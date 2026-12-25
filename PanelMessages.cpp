#include <stdio.h>
#include <stdexcept>
#include "PanelMessages.h"
#include "picojson.h"

static const size_t MAX_STACK_NAME = 128;  // bytes: 32 characters, the limit for names on the wire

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

static std::string trim( const std::string& s )
{
    const size_t first = s.find_first_not_of( " \t\r\n" );
    if( first == std::string::npos )
        return std::string();
    return s.substr( first, s.find_last_not_of( " \t\r\n" ) - first + 1 );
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
    else if( cmd == "moveResize" || cmd == "vr" )
    {
        c.type = cmd == "vr" ? PanelCommand::Vr : PanelCommand::MoveResize;
        if( !getBool( o, "on", c.on ) )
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
    else if( cmd == "stack" )
    {
        c.type = PanelCommand::Stack;
        if( !getStr( o, "name", c.text ) || c.text.empty() || c.text.size() > MAX_STACK_NAME )
            return false;
        if( !getStr( o, "pos", c.pos ) || ( c.pos != "off" && c.pos != "above" && c.pos != "below" ) )
            return false;
    }
    else
    {
        return false;
    }

    out = c;
    return true;
}

std::string stackCommandJson( const std::string& name, const std::string& pos )
{
    std::string escaped;
    for( const char c : name )
    {
        if( (unsigned char)c < 0x20 )
        {
            char buf[8];
            sprintf( buf, "\\u%04x", (unsigned)c );
            escaped += buf;
            continue;
        }
        if( c == '"' || c == '\\' )
            escaped += '\\';
        escaped += c;
    }
    return "{\"cmd\":\"stack\",\"name\":\"" + escaped + "\",\"pos\":\"" + pos + "\"}";
}

std::vector<StackEntry> stackEntries( const std::vector<std::string>& names, const std::map<std::string,std::string>& saved, const std::string& myName )
{
    std::map<std::string,std::string> all;  // name -> position
    for( const std::string& name : names )
        all[name] = "off";
    if( !myName.empty() )
        all[myName] = "off";
    for( const auto& kv : saved )
        if( !kv.first.empty() && kv.first.size() <= MAX_STACK_NAME )
            all[kv.first] = kv.second == "above" || kv.second == "below" ? kv.second : "off";

    std::vector<StackEntry> entries;
    for( const auto& kv : all )
        if( kv.first != myName )
            entries.push_back( { kv.first, kv.second, false } );
    if( !myName.empty() )
        entries.push_back( { myName, all[myName], true } );
    return entries;
}

std::string panelStateJson( const PanelState& s )
{
    picojson::object overlays;
    for( const auto& kv : s.overlays )
        overlays[kv.first] = picojson::value( kv.second );

    picojson::array stack;
    for( const StackEntry& e : s.stack )
    {
        picojson::object entry;
        entry["name"] = picojson::value( e.name );
        entry["pos"] = picojson::value( e.pos );
        entry["me"] = picojson::value( e.me );
        stack.push_back( picojson::value( entry ) );
    }

    picojson::object o;
    o["iracing"] = picojson::value( s.iracing );
    o["teamSetUp"] = picojson::value( s.teamSetUp );
    o["teammate"] = picojson::value( s.teammate );
    o["overlays"] = picojson::value( overlays );
    o["moveResize"] = picojson::value( s.moveResize );
    o["vr"] = picojson::value( s.vr );
    o["scrollSpeed"] = picojson::value( (double)s.scrollSpeed );
    o["teamName"] = picojson::value( s.teamName );
    o["stack"] = picojson::value( stack );
    return picojson::value( o ).serialize();
}
