#include <algorithm>
#include <set>
#include <stdexcept>
#include "PanelMessages.h"
#include "picojson.h"

static bool getStr( const picojson::object& o, const char* k, std::string& out )
{
    picojson::object::const_iterator it = o.find( k );
    if( it == o.end() || !it->second.is<std::string>() )
        return false;
    out = it->second.get<std::string>();
    return true;
}

static bool getBool( const picojson::object& o, const char* k, bool& out )
{
    picojson::object::const_iterator it = o.find( k );
    if( it == o.end() || !it->second.is<bool>() )
        return false;
    out = it->second.get<bool>();
    return true;
}

static bool getFloat( const picojson::object& o, const char* k, float& out )
{
    picojson::object::const_iterator it = o.find( k );
    if( it == o.end() || !it->second.is<double>() )
        return false;
    out = (float)it->second.get<double>();
    return true;
}

static bool getIndex( const picojson::object& o, const char* k, int& out )
{
    float f = 0;
    if( !getFloat( o, k, f ) || !( f >= 0 && f <= 100000 ) || f != (int)f )
        return false;
    out = (int)f;
    return true;
}

static bool getPanelId( const picojson::object& o, int& out, const char* k = "panel" )
{
    return getIndex( o, k, out ) && out > 0;
}

// "graph", "who" and "name". False unless it shows something.
static bool getShow( const picojson::object& o, PanelShow& out )
{
    getStr( o, "graph", out.graph );
    getStr( o, "who", out.who );
    if( out.who == "mate" )
        getStr( o, "name", out.name );
    return graphLabel( out.graph ) && ( out.who == "me" || out.who == "reference" || out.who == "mate" && validDriverName( out.name ) );
}

static bool getDropAt( const std::string& at, DropAt& out )
{
    static const std::pair<const char*, DropAt> PLACES[] =
    {
        { "front", DropAt::Front }, { "back", DropAt::Back }, { "above", DropAt::Above }, { "below", DropAt::Below },
        { "new", DropAt::NewStack }, { "remove", DropAt::Remove }
    };
    for( const auto& place : PLACES )
    {
        if( at != place.first )
            continue;
        out = place.second;
        return true;
    }
    return false;
}

static std::string trim( const std::string& s )
{
    const size_t first = s.find_first_not_of( " \t\r\n" );
    if( first == std::string::npos )
        return std::string();
    return s.substr( first, s.find_last_not_of( " \t\r\n" ) - first + 1 );
}

static bool isTeamKey( const std::string& s )
{
    return s.size() == 64 && s.find_first_not_of( "0123456789abcdefABCDEF" ) == std::string::npos;
}

bool parsePanelCommand( const std::string& json, PanelCommand& out )
{
    picojson::value v;
    std::string err;
    const char* last = json.data() + json.size();
    const char* end = NULL;
    try
    {
        end = picojson::parse( v, json.data(), last, &err );
    }
    catch( const std::overflow_error& )  // picojson throws on numbers like 1e999
    {
        return false;
    }
    if( !err.empty() || end != last || !v.is<picojson::object>() )
        return false;
    const picojson::object& o = v.get<picojson::object>();

    PanelCommand c;
    std::string cmd;
    if( !getStr( o, "cmd", cmd ) )
        return false;

    if( cmd == "exit" )
    {
        c.type = PanelCommand::Exit;
    }
    else if( cmd == "toggle" )
    {
        c.type = PanelCommand::Toggle;
        if( !getStr( o, "overlay", c.overlay ) || !getBool( o, "on", c.on ) )
            return false;
        if( c.overlay != "OverlaySlipAngleFrontRear" )
            return false;
    }
    else if( cmd == "moveResize" || cmd == "monitors" || cmd == "vr" )
    {
        c.type = cmd == "vr" ? PanelCommand::Vr : cmd == "monitors" ? PanelCommand::Monitors : PanelCommand::MoveResize;
        if( !getBool( o, "on", c.on ) )
            return false;
    }
    else if( cmd == "vrLayer" )
    {
        c.type = PanelCommand::VrLayer;
        if( !getBool( o, "install", c.on ) )
            return false;
    }
    else if( cmd == "scrollSpeed" )
    {
        c.type = PanelCommand::ScrollSpeed;
        if( !getFloat( o, "value", c.speed ) || !( c.speed >= PANEL_MIN_SCROLL_SPEED && c.speed <= PANEL_MAX_SCROLL_SPEED ) )
            return false;
    }
    else if( cmd == "teamName" )
    {
        c.type = PanelCommand::TeamName;
        if( !getStr( o, "value", c.text ) )
            return false;
        c.text = trim( c.text );
    }
    else if( cmd == "teamKey" )
    {
        c.type = PanelCommand::TeamKey;
        if( !getStr( o, "value", c.text ) )
            return false;
        c.text = trim( c.text );
        if( !isTeamKey( c.text ) )
            return false;
    }
    else if( cmd == "addPanel" )
    {
        c.type = PanelCommand::AddPanel;
        if( !getStr( o, "at", c.at ) )
            return false;
        if( c.at == "above" || c.at == "below" )
        {
            if( !getPanelId( o, c.panel ) )
                return false;
        }
        else if( c.at != "new" )
            return false;
    }
    else if( cmd == "setPanel" )
    {
        c.type = PanelCommand::SetPanel;
        if( !getPanelId( o, c.panel ) || !getShow( o, c.show ) )
            return false;
    }
    else if( cmd == "movePanel" )
    {
        c.type = PanelCommand::MovePanel;
        if( !getPanelId( o, c.panel ) || !getBool( o, "up", c.on ) )
            return false;
    }
    else if( cmd == "placePanel" )
    {
        c.type = PanelCommand::PlacePanel;
        if( !getPanelId( o, c.panel ) || !getStr( o, "at", c.at ) )
            return false;
        if( c.at == "above" || c.at == "below" )
        {
            if( !getPanelId( o, c.next, "next" ) )
                return false;
        }
        else if( c.at != "new" )
            return false;
    }
    else if( cmd == "removePanel" )
    {
        c.type = PanelCommand::RemovePanel;
        if( !getPanelId( o, c.panel ) )
            return false;
    }
    else if( cmd == "dropMetric" )
    {
        c.type = PanelCommand::DropMetric;
        if( !getStr( o, "graph", c.metric.graph ) || !getStr( o, "who", c.metric.who ) || !validMetric( c.metric ) )
            return false;
        if( o.count( "from" ) && !getPanelId( o, c.source, "from" ) )
            return false;
        if( !getStr( o, "at", c.at ) || !getDropAt( c.at, c.dropAt ) )
            return false;
        if( c.dropAt != DropAt::NewStack && c.dropAt != DropAt::Remove && !getPanelId( o, c.panel ) )
            return false;
    }
    else if( cmd == "setMate" )
    {
        c.type = PanelCommand::SetMate;
        int slot = 0;
        if( !getIndex( o, "slot", slot ) || slot != 1 && slot != 2 )
            return false;
        if( !getStr( o, "name", c.text ) || !c.text.empty() && !validDriverName( c.text ) )
            return false;
        c.slot = slot - 1;
    }
    else if( cmd == "useLap" )
    {
        c.type = PanelCommand::UseLap;
        if( !getStr( o, "from", c.from ) )
            return false;
        if( c.from == "teammate" )
        {
            if( !getStr( o, "name", c.text ) || !validDriverName( c.text ) )
                return false;
        }
        else if( c.from != "best" && c.from != "mine" )
            return false;
    }
    else if( cmd == "importLap" || cmd == "importGarage61" || cmd == "closeImport" )
    {
        c.type = cmd == "importLap" ? PanelCommand::ImportLap : cmd == "importGarage61" ? PanelCommand::ImportGarage61 : PanelCommand::CloseImport;
    }
    else if( cmd == "installUpdate" )
    {
        c.type = PanelCommand::InstallUpdate;
    }
    else if( cmd == "loadSettings" )
    {
        c.type = PanelCommand::LoadSettings;
    }
    else if( cmd == "useImported" )
    {
        c.type = PanelCommand::UseImported;
        if( !getIndex( o, "import", c.import ) || !getIndex( o, "lap", c.lap ) )
            return false;
        if( o.count( "session" ) && !getStr( o, "session", c.session ) )
            return false;
    }
    else
    {
        return false;
    }

    out = c;
    return true;
}

std::string loggedCommand( const std::string& json )
{
    return json.find( "teamKey" ) == std::string::npos ? json.substr( 0, 200 ) : "teamKey (not shown)";
}

static picojson::object panelCommand( const char* cmd, int panel )
{
    picojson::object o;
    o["cmd"] = picojson::value( cmd );
    o["panel"] = picojson::value( (double)panel );
    return o;
}

std::string addPanelJson( const std::string& at, int panel )
{
    picojson::object o = panelCommand( "addPanel", panel );
    o["at"] = picojson::value( at );
    if( at == "new" )
        o.erase( "panel" );
    return picojson::value( o ).serialize();
}

std::string setPanelJson( int panel, const PanelShow& show )
{
    picojson::object o = panelCommand( "setPanel", panel );
    o["graph"] = picojson::value( show.graph );
    o["who"] = picojson::value( show.who );
    if( !show.name.empty() )
        o["name"] = picojson::value( show.name );
    return picojson::value( o ).serialize();
}

std::string movePanelJson( int panel, bool up )
{
    picojson::object o = panelCommand( "movePanel", panel );
    o["up"] = picojson::value( up );
    return picojson::value( o ).serialize();
}

std::string removePanelJson( int panel )
{
    return picojson::value( panelCommand( "removePanel", panel ) ).serialize();
}

std::string dropMetricJson( const Metric& m, int from, const std::string& at, int panel )
{
    picojson::object o;
    o["cmd"] = picojson::value( "dropMetric" );
    o["graph"] = picojson::value( m.graph );
    o["who"] = picojson::value( m.who );
    o["at"] = picojson::value( at );
    if( from )
        o["from"] = picojson::value( (double)from );
    if( panel )
        o["panel"] = picojson::value( (double)panel );
    return picojson::value( o ).serialize();
}

std::string setMateJson( int slot, const std::string& name )
{
    picojson::object o;
    o["cmd"] = picojson::value( "setMate" );
    o["slot"] = picojson::value( slot + 1.0 );
    o["name"] = picojson::value( name );
    return picojson::value( o ).serialize();
}

std::string useLapCommandJson( const std::string& from, const std::string& name )
{
    picojson::object o;
    o["cmd"] = picojson::value( "useLap" );
    o["from"] = picojson::value( from );
    if( !name.empty() )
        o["name"] = picojson::value( name );
    return picojson::value( o ).serialize();
}

std::vector<PersonEntry> peopleEntries( const std::vector<std::string>& names, const Layout& l, const std::string& myName )
{
    std::set<std::string> sorted( names.begin(), names.end() );
    sorted.insert( l.mates, l.mates + 2 );
    sorted.erase( myName );

    std::vector<PersonEntry> people;
    for( const std::string& name : sorted )
        if( validDriverName( name ) )
            people.push_back( { name, name } );
    if( validDriverName( myName ) )
        people.push_back( { myName, myName + " (relay)" } );
    return people;
}

std::vector<DriverEntry> driverEntries( const std::vector<PersonEntry>& people, const std::string& myName )
{
    std::vector<DriverEntry> entries = { { "me", "", "Me" } };
    for( const PersonEntry& p : people )
        entries.push_back( { "mate", p.name, p.name == myName ? "My relayed data" : p.label } );
    entries.push_back( { "reference", "", "Reference lap" } );
    return entries;
}

PanelShow panelShow( const Layout& l, const Panel& p )
{
    const Metric& m = p.front[0];
    const int slot = mateSlot( m.who );
    return slot < 0 ? PanelShow{ m.graph, m.who, "" } : PanelShow{ m.graph, "mate", l.mates[slot] };
}

bool setPanelShow( Layout& l, int panelId, const PanelShow& show )
{
    Layout now = l;
    Metric m = { show.graph, show.who };
    if( show.who == "mate" )
    {
        if( !validDriverName( show.name ) )
            return false;
        const int slot = now.mates[0] == show.name ? 0 : now.mates[1] == show.name ? 1 : now.mates[0].empty() ? 0 : now.mates[1].empty() ? 1 : 0;
        now.mates[slot] = show.name;
        m.who = slot == 0 ? "mate1" : "mate2";
    }
    Panel* p = const_cast<Panel*>( findPanel( now, panelId ) );     // `now` isn't const
    if( !p || !validMetric( m ) || std::find( p->back.begin(), p->back.end(), m ) != p->back.end() )
        return false;
    if( std::any_of( p->front.begin() + 1, p->front.end(), [&]( const Metric& other ) { return metricsClash( other, m ); } ) )
        return false;
    p->front[0] = m;
    l = now;
    return true;
}

bool heardFromMate( const std::vector<std::string>& names, const std::string& myName )
{
    return std::any_of( names.begin(), names.end(), [&]( const std::string& name ) { return name != myName; } );
}

std::string panelStateJson( const PanelState& s )
{
    picojson::object overlays;
    for( const auto& kv : s.overlays )
        overlays[kv.first] = picojson::value( kv.second );

    picojson::array stacks;
    for( const Stack& stack : s.layout.stacks )
    {
        picojson::array panels;
        for( const Panel& p : stack.panels )
        {
            picojson::object panel;
            panel["id"] = picojson::value( (double)p.id );
            panel["front"] = metricsToJson( p.front );
            panel["back"] = metricsToJson( p.back );
            const PanelShow show = panelShow( s.layout, p );
            panel["graph"] = picojson::value( show.graph );
            panel["who"] = picojson::value( show.who );
            panel["name"] = picojson::value( show.name );
            panels.push_back( picojson::value( panel ) );
        }
        picojson::object o;
        o["id"] = picojson::value( (double)stack.id );
        o["canAdd"] = picojson::value( stack.panels.size() < MAX_PANELS );
        o["panels"] = picojson::value( panels );
        stacks.push_back( picojson::value( o ) );
    }

    picojson::array drivers;
    for( const DriverEntry& e : s.drivers )
    {
        picojson::object driver;
        driver["who"] = picojson::value( e.who );
        driver["name"] = picojson::value( e.name );
        driver["label"] = picojson::value( e.label );
        drivers.push_back( picojson::value( driver ) );
    }

    picojson::array people;
    for( const PersonEntry& e : s.people )
    {
        picojson::object person;
        person["name"] = picojson::value( e.name );
        person["label"] = picojson::value( e.label );
        people.push_back( picojson::value( person ) );
    }

    picojson::array outdated;
    for( const std::string& name : s.outdated )
        outdated.push_back( picojson::value( name ) );

    picojson::array laps;
    for( const std::string& time : s.import.laps )
        laps.push_back( picojson::value( time ) );
    picojson::object import;
    import["id"] = picojson::value( (double)s.import.id );
    import["status"] = picojson::value( s.import.status );
    import["percent"] = picojson::value( (double)s.import.percent );
    import["file"] = picojson::value( s.import.file );
    import["error"] = picojson::value( s.import.error );
    import["driver"] = picojson::value( s.import.driver );
    import["track"] = picojson::value( s.import.track );
    import["car"] = picojson::value( s.import.car );
    import["laps"] = picojson::value( laps );
    import["fastest"] = picojson::value( (double)s.import.fastest );
    import["saved"] = picojson::value( (double)s.import.saved );
    import["saveFailed"] = picojson::value( s.import.saveFailed );
    import["garage61"] = picojson::value( s.import.garage61 );
    import["session"] = picojson::value( s.import.session );
    import["sessionTrack"] = picojson::value( s.import.sessionTrack );
    import["sessionCar"] = picojson::value( s.import.sessionCar );
    import["sameTrack"] = picojson::value( s.import.sameTrack );
    import["sameCar"] = picojson::value( s.import.sameCar );

    picojson::object vrLayer;
    vrLayer["installed"] = picojson::value( s.vrLayerInstalled );
    vrLayer["status"] = picojson::value( s.vrLayerStatus );

    picojson::object update;
    update["status"] = picojson::value( s.update.status );
    update["version"] = picojson::value( s.update.version );
    update["percent"] = picojson::value( (double)s.update.percent );
    update["error"] = picojson::value( s.update.error );

    picojson::object o;
    o["iracing"] = picojson::value( s.iracing );
    o["teamSetUp"] = picojson::value( s.teamSetUp );
    o["teammate"] = picojson::value( s.teammate );
    o["outdated"] = picojson::value( outdated );
    o["overlays"] = picojson::value( overlays );
    o["moveResize"] = picojson::value( s.moveResize );
    o["monitors"] = picojson::value( s.monitors );
    o["vr"] = picojson::value( s.vr );
    o["vrLayer"] = picojson::value( vrLayer );
    o["scrollSpeed"] = picojson::value( (double)s.scrollSpeed );
    o["teamName"] = picojson::value( s.teamName );
    o["stacks"] = picojson::value( stacks );
    o["canAddStack"] = picojson::value( s.layout.stacks.size() < MAX_STACKS );
    o["mates"] = matesToJson( s.layout );
    o["people"] = picojson::value( people );
    o["drivers"] = picojson::value( drivers );
    o["heardFromMate"] = picojson::value( s.heardFromMate );
    o["reference"] = picojson::value( s.reference );
    o["import"] = picojson::value( import );
    o["version"] = picojson::value( s.version );
    o["update"] = picojson::value( update );
    return picojson::value( o ).serialize();
}
