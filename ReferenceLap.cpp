#include <windows.h>
#include <shlobj.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <set>
#include <utility>
#include "ReferenceLap.h"
#include "Config.h"
#include "OptimumLap.h"
#include "TeamTelemetry.h"
#include "iracing.h"
#include "util.h"

// ---------------------------------------------------------------------------------------------
// Recorder
// ---------------------------------------------------------------------------------------------

bool lapComplete( const LapTrace& trace )
{
    return trace.filled() >= LAP_BINS * 95 / 100;
}

bool LapRecorder::add( const LapPos& pos, const RowData& d, const SlipGeom& geom, double t )
{
    m_dropped.clear();
    const auto drop = [this]( const char* format, auto... values )
    {
        char text[128];
        snprintf( text, sizeof(text), format, values... );
        m_dropped = text;
    };
    if( !pos.valid )
        return interrupt();
    if( pos.track != m_track )
    {
        clear();
        m_track = pos.track;
    }
    else if( t == m_prevTime )
        return false;  // iRacing's data hasn't been updated yet

    const bool counted = pos.incidents >= 0;
    const bool incident = counted && m_incidents >= 0 && pos.incidents != m_incidents;
    if( counted )
        m_incidents = pos.incidents;

    const bool continues = m_trace.add( pos.pct, d, t );
    const bool line = continues && pos.pct < m_prevPct;
    // When the car was at `place` laps, between the previous sample and this one, and how far from the previous one
    const auto partTo = [&]( double place ) { return ( place - m_prevPct ) / ( pos.pct + ( line ? 1.0 : 0.0 ) - m_prevPct ); };
    const auto passedAt = [&]( double place ) { return m_prevTime + partTo( place ) * ( t - m_prevTime ); };
    const Vec2 velocity = groundVelocity( d ), step = ( m_prevVelocity + velocity ) * ( 0.5 * ( t - m_prevTime ) );
    const auto wayTo = [&]( double place ) { return step * partTo( place ); };
    const auto point = []( const Vec2& v ) { return PathPoint{ (float)v.x, (float)v.y }; };
    if( pos.car != m_car )
        m_started = false;
    m_car = pos.car;
    if( m_started && continues )
    {
        for( int i = (int)( (double)m_prevPct * LAP_BINS ) + 1; i < LAP_BINS && ( line || i <= (double)pos.pct * LAP_BINS ); ++i )
            m_at[i] = (float)( passedAt( (double)i / LAP_BINS ) - m_startedAt );
        for( int i = (int)( (double)m_prevPct * LAP_BINS + 0.5 ); i < LAP_BINS && ( line || i + 0.5 <= (double)pos.pct * LAP_BINS ); ++i )
            m_path[i] = point( m_driven + wayTo( ( i + 0.5 ) / LAP_BINS ) );
    }

    if( m_started && !continues && !pos.onPit )
        drop( "the car went from %.2f%% to %.2f%% in %.3f s", m_prevPct * 100.0, pos.pct * 100.0, t - m_prevTime );
    if( !continues || pos.onPit )
        m_started = false;
    else if( line )
    {
        const double lineAt = passedAt( 1 );
        // add() has filled in the positions between the line and this sample, which are the start of the new lap
        LapTrace next;
        RowData start;
        for( int i = 0; i < LapTrace::bin( pos.pct ); ++i )
            if( m_trace.getBin( i, start ) )
                next.setBin( i, start );
        next.add( pos.pct, d, t );
        if( m_started && !lapComplete( m_trace ) )
            drop( "only %.1f%% of it is known", m_trace.filled() * 100.0 / LAP_BINS );
        else if( m_started )
        {
            m_finished = Lap();
            m_finished.track = m_track;
            m_finished.drivenCar = m_car;
            m_finished.geom = geom;
            m_finished.trace = std::move( m_trace );
            m_finished.at = std::move( m_at );
            if( isfinite( ( m_driven + step ).x ) )
                m_finished.path = std::move( m_path );
            m_finished.mark = m_mark;
            m_waiting = true;
            m_finishedAt = t;
            m_measured = (float)( lineAt - m_startedAt );
            m_timeBefore = m_prevLastLap;  // not this sample's, which can already have the new time
        }
        m_trace = std::move( next );
        m_started = true;
        m_startedAt = lineAt;
        m_mark = LapMark::Clean;
        m_at.assign( LAP_BINS, 0.0f );
        for( int i = 1; i <= (double)pos.pct * LAP_BINS; ++i )
            m_at[i] = (float)( passedAt( 1 + (double)i / LAP_BINS ) - lineAt );
        m_path.assign( LAP_BINS, PathPoint() );
        for( int i = 0; i + 0.5 <= (double)pos.pct * LAP_BINS; ++i )
            m_path[i] = point( wayTo( 1 + ( i + 0.5 ) / LAP_BINS ) - wayTo( 1 ) );
        m_driven = step - wayTo( 1 );
    }
    else
        m_driven = m_driven + step;
    m_prevVelocity = velocity;
    m_prevPct = pos.pct;
    m_prevTime = t;
    m_prevLastLap = pos.lastLap;

    // For a while after the line an incident can be from before it, so it counts for both laps
    const auto mark = [&]( LapMark& m )
    {
        if( incident )
            m = LapMark::Incident;
        else if( !counted && m == LapMark::Clean )
            m = LapMark::Unknown;
    };
    mark( m_mark );
    if( m_waiting )
        mark( m_finished.mark );

    // iRacing publishes the time 0.2 to 0.33 s after the line. Until then it is an older lap's, which can be close
    // to this one's, so an unchanged time counts only after 1.5 s: two equal laps.
    if( !m_waiting )
        return false;
    const double waited = t - m_finishedAt;
    if( m_finished.time <= 0 )
    {
        if( waited < 0 || waited > 3 )
        {
            drop( "it took %.3f s, but iRacing's last lap time is %.3f", (double)m_measured, (double)pos.lastLap );
            m_waiting = false;
            return false;
        }
        if( pos.lastLap == m_timeBefore && waited < 1.5 )
            return false;
        if( pos.lastLap <= 0 || fabsf( pos.lastLap - m_measured ) > 0.5f )
            return false;
        m_finished.time = pos.lastLap;
        for( float& at : m_finished.at )
            at = std::min( pos.lastLap, (float)( (double)at * pos.lastLap / m_measured ) );
    }
    else if( waited < 0 && m_finished.mark == LapMark::Clean )
        m_finished.mark = LapMark::Unknown;  // the clock went back: another session
    if( m_finished.mark == LapMark::Clean && waited < INCIDENT_DELAY )
        return false;  // waiting can't make any other lap clean
    m_waiting = false;
    m_last = std::move( m_finished );
    return true;
}

bool LapRecorder::interrupt()
{
    m_started = false;
    m_trace.clear();  // so the next sample doesn't continue the one before
    if( !m_waiting || m_finished.time <= 0 )
        return false;
    m_waiting = false;
    m_last = std::move( m_finished );
    m_last.mark = LapMark::Unknown;
    return true;
}

const Lap* LapRecorder::last() const
{
    return m_last.time > 0 ? &m_last : NULL;
}

void LapRecorder::clear()
{
    *this = LapRecorder();
}

// ---------------------------------------------------------------------------------------------
// Files: "SGL4", LAP_BINS, time, geometry, driver, track and car (a length byte, then the text), session, mark, whether
// the times are known, the number of sources, each with driver and geometry, one byte of flags per bin, then the source
// per bin, then ten floats per bin (the last is the time), then the gear as one signed byte per bin,
// then whether the path is known, then three floats per bin: heading and path, all 0 without a path.
// "SGL3" ends after the gears. "SGL2" has nothing between car and flags, no source per bin and nine floats. "SGL1" also has no gears.
// ---------------------------------------------------------------------------------------------

static const char   MAGIC[3] = { 'S', 'G', 'L' };   // then the version
static const size_t MAX_TEXT = 128;
static const size_t MAX_SOURCES = 255;
static const int    VALUES = 10;
static const size_t PATH_SIZE = 1 + LAP_BINS * 3 * 4;
static const size_t MAX_FILE = 4 + 4 + 4 * 4 + 3 * ( 1 + MAX_TEXT ) + 4 + 3 + MAX_SOURCES * ( 1 + MAX_TEXT + 3 * 4 ) + LAP_BINS * ( 1 + 1 + VALUES * 4 + 1 ) + PATH_SIZE;
enum { FILLED = 1, EXTRA = 2, DELTA = 4 };

static void put( std::string& out, const void* data, size_t len )
{
    out.append( (const char*)data, len );
}

static bool putText( std::string& out, const std::string& text )
{
    if( text.size() > MAX_TEXT )
        return false;
    out += (char)text.size();
    out += text;
    return true;
}

bool lapWrite( const std::wstring& to, const Lap& lap )
{
    const bool times = !lap.at.empty(), hasPath = !lap.path.empty();
    if( lap.sources.size() > MAX_SOURCES )
        return false;
    std::string out;
    out.reserve( MAX_FILE );
    put( out, MAGIC, 3 );
    out += '4';
    const int bins = LAP_BINS;
    put( out, &bins, 4 );
    const float head[4] = { lap.time, lap.geom.cgToFront, lap.geom.cgToRear, lap.geom.steeringRatio };
    put( out, head, sizeof(head) );
    for( const std::string* text : { &lap.driver, &lap.track, &lap.car } )
    {
        if( !putText( out, *text ) )
            return false;
    }
    put( out, &lap.session, 4 );
    out += (char)lap.mark;
    out += (char)times;
    out += (char)lap.sources.size();
    for( const LapSource& source : lap.sources )
    {
        if( !putText( out, source.driver ) )
            return false;
        const float geom[3] = { source.geom.cgToFront, source.geom.cgToRear, source.geom.steeringRatio };
        put( out, geom, sizeof(geom) );
    }

    std::string sources, values, gears, path;
    sources.reserve( LAP_BINS );
    values.reserve( LAP_BINS * VALUES * 4 );
    gears.reserve( LAP_BINS );
    path.reserve( PATH_SIZE );
    path += (char)hasPath;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        const bool filled = lap.trace.getBin( i, d );
        const bool delta = !isnan( d.delta );
        out += (char)( ( filled ? FILLED : 0 ) | ( d.extra ? EXTRA : 0 ) | ( delta ? DELTA : 0 ) );
        sources += (char)( lap.sources.empty() ? 0 : lap.source[i] );
        const float v[VALUES] = { d.slip.vx, d.slip.vy, d.slip.yawRate, d.slip.steer, d.throttle, d.brake, d.lat, d.lon, delta ? d.delta : 0.0f, times ? lap.at[i] : 0.0f };
        put( values, v, sizeof(v) );
        gears += (char)d.gear;
        const PathPoint p = hasPath ? lap.path[i] : PathPoint();
        const float way[3] = { hasPath && filled ? d.heading : 0.0f, p.x, p.y };
        put( path, way, sizeof(way) );
    }
    out += sources;
    out += values;
    out += gears;
    out += path;

    return saveFile( to, out );
}

static bool parseLap( const std::string& file, Lap& out )
{
    size_t at = 0;
    const auto get = [&]( void* data, size_t len )
    {
        if( file.size() - at < len )
            return false;
        memcpy( data, file.data() + at, len );
        at += len;
        return true;
    };
    const auto finite = []( const float* v, int n )
    {
        for( int i = 0; i < n; ++i )
            if( !isfinite( v[i] ) )
                return false;
        return true;
    };

    const auto getText = [&]( std::string& text )
    {
        unsigned char len = 0;
        if( !get( &len, 1 ) || len > MAX_TEXT || file.size() - at < len )
            return false;
        text.assign( file, at, len );
        at += len;
        return true;
    };

    Lap lap;
    char magic[4];
    int bins = 0;
    float head[4];
    if( !get( magic, 4 ) )
        return false;
    const int version = magic[3] - '0';
    if( memcmp( magic, MAGIC, 3 ) != 0 || version < 1 || version > 4 || !get( &bins, 4 ) || bins != LAP_BINS )
        return false;
    const bool hasGear = version >= 2;
    const int values = version >= 3 ? VALUES : VALUES - 1;
    if( !get( head, sizeof(head) ) || !finite( head, 4 ) || head[0] <= 0 )
        return false;
    lap.time = head[0];
    lap.geom.cgToFront = head[1];
    lap.geom.cgToRear = head[2];
    lap.geom.steeringRatio = head[3];
    for( std::string* text : { &lap.driver, &lap.track, &lap.car } )
    {
        if( !getText( *text ) )
            return false;
    }
    bool times = false;
    if( version >= 3 )
    {
        unsigned char known[3];  // mark, times, sources
        if( !get( &lap.session, 4 ) || !get( known, 3 ) || known[0] > (int)LapMark::Incident || known[1] > 1 )
            return false;
        lap.mark = (LapMark)known[0];
        times = known[1] != 0;
        lap.sources.resize( known[2] );
        for( LapSource& source : lap.sources )
        {
            float geom[3];
            if( !getText( source.driver ) || !get( geom, sizeof(geom) ) || !finite( geom, 3 ) )
                return false;
            source.geom.cgToFront = geom[0];
            source.geom.cgToRear = geom[1];
            source.geom.steeringRatio = geom[2];
        }
    }

    if( file.size() - at != (size_t)LAP_BINS * ( 1 + ( version >= 3 ? 1 : 0 ) + values * 4 + ( hasGear ? 1 : 0 ) ) + ( version >= 4 ? PATH_SIZE : 0 ) )
        return false;
    std::string flags( LAP_BINS, '\0' );
    get( &flags[0], flags.size() );
    if( version >= 3 )
    {
        std::vector<uint8_t> source( LAP_BINS );
        get( source.data(), source.size() );
        for( const uint8_t s : source )
            if( s >= std::max<size_t>( 1, lap.sources.size() ) )
                return false;
        if( !lap.sources.empty() )
            lap.source = std::move( source );
    }
    if( times )
        lap.at.resize( LAP_BINS );
    const char* const more = file.data() + file.size() - ( version >= 4 ? PATH_SIZE : 0 );  // after the gears
    if( version >= 4 && (unsigned char)*more > 1 )
        return false;
    const bool hasPath = version >= 4 && *more;
    if( hasPath )
        lap.path.resize( LAP_BINS );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        float v[VALUES];
        get( v, values * sizeof(float) );
        const int gear = hasGear ? (signed char)more[i - LAP_BINS] : GEAR_UNKNOWN;
        if( !finite( v, values ) || gear != GEAR_UNKNOWN && !validGear( gear ) )
            return false;
        if( times )
        {
            if( i == 0 ? v[9] != 0 : v[9] < lap.at[i - 1] || v[9] > lap.time )
                return false;
            lap.at[i] = v[9];
        }
        float way[3] = {};
        if( version >= 4 )
            memcpy( way, more + 1 + i * sizeof(way), sizeof(way) );
        if( !finite( way, 3 ) )
            return false;
        if( hasPath )
            lap.path[i] = { way[1], way[2] };
        if( !( flags[i] & FILLED ) )
            continue;
        RowData d;
        d.slip.vx = v[0]; d.slip.vy = v[1]; d.slip.yawRate = v[2]; d.slip.steer = v[3];
        d.gear = gear;
        d.extra = ( flags[i] & EXTRA ) != 0;
        d.throttle = v[4]; d.brake = v[5]; d.lat = v[6]; d.lon = v[7];
        if( flags[i] & DELTA )
            d.delta = v[8];
        if( hasPath )
            d.heading = way[0];
        lap.trace.setBin( i, d );
    }
    out = std::move( lap );
    return true;
}

// Our file names are ASCII, the folder's may not be
static const wchar_t* fileName( const std::wstring& path )
{
    return path.c_str() + path.find_last_of( L'\\' ) + 1;  // npos + 1 is 0
}

bool lapRead( const std::wstring& path, Lap& lap )
{
    FILE* f = _wfopen( path.c_str(), L"rb" );
    if( !f )
    {
        if( errno != ENOENT )
            printf( "laps: could not open %ls\n", fileName( path ) );
        return false;
    }
    std::string file( MAX_FILE + 1, '\0' );  // one extra byte, so a longer file is seen as such
    file.resize( fread( &file[0], 1, file.size(), f ) );
    fclose( f );
    if( parseLap( file, lap ) )
        return true;
    printf( "laps: %ls is damaged or from another version, ignored\n", fileName( path ) );
    return false;
}

std::string lapFileStem( const std::string& track, const std::string& car )
{
    std::string stem = track + "__" + car;
    for( char& c : stem )
        if( !( ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '.' || c == '_' || c == '-' ) )
            c = '_';
    return stem;
}

// ---------------------------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------------------------

// In the order of PRESETS
static const char* const    NAMES[PRESET_COUNT] = { "My best lap", "Saved lap", "Session best lap", "Session optimum", "All-time optimum",
                                                      "Team best lap", "Team session optimum", "Teammate's optimum" };
static const wchar_t* const EXTENSIONS[PRESET_COUNT] = { L".best.lap", L".saved.lap", L".session-best.lap", L".session-optimum.lap", L".optimum.lap" };  // the team's have no file

static bool ofSession( int preset ) { return preset == PRESET_SESSION_BEST || preset == PRESET_SESSION_OPTIMUM; }
static bool isOptimum( int preset ) { return preset == PRESET_SESSION_OPTIMUM || preset == PRESET_OPTIMUM; }

static int presetIndex( const std::string& id )
{
    for( int i = 0; i < PRESET_COUNT; ++i )
        if( id == PRESETS[i] )
            return i;
    return -1;
}

bool validPreset( const std::string& id )
{
    return presetIndex( id ) >= 0;
}

std::string presetName( const std::string& id )
{
    const int i = presetIndex( id );
    return i < 0 ? "" : NAMES[i];
}

static std::string mateOptimumName( const std::string& name )
{
    return name + "'s optimum";
}

static std::wstring lapPath( const std::wstring& folder, const std::string& track, const std::string& car, const wchar_t* extension )
{
    const std::string stem = lapFileStem( track, car );
    return folder + L"\\" + std::wstring( stem.begin(), stem.end() ) + extension;
}

bool lapSaveTo( const std::wstring& folder, const Lap& lap )
{
    if( folder.empty() || lap.track.empty() || lap.car.empty() )
        return false;
    SHCreateDirectoryExW( NULL, folder.c_str(), NULL );
    return lapWrite( lapPath( folder, lap.track, lap.car, EXTENSIONS[PRESET_SAVED] ), lap );
}

void LapStore::write( int preset ) const
{
    if( !EXTENSIONS[preset] || ( ofSession( preset ) && !m_session ) )
        return;
    if( !m_folder.empty() )
        SHCreateDirectoryExW( NULL, m_folder.c_str(), NULL );
    const std::wstring path = lapPath( m_folder, m_track, m_car, EXTENSIONS[preset] );
    if( m_folder.empty() || !lapWrite( path, m_laps[preset] ) )
        printf( "laps: could not write %ls; the lap is kept until the track or car changes\n", fileName( path ) );
}

void LapStore::read( int preset )
{
    if( !EXTENSIONS[preset] || m_folder.empty() || m_track.empty() || m_car.empty() || ( ofSession( preset ) && !m_session ) )
        return;
    Lap lap;
    if( !lapRead( lapPath( m_folder, m_track, m_car, EXTENSIONS[preset] ), lap ) )
        return;
    // Different names can become the same file name, and the session's files can be from an earlier one
    if( lap.track != m_track || lap.car != m_car || ( ofSession( preset ) && lap.session != m_session ) || ( isOptimum( preset ) && lap.sources.empty() ) )
        return;
    if( isOptimum( preset ) && lap.path.empty() )
    {
        printf( "laps: the %s starts again, because it has no path\n", presetName( PRESETS[preset] ).c_str() );
        return;
    }
    put( preset, std::move( lap ) );
}

void LapStore::put( int preset, Lap lap )
{
    m_laps[preset] = std::move( lap );
    m_changes[preset] = ++m_change;
}

void LapStore::empty( int preset )
{
    put( preset, Lap() );
}

void LapStore::load( const std::wstring& folder, const std::string& track, const std::string& car, int session )
{
    m_folder = folder;
    m_track = track;
    m_car = car;
    m_session = session;
    m_lastTime = 0;
    m_borders.clear();
    for( int i = 0; i < PRESET_COUNT; ++i )
    {
        empty( i );
        read( i );
    }
    restartTeam();
    updateVersion();
}

void LapStore::restartTeam()
{
    put( PRESET_TEAM_BEST, m_laps[PRESET_SESSION_BEST] );
    put( PRESET_TEAM_OPTIMUM, m_laps[PRESET_SESSION_OPTIMUM] );
    m_mates.clear();
}

void LapStore::setSession( int session )
{
    if( session == m_session )
        return;
    m_session = session;
    m_lastTime = 0;
    for( const int i : { PRESET_SESSION_BEST, PRESET_SESSION_OPTIMUM } )
    {
        empty( i );
        read( i );
    }
    restartTeam();
    updateVersion();
}

void LapStore::endSession()
{
    if( m_session )
        return;     // it goes on if iRacing comes back with the same number
    m_lastTime = 0;
    empty( PRESET_SESSION_BEST );
    empty( PRESET_SESSION_OPTIMUM );
    restartTeam();
    updateVersion();
}

void LapStore::improve( int preset, const Lap& lap, const std::vector<int>& borders )
{
    const bool first = m_laps[preset].time <= 0;
    if( !improveOptimum( m_laps[preset], lap, borders ) )
        return;
    if( first )
        m_changes[preset] = ++m_change;
    write( preset );
}

bool LapStore::offer( Lap lap )
{
    if( lap.time <= 0 || lap.track != m_track || m_car.empty() )
        return false;
    m_lastTime = lap.time;
    if( lap.mark != LapMark::Clean )
        return false;
    lap.car = m_car;
    lap.session = m_session;
    const auto faster = [&]( int preset ) { return m_laps[preset].time <= 0 || lap.time < m_laps[preset].time; };
    if( faster( PRESET_BEST ) )
    {
        put( PRESET_BEST, lap );
        write( PRESET_BEST );
    }

    const std::vector<int> borders = cornerBorders( m_laps[PRESET_BEST] );
    if( borders != m_borders )
    {
        printf( "laps: corners start at" );
        for( const int b : borders )
            printf( " %.1f%%", 100.0 * b / LAP_BINS );
        printf( " of the lap\n" );
        m_borders = borders;
    }
    improve( PRESET_SESSION_OPTIMUM, lap, borders );
    improve( PRESET_OPTIMUM, lap, borders );
    improve( PRESET_TEAM_OPTIMUM, lap, borders );
    if( faster( PRESET_TEAM_BEST ) )
        put( PRESET_TEAM_BEST, lap );
    if( faster( PRESET_SESSION_BEST ) )
    {
        put( PRESET_SESSION_BEST, std::move( lap ) );
        write( PRESET_SESSION_BEST );
    }
    updateVersion();
    return true;
}

bool LapStore::offerTeam( const std::string& name, const Lap& theirs )
{
    if( theirs.mark != LapMark::Clean || theirs.time <= 0 || theirs.track != m_track || m_car.empty() || theirs.drivenCar.empty() || !validDriverName( name ) )
        return false;
    Lap lap = theirs;
    lap.driver = name;
    lap.car = m_car;
    lap.session = m_session;
    const std::vector<int> borders = cornerBorders( m_laps[PRESET_BEST] );
    if( lap.drivenCar == m_car )
        improve( PRESET_TEAM_OPTIMUM, lap, borders );

    Mate& mate = m_mates[name];
    if( mate.car != lap.drivenCar )
    {
        mate.car = lap.drivenCar;
        mate.lap = Lap();
        mate.change = ++m_change;
    }
    improveOptimum( mate.lap, lap, borders );

    if( m_laps[PRESET_TEAM_BEST].time <= 0 || lap.time < m_laps[PRESET_TEAM_BEST].time )
        put( PRESET_TEAM_BEST, std::move( lap ) );
    updateVersion();
    return true;
}

bool LapStore::save( Lap lap )
{
    if( lap.track != m_track || m_car.empty() )
        return false;
    lap.car = m_car;
    put( PRESET_SAVED, std::move( lap ) );
    write( PRESET_SAVED );
    updateVersion();
    return true;
}

void LapStore::choose( const std::string& preset, const std::string& name )
{
    m_chosen = presetIndex( preset );
    m_chosenMate.clear();
    if( m_chosen == PRESET_MATE_OPTIMUM )
    {
        if( validDriverName( name ) )
            m_chosenMate = name;
        else
            m_chosen = -1;
    }
    updateVersion();
}

std::string LapStore::chosen() const
{
    return PRESETS[m_chosen >= 0 ? m_chosen : m_laps[PRESET_SAVED].time > 0 ? PRESET_SAVED : PRESET_BEST];
}

std::string LapStore::chosenMate() const
{
    return m_chosenMate;
}

const Lap& LapStore::lapOf( int preset, const std::string& name ) const
{
    if( preset != PRESET_MATE_OPTIMUM )
        return m_laps[preset];
    static const Lap none;
    const auto mate = m_mates.find( name );
    return mate == m_mates.end() ? none : mate->second.lap;
}

const Lap* LapStore::preset( const std::string& id, const std::string& name ) const
{
    const int i = presetIndex( id );
    return i >= 0 && lapOf( i, name ).time > 0 ? &lapOf( i, name ) : NULL;
}

int LapStore::shownIndex() const
{
    for( const int i : { presetIndex( chosen() ), (int)PRESET_SESSION_OPTIMUM, (int)PRESET_BEST } )
        if( lapOf( i, m_chosenMate ).time > 0 )
            return i;
    return -1;
}

const Lap* LapStore::reference() const
{
    const int i = shownIndex();
    return i < 0 ? NULL : &lapOf( i, m_chosenMate );
}

std::string LapStore::shown() const
{
    const int i = shownIndex();
    return i < 0 ? "" : PRESETS[i];
}

void LapStore::updateVersion()
{
    const int i = shownIndex();
    const unsigned shown = i < 0 ? 0 : i == PRESET_MATE_OPTIMUM ? m_mates.at( m_chosenMate ).change : m_changes[i];
    if( shown == m_lastShown )
        return;
    m_lastShown = shown;
    m_version++;
}

std::vector<PresetEntry> LapStore::entries( const std::vector<std::string>& names ) const
{
    std::vector<PresetEntry> all;
    for( int i = 0; i < PRESET_MATE_OPTIMUM; ++i )
    {
        PresetEntry e;
        e.id = PRESETS[i];
        e.label = NAMES[i];
        const Lap& lap = m_laps[i];
        if( lap.time > 0 )
        {
            e.time = lapTimeText( lap.time );
            if( i == PRESET_SAVED || i == PRESET_TEAM_BEST )
                e.label += ": " + ( lap.driver.empty() ? "mine" : lap.driver );
        }
        all.push_back( e );
    }

    std::set<std::string> mates( names.begin(), names.end() );
    if( !m_chosenMate.empty() )
        mates.insert( m_chosenMate );
    for( const std::string& name : mates )
    {
        const Lap& lap = lapOf( PRESET_MATE_OPTIMUM, name );
        all.push_back( { PRESETS[PRESET_MATE_OPTIMUM], mateOptimumName( name ), lap.time > 0 ? lapTimeText( lap.time ) : "", name } );
    }
    return all;
}

std::string lapTimeText( float seconds, int decimals )
{
    const long scale = lround( pow( 10, decimals ) );
    const long n = lround( (double)seconds * scale );  // before splitting, or 119.96 becomes 1:60.0
    char s[48];
    if( n < 60 * scale )
        sprintf( s, "%ld.%0*ld", n / scale, decimals, n % scale );
    else
        sprintf( s, "%ld:%02ld.%0*ld", n / ( 60 * scale ), n / scale % 60, decimals, n % scale );
    return s;
}

std::string lapLabel( const Lap& lap, const std::string& preset )
{
    std::string name = presetName( preset );
    if( preset == PRESETS[PRESET_SAVED] )
        name = lap.driver.empty() ? "My lap" : lap.driver;
    else if( preset == PRESETS[PRESET_TEAM_BEST] )
        name += " (" + ( lap.driver.empty() ? "mine" : lap.driver ) + ")";
    else if( preset == PRESETS[PRESET_MATE_OPTIMUM] )
        name = mateOptimumName( lap.driver );
    return name + " " + lapTimeText( lap.time );
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

static LapRecorder g_recorder;  // the user's
static LapStore    g_store;
static bool        g_noIncidentsLogged = false;

static std::wstring lapsFolder()
{
    const std::string custom = g_cfg.getString( "General", "laps_folder", "" );
    if( !custom.empty() )
    {
        std::wstring dir( MultiByteToWideChar( CP_UTF8, 0, custom.data(), (int)custom.size(), NULL, 0 ), L'\0' );
        MultiByteToWideChar( CP_UTF8, 0, custom.data(), (int)custom.size(), &dir[0], (int)dir.size() );
        return dir;
    }
    std::wstring dir;
    PWSTR local = NULL;
    if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_LocalAppData, 0, NULL, &local ) ) )
        dir = std::wstring( local ) + L"\\SlideGuideOverlays\\laps";
    CoTaskMemFree( local );
    return dir;
}

void laps_tick( ConnectionStatus status )
{
    // A name that doesn't fit in a file counts as unknown
    const std::string car = ir_session.carPath.size() <= MAX_TEXT ? ir_session.carPath : std::string();
    if( ir_session.trackName != g_store.track() || car != g_store.car() )
    {
        g_recorder.clear();
        g_store.load( lapsFolder(), ir_session.trackName, car, ir_session.subsessionId );
    }
    // After iRacing closed, ir_session still has the last session
    static ConnectionStatus last = ConnectionStatus::UNKNOWN;
    if( status == ConnectionStatus::DISCONNECTED && status != last )
    {
        if( g_recorder.interrupt() )
            g_store.offer( *g_recorder.last() );
        g_store.endSession();
    }
    else if( status != ConnectionStatus::DISCONNECTED && ir_session.subsessionId != g_store.session() )
    {
        g_recorder.interrupt();     // a lap that still waits is from the session before
        g_store.setSession( ir_session.subsessionId );
    }
    last = status;

    // Also those that don't count now, so that they aren't taken for new ones later. What teammates drive after iRacing
    // closed isn't in the user's session any more.
    for( const auto& kv : team_newLaps() )
        if( status != ConnectionStatus::DISCONNECTED )
            g_store.offerTeam( kv.first, *kv.second );

    RowData d;
    if( status != ConnectionStatus::DRIVING || car.empty() || !localRowData( d ) )
    {
        if( g_recorder.interrupt() )
            g_store.offer( *g_recorder.last() );    // not clean, so it is only the last lap
        return;
    }
    const LapPos pos = team_myLapPos();
    if( pos.valid && pos.incidents < 0 && !g_noIncidentsLogged )
    {
        printf( "laps: no incident count, so no lap can become the best one\n" );
        g_noIncidentsLogged = true;
    }
    if( g_recorder.add( pos, d, readSlipGeom( "OverlaySlipAngleFrontRear" ), ir_SessionTime.getDouble() ) )
        g_store.offer( *g_recorder.last() );
    if( !g_recorder.dropped().empty() )
        printf( "laps: a lap doesn't count: %s\n", g_recorder.dropped().c_str() );
}

const Lap* laps_reference()
{
    return g_store.reference();
}

const Lap* laps_last()
{
    return g_recorder.last();
}

const Lap* laps_sessionBest()
{
    return g_store.preset( PRESETS[PRESET_SESSION_BEST] );
}

float laps_lastTime()
{
    return g_store.lastTime();
}

void laps_handleConfigChange()
{
    const auto text = []( const char* key )
    {
        const picojson::value v = g_cfg.getValue( "General", key );  // can be anything
        return v.is<std::string>() ? v.get<std::string>() : std::string();
    };
    g_store.choose( text( "reference" ), text( "reference_mate" ) );
}

std::string laps_chosen()
{
    return g_store.chosen();
}

std::string laps_chosenMate()
{
    return g_store.chosenMate();
}

std::string laps_shown()
{
    return g_store.shown();
}

std::vector<PresetEntry> laps_presets()
{
    std::vector<std::string> names = team_names();
    names.erase( std::remove( names.begin(), names.end(), team_myName() ), names.end() );
    return g_store.entries( names );
}

unsigned laps_version()
{
    return g_store.version();
}

std::string laps_referenceLabel()
{
    const Lap* lap = g_store.reference();
    return lap ? lapLabel( *lap, g_store.shown() ) : std::string();
}

bool laps_useLast( const std::string& teammate )
{
    const Lap* lap = teammate.empty() ? g_recorder.last() : NULL;
    if( !teammate.empty() )
        for( const auto& kv : team_lastLaps( g_store.track() ) )
            if( kv.first == teammate )
                lap = kv.second;
    if( lap )
    {
        Lap copy = *lap;
        copy.driver = teammate;
        if( g_store.save( std::move( copy ) ) )
            return true;
    }
    printf( "laps: %s has no complete lap on this track\n", teammate.empty() ? "the user" : teammate.c_str() );
    return false;
}

bool laps_saveImported( const Lap& lap )
{
    // The store keeps a lap that can't be written, but only for the current track and car
    return lap.track == g_store.track() && lap.car == g_store.car() ? g_store.save( lap ) : lapSaveTo( lapsFolder(), lap );
}
