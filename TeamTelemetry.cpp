#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <stdexcept>
#include "TeamTelemetry.h"
#include "Config.h"
#include "LayoutShare.h"
#include "Update.h"
#include "iracing.h"

// ---------------------------------------------------------------------------------------------
// Pure codec
// ---------------------------------------------------------------------------------------------

bool hmacSha256( const std::string& key, const uint8_t* data, size_t len, uint8_t out[32] )
{
    static BCRYPT_ALG_HANDLE alg = []() -> BCRYPT_ALG_HANDLE {
        BCRYPT_ALG_HANDLE h = NULL;
        return BCRYPT_SUCCESS( BCryptOpenAlgorithmProvider( &h, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG ) ) ? h : NULL;
    }();
    if( !alg )
        return false;

    BCRYPT_HASH_HANDLE h = NULL;
    if( !BCRYPT_SUCCESS( BCryptCreateHash( alg, &h, NULL, 0, (PUCHAR)key.data(), (ULONG)key.size(), 0 ) ) )
        return false;
    const bool ok = BCRYPT_SUCCESS( BCryptHashData( h, (PUCHAR)data, (ULONG)len, 0 ) ) &&
                    BCRYPT_SUCCESS( BCryptFinishHash( h, out, 32, 0 ) );
    BCryptDestroyHash( h );
    return ok;
}

static picojson::value num( double d )
{
    return picojson::value( std::isfinite( d ) ? d : 0.0 );  // picojson throws on NaN/inf
}

static std::string encodeBody( const Packet& p, size_t nvars )
{
    picojson::object o;
    o["v"] = picojson::value( 1.0 );
    o["name"] = picojson::value( p.name );
    o["seq"] = num( (double)p.seq );
    o["ts"] = num( (double)p.ts );
    if( p.echo )
    {
        o["echo"] = picojson::value( true );
        return picojson::value( o ).serialize();
    }
    o["driving"] = picojson::value( p.driving );
    if( !p.app.empty() )
        o["app"] = picojson::value( p.app );
    if( p.shares )
        o["shares"] = picojson::value( true );

    picojson::object slip, geom, vars;
    slip["VelocityX"] = num( p.data.slip.vx );
    slip["VelocityY"] = num( p.data.slip.vy );
    slip["YawRate"] = num( p.data.slip.yawRate );
    slip["SteeringWheelAngle"] = num( p.data.slip.steer );
    geom["cg_to_front_axle_m"] = num( p.geom.cgToFront );
    geom["cg_to_rear_axle_m"] = num( p.geom.cgToRear );
    geom["steering_ratio"] = num( p.geom.steeringRatio );
    for( size_t i = 0; i < nvars; ++i )
        vars[p.vars[i].first] = num( p.vars[i].second );
    o["slip"] = picojson::value( slip );
    o["geom"] = picojson::value( geom );
    o["vars"] = picojson::value( vars );
    if( p.driving && p.data.extra )
    {
        picojson::object inputs;
        inputs["throttle"] = num( p.data.throttle );
        inputs["brake"] = num( p.data.brake );
        inputs["lat"] = num( p.data.lat );
        inputs["lon"] = num( p.data.lon );
        if( std::isfinite( p.data.delta ) )
            inputs["delta"] = num( p.data.delta );
        if( validGear( p.data.gear ) )
            inputs["gear"] = num( p.data.gear );
        o["inputs"] = picojson::value( inputs );
    }
    if( p.driving && p.lap.valid )
    {
        picojson::object lap;
        lap["pct"] = num( p.lap.pct );
        lap["track"] = picojson::value( p.lap.track );
        lap["last"] = num( p.lap.lastLap );
        lap["pit"] = picojson::value( p.lap.onPit );
        if( validCar( p.lap.car ) )
            lap["car"] = picojson::value( p.lap.car );
        if( p.lap.incidents >= 0 && p.lap.incidents <= MAX_INCIDENTS )
            lap["inc"] = num( p.lap.incidents );
        o["lap"] = picojson::value( lap );
    }
    const char* prev = picojson::fractional_format();
    picojson::fractional_format() = "%.9g";  // round-trips any float; config.json keeps its 2 decimals
    const std::string body = picojson::value( o ).serialize();
    picojson::fractional_format() = prev;
    return body;
}

// Tag + body
static std::string signedDatagram( const std::string& body, const std::string& key )
{
    uint8_t tag[TEAM_TAG_LEN];
    if( !hmacSha256( key, (const uint8_t*)body.data(), body.size(), tag ) )
        return std::string();
    return std::string( (const char*)tag, TEAM_TAG_LEN ) + body;
}

std::string encodePacket( const Packet& p, const std::string& key, std::vector<std::string>* dropped )
{
    const size_t maxBody = TEAM_MAX_DATAGRAM - TEAM_TAG_LEN;
    size_t n = p.vars.size();
    std::string body = encodeBody( p, n );
    if( body.size() > maxBody )
    {
        // The body only grows with the number of vars kept: binary search the most that fit (0 always does)
        size_t lo = 0, hi = n;
        while( hi - lo > 1 )
        {
            const size_t mid = (lo + hi) / 2;
            if( encodeBody( p, mid ).size() <= maxBody )
                lo = mid;
            else
                hi = mid;
        }
        n = lo;
        body = encodeBody( p, n );
        if( dropped )
            for( size_t i = n; i < p.vars.size(); ++i )
                dropped->push_back( p.vars[i].first );
    }

    return signedDatagram( body, key );
}

// ts is 0, so the echo doesn't count for the latency
static std::string encodeOther( const std::string& name, uint64_t seq, const char* kind, const picojson::value& content, const std::string& key )
{
    picojson::object o;
    o["v"] = picojson::value( 1.0 );
    o["name"] = picojson::value( name );
    o["seq"] = num( (double)seq );
    o["ts"] = picojson::value( 0.0 );
    o[kind] = content;
    const std::string body = picojson::value( o ).serialize();
    return body.size() <= TEAM_MAX_DATAGRAM - TEAM_TAG_LEN ? signedDatagram( body, key ) : std::string();
}

std::string encodeShare( const std::string& name, uint64_t seq, const PortableLayout& layout, uint64_t id, const std::string& key )
{
    return encodeOther( name, seq, "share", shareToJson( layout, id ), key );
}

std::string encodeAnswer( const ShareAnswer& answer, uint64_t seq, const std::string& key )
{
    picojson::object got;
    got["from"] = picojson::value( answer.from );
    got["id"] = num( (double)answer.id );
    return encodeOther( answer.by, seq, "got", picojson::value( got ), key );
}

static bool getNum( const picojson::object& o, const char* k, double& out )
{
    picojson::object::const_iterator it = o.find( k );
    if( it == o.end() || !it->second.is<double>() )
        return false;
    out = it->second.get<double>();
    return true;
}

static bool getNum( const picojson::object& o, const char* k, float& out )
{
    double d;
    if( !getNum( o, k, d ) )
        return false;
    out = (float)d;
    return true;
}

// Also false for a number that doesn't fit in a float
static bool getFinite( const picojson::object& o, const char* k, float& out )
{
    float f;
    if( !getNum( o, k, f ) || !std::isfinite( f ) )
        return false;
    out = f;
    return true;
}

static const picojson::object* getObj( const picojson::object& o, const char* k )
{
    picojson::object::const_iterator it = o.find( k );
    return it != o.end() && it->second.is<picojson::object>() ? &it->second.get<picojson::object>() : NULL;
}

static size_t utf8Chars( const std::string& s )
{
    size_t n = 0;
    for( unsigned char c : s )
        n += (c & 0xC0) != 0x80;
    return n;
}

// What all datagrams have: the tag, v, name, seq and ts. o: the whole body.
static bool openDatagram( const uint8_t* buf, size_t len, const std::string& key, picojson::object& o, Packet& p )
{
    if( len <= TEAM_TAG_LEN || len > TEAM_MAX_DATAGRAM )
        return false;

    uint8_t tag[TEAM_TAG_LEN];
    if( !hmacSha256( key, buf + TEAM_TAG_LEN, len - TEAM_TAG_LEN, tag ) )
        return false;
    uint8_t diff = 0;  // constant time
    for( size_t i = 0; i < TEAM_TAG_LEN; ++i )
        diff |= tag[i] ^ buf[i];
    if( diff )
        return false;

    picojson::value v;
    std::string err;
    const char* first = (const char*)buf + TEAM_TAG_LEN;
    const char* last = (const char*)buf + len;
    try
    {
        picojson::parse( v, first, last, &err );
    }
    catch( const std::overflow_error& )  // picojson throws on numbers like 1e999
    {
        return false;
    }
    if( !err.empty() || !v.is<picojson::object>() )
        return false;
    o = v.get<picojson::object>();

    double d;
    if( !getNum( o, "v", d ) || d != 1.0 )
        return false;

    picojson::object::const_iterator name = o.find( "name" );
    if( name == o.end() || !name->second.is<std::string>() )
        return false;
    p.name = name->second.get<std::string>();
    const size_t chars = utf8Chars( p.name );
    if( chars < 1 || chars > 32 )
        return false;

    if( !getNum( o, "seq", d ) || d < 0 || d > 9007199254740991.0 )
        return false;
    p.seq = (uint64_t)d;

    if( getNum( o, "ts", d ) && d >= 0 && d < 1.8e19 )
        p.ts = (uint64_t)d;

    picojson::object::const_iterator echo = o.find( "echo" );
    p.echo = echo != o.end() && echo->second.is<bool>() && echo->second.get<bool>();
    return true;
}

static bool readTelemetry( const picojson::object& o, Packet& p )
{
    double d;
    if( !p.echo )
    {
        picojson::object::const_iterator driving = o.find( "driving" );
        p.driving = driving != o.end() && driving->second.is<bool>() && driving->second.get<bool>();

        const picojson::object::const_iterator app = o.find( "app" );
        if( app != o.end() && app->second.is<std::string>() )
        {
            const std::string version = app->second.get<std::string>();
            int numbers[4];
            if( version == "dev" || parseVersion( version, numbers ) )
                p.app = version;
        }

        const picojson::object::const_iterator shares = o.find( "shares" );
        p.shares = shares != o.end() && shares->second.is<bool>() && shares->second.get<bool>();

        const picojson::object* slip = getObj( o, "slip" );
        const picojson::object* geom = getObj( o, "geom" );
        if( !slip || !geom ||
            !getFinite( *slip, "VelocityX", p.data.slip.vx ) || !getFinite( *slip, "VelocityY", p.data.slip.vy ) ||
            !getFinite( *slip, "YawRate", p.data.slip.yawRate ) || !getFinite( *slip, "SteeringWheelAngle", p.data.slip.steer ) ||
            !getFinite( *geom, "cg_to_front_axle_m", p.geom.cgToFront ) || !getFinite( *geom, "cg_to_rear_axle_m", p.geom.cgToRear ) ||
            !getFinite( *geom, "steering_ratio", p.geom.steeringRatio ) )
            return false;

        if( const picojson::object* vars = getObj( o, "vars" ) )
            for( const auto& kv : *vars )
                if( kv.second.is<double>() )
                    p.vars.push_back( std::make_pair( kv.first, kv.second.get<double>() ) );

        if( const picojson::object* inputs = getObj( o, "inputs" ) )
        {
            p.data.extra = getFinite( *inputs, "throttle", p.data.throttle ) && getFinite( *inputs, "brake", p.data.brake ) &&
                           getFinite( *inputs, "lat", p.data.lat ) && getFinite( *inputs, "lon", p.data.lon );
            getFinite( *inputs, "delta", p.data.delta );
            if( getNum( *inputs, "gear", d ) && validGear( d ) )
                p.data.gear = (int)d;
        }

        if( const picojson::object* lap = getObj( o, "lap" ) )
        {
            const picojson::object::const_iterator track = lap->find( "track" );
            const picojson::object::const_iterator pit = lap->find( "pit" );
            float lastLap = 0;
            getFinite( *lap, "last", lastLap );
            if( getNum( *lap, "pct", d ) && track != lap->end() && track->second.is<std::string>() )
                p.lap = makeLapPos( d, track->second.get<std::string>(), lastLap, pit != lap->end() && pit->second.is<bool>() && pit->second.get<bool>() );

            const picojson::object::const_iterator car = lap->find( "car" );
            if( p.lap.valid && car != lap->end() && car->second.is<std::string>() && validCar( car->second.get<std::string>() ) )
                p.lap.car = car->second.get<std::string>();
            if( p.lap.valid && getNum( *lap, "inc", d ) && d >= 0 && d <= MAX_INCIDENTS && d == floor( d ) )
                p.lap.incidents = (int)d;
        }
    }

    return true;
}

Datagram decodeDatagram( const uint8_t* buf, size_t len, const std::string& key, Packet& packet, Offer& offer, ShareAnswer& answer )
{
    picojson::object o;
    Packet p;
    if( !openDatagram( buf, len, key, o, p ) )
        return Datagram::Invalid;

    // Whatever else is in one with these, it never counts as telemetry
    const picojson::object::const_iterator share = o.find( "share" );
    if( !p.echo && share != o.end() )
    {
        Offer read;
        read.from = p.name;
        if( !shareFromJson( share->second, read.layout, read.id ) )
            return Datagram::Invalid;
        offer = read;
        return Datagram::Layout;
    }
    if( !p.echo && o.count( "got" ) )
    {
        const picojson::object* const got = getObj( o, "got" );
        if( !got || !got->count( "from" ) || !got->count( "id" ) || !got->at( "from" ).is<std::string>() || !shareId( got->at( "id" ) ) )
            return Datagram::Invalid;
        answer.by = p.name;
        answer.from = got->at( "from" ).get<std::string>();
        answer.id = shareId( got->at( "id" ) );
        return Datagram::Answer;
    }

    if( !readTelemetry( o, p ) )
        return Datagram::Invalid;
    packet = p;
    return Datagram::Telemetry;
}

bool decodePacket( const uint8_t* buf, size_t len, const std::string& key, Packet& out )
{
    Offer offer;
    ShareAnswer answer;
    return decodeDatagram( buf, len, key, out, offer, answer ) == Datagram::Telemetry;
}

float p95( std::vector<float> samples )
{
    if( samples.empty() )
        return -1.0f;
    std::sort( samples.begin(), samples.end() );
    const size_t rank = (95 * samples.size() + 99) / 100;  // nearest rank, ceil(0.95 n)
    return samples[rank - 1];
}

bool peerAccept( PeerTable& peers, const Packet& p, double now )
{
    PeerTable::iterator it = peers.find( p.name );
    if( it != peers.end() && p.seq <= it->second.last.seq )
        return false;
    Peer& peer = peers[p.name];
    peer.last = p;
    peer.lastSeen = now;
    if( p.driving && p.lap.valid )
    {
        if( peer.traceTrack != p.lap.track )
            peer.trace.clear();
        peer.traceTrack = p.lap.track;
        peer.trace.add( p.lap.pct, p.data, p.ts / 1e6 );
    }
    if( p.driving ? peer.recorder.add( p.lap, p.data, p.geom, p.ts / 1e6 ) : peer.recorder.interrupt() )
        peer.finished++;
    return true;
}

std::vector<std::pair<std::string,const Lap*>> takeNewLaps( PeerTable& peers, const std::string& myName )
{
    std::vector<std::pair<std::string,const Lap*>> laps;
    for( auto& kv : peers )
    {
        Peer& peer = kv.second;
        if( peer.taken == peer.finished )
            continue;
        peer.taken = peer.finished;
        const Lap* lap = peer.recorder.last();
        if( lap && kv.first != myName )  // null if they are on another track already
            laps.push_back( std::make_pair( kv.first, lap ) );
    }
    return laps;
}

static std::string cutToWireLimit( std::string s )
{
    size_t cut = 0, chars = 0;  // cut before the 33rd UTF-8 sequence
    while( cut < s.size() && !(((unsigned char)s[cut] & 0xC0) != 0x80 && ++chars > 32) )
        cut++;
    s.resize( cut );
    return s;
}

std::string cp1252ToUtf8( const std::string& cp1252 )
{
    std::string out;
    const int nw = MultiByteToWideChar( 1252, 0, cp1252.data(), (int)cp1252.size(), NULL, 0 );
    if( nw > 0 )
    {
        std::wstring w( nw, L'\0' );
        MultiByteToWideChar( 1252, 0, cp1252.data(), (int)cp1252.size(), &w[0], nw );
        out.resize( WideCharToMultiByte( CP_UTF8, 0, w.data(), nw, NULL, 0, NULL, NULL ) );
        WideCharToMultiByte( CP_UTF8, 0, w.data(), nw, &out[0], (int)out.size(), NULL, NULL );
    }
    return out;
}

std::string teamWireName( const std::string& cp1252 )
{
    return cutToWireLimit( cp1252ToUtf8( cp1252 ) );
}

std::string teamMyName( const std::string& override, const std::string& iracingName, const std::string& remembered, int userId )
{
    // config.json is already UTF-8
    if( !override.empty() )
        return cutToWireLimit( override );
    if( !iracingName.empty() )
        return iracingName;
    if( !remembered.empty() )
        return cutToWireLimit( remembered );
    return userId > 0 ? "User " + std::to_string( userId ) : "";
}

static bool isDriving( const Peer& p, double now )
{
    return p.last.driving && now - p.lastSeen < 1.0;
}

const Peer* drivingPeer( const PeerTable& peers, double now )
{
    const Peer* best = NULL;
    for( const auto& kv : peers )
        if( isDriving( kv.second, now ) && (!best || kv.second.lastSeen > best->lastSeen) )
            best = &kv.second;
    return best;
}

bool echoAccept( std::deque<Packet>& sent, const Packet& echo, Peer& self, double now )
{
    while( !sent.empty() && sent.front().seq < echo.seq )
        sent.pop_front();
    if( sent.empty() || sent.front().seq != echo.seq )
        return false;
    self.last = sent.front();
    self.lastSeen = now;
    sent.pop_front();
    return true;
}

const Peer* peerByName( const PeerTable& peers, const Peer& self, const std::string& myName, const std::string& name, double now )
{
    const Peer* p = &self;
    if( name != myName )
    {
        const PeerTable::const_iterator it = peers.find( name );
        if( it == peers.end() )
            return NULL;
        p = &it->second;
    }
    return isDriving( *p, now ) ? p : NULL;
}

std::vector<std::string> outdatedPeers( const PeerTable& peers, const std::string& myName, const std::string& myVersion )
{
    std::vector<std::string> names;
    int numbers[4];
    if( !parseVersion( myVersion, numbers ) )
        return names;
    for( const auto& kv : peers )
    {
        const std::string& app = kv.second.last.app;
        if( kv.first != myName && app != "dev" && ( app.empty() || compareVersions( app, myVersion ) < 0 ) )
            names.push_back( kv.first );
    }
    return names;
}

std::vector<std::string> onlinePeers( const PeerTable& peers, const std::string& myName, bool shares, double now )
{
    std::vector<std::string> names;
    for( const auto& kv : peers )
        if( kv.first != myName && kv.second.last.shares == shares && now - kv.second.lastSeen < SHARE_SECONDS )
            names.push_back( kv.first );
    return names;
}

RowSource rowSource( const Peer* p, const LapPos& mine, bool linedUp, RowData& data, SlipGeom& geom )
{
    if( !p )
        return RowSource::None;
    data = p->last.data;
    geom = p->last.geom;
    if( !linedUp )
        return RowSource::Live;
    if( !p->last.lap.valid )
        return data.extra ? RowSource::LiveNoSpot : RowSource::LiveOldVersion;
    if( !mine.valid || mine.onPit )  // in the pit stall the position doesn't change, which would freeze the row
        return RowSource::LiveNoSpot;
    if( mine.track != p->last.lap.track )
        return RowSource::LiveOtherTrack;
    if( p->trace.at( mine.pct, data ) )
        return RowSource::LinedUp;
    data = RowData();
    return RowSource::NotHereYet;
}

SlipInputs sampleSlipInputs( double t )
{
    SlipInputs in;
    in.vx = 40.0f;
    in.vy = (float)( 3.5 * sin( 0.8 * t + 0.6 ) );
    in.yawRate = (float)( 0.5 * sin( 0.8 * t ) );
    in.steer = (float)( 0.8 * sin( 0.5 * t + 1.0 ) );
    return in;
}

RowData sampleRowData( double t )
{
    RowData d;
    d.slip = sampleSlipInputs( t );
    d.extra = true;
    d.throttle = (float)( 0.5 + 0.4 * sin( 0.7 * t ) );
    d.brake = (float)( 0.5 - 0.4 * sin( 0.7 * t + 0.5 ) );
    d.lat = (float)( 15.0 * sin( 0.8 * t ) );
    d.lon = (float)( 10.0 * sin( 0.7 * t + 0.3 ) );
    d.delta = (float)( 1.2 * sin( 0.4 * t ) );
    d.gear = 2 + (int)fmod( t / 1.5, 4 );
    return d;
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

namespace
{
    struct TeamVar
    {
        std::string label;      // as configured, e.g. "Throttle" or "CarIdxLap[3]"
        irsdkCVar   cvar;
        int         entry = 0;
        bool        warned = false;
    };

    bool                    g_wsa = false;
    SOCKET                  g_sock = INVALID_SOCKET;
    std::string             g_key;
    std::string             g_host;
    int                     g_port = 0;
    sockaddr_in             g_addr = {};
    bool                    g_resolved = false;
    bool                    g_resolveFailLogged = false;
    double                  g_resolveAt = 0;
    std::vector<TeamVar>    g_vars;
    bool                    g_droppedWarned = false;
    PeerTable               g_peers;
    std::deque<Packet>      g_unechoed;     // sent, echo not received yet
    Peer                    g_self;         // my own telemetry as echoed by the relay
    std::string             g_myName;
    std::string             g_nameOverride;
    std::string             g_rememberedName;   // my iRacing name, for when iRacing doesn't list me as a driver
    uint64_t                g_seq = 0;
    double                  g_nextSend = 0;
    double                  g_nextKeepalive = 0;
    double                  g_statsStart = 0;
    unsigned                g_sent = 0;
    std::vector<float>      g_rttMs;
    ShareSender             g_share;        // my layout on its way to the teammates
    ShareInbox              g_inbox;        // theirs. Kept until the app exits, also without a key.
}

static double nowSec()
{
    return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch() ).count();
}

static uint64_t nowUs()
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>( std::chrono::steady_clock::now().time_since_epoch() ).count();
}

static void closeSocket()
{
    if( g_sock != INVALID_SOCKET )
        closesocket( g_sock );
    g_sock = INVALID_SOCKET;
}

SlipGeom readSlipGeom( const std::string& section )
{
    SlipGeom g;
    g.cgToFront = g_cfg.getFloat( section, "cg_to_front_axle_m", g.cgToFront );
    g.cgToRear = g_cfg.getFloat( section, "cg_to_rear_axle_m", g.cgToRear );
    g.steeringRatio = g_cfg.getFloat( section, "steering_ratio", g.steeringRatio );
    return g;
}

void team_init()
{
    const std::string key = g_cfg.getString( "General", "team_key", "" );
    const std::string host = g_cfg.getString( "General", "relay_host", "slideguide.tinetti.net" );
    const int port = g_cfg.getInt( "General", "relay_port", 47800 );
    g_nameOverride = g_cfg.getString( "General", "team_name", "" );
    g_rememberedName = g_cfg.getString( "General", "iracing_name", "" );

    g_vars.clear();
    g_droppedWarned = false;
    for( const std::string& label : g_cfg.getStringVec( "General", "team_vars", std::vector<std::string>() ) )
    {
        TeamVar v;
        v.label = label;
        const size_t br = label.find( '[' );
        v.cvar.setVarName( label.substr( 0, br ).c_str() );
        if( br != std::string::npos )
            v.entry = atoi( label.c_str() + br + 1 );
        g_vars.push_back( v );
    }

    if( key.empty() )
    {
        if( g_sock != INVALID_SOCKET )
            printf( "team: telemetry disabled (General.team_key is empty)\n" );
        team_shutdown();
        return;
    }

    if( key != g_key )
    {
        g_peers.clear();
        g_share = ShareSender();
    }
    if( !g_seq )  // wall-clock ms, so seq keeps rising across app restarts (the relay never forgets last_seq)
        g_seq = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() ).count();
    g_key = key;

    if( !g_wsa )
    {
        WSADATA wsa;
        if( WSAStartup( MAKEWORD(2,2), &wsa ) != 0 )
        {
            printf( "team: could not initialize Winsock; telemetry disabled\n" );
            return;
        }
        g_wsa = true;
    }

    if( g_sock == INVALID_SOCKET )
    {
        g_sock = socket( AF_INET, SOCK_DGRAM, IPPROTO_UDP );
        sockaddr_in any = {};
        any.sin_family = AF_INET;
        u_long nonBlocking = 1;
        if( g_sock == INVALID_SOCKET ||
            bind( g_sock, (const sockaddr*)&any, sizeof(any) ) != 0 ||   // so recvfrom works before the first send
            ioctlsocket( g_sock, FIONBIO, &nonBlocking ) != 0 )
        {
            printf( "team: could not create UDP socket (error %d); telemetry disabled\n", WSAGetLastError() );
            closeSocket();
            return;
        }
        g_host.clear();  // forces a resolve and the "active" message below
    }

    if( host != g_host || port != g_port )
    {
        g_host = host;
        g_port = port;
        g_resolved = false;
        g_resolveFailLogged = false;
        g_resolveAt = 0;
        printf( "team: telemetry active, relay %s:%d\n", g_host.c_str(), g_port );
    }
}

void team_shutdown()
{
    closeSocket();
    if( g_wsa )
        WSACleanup();
    g_wsa = false;
    g_key.clear();
    g_host.clear();
    g_resolved = false;
    g_peers.clear();
    g_unechoed.clear();
    g_self = Peer();
    g_share = ShareSender();
    g_myName.clear();
}

// shortcut: getaddrinfo blocks the main loop while it runs (fast when cached or for an IP literal); move it to a thread if slow DNS ever shows up as stutter.
static void resolveRelay( double now )
{
    if( now < g_resolveAt )  // re-resolved every 5 min so a changed relay IP is picked up; the old address is kept on failure
        return;

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = NULL;
    char port[16];
    sprintf( port, "%d", g_port );
    if( getaddrinfo( g_host.c_str(), port, &hints, &res ) == 0 && res && res->ai_addrlen <= sizeof(g_addr) )
    {
        memcpy( &g_addr, res->ai_addr, res->ai_addrlen );
        g_resolved = true;
        g_resolveFailLogged = false;
        g_resolveAt = now + 300.0;
    }
    else
    {
        if( !g_resolveFailLogged )
            printf( "team: could not resolve relay host %s; retrying every 30 s\n", g_host.c_str() );
        g_resolveFailLogged = true;
        g_resolveAt = now + 30.0;
    }
    if( res )
        freeaddrinfo( res );
}

static bool sendDatagram( const std::string& d )
{
    return !d.empty() && sendto( g_sock, d.data(), (int)d.size(), 0, (const sockaddr*)&g_addr, sizeof(g_addr) ) != SOCKET_ERROR;
}

// Every attempt needs a new seq, or the relay drops it as a replay. The id stays.
static void sendShare( double now )
{
    if( !g_resolved || g_myName.empty() || !g_share.due( now ) )
        return;
    const uint64_t seq = ++g_seq;
    if( !g_share.id )
        g_share.id = seq;
    sendDatagram( encodeShare( g_myName, seq, g_share.layout, g_share.id, g_key ) );
}

static void receive( double now )
{
    uint8_t buf[TEAM_MAX_DATAGRAM + 1];  // one extra byte so oversized datagrams are seen as such
    for( ;; )
    {
        const int n = recvfrom( g_sock, (char*)buf, (int)sizeof(buf), 0, NULL, NULL );
        if( n == SOCKET_ERROR )
        {
            const int e = WSAGetLastError();
            if( e == WSAECONNRESET || e == WSAEMSGSIZE )  // ICMP port unreachable from an earlier send, or an oversized datagram
                continue;
            break;  // WSAEWOULDBLOCK (drained) or anything else: try again next tick
        }

        Packet p;
        Offer offer;
        ShareAnswer answer;
        const Datagram kind = decodeDatagram( buf, (size_t)n, g_key, p, offer, answer );
        if( kind == Datagram::Layout )
        {
            if( offer.from == g_myName )
                continue;
            g_inbox.receive( offer );
            // Also when it was seen before: the last answer may be lost
            if( g_resolved && !g_myName.empty() )
                sendDatagram( encodeAnswer( { g_myName, offer.from, offer.id }, ++g_seq, g_key ) );
            continue;
        }
        if( kind == Datagram::Answer )
        {
            if( answer.from == g_myName && answer.by != g_myName )
                g_share.got( answer.by, answer.id );
            continue;
        }
        if( kind != Datagram::Telemetry )
            continue;

        if( p.name == g_myName )
        {
            const uint64_t us = nowUs();
            if( p.echo && p.ts && p.ts <= us )
                g_rttMs.push_back( (us - p.ts) / 1000.0f );
            if( p.echo )
                echoAccept( g_unechoed, p, g_self, now );
        }
        else if( !p.echo )
            peerAccept( g_peers, p, now );
    }
}

bool localRowData( RowData& out )
{
    if( !ir_IsOnTrack.getBool() || !ir_IsOnTrackCar.getBool() )  // both, like ir_tick()
        return false;

    out.slip.vx = ir_VelocityX.getFloat();                  // Forward velocity at CG (m/s)
    out.slip.vy = ir_VelocityY.getFloat();                  // Lateral velocity at CG (m/s)
    out.slip.yawRate = ir_YawRate.getFloat();               // Yaw rate (rad/s)
    out.slip.steer = ir_SteeringWheelAngle.getFloat();      // Steering wheel angle (rad)
    out.extra = true;
    out.throttle = ir_Throttle.getFloat();
    out.brake = ir_Brake.getFloat();
    out.lat = ir_LatAccel.getFloat();
    out.lon = ir_LongAccel.getFloat();
    out.delta = ir_LapDeltaToBestLap_OK.getBool() ? ir_LapDeltaToBestLap.getFloat() : NAN;
    out.gear = ir_Gear.isValid() && validGear( ir_Gear.getInt() ) ? ir_Gear.getInt() : GEAR_UNKNOWN;  // without the variable it reads 0, neutral
    return true;
}

LapPos team_myLapPos()
{
    if( !ir_LapDistPct.isValid() )  // or it would read as 0, the start line
        return LapPos();
    LapPos p = makeLapPos( ir_LapDistPct.getFloat(), ir_session.trackName, ir_LapLastLapTime.getFloat(), ir_OnPitRoad.getBool() );
    if( p.valid && ir_PlayerCarMyIncidentCount.isValid() )
        p.incidents = ir_PlayerCarMyIncidentCount.getInt();
    if( p.valid && validCar( ir_session.carPath ) )
        p.car = ir_session.carPath;
    return p;
}

static void sendPacket( bool driving, const std::string& version )
{
    if( !g_resolved || g_myName.empty() )
        return;

    Packet p;
    p.driving = driving;
    p.name = g_myName;
    p.app = version;
    p.shares = true;
    p.seq = ++g_seq;
    p.ts = nowUs();
    p.geom = readSlipGeom( "OverlaySlipAngleFrontRear" );  // this PC's tuning for the car being driven
    if( driving )
    {
        localRowData( p.data );
        p.lap = team_myLapPos();

        for( TeamVar& v : g_vars )
        {
            if( !v.cvar.isValid() || v.entry < 0 || v.entry >= v.cvar.getCount() )
            {
                if( !v.warned )
                    printf( "team: unknown irsdk var '%s' in General.team_vars, skipped\n", v.label.c_str() );
                v.warned = true;
                continue;
            }
            p.vars.push_back( std::make_pair( v.label, v.cvar.getDouble( v.entry ) ) );
        }
    }

    std::vector<std::string> dropped;
    const std::string d = encodePacket( p, g_key, &dropped );
    if( !dropped.empty() && !g_droppedWarned )
    {
        printf( "team: packet over %u bytes, not sending these General.team_vars:", (unsigned)TEAM_MAX_DATAGRAM );
        for( const std::string& name : dropped )
            printf( " %s", name.c_str() );
        printf( "\n" );
        g_droppedWarned = true;
    }

    if( sendDatagram( d ) )
    {
        if( driving )
            g_sent++;
        g_unechoed.push_back( p );
        if( g_unechoed.size() > 100 )  // 5 s at 20 Hz; bounds it while the relay is unreachable
            g_unechoed.pop_front();
    }
}

static void printStats( bool driving, double now )
{
    // Windows only cover time spent driving, so hz is the real send rate
    if( !driving || g_statsStart == 0 )
    {
        g_statsStart = now;
        g_sent = 0;
        g_rttMs.clear();
        return;
    }
    if( now - g_statsStart < 30.0 )
        return;

    unsigned peers = 0;
    for( const auto& kv : g_peers )
        peers += now - kv.second.lastSeen < 10.0;

    const float p = p95( g_rttMs );
    char p95Str[32] = "n/a";
    if( p >= 0 )
        sprintf( p95Str, "%.1f", p );

    char line[256];
    sprintf( line, "team: hz=%.1f sent=%u echoes=%u p95_ms=%s peers=%u",
        g_sent / (now - g_statsStart), g_sent, (unsigned)g_rttMs.size(), p95Str, peers );
    printf( "%s\n", line );

    // No echoes: app log only, so the latency log's check never reads "n/a" as 0
    if( p >= 0 )
    {
        if( FILE* f = fopen( "telemetry-latency.log", "a" ) )
        {
            fprintf( f, "%s\n", line );
            fclose( f );
        }
    }

    g_statsStart = now;
    g_sent = 0;
    g_rttMs.clear();
}

void team_tick( ConnectionStatus status, const std::string& version )
{
    if( g_sock == INVALID_SOCKET )
        return;

    const double now = nowSec();
    const bool driving = status == ConnectionStatus::DRIVING;

    // The local user, not the car's current driver (in team sessions those differ for a spectating teammate)
    const std::string iracingName = teamWireName( ir_session.localUserName );
    if( !iracingName.empty() && iracingName != g_rememberedName )
    {
        g_rememberedName = iracingName;
        g_cfg.setString( "General", "iracing_name", iracingName );
        g_cfg.save();
    }
    g_myName = teamMyName( g_nameOverride, iracingName, g_rememberedName, ir_session.localUserId );

    receive( now );
    resolveRelay( now );

    if( driving )
    {
        if( now - g_nextSend > 0.1 )  // just started driving or the loop stalled: restart the schedule instead of bursting
            g_nextSend = now;
        if( now >= g_nextSend )
        {
            sendPacket( true, version );
            g_nextSend += 0.05;
        }
    }
    else if( now >= g_nextKeepalive )
    {
        sendPacket( false, version );  // clears our DRIVING flag on viewers and keeps the relay's NAT mapping, so we can receive
        g_nextKeepalive = now + 1.0;
    }

    sendShare( now );

    printStats( driving, now );
}

RowSource team_row( const std::string& name, const LapPos& mine, RowData& data, SlipGeom& geom )
{
    if( name.empty() )  // also while my own name is unknown
        return RowSource::None;
    return rowSource( peerByName( g_peers, g_self, g_myName, name, nowSec() ), mine, name != g_myName, data, geom );
}

std::vector<std::pair<std::string,const Lap*>> team_lastLaps( const std::string& track )
{
    std::vector<std::pair<std::string,const Lap*>> laps;
    for( const auto& kv : g_peers )
    {
        const Lap* lap = kv.second.recorder.last();
        if( lap && lap->track == track && kv.first != g_myName )
            laps.push_back( std::make_pair( kv.first, lap ) );
    }
    return laps;
}

std::vector<std::pair<std::string,const Lap*>> team_newLaps()
{
    return takeNewLaps( g_peers, g_myName );
}

std::vector<std::string> team_names()
{
    std::set<std::string> names;  // g_peers can hold my own name too, after a rename
    for( const auto& kv : g_peers )
        names.insert( kv.first );
    if( !g_myName.empty() )
        names.insert( g_myName );
    return std::vector<std::string>( names.begin(), names.end() );
}

std::vector<std::string> team_outdated( const std::string& version )
{
    return outdatedPeers( g_peers, g_myName, version );
}

std::string team_myName()
{
    return g_myName;
}

bool team_isSetUp()
{
    return !g_key.empty();
}

std::string team_cantShare()
{
    const double now = nowSec();
    if( g_key.empty() )
        return "Enter the team key in Settings first";
    if( g_myName.empty() )
        return "Enter your name in Settings first";
    if( onlinePeers( g_peers, g_myName, true, now ).empty() && onlinePeers( g_peers, g_myName, false, now ).empty() )
        return "No teammate is online";
    return std::string();
}

bool team_share( const PortableLayout& layout )
{
    if( !team_cantShare().empty() )
        return false;
    const double now = nowSec();
    g_share.start( layout, onlinePeers( g_peers, g_myName, true, now ), onlinePeers( g_peers, g_myName, false, now ), now );
    return true;
}

std::string team_shareLine()
{
    return g_share.line( nowSec() );
}

const std::vector<Offer>& team_offers()
{
    return g_inbox.offers;
}

bool team_takeOffer( const std::string& from, uint64_t id, Offer& out )
{
    const Offer* const o = g_inbox.find( from, id );
    if( !o )
        return false;
    out = *o;
    return g_inbox.remove( from, id );
}

std::string team_teammateName()
{
    const Peer* p = drivingPeer( g_peers, nowSec() );
    return p ? p->last.name : std::string();
}
