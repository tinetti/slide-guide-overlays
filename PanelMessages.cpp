#include <algorithm>
#include <map>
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
static bool getShow( const picojson::object& o, Place& out )
{
    std::map<std::string,std::string> section;
    for( const char* k : { "graph", "who", "name" } )
        getStr( o, k, section[k] );
    out = placeFromConfig( section );
    return !out.graph.empty();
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
    else if( cmd == "changingPedals" )
    {
        c.type = PanelCommand::ChangingPedals;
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
    else if( cmd == "lineUp" )
    {
        c.type = PanelCommand::LineUp;
        if( !getPanelId( o, c.panel ) || !getBool( o, "on", c.on ) )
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
        if( !getPanelId( o, c.panel ) || !getShow( o, c.row ) )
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

std::string setPanelJson( int panel, const Place& p )
{
    picojson::object o = panelCommand( "setPanel", panel );
    o["graph"] = picojson::value( p.graph );
    o["who"] = picojson::value( p.who );
    if( !p.name.empty() )
        o["name"] = picojson::value( p.name );
    return picojson::value( o ).serialize();
}

std::string lineUpPanelJson( int panel, bool on )
{
    picojson::object o = panelCommand( "lineUp", panel );
    o["on"] = picojson::value( on );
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

std::string useLapCommandJson( const std::string& from, const std::string& name )
{
    picojson::object o;
    o["cmd"] = picojson::value( "useLap" );
    o["from"] = picojson::value( from );
    if( !name.empty() )
        o["name"] = picojson::value( name );
    return picojson::value( o ).serialize();
}

std::vector<Place> shownPlaces( const Layout& l )
{
    std::vector<Place> shown;
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            shown.push_back( p.show );
    return shown;
}

std::vector<DriverEntry> driverEntries( const std::vector<std::string>& names, const std::vector<Place>& shown, const std::string& myName )
{
    std::set<std::string> mates;
    for( const std::string& name : names )
        if( validDriverName( name ) )
            mates.insert( name );
    for( const Place& p : shown )
        if( validDriverName( p.name ) )
            mates.insert( p.name );
    mates.erase( myName );

    std::vector<DriverEntry> entries = { { "me", "", "Me" } };
    for( const std::string& name : mates )
        entries.push_back( { "mate", name, name } );
    if( !myName.empty() )
        entries.push_back( { "mate", myName, "My relayed data" } );
    entries.push_back( { "reference", "", "Reference lap" } );
    return entries;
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
            panel["graph"] = picojson::value( p.show.graph );
            panel["who"] = picojson::value( p.show.who );
            panel["name"] = picojson::value( p.show.name );
            if( canLineUp( p.show, s.myName ) )
                panel["linedUp"] = picojson::value( p.show.linedUp );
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
    o["changingPedals"] = picojson::value( s.changingPedals );
    o["scrollSpeed"] = picojson::value( (double)s.scrollSpeed );
    o["teamName"] = picojson::value( s.teamName );
    o["stacks"] = picojson::value( stacks );
    o["canAddStack"] = picojson::value( s.layout.stacks.size() < MAX_STACKS );
    o["drivers"] = picojson::value( drivers );
    o["heardFromMate"] = picojson::value( s.heardFromMate );
    o["reference"] = picojson::value( s.reference );
    o["import"] = picojson::value( import );
    o["version"] = picojson::value( s.version );
    o["update"] = picojson::value( update );
    return picojson::value( o ).serialize();
}
