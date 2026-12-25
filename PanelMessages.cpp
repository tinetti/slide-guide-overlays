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

bool parsePanelCommand( const std::string& json, PanelCommand& out )
{
    picojson::value v;
    std::string err;
    const char* last = json.data() + json.size();
    const char* end = picojson::parse( v, json.data(), last, &err );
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
        picojson::object::const_iterator on = o.find( "on" );
        if( !getStr( o, "overlay", c.overlay ) || on == o.end() || !on->second.is<bool>() )
            return false;
        if( c.overlay != "OverlaySlipAngleFrontRear" && c.overlay != "OverlaySlipAngleRemote" )
            return false;
        c.on = on->second.get<bool>();
    }
    else
    {
        return false;
    }

    out = c;
    return true;
}

std::string panelStateJson( const PanelState& s )
{
    picojson::object overlays;
    for( const auto& kv : s.overlays )
        overlays[kv.first] = picojson::value( kv.second );

    picojson::object o;
    o["iracing"] = picojson::value( s.iracing );
    o["teamSetUp"] = picojson::value( s.teamSetUp );
    o["teammate"] = picojson::value( s.teammate );
    o["overlays"] = picojson::value( overlays );
    return picojson::value( o ).serialize();
}
