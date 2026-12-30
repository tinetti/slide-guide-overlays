#include <math.h>
#include <share.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <windows.h>
#include "IbtFile.h"
#include "TeamTelemetry.h"
#include "irsdk/irsdk_defines.h"
#include "irsdk/yaml_parser.h"

namespace
{
    const int MAX_INFO = 16 << 20, MAX_VARS = 10000, MAX_ROW = 1 << 20;     // far above what iRacing writes

    const char* const NOT_TELEMETRY = "This isn't an iRacing telemetry file, or it is damaged";

    struct Var
    {
        const char* name;
        bool        required;
        int         type = 0, offset = -1;  // -1 = not in the file

        double get( const char* row ) const
        {
            if( offset < 0 )
                return 0;
            row += offset;
            const auto as = [row]( auto v ) { memcpy( &v, row, sizeof(v) ); return (double)v; };
            switch( type )
            {
            case irsdk_bool:   return *row != 0;
            case irsdk_int:    return as( 0 );
            case irsdk_float:  return as( 0.0f );
            case irsdk_double: return as( 0.0 );
            }
            return 0;
        }
    };
}

static bool readAt( FILE* f, long long at, void* data, size_t len )
{
    return _fseeki64( f, at, SEEK_SET ) == 0 && fread( data, 1, len, f ) == len;
}

static std::string yamlText( const std::string& yaml, const char* path )
{
    const char* s = NULL;
    int len = 0;
    if( !parseYaml( yaml.c_str(), path, &s, &len ) || !s || len <= 0 )
        return std::string();
    std::string text( s, len );
    if( text.front() == '"' )
        text.erase( 0, 1 );
    if( !text.empty() && text.back() == '"' )
        text.pop_back();
    return text;
}

// As ir_tick() does it, or the laps wouldn't be found for the live track and car
static std::string plain( std::string text )
{
    for( char& c : text )
        if( c < 0x20 || c > 0x7e )
            c = '_';
    return text;
}

static IbtLaps readFile( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress, const std::function<void(const IbtRow&)>& everyRow )
{
    IbtLaps out;
    const auto fail = [&out]( const char* error )
    {
        out.error = error;
        out.laps.clear();
        return out;
    };

    // Shared: iRacing may still be recording it
    const std::unique_ptr<FILE, int (*)( FILE* )> file( _wfsopen( path.c_str(), L"rb", _SH_DENYNO ), fclose );
    FILE* f = file.get();
    if( !f || _fseeki64( f, 0, SEEK_END ) != 0 )
        return fail( "This file can't be opened" );
    const long long size = _ftelli64( f );

    irsdk_header head;
    if( !readAt( f, 0, &head, sizeof(head) ) )
        return fail( NOT_TELEMETRY );
    const long long rowsAt = head.varBuf[0].bufOffset;
    const long long dataAt = sizeof(irsdk_header) + sizeof(irsdk_diskSubHeader);
    if( head.sessionInfoLen <= 0 || head.sessionInfoLen > MAX_INFO || head.sessionInfoOffset < dataAt || head.numVars <= 0 || head.numVars > MAX_VARS ||
        head.varHeaderOffset < dataAt || head.bufLen <= 0 || head.bufLen > MAX_ROW || rowsAt < dataAt || rowsAt > size )
        return fail( NOT_TELEMETRY );

    std::string yaml( head.sessionInfoLen, '\0' );
    std::vector<irsdk_varHeader> heads( head.numVars );
    if( !readAt( f, head.sessionInfoOffset, &yaml[0], yaml.size() ) || !readAt( f, head.varHeaderOffset, heads.data(), heads.size() * sizeof(heads[0]) ) )
        return fail( NOT_TELEMETRY );

    out.track = plain( yamlText( yaml, "WeekendInfo:TrackName:" ) );
    const std::string me = "DriverInfo:Drivers:CarIdx:{" + yamlText( yaml, "DriverInfo:DriverCarIdx:" ) + "}";
    out.car = plain( yamlText( yaml, ( me + "CarPath:" ).c_str() ) );
    out.driver = teamWireName( yamlText( yaml, ( me + "UserName:" ).c_str() ) );
    if( out.track.empty() || out.car.empty() || out.car.size() > MAX_DRIVER_NAME )
        return fail( "This file doesn't say which track and car it is for" );

    Var time = { "SessionTime", true }, pct = { "LapDistPct", true }, lastLap = { "LapLastLapTime", true }, onPit = { "OnPitRoad", true },
        onTrack = { "IsOnTrack", true }, onTrackCar = { "IsOnTrackCar", true }, vx = { "VelocityX", true }, vy = { "VelocityY", true },
        yawRate = { "YawRate", true }, steer = { "SteeringWheelAngle", true }, throttle = { "Throttle", true }, brake = { "Brake", true },
        lat = { "LatAccel", true }, lon = { "LongAccel", true }, delta = { "LapDeltaToBestLap", false }, deltaOk = { "LapDeltaToBestLap_OK", false },
        gear = { "Gear", false }, heading = { "YawNorth", false }, latitude = { "Lat", false }, longitude = { "Lon", false }, surface = { "PlayerTrackSurface", false };
    for( Var* v : { &time, &pct, &lastLap, &onPit, &onTrack, &onTrackCar, &vx, &vy, &yawRate, &steer, &throttle, &brake, &lat, &lon, &delta, &deltaOk, &gear, &heading, &latitude, &longitude, &surface } )
    {
        for( const irsdk_varHeader& h : heads )
        {
            if( strncmp( h.name, v->name, sizeof(h.name) ) != 0 )
                continue;
            if( h.type != irsdk_bool && h.type != irsdk_int && h.type != irsdk_float && h.type != irsdk_double ||
                h.count < 1 || h.offset < 0 || h.offset > head.bufLen - irsdk_VarTypeBytes[h.type] )
                return fail( NOT_TELEMETRY );
            v->type = h.type;
            v->offset = h.offset;
        }
        if( v->required && v->offset < 0 )
            return fail( "This file doesn't have all the data a lap needs" );
    }

    // By size: the number of rows in the file is only written when iRacing closes it
    const long long rows = ( size - rowsAt ) / head.bufLen;
    const int chunk = std::max( 1, MAX_ROW / head.bufLen );
    std::vector<char> data( (size_t)chunk * head.bufLen );
    LapRecorder recorder;
    if( _fseeki64( f, rowsAt, SEEK_SET ) != 0 )
        return fail( NOT_TELEMETRY );
    for( long long row = 0; row < rows; )
    {
        const int n = (int)std::min<long long>( chunk, rows - row );
        if( fread( data.data(), head.bufLen, n, f ) != (size_t)n )
            return fail( "This file can't be read" );
        for( int i = 0; i < n; ++i )
        {
            const char* r = data.data() + (size_t)i * head.bufLen;
            RowData d;
            d.slip = { (float)vx.get( r ), (float)vy.get( r ), (float)yawRate.get( r ), (float)steer.get( r ) };
            d.extra = true;
            d.throttle = (float)throttle.get( r );
            d.brake = (float)brake.get( r );
            d.lat = (float)lat.get( r );
            d.lon = (float)lon.get( r );
            if( delta.offset >= 0 && deltaOk.get( r ) && isfinite( delta.get( r ) ) )
                d.delta = (float)delta.get( r );
            if( gear.offset >= 0 && validGear( gear.get( r ) ) )
                d.gear = (int)gear.get( r );
            if( heading.offset >= 0 && isfinite( heading.get( r ) ) )
                d.heading = (float)heading.get( r );

            // One value that isn't finite makes the lap's file unreadable
            bool usable = onTrack.get( r ) && onTrackCar.get( r ) && isfinite( time.get( r ) );
            for( const float v : { d.slip.vx, d.slip.vy, d.slip.yawRate, d.slip.steer, d.throttle, d.brake, d.lat, d.lon } )
                usable = usable && isfinite( v );
            const LapPos pos = usable ? makeLapPos( pct.get( r ), out.track, (float)lastLap.get( r ), onPit.get( r ) != 0 ) : LapPos();
            if( everyRow )
            {
                IbtRow all;
                all.pos = pos;
                all.d = usable ? d : RowData();
                all.t = time.get( r );
                all.latitude = latitude.offset >= 0 ? latitude.get( r ) : NAN;
                all.longitude = longitude.offset >= 0 ? longitude.get( r ) : NAN;
                all.onTrack = surface.get( r ) == irsdk_OnTrack;
                everyRow( all );
            }
            if( !usable )
            {
                recorder.interrupt();
                continue;
            }
            if( recorder.add( pos, d, geom, time.get( r ) ) )
            {
                out.laps.push_back( *recorder.last() );
                out.laps.back().driver = out.driver;
                out.laps.back().car = out.car;
            }
        }
        row += n;
        if( !progress( (int)( row * 100 / rows ) ) )
            return fail( "Stopped" );
    }
    if( out.laps.empty() )
        return fail( "There is no complete lap with a time in this file" );
    return out;
}

IbtLaps ibtReadLaps( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress )
{
    return readFile( path, geom, progress, nullptr );
}

IbtLaps ibtReadRows( const std::wstring& path, const SlipGeom& geom, const std::function<void(const IbtRow&)>& row )
{
    return readFile( path, geom, []( int ) { return true; }, row );
}
