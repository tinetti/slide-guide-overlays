#include <algorithm>
#include <math.h>
#include "LayoutShare.h"
#include "Layouts.h"

// ---- The compact form ----

// Both sides need the same table: add new metrics with other characters, and never change one
static const struct { char code; Metric metric; } CODES[] =
{
    { 'A', { "slip", "me" } }, { 'B', { "inputs", "me" } }, { 'C', { "throttle", "me" } },
    { 'D', { "brake", "me" } }, { 'E', { "steering", "me" } }, { 'F', { "speed", "me" } },
    { 'G', { "g", "me" } }, { 'H', { "delta", "me" } }, { 'I', { "yaw", "me" } },
    { 'J', { "slip", "reference" } }, { 'K', { "inputs", "reference" } }, { 'L', { "throttle", "reference" } },
    { 'M', { "brake", "reference" } }, { 'N', { "steering", "reference" } }, { 'O', { "speed", "reference" } },
    { 'P', { "g", "reference" } }, { 'Q', { "delta", "reference" } }, { 'R', { "yaw", "reference" } },
    { 'S', { "slip", "mate1" } }, { 'T', { "inputs", "mate1" } }, { 'U', { "throttle", "mate1" } },
    { 'V', { "brake", "mate1" } }, { 'W', { "steering", "mate1" } }, { 'X', { "speed", "mate1" } },
    { 'Y', { "g", "mate1" } }, { 'Z', { "delta", "mate1" } }, { '0', { "yaw", "mate1" } },
    { '1', { "slip", "mate2" } }, { '2', { "inputs", "mate2" } }, { '3', { "throttle", "mate2" } },
    { '4', { "brake", "mate2" } }, { '5', { "steering", "mate2" } }, { '6', { "speed", "mate2" } },
    { '7', { "g", "mate2" } }, { '8', { "delta", "mate2" } }, { '9', { "yaw", "mate2" } },
    { 'a', { "gear", "me" } }, { 'b', { "gear", "reference" } }, { 'c', { "gear", "mate1" } }, { 'd', { "gear", "mate2" } },
    { 'e', { "cornerDelta", "me" } },
};

// The numbers of a stack, in this order and with the names that layoutFromJson() knows
static const char* const NUMBERS[] = { "x", "y", "w", "h", "top", "vr_pos_x", "vr_pos_y", "vr_pos_z", "vr_yaw", "vr_pitch", "vr_width", "vr_height" };
static const size_t NUMBER_COUNT = sizeof(NUMBERS) / sizeof(NUMBERS[0]);

char metricCode( const Metric& m )
{
    for( const auto& c : CODES )
        if( c.metric == m )
            return c.code;
    return 0;
}

static std::string codesOf( const std::vector<Metric>& metrics )
{
    std::string text;
    for( const Metric& m : metrics )
        if( const char code = metricCode( m ) )
            text += code;
    return text;
}

static std::vector<Metric> metricsOf( const std::string& codes )
{
    std::vector<Metric> metrics;
    for( const char code : codes )
        for( const auto& c : CODES )
            if( c.code == code )
                metrics.push_back( c.metric );
    return metrics;
}

uint64_t shareId( const picojson::value& v )
{
    const double id = v.is<double>() ? v.get<double>() : 0;
    return id >= 1 && id <= 9007199254740991.0 && id == floor( id ) ? (uint64_t)id : 0;
}

picojson::value shareToJson( const PortableLayout& p, uint64_t id )
{
    picojson::array stacks;
    for( const Stack& s : p.stacks )
    {
        const VrPlacement d;
        const auto finite = []( float v, float defaultVal ) { return (double)( isfinite( v ) ? v : defaultVal ); };     // JSON can't hold the others
        const double numbers[NUMBER_COUNT] =
        {
            (double)s.row.x, (double)s.row.y, (double)s.row.w, (double)s.row.h, (double)s.top,
            finite( s.vr.posX, d.posX ), finite( s.vr.posY, d.posY ), finite( s.vr.posZ, d.posZ ),
            finite( s.vr.yawDeg, d.yawDeg ), finite( s.vr.pitchDeg, d.pitchDeg ), finite( s.vr.widthM, d.widthM ), finite( s.vr.heightM, d.heightM )
        };
        picojson::array stack;
        for( const double n : numbers )
            stack.push_back( picojson::value( n == 0 ? 0 : n ) );   // not "-0"
        std::string panels;
        for( const Panel& panel : s.panels )
            panels += ( &panel == &s.panels[0] ? "" : "," ) + codesOf( panel.front ) + ( panel.back.empty() ? "" : "/" + codesOf( panel.back ) );
        stack.push_back( picojson::value( panels ) );
        stacks.push_back( picojson::value( stack ) );
    }
    picojson::array screen;
    screen.push_back( picojson::value( (double)p.screenW ) );
    screen.push_back( picojson::value( (double)p.screenH ) );
    picojson::object o;
    o["id"] = picojson::value( (double)id );
    o["n"] = picojson::value( p.name );
    o["s"] = picojson::value( screen );
    o["k"] = picojson::value( stacks );
    return picojson::value( o );
}

static std::vector<std::string> split( const std::string& text, char at )
{
    std::vector<std::string> parts( 1 );
    for( const char c : text )
    {
        if( c == at )
            parts.push_back( std::string() );
        else
            parts.back() += c;
    }
    return parts;
}

// A stack as in Layout.stacks. False if it isn't one. Numbers after those that are known are for later versions.
static bool readStack( const picojson::value& v, int id, int& nextPanel, picojson::object& out )
{
    if( !v.is<picojson::array>() )
        return false;
    const picojson::array& stack = v.get<picojson::array>();
    if( stack.size() <= NUMBER_COUNT || !stack[NUMBER_COUNT].is<std::string>() )
        return false;
    for( size_t i = 0; i < NUMBER_COUNT; ++i )
    {
        if( !stack[i].is<double>() )
            return false;
        out[NUMBERS[i]] = stack[i];
    }

    picojson::array panels;
    double top = stack[4].get<double>();
    for( const std::string& text : split( stack[NUMBER_COUNT].get<std::string>(), ',' ) )
    {
        const std::vector<std::string> layers = split( text, '/' );
        const std::vector<Metric> front = metricsOf( layers[0] ), back = metricsOf( layers.size() > 1 ? layers[1] : "" );
        if( front.empty() && back.empty() )     // nothing that this version knows
        {
            if( panels.empty() )
                top++;      // the others stay where they are, as in removePanel()
            continue;
        }
        picojson::object panel;
        panel["id"] = picojson::value( (double)nextPanel++ );
        panel["front"] = metricsToJson( front );
        panel["back"] = metricsToJson( back );
        panels.push_back( picojson::value( panel ) );
    }
    out["id"] = picojson::value( (double)id );
    out["top"] = picojson::value( top );
    out["panels"] = picojson::value( panels );
    return true;
}

bool shareFromJson( const picojson::value& share, PortableLayout& out, uint64_t& id )
{
    if( !share.is<picojson::object>() || !share.get( "k" ).is<picojson::array>() || !share.get( "n" ).is<std::string>() )
        return false;
    picojson::array stacks;
    int nextPanel = 1;
    for( const picojson::value& v : share.get( "k" ).get<picojson::array>() )
    {
        picojson::object stack;
        if( readStack( v, (int)stacks.size() + 1, nextPanel, stack ) )
            stacks.push_back( picojson::value( stack ) );
    }

    PortableLayout p;
    const uint64_t number = shareId( share.get( "id" ) );
    p.name = layoutName( share.get( "n" ).get<std::string>() );
    p.stacks = layoutFromJson( picojson::value( stacks ), picojson::value() ).stacks;
    if( !number || p.name.empty() || p.stacks.empty() )
        return false;
    p.screenW = screenSide( share.get( "s" ), 0 );
    p.screenH = screenSide( share.get( "s" ), 1 );
    out = p;
    id = number;
    return true;
}

// ---- Sending ----

void ShareSender::start( const PortableLayout& p, const std::vector<std::string>& to, const std::vector<std::string>& old, double now )
{
    *this = ShareSender();
    layout = p;
    m_started = true;
    m_start = m_next = now;
    m_waiting = to;
    m_old = old;
}

bool ShareSender::due( double now )
{
    if( m_waiting.empty() || now < m_next || now - m_start >= SHARE_SECONDS )
        return false;
    m_next = now + 1;
    return true;
}

void ShareSender::got( const std::string& from, uint64_t answered )
{
    if( !id || answered != id || std::find( m_received.begin(), m_received.end(), from ) != m_received.end() )
        return;
    // Maybe in none of them: someone who came online meanwhile
    m_waiting.erase( std::remove( m_waiting.begin(), m_waiting.end(), from ), m_waiting.end() );
    m_old.erase( std::remove( m_old.begin(), m_old.end(), from ), m_old.end() );
    m_received.push_back( from );
}

static std::string listed( const std::vector<std::string>& names )
{
    std::string text;
    for( size_t i = 0; i < names.size(); ++i )
        text += ( i == 0 ? "" : i + 1 == names.size() ? " and " : ", " ) + names[i];
    return text;
}

std::string ShareSender::line( double now ) const
{
    if( !m_started )
        return std::string();
    std::vector<std::string> parts;
    const bool over = now - m_start >= SHARE_SECONDS;
    if( !m_received.empty() )
        parts.push_back( "Received by " + listed( m_received ) + "." );
    if( !m_waiting.empty() )
        parts.push_back( over ? "Not received by " + listed( m_waiting ) + "." :
                         m_received.empty() ? "Sharing \"" + layout.name + "\"..." : "Waiting for " + listed( m_waiting ) + "." );
    if( !m_old.empty() )
        parts.push_back( listed( m_old ) + ( m_old.size() == 1 ? " needs" : " need" ) + " a newer version of Slide Guide." );
    std::string text;
    for( const std::string& part : parts )
        text += ( text.empty() ? "" : " " ) + part;
    return text;
}

// ---- Receiving ----

bool ShareInbox::receive( const Offer& o )
{
    uint64_t& last = m_last[o.from];
    if( o.id <= last )
        return false;
    last = o.id;
    for( Offer& old : offers )
    {
        if( old.from != o.from )
            continue;
        old = o;
        return true;
    }
    offers.push_back( o );
    return true;
}

const Offer* ShareInbox::find( const std::string& from, uint64_t id ) const
{
    for( const Offer& o : offers )
        if( o.from == from && o.id == id )
            return &o;
    return nullptr;
}

bool ShareInbox::remove( const std::string& from, uint64_t id )
{
    const Offer* const o = find( from, id );
    if( o )
        offers.erase( offers.begin() + ( o - offers.data() ) );
    return o != nullptr;
}
