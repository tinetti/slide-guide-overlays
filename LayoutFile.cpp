#include <algorithm>
#include <math.h>
#include <stdexcept>
#include <string.h>
#include "LayoutFile.h"
#include "Layouts.h"

static const int LAYOUT_FILE_VERSION = 2, MAX_SCREEN = 100000;     // 1 had strips inside the panels and no widgets
static const char* const VERSION_KEY = "slide_guide_layout";

std::string layoutFileText( const PortableLayout& p )
{
    Layout l;
    l.stacks = p.stacks;
    picojson::array screen;
    screen.push_back( picojson::value( (double)p.screenW ) );
    screen.push_back( picojson::value( (double)p.screenH ) );
    picojson::object o;
    o[VERSION_KEY] = picojson::value( (double)LAYOUT_FILE_VERSION );
    o["name"] = picojson::value( p.name );
    o["screen"] = picojson::value( screen );
    o["stacks"] = layoutToJson( l );
    return picojson::value( o ).serialize();
}

static bool parseJson( const std::string& text, picojson::value& v )
{
    std::string err;
    const char* const first = text.data() + ( text.compare( 0, 3, "\xEF\xBB\xBF" ) == 0 ? 3 : 0 );    // some editors add a byte order mark
    const char* const last = text.data() + text.size();
    try
    {
        const char* const end = picojson::parse( v, first, last, &err );
        return err.empty() && std::all_of( end, last, []( char c ) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; } );
    }
    catch( const std::overflow_error& )     // picojson throws on numbers like 1e999
    {
        return false;
    }
}

// A side of [width, height], 0 if it isn't there or impossible
static int screenSide( const picojson::value& screen, size_t i )
{
    if( !screen.is<picojson::array>() || screen.get<picojson::array>().size() != 2 || !screen.get( i ).is<double>() )
        return 0;
    const double side = screen.get( i ).get<double>();
    return side >= 1 && side <= MAX_SCREEN && side == floor( side ) ? (int)side : 0;
}

bool parseLayoutFile( const std::string& text, PortableLayout& out, std::string& error )
{
    const auto refuse = [&]( const char* why ) { error = why; return false; };
    const char* const other = "This isn't a Slide Guide layout";
    const char* const damaged = "This layout file is damaged";

    if( text.size() > MAX_LAYOUT_FILE )
        return refuse( "This file is too large to be a layout" );
    picojson::value v;
    if( !parseJson( text, v ) )
        return refuse( text.find( VERSION_KEY ) == std::string::npos ? other : damaged );
    if( !v.is<picojson::object>() || !v.contains( VERSION_KEY ) )
        return refuse( other );

    // Before anything else, which may be different in a newer one
    const picojson::value& version = v.get( VERSION_KEY );
    const double number = version.is<double>() ? version.get<double>() : 0;
    if( number > LAYOUT_FILE_VERSION && number == floor( number ) )
        return refuse( "This layout was made by a newer version of Slide Guide" );
    if( number != 1 && number != LAYOUT_FILE_VERSION )
        return refuse( damaged );

    PortableLayout p;
    if( v.get( "name" ).is<std::string>() )
        p.name = layoutName( v.get( "name" ).get<std::string>() );
    if( p.name.empty() )
        return refuse( damaged );
    p.stacks = layoutFromJson( v.get( "stacks" ), picojson::value() ).stacks;
    if( std::all_of( p.stacks.begin(), p.stacks.end(), []( const Stack& s ) { return panelCount( s ) == 0; } ) )
        return refuse( "This layout has no panels that can be shown" );
    p.screenW = screenSide( v.get( "screen" ), 0 );
    p.screenH = screenSide( v.get( "screen" ), 1 );
    out = p;
    return true;
}

void centerStacks( std::vector<Stack>& stacks, int fromW, int fromH, int toW, int toH )
{
    for( const int side : { fromW, fromH, toW, toH } )
        if( side < 1 || side > MAX_SCREEN )
            return;
    const auto move = []( int at, int by ) { return std::min( 100000, std::max( -100000, at + by ) ); };    // the limits of layoutFromJson()
    for( Stack& s : stacks )
    {
        s.row.x = move( s.row.x, ( toW - fromW ) / 2 );
        s.row.y = move( s.row.y, ( toH - fromH ) / 2 );
    }
}

std::string layoutFileName( const std::string& name )
{
    std::string file;
    for( const char c : name )
        if( (unsigned char)c >= 0x20 && !strchr( "<>:\"/\\|?*", c ) )
            file += c;
    file.erase( 0, file.find_first_not_of( ' ' ) );
    file.erase( file.find_last_not_of( ". " ) + 1 );
    if( file.empty() )
        file = "Layout";

    // Devices, whatever comes after the first dot
    std::string device = file.substr( 0, file.find( '.' ) );
    device.erase( device.find_last_not_of( ' ' ) + 1 );
    for( char& c : device )
        c = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    const bool numbered = device.size() == 4 && ( device.compare( 0, 3, "COM" ) == 0 || device.compare( 0, 3, "LPT" ) == 0 ) && device[3] >= '0' && device[3] <= '9';
    if( numbered || device == "CON" || device == "PRN" || device == "AUX" || device == "NUL" )
        file = "_" + file;
    return file + ".sglayout";
}
