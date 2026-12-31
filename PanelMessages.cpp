#include <algorithm>
#include <set>
#include <stdexcept>
#include "PanelMessages.h"
#include "WindowSize.h"
#include "Zoom.h"
#include "TextSize.h"
#include "Opacity.h"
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

bool getDropAt( const std::string& at, DropAt& out )
{
    static const std::pair<const char*, DropAt> PLACES[] =
    {
        { "front", DropAt::Front }, { "back", DropAt::Back }, { "above", DropAt::Above }, { "below", DropAt::Below },
        { "stripAbove", DropAt::StripAbove }, { "stripBelow", DropAt::StripBelow },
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
    else if( cmd == "duration" )
    {
        c.type = PanelCommand::Duration;
        if( !getFloat( o, "value", c.seconds ) || !( c.seconds >= MIN_DURATION && c.seconds <= MAX_DURATION ) )
            return false;
    }
    else if( cmd == "zoom" )
    {
        c.type = PanelCommand::Zoom;
        std::string where;
        if( !getStr( o, "where", where ) || where != "screen" && where != "vr" )
            return false;
        c.zoomVr = where == "vr";
        if( !getIndex( o, "value", c.zoom ) || c.zoom < MIN_ZOOM || c.zoom > MAX_ZOOM )
            return false;
    }
    else if( cmd == "textSize" )
    {
        c.type = PanelCommand::TextSize;
        std::string where;
        if( !getStr( o, "where", where ) || where != "screen" && where != "vr" )
            return false;
        c.textVr = where == "vr";
        if( !getIndex( o, "value", c.textSize ) || c.textSize < MIN_TEXT_SIZE || c.textSize > MAX_TEXT_SIZE )
            return false;
    }
    else if( cmd == "opacity" )
    {
        c.type = PanelCommand::Opacity;
        std::string where;
        if( !getStr( o, "where", where ) || where != "panels" && where != "gearTint" && where != "slipFill" && where != "border" )
            return false;
        c.opacityOf = where == "gearTint" ? OpacityOf::GearTint : where == "slipFill" ? OpacityOf::SlipFill : where == "border" ? OpacityOf::Border : OpacityOf::Panels;
        if( !getIndex( o, "value", c.opacity ) || c.opacity < ( c.opacityOf == OpacityOf::Panels ? MIN_OPACITY : 0 ) || c.opacity > 100 )
            return false;
    }
    else if( cmd == "cornerSize" )
    {
        c.type = PanelCommand::CornerSize;
        if( !getIndex( o, "value", c.cornerSize ) || c.cornerSize < MIN_CORNER_SIZE || c.cornerSize > MAX_CORNER_SIZE )
            return false;
    }
    else if( cmd == "sideSize" )
    {
        c.type = PanelCommand::SideSize;
        if( !getIndex( o, "value", c.sideSize ) || c.sideSize < MIN_CORNER_SIZE || c.sideSize > MAX_CORNER_SIZE )
            return false;
    }
    else if( cmd == "showText" )
    {
        c.type = PanelCommand::ShowText;
        if( !getBool( o, "on", c.on ) )
            return false;
    }
    else if( cmd == "cornerBell" )
    {
        c.type = PanelCommand::CornerBell;
        if( !getBool( o, "on", c.on ) )
            return false;
    }
    else if( cmd == "cornerRule" )
    {
        c.type = PanelCommand::CornerRule;
        std::string id;
        if( !getStr( o, "rule", id ) || !getIndex( o, "value", c.ruleValue ) )
            return false;
        const auto rule = std::find_if( std::begin( CORNER_RULES ), std::end( CORNER_RULES ), [&]( const CornerRule& r ) { return id == r.id; } );
        if( rule == std::end( CORNER_RULES ) || c.ruleValue < rule->least || c.ruleValue > rule->most )
            return false;
        c.rule = (int)( rule - std::begin( CORNER_RULES ) );
    }
    else if( cmd == "cornerMarkerAt" )
    {
        c.type = PanelCommand::CornerMarkerAt;
        std::string at;
        if( !getStr( o, "at", at ) || at != "lift" && at != "brake" )
            return false;
        c.on = at == "brake";
    }
    else if( cmd == "bellVolume" )
    {
        c.type = PanelCommand::BellVolume;
        if( !getIndex( o, "value", c.bellVolume ) || c.bellVolume < MIN_BELL_VOLUME || c.bellVolume > 100 )
            return false;
    }
    else if( cmd == "cornerFlash" )
    {
        c.type = PanelCommand::CornerFlash;
        if( !getIndex( o, "value", c.flashMs ) || c.flashMs < MIN_FLASH_MS || c.flashMs > MAX_FLASH_MS )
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
    else if( cmd == "placeWidget" )
    {
        c.type = PanelCommand::PlaceWidget;
        if( !getStr( o, "widget", c.widget ) || !widgetKind( c.widget ) || !getStr( o, "at", c.at ) || !getDropAt( c.at, c.dropAt ) )
            return false;
        if( c.dropAt == DropAt::Above || c.dropAt == DropAt::Below )
        {
            if( !getPanelId( o, c.next, "next" ) )
                return false;
        }
        else if( c.dropAt != DropAt::NewStack )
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
    else if( cmd == "openLayout" || cmd == "newLayout" || cmd == "duplicateLayout" )
    {
        c.type = cmd == "openLayout" ? PanelCommand::OpenLayout : cmd == "newLayout" ? PanelCommand::NewLayout : PanelCommand::DuplicateLayout;
        if( cmd == "openLayout" && !getPanelId( o, c.layout, "layout" ) )
            return false;
    }
    else if( cmd == "undoLayout" )
    {
        c.type = PanelCommand::UndoLayout;
    }
    else if( cmd == "exportLayout" || cmd == "importLayout" )
    {
        c.type = cmd == "exportLayout" ? PanelCommand::ExportLayout : PanelCommand::ImportLayout;
    }
    else if( cmd == "renameLayout" )
    {
        c.type = PanelCommand::RenameLayout;
        if( !getPanelId( o, c.layout, "layout" ) || !getStr( o, "name", c.text ) )
            return false;
        c.text = layoutName( c.text );
        if( c.text.empty() )
            return false;
    }
    else if( cmd == "deleteLayout" )
    {
        c.type = PanelCommand::DeleteLayout;
        if( !getPanelId( o, c.layout, "layout" ) )
            return false;
    }
    else if( cmd == "reference" )
    {
        c.type = PanelCommand::Reference;
        if( !getStr( o, "preset", c.preset ) || !validPreset( c.preset ) )
            return false;
        const bool mate = c.preset == PRESETS[PRESET_MATE_OPTIMUM];
        if( o.size() != ( mate ? 3 : 2 ) || mate && ( !getStr( o, "name", c.text ) || !validDriverName( c.text ) ) )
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
        else if( c.from != "mine" )
            return false;
    }
    else if( cmd == "importLap" || cmd == "importGarage61" || cmd == "closeImport" )
    {
        c.type = cmd == "importLap" ? PanelCommand::ImportLap : cmd == "importGarage61" ? PanelCommand::ImportGarage61 : PanelCommand::CloseImport;
    }
    else if( cmd == "checkUpdate" )
    {
        c.type = PanelCommand::CheckUpdate;
    }
    else if( cmd == "installUpdate" )
    {
        c.type = PanelCommand::InstallUpdate;
        if( !getStr( o, "version", c.text ) || c.text.empty() )
            return false;
    }
    else if( cmd == "recordSessions" )
    {
        c.type = PanelCommand::RecordSessions;
        if( !getBool( o, "on", c.on ) )
            return false;
    }
    else if( cmd == "sessionsMaxGb" )
    {
        c.type = PanelCommand::SessionsMaxGb;
        if( !getIndex( o, "value", c.maxGb ) || c.maxGb > 10000 )
            return false;
    }
    else if( cmd == "pickSessionsFolder" || cmd == "sessionsFolderDefault" )
    {
        c.type = cmd == "pickSessionsFolder" ? PanelCommand::PickSessionsFolder : PanelCommand::SessionsFolderDefault;
    }
    else if( cmd == "windowSize" )
    {
        c.type = PanelCommand::WindowSize;
        if( !getIndex( o, "w", c.width ) || !getIndex( o, "h", c.height ) || !validWindowSide( c.width ) || !validWindowSide( c.height ) )
            return false;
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

std::string placeWidgetJson( const std::string& widget, const std::string& at, int next )
{
    picojson::object o;
    o["cmd"] = picojson::value( "placeWidget" );
    o["widget"] = picojson::value( widget );
    o["at"] = picojson::value( at );
    if( next )
        o["next"] = picojson::value( (double)next );
    return picojson::value( o ).serialize();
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

std::string referenceCommandJson( const std::string& preset, const std::string& name )
{
    picojson::object o;
    o["cmd"] = picojson::value( "reference" );
    o["preset"] = picojson::value( preset );
    if( !name.empty() )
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
            if( p.isWidget() )
            {
                panel["widget"] = picojson::value( p.widget );
                panels.push_back( picojson::value( panel ) );
                continue;
            }
            panel["front"] = metricsToJson( p.front );
            panel["back"] = metricsToJson( p.back );
            panel["above"] = metricsToJson( p.above );
            panel["below"] = metricsToJson( p.below );
            panels.push_back( picojson::value( panel ) );
        }
        picojson::object o;
        o["id"] = picojson::value( (double)stack.id );
        o["canAdd"] = picojson::value( canAddPanel( s.layout, stack ) );
        o["panels"] = picojson::value( panels );
        stacks.push_back( picojson::value( o ) );
    }

    picojson::array layouts;
    for( const SavedLayout& l : s.layouts.all )
    {
        picojson::object o;
        o["id"] = picojson::value( (double)l.id );
        o["name"] = picojson::value( l.name );
        layouts.push_back( picojson::value( o ) );
    }

    picojson::array people;
    for( const PersonEntry& e : s.people )
    {
        picojson::object person;
        person["name"] = picojson::value( e.name );
        person["label"] = picojson::value( e.label );
        people.push_back( picojson::value( person ) );
    }

    picojson::array presets;
    for( const PresetEntry& e : s.presets )
    {
        picojson::object preset;
        preset["id"] = picojson::value( e.id );
        preset["label"] = picojson::value( e.label );
        preset["time"] = picojson::value( e.time );
        preset["name"] = picojson::value( e.name );
        presets.push_back( picojson::value( preset ) );
    }

    picojson::array outdated;
    for( const std::string& name : s.outdated )
        outdated.push_back( picojson::value( name ) );

    picojson::array needRestart;
    for( const std::string& widget : s.needRestart )
        needRestart.push_back( picojson::value( widget ) );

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

    picojson::object sessions;
    sessions["on"] = picojson::value( s.sessions.on );
    sessions["folder"] = picojson::value( s.sessions.folder );
    sessions["maxGb"] = picojson::value( (double)s.sessions.maxGb );
    sessions["usedMb"] = picojson::value( (double)s.sessions.usedMb );
    sessions["error"] = picojson::value( s.sessions.error );

    picojson::object update;
    update["status"] = picojson::value( s.update.status );
    update["version"] = picojson::value( s.update.version );
    update["checks"] = picojson::value( (double)s.update.checks );
    update["percent"] = picojson::value( (double)s.update.percent );
    update["error"] = picojson::value( s.update.error );

    picojson::object cornerRules;
    for( const CornerRule& r : CORNER_RULES )
        cornerRules[r.id] = picojson::value( (double)( s.cornerRules.*r.value ) );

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
    o["duration"] = picojson::value( (double)s.duration );
    o["zoomScreen"] = picojson::value( (double)s.zoomScreen );
    o["zoomVr"] = picojson::value( (double)s.zoomVr );
    o["textScreen"] = picojson::value( (double)s.textScreen );
    o["textVr"] = picojson::value( (double)s.textVr );
    o["opacity"] = picojson::value( (double)s.opacity );
    o["gearTint"] = picojson::value( (double)s.gearTint );
    o["slipFill"] = picojson::value( (double)s.slipFill );
    o["border"] = picojson::value( (double)s.border );
    o["showText"] = picojson::value( s.showText );
    o["cornerRules"] = picojson::value( cornerRules );
    o["corners"] = picojson::value( (double)s.corners );
    o["needRestart"] = picojson::value( needRestart );
    o["cornerMarkerAt"] = picojson::value( s.markerAtBrake ? "brake" : "lift" );
    o["cornerSize"] = picojson::value( (double)s.cornerSize );
    o["sideSize"] = picojson::value( (double)s.sideSize );
    o["cornerFlash"] = picojson::value( (double)s.flashMs );
    o["cornerBell"] = picojson::value( s.cornerBell );
    o["bellVolume"] = picojson::value( (double)s.bellVolume );
    o["teamName"] = picojson::value( s.teamName );
    o["stacks"] = picojson::value( stacks );
    o["canAddStack"] = picojson::value( canAddStack( s.layout ) );
    o["layouts"] = picojson::value( layouts );
    o["openLayout"] = picojson::value( (double)s.layouts.open );
    o["canUndo"] = picojson::value( s.canUndo );
    o["layoutNote"] = picojson::value( s.layoutNote );
    o["mates"] = matesToJson( s.layout );
    o["people"] = picojson::value( people );
    o["heardFromMate"] = picojson::value( s.heardFromMate );
    o["reference"] = picojson::value( s.reference );
    o["preset"] = picojson::value( s.preset );
    o["presetMate"] = picojson::value( s.presetMate );
    o["presets"] = picojson::value( presets );
    o["import"] = picojson::value( import );
    o["sessions"] = picojson::value( sessions );
    o["version"] = picojson::value( s.version );
    o["update"] = picojson::value( update );
    return picojson::value( o ).serialize();
}
