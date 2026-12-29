#include <math.h>
#include <share.h>
#include <stdio.h>
#include <algorithm>
#include <charconv>
#include <memory>
#include <string_view>
#include <windows.h>
#include "Garage61File.h"

namespace
{
    const size_t MAX_FILE = 64 << 20;           // far above any lap
    const double ROWS_PER_SECOND = 60;          // there is no time column
    const float  AT_LINE = 0.01f;               // the lap starts and ends this close to the line

    const char* const NOT_A_LAP = "This isn't a Garage 61 lap, or it is damaged";

    struct Names
    {
        std::string driver = "Garage 61", car, track;   // not an empty driver, that is the user
        float       time = 0;                           // 0 = not known
    };
}

static std::string utf8( const std::wstring& w )
{
    std::string s( WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL ), '\0' );
    WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), NULL, NULL );
    return s;
}

static bool isDigit( wchar_t c ) { return c >= L'0' && c <= L'9'; }

// "02.00.159", 0 if it is something else
static float lapTime( const std::wstring& s )
{
    if( s.size() != 9 || s[2] != L'.' || s[5] != L'.' )
        return 0;
    int digits[7], n = 0;
    for( const size_t i : { 0, 1, 3, 4, 6, 7, 8 } )
    {
        if( !isDigit( s[i] ) )
            return 0;
        digits[n++] = s[i] - L'0';
    }
    const int ms = ( ( digits[0] * 10 + digits[1] ) * 60 + digits[2] * 10 + digits[3] ) * 1000 + digits[4] * 100 + digits[5] * 10 + digits[6];
    return ms / 1000.0f;
}

static bool isLapId( const std::wstring& s )
{
    return s.size() == 26 && std::all_of( s.begin(), s.end(), []( wchar_t c ) { return isDigit( c ) || c >= L'A' && c <= L'Z'; } );
}

// From "Garage 61 - <driver> - <car> - <track> - <time> - <lap id>.csv"
static Names parseName( const std::wstring& path )
{
    std::wstring name = path.substr( path.find_last_of( L"\\/" ) + 1 );  // npos + 1 is 0
    name = name.substr( 0, name.find_last_of( L'.' ) );

    // " (1)", from a browser that already had the file
    if( !name.empty() && name.back() == L')' )
    {
        size_t at = name.size() - 1;
        while( at > 0 && isDigit( name[at - 1] ) )
            at--;
        if( at > 0 && at < name.size() - 1 && name[at - 1] == L'(' )
        {
            name.resize( at - 1 );
            if( !name.empty() && name.back() == L' ' )
                name.pop_back();
        }
    }

    const std::wstring between = L" - ";
    std::vector<std::wstring> parts;
    for( size_t at = 0; ; )
    {
        const size_t end = name.find( between, at );
        parts.push_back( name.substr( at, end - at ) );
        if( end == std::wstring::npos )
            break;
        at = end + between.size();
    }
    const size_t n = parts.size();
    if( n < 6 || parts[0] != L"Garage 61" || parts[1].empty() || parts[2].empty() || !isLapId( parts[n - 1] ) || lapTime( parts[n - 2] ) <= 0 )
        return Names();

    Names out;
    out.driver = utf8( parts[1] );
    if( out.driver.size() > MAX_DRIVER_NAME )
    {
        size_t cut = MAX_DRIVER_NAME;
        while( ( out.driver[cut] & 0xC0 ) == 0x80 )  // not within a character
            cut--;
        out.driver.resize( cut );
    }
    out.car = utf8( parts[2] );
    std::wstring track = parts[3];
    for( size_t i = 4; i < n - 2; ++i )
        track += between + parts[i];
    out.track = utf8( track );
    out.time = lapTime( parts[n - 2] );
    return out;
}

static void split( std::string_view line, std::vector<std::string_view>& cells )
{
    cells.clear();
    for( size_t at = 0; ; )
    {
        const size_t end = line.find( ',', at );
        cells.push_back( line.substr( at, end - at ) );
        if( end == std::string_view::npos )
            return;
        at = end + 1;
    }
}

// from_chars, because it doesn't depend on the locale
static bool number( std::string_view s, float& out )
{
    double v = 0;
    const std::from_chars_result r = std::from_chars( s.data(), s.data() + s.size(), v );
    out = (float)v;
    return r.ec == std::errc() && r.ptr == s.data() + s.size() && isfinite( out );
}

struct Passed { double place; int row; };   // laps from the line at the start of the lap, over 1 after the one at its end

// Lap::at from the rows in which the car moved. They start just after the line and end just before or after it, so when it
// was at the line follows from the rows next to it.
static std::vector<float> passingTimes( const std::vector<Passed>& passed, float lapTime )
{
    const auto rowAt = [&]( double place )
    {
        const auto it = std::lower_bound( passed.begin() + 1, passed.end() - 1, place, []( const Passed& p, double x ) { return p.place < x; } );
        const Passed& to = *it, &from = *( it - 1 );
        return from.row + ( place - from.place ) / ( to.place - from.place ) * ( to.row - from.row );
    };
    const double start = rowAt( 0 ), scale = lapTime / ( rowAt( 1 ) - start );
    std::vector<float> at( LAP_BINS );
    for( int i = 1; i < LAP_BINS; ++i )
        at[i] = std::min( lapTime, std::max( at[i - 1], (float)( ( rowAt( (double)i / LAP_BINS ) - start ) * scale ) ) );
    return at;
}

IbtLaps garage61ReadLap( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress )
{
    IbtLaps out;
    const auto fail = [&out]( const char* error )
    {
        out.error = error;
        out.laps.clear();
        return out;
    };

    const Names names = parseName( path );
    out.driver = names.driver;
    out.car = names.car;
    out.track = names.track;

    // Shared: the browser or a virus scanner may still have it open
    const std::unique_ptr<FILE, int (*)( FILE* )> file( _wfsopen( path.c_str(), L"rb", _SH_DENYNO ), fclose );
    if( !file )
        return fail( "This file can't be opened" );
    std::string data;
    std::vector<char> chunk( 1 << 20 );
    while( const size_t n = fread( chunk.data(), 1, chunk.size(), file.get() ) )
    {
        data.append( chunk.data(), n );
        if( data.size() > MAX_FILE )
            return fail( NOT_A_LAP );
        if( !progress( 0 ) )  // reading can be slow, parsing isn't
            return fail( "Stopped" );
    }
    if( ferror( file.get() ) )
        return fail( "This file can't be read" );

    std::string_view rest = data;
    if( rest.substr( 0, 3 ) == "\xef\xbb\xbf" )
        rest.remove_prefix( 3 );
    rest = rest.substr( 0, rest.find_last_not_of( "\r\n" ) + 1 );
    const auto nextLine = [&rest]()
    {
        const size_t end = rest.find( '\n' );
        std::string_view line = rest.substr( 0, end );
        rest.remove_prefix( end == std::string_view::npos ? rest.size() : end + 1 );
        if( !line.empty() && line.back() == '\r' )
            line.remove_suffix( 1 );
        return line;
    };

    enum { PCT, VX, VY, YAW_RATE, STEER, THROTTLE, BRAKE, LAT, LON, POSITION_TYPE, GEAR, COLUMNS };
    const char* const columns[COLUMNS] = { "LapDistPct", "VelocityX", "VelocityY", "YawRate", "SteeringWheelAngle", "Throttle", "Brake", "LatAccel", "LongAccel", "PositionType", "Gear" };
    size_t at[COLUMNS];
    std::vector<std::string_view> cells;
    split( nextLine(), cells );
    const size_t width = cells.size();
    for( int i = 0; i < COLUMNS; ++i )
    {
        at[i] = std::find( cells.begin(), cells.end(), columns[i] ) - cells.begin();
        if( at[i] == width && i != GEAR )  // a lap without gears is still a lap
            return fail( NOT_A_LAP );
    }

    Lap lap;
    lap.driver = out.driver;
    lap.geom = geom;
    int rows = 0;
    std::vector<Passed> passed;
    float prevPct = 0;
    bool whole = true, pit = false, crossed = false;
    while( !rest.empty() )
    {
        split( nextLine(), cells );
        if( cells.size() != width )
            return fail( NOT_A_LAP );
        float v[COLUMNS];
        for( int i = 0; i < COLUMNS; ++i )
            if( at[i] == width )
                v[i] = GEAR_UNKNOWN;
            else if( !number( cells[at[i]], v[i] ) )
                return fail( NOT_A_LAP );

        pit = pit || v[POSITION_TYPE] == 1 || v[POSITION_TYPE] == 2;  // pit lane, pit stop
        RowData d;
        d.slip = { v[VX], v[VY], v[YAW_RATE], v[STEER] };
        d.extra = true;
        d.throttle = std::min( 1.0f, std::max( 0.0f, v[THROTTLE] ) );
        d.brake = std::min( 1.0f, std::max( 0.0f, v[BRAKE] ) );
        d.lat = v[LAT];
        d.lon = v[LON];
        if( validGear( v[GEAR] ) )
            d.gear = (int)v[GEAR];

        const float pct = v[PCT] == 1 ? nextafterf( 1, 0 ) : v[PCT];  // the last bit before the line can round up to it
        const bool continues = lap.trace.add( pct, d, rows / ROWS_PER_SECOND );
        if( rows == 0 )
            whole = pct < AT_LINE;
        else if( !continues )
            whole = false;
        else if( pct < prevPct )
        {
            whole = whole && !crossed;
            crossed = true;
        }
        if( crossed && pct > AT_LINE )
            whole = false;  // on into the next lap
        const double place = pct + ( crossed ? 1.0 : 0.0 );
        if( passed.empty() || place > passed.back().place )
            passed.push_back( { place, rows } );
        prevPct = pct;
        rows++;
        if( rows % 1000 == 0 && !progress( (int)( ( data.size() - rest.size() ) * 100 / data.size() ) ) )
            return fail( "Stopped" );
    }
    if( !progress( 100 ) )
        return fail( "Stopped" );
    if( pit )
        return fail( "This lap goes through the pit lane" );
    const float time = (float)( rows / ROWS_PER_SECOND );
    if( !whole || !lapComplete( lap.trace ) || names.time > 0 && fabsf( names.time - time ) > 0.5f )
        return fail( "This file doesn't hold one complete lap" );
    lap.time = names.time > 0 ? names.time : time;
    lap.at = passingTimes( passed, lap.time );
    out.laps.push_back( std::move( lap ) );
    return out;
}

// Letters and digits in lower case
static std::wstring plain( const std::string& s )
{
    std::wstring w( MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0 ), L'\0' );
    MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size() );

    // One character for a letter and its accent
    std::wstring folded( FoldStringW( MAP_PRECOMPOSED, w.data(), (int)w.size(), NULL, 0 ), L'\0' );
    FoldStringW( MAP_PRECOMPOSED, w.data(), (int)w.size(), &folded[0], (int)folded.size() );

    folded.erase( std::remove_if( folded.begin(), folded.end(), []( wchar_t c ) { return !IsCharAlphaNumericW( c ); } ), folded.end() );
    CharLowerBuffW( &folded[0], (DWORD)folded.size() );
    return folded;
}

bool garage61SameName( const std::string& a, const std::string& b )
{
    const std::wstring name = plain( a );
    return !name.empty() && name == plain( b );
}
