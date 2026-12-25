// Assert-based tests for the team telemetry codec, the management window messages, the stack layout and
// the config lists. Exit code 0 = all passed.

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <deque>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <vector>
#include "../Config.h"
#include "../PanelMessages.h"
#include "../StackLayout.h"
#include "../TeamTelemetry.h"
#include "../picojson.h"

static int g_failures = 0;
#define CHECK(cond) do { if( !(cond) ) { printf( "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond ); g_failures++; } } while(0)

static const std::string KEY = "team-relay-test-key-v1";

static std::vector<uint8_t> unhex( const std::string& s )
{
    std::vector<uint8_t> out;
    for( size_t i = 0; i + 1 < s.size(); i += 2 )
        out.push_back( (uint8_t)strtoul( s.substr(i,2).c_str(), NULL, 16 ) );
    return out;
}

static bool decodeStr( const std::string& d, const std::string& key, Packet& out )
{
    return decodePacket( (const uint8_t*)d.data(), d.size(), key, out );
}

// A datagram with a valid MAC over an arbitrary body
static std::string signedBody( const std::string& body, const std::string& key = KEY )
{
    uint8_t tag[32];
    hmacSha256( key, (const uint8_t*)body.data(), body.size(), tag );
    return std::string( (const char*)tag, 32 ) + body;
}

static Packet sample()
{
    Packet p;
    p.name = "Jane Doe";
    p.driving = true;
    p.seq = 42;
    p.ts = 123456789;
    p.slip.vx = 41.25f; p.slip.vy = -0.75f; p.slip.yawRate = 0.5f; p.slip.steer = 0.25f;
    p.geom.cgToFront = 1.25f; p.geom.cgToRear = 1.5f; p.geom.steeringRatio = 12.0f;
    return p;
}

static void test_hmac_vector()
{
    std::ifstream f( TESTDATA_DIR "/hmac_vector.txt" );
    CHECK( f.good() );
    std::string line, key, body, mac;
    while( std::getline( f, line ) )
    {
        if( !line.empty() && line.back() == '\r' ) line.pop_back();
        if( line.rfind( "key=", 0 ) == 0 ) key = line.substr( 4 );
        if( line.rfind( "body=", 0 ) == 0 ) body = line.substr( 5 );
        if( line.rfind( "mac=", 0 ) == 0 ) mac = line.substr( 4 );
    }
    const std::vector<uint8_t> k = unhex( key ), b = unhex( body ), m = unhex( mac );
    CHECK( k.size() == 22 && m.size() == 32 && !b.empty() );
    const std::string keyStr( k.begin(), k.end() );
    CHECK( keyStr == KEY );

    uint8_t tag[32] = {};
    CHECK( hmacSha256( keyStr, b.data(), b.size(), tag ) );
    CHECK( m.size() == 32 && memcmp( tag, m.data(), 32 ) == 0 );

    std::vector<uint8_t> dgram( m );
    dgram.insert( dgram.end(), b.begin(), b.end() );
    Packet p;
    CHECK( decodePacket( dgram.data(), dgram.size(), keyStr, p ) );
    CHECK( p.name == "Jane Doe" && p.driving && !p.echo && p.seq == 42 && p.ts == 123456789 );
    CHECK( p.slip.vx == 41.2f && p.slip.vy == -0.8f && p.slip.yawRate == 0.12f && p.slip.steer == 0.31f );
    CHECK( p.geom.cgToFront == 1.3f && p.geom.cgToRear == 1.4f && p.geom.steeringRatio == 14.0f );
    CHECK( p.vars.size() == 2 );
}

static void test_roundtrip()
{
    for( int nvars : { 0, 3 } )
    {
        Packet in = sample();
        for( int i = 0; i < nvars; ++i )
            in.vars.push_back( std::make_pair( "Var" + std::to_string(i), i * 0.5 ) );

        std::vector<std::string> dropped;
        const std::string d = encodePacket( in, KEY, &dropped );
        CHECK( dropped.empty() );
        CHECK( d.size() > 32 && d.size() <= TEAM_MAX_DATAGRAM );

        Packet out;
        CHECK( decodeStr( d, KEY, out ) );
        CHECK( out.name == in.name && out.driving == in.driving && !out.echo && out.seq == in.seq && out.ts == in.ts );
        CHECK( out.slip.vx == in.slip.vx && out.slip.vy == in.slip.vy && out.slip.yawRate == in.slip.yawRate && out.slip.steer == in.slip.steer );
        CHECK( out.geom.cgToFront == in.geom.cgToFront && out.geom.cgToRear == in.geom.cgToRear && out.geom.steeringRatio == in.geom.steeringRatio );
        CHECK( (int)out.vars.size() == nvars );
        for( const auto& v : out.vars )  // vars come back in key order, so match by name
        {
            const int i = atoi( v.first.c_str() + 3 );
            CHECK( v.first == "Var" + std::to_string(i) && v.second == i * 0.5 );
        }
    }

    // Not driving
    Packet in = sample();
    in.driving = false;
    Packet out;
    CHECK( decodeStr( encodePacket( in, KEY, NULL ), KEY, out ) && !out.driving );

    // Echo (as the relay sends it)
    Packet echo;
    CHECK( decodeStr( signedBody( "{\"v\":1,\"echo\":true,\"name\":\"A\",\"seq\":5,\"ts\":77}" ), KEY, echo ) );
    CHECK( echo.echo && echo.name == "A" && echo.seq == 5 && echo.ts == 77 );

    // Non-finite values must not break encoding
    in = sample();
    in.vars.push_back( std::make_pair( std::string("Nan"), std::numeric_limits<double>::quiet_NaN() ) );
    CHECK( decodeStr( encodePacket( in, KEY, NULL ), KEY, out ) && out.vars.size() == 1 && out.vars[0].second == 0 );
}

static void test_cap_1200()
{
    Packet in = sample();
    for( int i = 0; i < 200; ++i )
        in.vars.push_back( std::make_pair( "SomeLongTelemetryVarName" + std::to_string(i), -1234.5 ) );

    std::vector<std::string> dropped;
    const std::string d = encodePacket( in, KEY, &dropped );
    CHECK( d.size() <= TEAM_MAX_DATAGRAM );
    CHECK( !dropped.empty() );
    CHECK( !dropped.empty() && dropped.back() == "SomeLongTelemetryVarName199" );  // trailing ones go first

    Packet out;
    CHECK( decodeStr( d, KEY, out ) );
    CHECK( out.vars.size() + dropped.size() == 200 );
    CHECK( !out.vars.empty() );

    // One more var would not have fit
    Packet more = in;
    more.vars.resize( out.vars.size() + 1 );
    std::vector<std::string> dropped2;
    encodePacket( more, KEY, &dropped2 );
    CHECK( dropped2.size() == 1 );
}

static void test_reject()
{
    const std::string good = encodePacket( sample(), KEY, NULL );
    Packet out;
    CHECK( decodeStr( good, KEY, out ) );

    // Flipped byte anywhere (tag or body)
    for( size_t i = 0; i < good.size(); ++i )
    {
        std::string bad = good;
        bad[i] ^= 0x01;
        CHECK( !decodeStr( bad, KEY, out ) );
    }

    CHECK( !decodeStr( good, "wrong-key", out ) );

    // Every truncation
    for( size_t n = 0; n < good.size(); ++n )
        CHECK( !decodePacket( (const uint8_t*)good.data(), n, KEY, out ) );

    // Oversized
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"pad\":\"" + std::string( 1200, 'x' ) + "\"}" ), KEY, out ) );

    const std::string slipGeom = ",\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                 ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}";
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );  // control: valid

    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1" + slipGeom ), KEY, out ) );          // malformed JSON
    CHECK( !decodeStr( signedBody( "[1,2,3]" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":2,\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"" + std::string( 33, 'a' ) + "\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"" + std::string( 32, 'a' ) + "\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"\xc3\xa9\xc3\xa9\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );  // 2 chars, 4 bytes
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":7,\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\"" + slipGeom + "}" ), KEY, out ) );                // missing seq
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}" ), KEY, out ) );  // missing slip
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}}" ), KEY, out ) );  // missing geom
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"slip\":{\"VelocityX\":\"1\",\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                   ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}" ), KEY, out ) );  // non-numeric slip field
}

static void test_replay()
{
    PeerTable peers;
    Packet p = sample();

    p.seq = 5;
    CHECK( peerAccept( peers, p, 100.0 ) );     // new peer
    CHECK( !peerAccept( peers, p, 100.1 ) );    // equal
    p.seq = 4;
    CHECK( !peerAccept( peers, p, 100.2 ) );    // lower
    p.seq = 6;
    CHECK( peerAccept( peers, p, 100.3 ) );     // higher
    CHECK( peers["Jane Doe"].last.seq == 6 && peers["Jane Doe"].lastSeen == 100.3 );

    p.seq = 1;                                  // replay, even after 10 s silence
    CHECK( !peerAccept( peers, p, 105.0 ) );
    CHECK( !peerAccept( peers, p, 110.3 ) );
    p.seq = 1766000000000ULL;                   // app restarted: seq seeded from wall-clock ms
    CHECK( peerAccept( peers, p, 110.3 ) );

    Packet q = sample();
    q.name = "Other";
    q.seq = 1;
    CHECK( peerAccept( peers, q, 110.4 ) );     // independent per name

    // Driving teammate: newest driving peer seen within 1 s
    CHECK( drivingPeer( peers, 110.5 ) == &peers["Other"] );
    CHECK( drivingPeer( peers, 111.35 ) == &peers["Other"] );
    CHECK( drivingPeer( peers, 111.5 ) == NULL );  // stale -> neutral
    q.seq = 2;
    q.driving = false;
    CHECK( peerAccept( peers, q, 110.6 ) );
    CHECK( drivingPeer( peers, 110.7 ) == &peers["Jane Doe"] );
}

static void test_echo_accept()
{
    std::deque<Packet> sent;
    for( uint64_t seq = 1; seq <= 4; ++seq )
    {
        Packet p = sample();
        p.seq = seq;
        p.slip.vx = (float)seq;
        sent.push_back( p );
    }
    Peer self;
    Packet echo;
    echo.echo = true;

    echo.seq = 2;                                           // echo 1 was lost
    CHECK( echoAccept( sent, echo, self, 10.0 ) );
    CHECK( self.last.seq == 2 && self.last.slip.vx == 2.0f && self.last.driving && self.lastSeen == 10.0 );
    CHECK( sent.size() == 2 );

    echo.seq = 1;                                           // late
    CHECK( !echoAccept( sent, echo, self, 10.1 ) );
    echo.seq = 2;                                           // duplicate
    CHECK( !echoAccept( sent, echo, self, 10.1 ) );
    CHECK( self.last.seq == 2 && self.lastSeen == 10.0 && sent.size() == 2 );

    echo.seq = 4;
    CHECK( echoAccept( sent, echo, self, 10.2 ) );
    CHECK( self.last.slip.vx == 4.0f && sent.empty() );
    CHECK( !echoAccept( sent, echo, self, 10.3 ) );         // nothing outstanding
}

static void test_precision_and_big_seq()
{
    Packet in = sample();
    in.seq = 9007199254740991ULL;  // 2^53 - 1, the largest seq a JSON double carries exactly
    in.slip.vx = 12.345678f; in.slip.yawRate = -0.0123456f; in.slip.steer = 1.2345678f;
    in.geom.cgToFront = 1.23456f; in.geom.steeringRatio = 13.579f;
    in.vars.push_back( std::make_pair( std::string("V"), 0.123456789 ) );
    Packet out;
    CHECK( decodeStr( encodePacket( in, KEY, NULL ), KEY, out ) );
    CHECK( out.seq == in.seq );
    CHECK( out.slip.vx == in.slip.vx && out.slip.yawRate == in.slip.yawRate && out.slip.steer == in.slip.steer );
    CHECK( out.geom.cgToFront == in.geom.cgToFront && out.geom.steeringRatio == in.geom.steeringRatio );
    CHECK( out.vars.size() == 1 && fabs( out.vars[0].second - 0.123456789 ) < 1e-8 );
    CHECK( picojson::value( 0.123 ).serialize() == "0.12" );  // config.json formatting unchanged
}

static void test_wire_name()
{
    CHECK( teamWireName( "Jane Doe" ) == "Jane Doe" );
    CHECK( teamWireName( "Ren\xe9 M\xfcller" ) == "Ren\xc3\xa9 M\xc3\xbcller" );          // CP-1252 -> UTF-8
    const std::string n = teamWireName( std::string( 31, 'a' ) + "\xe9\xe9" );         // 33 chars
    CHECK( n == std::string( 31, 'a' ) + "\xc3\xa9" );                                 // cut at 32 chars, never mid-sequence
}

static void test_p95()
{
    std::vector<float> v;
    for( int i = 100; i >= 1; --i )
        v.push_back( (float)i );
    CHECK( p95( v ) == 95.0f );
    CHECK( p95( std::vector<float>() ) < 0 );
    CHECK( p95( std::vector<float>{ 7.0f } ) == 7.0f );
    CHECK( p95( std::vector<float>( 20, 3.0f ) ) == 3.0f );
    std::vector<float> w( 19, 1.0f );
    w.push_back( 500.0f );                     // 1 outlier in 20 sits exactly at p100
    CHECK( p95( w ) == 1.0f );
}

static void test_panel_command()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":true}", c ) );
    CHECK( c.type == PanelCommand::Toggle && c.overlay == "OverlaySlipAngleFrontRear" && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":false}", c ) );
    CHECK( c.type == PanelCommand::Toggle && c.overlay == "OverlaySlipAngleFrontRear" && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"exit\"}", c ) && c.type == PanelCommand::Exit );
    CHECK( parsePanelCommand( "{\"cmd\":\"moveResize\",\"on\":true}", c ) && c.type == PanelCommand::MoveResize && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"moveResize\",\"on\":false}", c ) && c.type == PanelCommand::MoveResize && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vr\",\"on\":true}", c ) && c.type == PanelCommand::Vr && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vr\",\"on\":false}", c ) && c.type == PanelCommand::Vr && !c.on );

    CHECK( parsePanelCommand( "{\"cmd\":\"scrollSpeed\",\"value\":0.35}", c ) && c.type == PanelCommand::ScrollSpeed && c.speed == 0.35f );
    CHECK( parsePanelCommand( "{\"cmd\":\"scrollSpeed\",\"value\":0.1}", c ) && c.speed == 0.1f );
    CHECK( parsePanelCommand( "{\"cmd\":\"scrollSpeed\",\"value\":8}", c ) && c.speed == 8.0f );

    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"J\xc3\xb6rg\"}", c ) && c.type == PanelCommand::TeamName && c.text == "J\xc3\xb6rg" );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"  A \\\"B\\\" \"}", c ) && c.text == "A \"B\"" );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"\"}", c ) && c.text.empty() );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"   \"}", c ) && c.text.empty() );

    for( const char* bad : {
        "", "{", "[]", "\"exit\"", "null", "{}", "{\"cmd\":\"exit\"", "{\"cmd\":\"exit\"} x",
        "{\"cmd\":7}",
        "{\"cmd\":\"format\"}",
        "{\"cmd\":\"toggle\"}",
        "{\"cmd\":\"toggle\",\"on\":true}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\"}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":\"yes\"}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":1}",
        "{\"cmd\":\"toggle\",\"overlay\":\"General\",\"on\":true}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlayMadeUp\",\"on\":true}",
        "{\"cmd\":\"stack\"}",
        "{\"cmd\":\"stack\",\"name\":\"Pauly\"}",
        "{\"cmd\":\"stack\",\"name\":\"Pauly\",\"pos\":\"left\"}",
        "{\"cmd\":\"stack\",\"name\":\"Pauly\",\"pos\":true}",
        "{\"cmd\":\"stack\",\"pos\":\"below\"}",
        "{\"cmd\":\"stack\",\"name\":\"\",\"pos\":\"below\"}",
        "{\"cmd\":\"stack\",\"name\":7,\"pos\":\"below\"}",
        "{\"cmd\":\"toggle\",\"overlay\":[\"OverlaySlipAngleFrontRear\"],\"on\":true}",
        "{\"cmd\":\"moveResize\"}",
        "{\"cmd\":\"moveResize\",\"on\":1}",
        "{\"cmd\":\"vr\",\"on\":\"true\"}",
        "{\"cmd\":\"scrollSpeed\"}",
        "{\"cmd\":\"scrollSpeed\",\"value\":0.09}",
        "{\"cmd\":\"scrollSpeed\",\"value\":8.01}",
        "{\"cmd\":\"scrollSpeed\",\"value\":-1}",
        "{\"cmd\":\"scrollSpeed\",\"value\":\"1\"}",
        "{\"cmd\":\"scrollSpeed\",\"value\":1e999}",
        "{\"cmd\":\"teamName\"}",
        "{\"cmd\":\"teamName\",\"value\":7}" } )
    {
        PanelCommand out;
        out.overlay = "untouched";
        const bool ok = parsePanelCommand( bad, out );
        CHECK( !ok && out.overlay == "untouched" );
        if( ok )
            printf( "  accepted: %s\n", bad );
    }
}

static void test_panel_state()
{
    PanelState s;
    s.iracing = "driving";
    s.teamSetUp = true;
    s.teammate = "J\xc3\xb6rg \"<b>\\";
    s.moveResize = true;
    s.vr = true;
    s.scrollSpeed = 0.35f;
    s.teamName = "Zo\xc3\xab \"Z\"";
    s.overlays = { { "OverlaySlipAngleFrontRear", true }, { "OverlayMadeUp", false } };
    s.stack = { { "Ann & \"<b>\\", "below", false }, { "Zo\xc3\xab", "off", true } };

    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() && v.is<picojson::object>() );
    CHECK( v.get( "iracing" ).get<std::string>() == "driving" );
    CHECK( v.get( "teamSetUp" ).get<bool>() );
    CHECK( v.get( "teammate" ).get<std::string>() == s.teammate );
    CHECK( v.get( "moveResize" ).get<bool>() );
    CHECK( v.get( "vr" ).get<bool>() );
    CHECK( fabs( v.get( "scrollSpeed" ).get<double>() - 0.35 ) < 1e-6 );
    CHECK( v.get( "teamName" ).get<std::string>() == s.teamName );
    CHECK( v.get( "overlays" ).get( "OverlaySlipAngleFrontRear" ).get<bool>() );
    CHECK( !v.get( "overlays" ).get( "OverlayMadeUp" ).get<bool>() );
    const picojson::array stack = v.get( "stack" ).get<picojson::array>();
    CHECK( stack.size() == 2 );
    CHECK( stack[0].get( "name" ).get<std::string>() == s.stack[0].name && stack[0].get( "pos" ).get<std::string>() == "below" && !stack[0].get( "me" ).get<bool>() );
    CHECK( stack[1].get( "name" ).get<std::string>() == s.stack[1].name && stack[1].get( "pos" ).get<std::string>() == "off" && stack[1].get( "me" ).get<bool>() );
    CHECK( v.get<picojson::object>().size() == 9 );  // nothing else, in particular no team key
}

// Through the parser, as when the overlay's menu sends it
static void test_stack_command()
{
    for( const std::string& name : { std::string( "Pauly" ), std::string( "J\xc3\xb6rg \"&\\\" <b>" ), std::string( "a\tb\n\x01" ), std::string( 128, 'x' ) } )
        for( const std::string pos : { "off", "above", "below" } )
        {
            PanelCommand c;
            CHECK( parsePanelCommand( stackCommandJson( name, pos ), c ) );
            CHECK( c.type == PanelCommand::Stack && c.text == name && c.pos == pos );
        }
    PanelCommand c;
    CHECK( !parsePanelCommand( stackCommandJson( std::string( 129, 'x' ), "above" ), c ) );
}

static void test_stack_entries()
{
    const auto text = []( const std::vector<StackEntry>& entries )
    {
        std::string s;
        for( const StackEntry& e : entries )
            s += e.name + "=" + e.pos + ( e.me ? "(me) " : " " );
        return s;
    };
    CHECK( stackEntries( {}, {}, "" ).empty() );
    CHECK( text( stackEntries( { "Pauly", "Austin" }, {}, "" ) ) == "Austin=off Pauly=off " );
    // Heard and saved, only saved, and the user, who sorts last and is in the heard names too
    CHECK( text( stackEntries( { "Pauly", "Austin", "Me" }, { { "Pauly", "below" }, { "Gone", "above" } }, "Me" ) ) == "Austin=off Gone=above Pauly=below Me=off(me) " );
    CHECK( text( stackEntries( {}, { { "Me", "above" } }, "Me" ) ) == "Me=above(me) " );
    CHECK( text( stackEntries( {}, { { "Zed", "above" } }, "Me" ) ) == "Zed=above Me=off(me) " );
    // Edited by hand
    CHECK( text( stackEntries( { "Pauly" }, { { "Pauly", "left" }, { "", "above" }, { std::string( 129, 'x' ), "above" } }, "" ) ) == "Pauly=off " );
}

static void test_sample_slip()
{
    // Same math and default geometry as the overlay
    const SlipGeom g;
    std::vector<float> fronts;
    for( double t : { 0.0, 1.0, 2.0, 5.0, 1e7 } )
    {
        const SlipInputs in = sampleSlipInputs( t );
        const float front = ( atan2f( in.vy + in.yawRate * g.cgToFront, in.vx ) - in.steer / g.steeringRatio ) * 57.29578f;
        const float rear = atan2f( in.vy - in.yawRate * g.cgToRear, in.vx ) * 57.29578f;
        CHECK( in.vx == 40.0f );
        CHECK( isfinite( front ) && isfinite( rear ) );
        CHECK( fabsf( front ) <= 10.0f && fabsf( rear ) <= 10.0f );
        CHECK( fabsf( front - rear ) > 0.1f );
        for( float f : fronts )
            CHECK( fabsf( f - front ) > 0.01f );
        fronts.push_back( front );
    }
}

static bool sameRect( const RowRect& a, const RowRect& b )
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void test_stack_window()
{
    const RowRect row = { 100, 300, 200, 120 };
    CHECK( sameRect( stackWindow( row, 0, 0 ), row ) );
    CHECK( sameRect( stackWindow( row, 1, 0 ), { 100, 180, 200, 240 } ) );
    CHECK( sameRect( stackWindow( row, 0, 1 ), { 100, 300, 200, 240 } ) );
    CHECK( sameRect( stackWindow( row, 2, 1 ), { 100, 60, 200, 480 } ) );
    for( int above = 0; above <= 3; ++above )
        for( int below = 0; below <= 3; ++below )
            CHECK( sameRect( stackRow( stackWindow( row, above, below ), above, below ), row ) );

    CHECK( sameRect( stackRow( { 0, 0, 200, 302 }, 1, 1 ), { 0, 100, 200, 100 } ) );   // leftover pixels stay at the bottom
    CHECK( sameRect( stackRow( { 0, 0, 200, 60 }, 1, 1 ), { 0, 30, 200, 30 } ) );      // rows are at least 30 high
    const RowRect low = stackWindow( { 5, 100, 200, 10 }, 1, 1 );
    CHECK( sameRect( low, { 5, 70, 200, 90 } ) );
    CHECK( sameRect( stackRow( low, 1, 1 ), { 5, 100, 200, 30 } ) );
}

static void test_stack_vr()
{
    for( float pitch : { 0.0f, 20.0f, 90.0f } )
    for( float yaw : { 0.0f, -30.0f } )
    for( float height : { 0.0f, 0.2f } )
    for( int above = 0; above <= 2; ++above )
    for( int below = 0; below <= 2; ++below )
    {
        VrPlacement row;
        row.posX = 0.1f; row.posY = -0.2f; row.posZ = -0.7f;
        row.pitchDeg = pitch; row.yawDeg = yaw; row.widthM = 0.4f; row.heightM = height;
        const VrPlacement p = stackVr( row, 200, 120, above, below );
        CHECK( p.widthM == row.widthM && p.pitchDeg == row.pitchDeg && p.yawDeg == row.yawDeg );
        if( above + below == 0 )
        {
            CHECK( p.posX == row.posX && p.posY == row.posY && p.posZ == row.posZ && p.heightM == row.heightM );
            continue;
        }

        const float rowH = height > 0 ? height : 0.24f;
        CHECK( fabsf( p.heightM - rowH * (above + 1 + below) ) < 1e-5f );

        // Center of the user's row on the panel, turned like the VR layer does: by -pitch about x, then by yaw about y
        const float up = p.heightM / 2 - (above + 0.5f) * rowH;
        const float a = -pitch * 3.14159265f / 180, b = yaw * 3.14159265f / 180;
        const float y = up * cosf( a ), z = up * sinf( a );
        CHECK( fabsf( p.posX + z * sinf( b ) - row.posX ) < 1e-5f );
        CHECK( fabsf( p.posY + y - row.posY ) < 1e-5f );
        CHECK( fabsf( p.posZ + z * cosf( b ) - row.posZ ) < 1e-5f );
    }
}

static void test_peer_by_name()
{
    PeerTable peers;
    Packet p = sample();
    p.name = "A"; p.slip.vy = 1.0f;
    CHECK( peerAccept( peers, p, 10.0 ) );
    p.name = "B"; p.slip.vy = 2.0f; p.geom.steeringRatio = 9.0f;
    CHECK( peerAccept( peers, p, 10.5 ) );
    p.name = "Idle"; p.driving = false;
    CHECK( peerAccept( peers, p, 10.5 ) );
    p.name = "Me"; p.driving = true; p.slip.vy = 3.0f;
    CHECK( peerAccept( peers, p, 10.5 ) );   // another PC that uses my name

    Peer self;
    self.last = sample();
    self.last.slip.vy = 4.0f;
    self.lastSeen = 10.5;

    const Peer* a = peerByName( peers, self, "Me", "A", 10.6 );
    const Peer* b = peerByName( peers, self, "Me", "B", 10.6 );
    CHECK( a && a->last.slip.vy == 1.0f );
    CHECK( b && b->last.slip.vy == 2.0f && b->last.geom.steeringRatio == 9.0f );
    CHECK( !peerByName( peers, self, "Me", "Idle", 10.6 ) );
    CHECK( !peerByName( peers, self, "Me", "Nobody", 10.6 ) );
    CHECK( peerByName( peers, self, "Me", "Me", 10.6 ) == &self );
    CHECK( !peerByName( peers, self, "Me", "A", 11.0 ) );    // A stopped 1 s ago
    CHECK( peerByName( peers, self, "Me", "B", 11.0 ) == b );
    CHECK( !peerByName( peers, self, "Me", "Me", 11.5 ) );
    self.last.driving = false;
    CHECK( !peerByName( peers, self, "Me", "Me", 10.6 ) );
}

// In memory only: nothing here may save or load, the tests run in the user's home folder
static void test_config_lists()
{
    const std::vector<std::string> two = { "Throttle", "Brake" };
    CHECK( g_cfg.getStringVec( "Test", "list", two ) == two );
    CHECK( g_cfg.getStringVec( "Test", "list", {} ) == two );
    CHECK( g_cfg.getStringVec( "Test", "none", {} ).empty() );

    CHECK( g_cfg.getStringMap( "Stack" ).empty() );
    g_cfg.remove( "Stack", "Pauly" );
    CHECK( g_cfg.getStringMap( "Stack" ).empty() );
    g_cfg.setString( "Stack", "Pauly", "below" );
    g_cfg.setString( "Stack", "Austin", "above" );
    g_cfg.setInt( "Stack", "Number", 7 );
    const std::map<std::string,std::string> both = { { "Austin", "above" }, { "Pauly", "below" } };
    CHECK( g_cfg.getStringMap( "Stack" ) == both );
    g_cfg.remove( "Stack", "Austin" );
    g_cfg.remove( "Stack", "Austin" );
    CHECK( g_cfg.getStringMap( "Stack" ).size() == 1 && g_cfg.getStringMap( "Stack" ).count( "Pauly" ) == 1 );
}

int main()
{
    test_hmac_vector();
    test_roundtrip();
    test_cap_1200();
    test_reject();
    test_replay();
    test_echo_accept();
    test_p95();
    test_precision_and_big_seq();
    test_wire_name();
    test_panel_command();
    test_panel_state();
    test_stack_command();
    test_stack_entries();
    test_sample_slip();
    test_stack_window();
    test_stack_vr();
    test_peer_by_name();
    test_config_lists();

    if( g_failures )
        printf( "%d check(s) failed\n", g_failures );
    else
        printf( "All telemetry tests passed\n" );
    return g_failures ? 1 : 0;
}
