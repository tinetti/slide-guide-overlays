#include <windows.h>
#include <shlobj.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <utility>
#include "ReferenceLap.h"
#include "Config.h"
#include "TeamTelemetry.h"
#include "iracing.h"

// ---------------------------------------------------------------------------------------------
// Recorder
// ---------------------------------------------------------------------------------------------

bool lapComplete( const LapTrace& trace )
{
    return trace.filled() >= LAP_BINS * 95 / 100;
}

bool LapRecorder::add( const LapPos& pos, const RowData& d, const SlipGeom& geom, double t )
{
    if( !pos.valid )
    {
        interrupt();
        return false;
    }
    if( pos.track != m_track )
    {
        clear();
        m_track = pos.track;
    }
    else if( t == m_prevTime )
        return false;  // iRacing's data hasn't been updated yet

    const bool continues = m_trace.add( pos.pct, d, t );
    if( !continues || pos.onPit )
        m_started = false;
    else if( pos.pct < m_prevPct )  // over the line
    {
        if( m_started && lapComplete( m_trace ) )
        {
            m_finished = Lap();
            m_finished.track = m_track;
            m_finished.geom = geom;
            m_finished.trace = std::move( m_trace );
            m_waiting = true;
            m_finishedAt = t;
            m_measured = (float)( t - m_startedAt );
            m_timeBefore = m_prevLastLap;  // not this sample's, which can already have the new time
        }
        m_trace = LapTrace();
        m_trace.add( pos.pct, d, t );
        m_started = true;
        m_startedAt = t;
    }
    m_prevPct = pos.pct;
    m_prevTime = t;
    m_prevLastLap = pos.lastLap;

    // iRacing publishes the time 0.2 to 0.33 s after the line. Until then it is an older lap's, which can be close
    // to this one's, so an unchanged time counts only after 1.5 s: two equal laps.
    if( !m_waiting )
        return false;
    const double waited = t - m_finishedAt;
    if( waited < 0 || waited > 3 )
    {
        m_waiting = false;
        return false;
    }
    if( pos.lastLap == m_timeBefore && waited < 1.5 )
        return false;
    if( pos.lastLap <= 0 || fabsf( pos.lastLap - m_measured ) > 0.5f )
        return false;
    m_waiting = false;
    m_last = std::move( m_finished );
    m_last.time = pos.lastLap;
    return true;
}

void LapRecorder::interrupt()
{
    m_started = false;
    m_trace.clear();  // so the next sample doesn't continue the one before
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
// Files: "SGL2", LAP_BINS, time, geometry, driver, track and car (a length byte, then the text), one byte of
// flags per bin, then nine floats per bin, then the gear as one signed byte per bin. "SGL1" is the same without gears.
// ---------------------------------------------------------------------------------------------

static const char   MAGIC[4] = { 'S', 'G', 'L', '2' };
static const char   MAGIC_NO_GEAR[4] = { 'S', 'G', 'L', '1' };
static const size_t MAX_TEXT = 128;
static const int    VALUES = 9;
static const size_t MAX_FILE = 4 + 4 + 4 * 4 + 3 * ( 1 + MAX_TEXT ) + LAP_BINS * ( 1 + VALUES * 4 + 1 );
enum { FILLED = 1, EXTRA = 2, DELTA = 4 };

static void put( std::string& out, const void* data, size_t len )
{
    out.append( (const char*)data, len );
}

bool lapWrite( const std::wstring& path, const Lap& lap )
{
    std::string out;
    out.reserve( MAX_FILE );
    put( out, MAGIC, 4 );
    const int bins = LAP_BINS;
    put( out, &bins, 4 );
    const float head[4] = { lap.time, lap.geom.cgToFront, lap.geom.cgToRear, lap.geom.steeringRatio };
    put( out, head, sizeof(head) );
    for( const std::string* text : { &lap.driver, &lap.track, &lap.car } )
    {
        if( text->size() > MAX_TEXT )
            return false;
        out += (char)text->size();
        out += *text;
    }

    std::string values, gears;
    values.reserve( LAP_BINS * VALUES * 4 );
    gears.reserve( LAP_BINS );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        const bool filled = lap.trace.getBin( i, d );
        const bool delta = !isnan( d.delta );
        out += (char)( ( filled ? FILLED : 0 ) | ( d.extra ? EXTRA : 0 ) | ( delta ? DELTA : 0 ) );
        const float v[VALUES] = { d.slip.vx, d.slip.vy, d.slip.yawRate, d.slip.steer, d.throttle, d.brake, d.lat, d.lon, delta ? d.delta : 0.0f };
        put( values, v, sizeof(v) );
        gears += (char)d.gear;
    }
    out += values;
    out += gears;

    const std::wstring temp = path + L".tmp";
    FILE* f = _wfopen( temp.c_str(), L"wb" );
    if( !f )
        return false;
    const bool written = fwrite( out.data(), 1, out.size(), f ) == out.size();
    const bool closed = fclose( f ) == 0;
    if( written && closed && MoveFileExW( temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING ) )
        return true;
    DeleteFileW( temp.c_str() );
    return false;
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

    Lap lap;
    char magic[4];
    int bins = 0;
    float head[4];
    if( !get( magic, 4 ) )
        return false;
    const bool hasGear = memcmp( magic, MAGIC, 4 ) == 0;
    if( !hasGear && memcmp( magic, MAGIC_NO_GEAR, 4 ) != 0 || !get( &bins, 4 ) || bins != LAP_BINS )
        return false;
    if( !get( head, sizeof(head) ) || !finite( head, 4 ) || head[0] <= 0 )
        return false;
    lap.time = head[0];
    lap.geom.cgToFront = head[1];
    lap.geom.cgToRear = head[2];
    lap.geom.steeringRatio = head[3];
    for( std::string* text : { &lap.driver, &lap.track, &lap.car } )
    {
        unsigned char len = 0;
        if( !get( &len, 1 ) || len > MAX_TEXT || file.size() - at < len )
            return false;
        text->assign( file, at, len );
        at += len;
    }

    if( file.size() - at != (size_t)LAP_BINS * ( 1 + VALUES * 4 + ( hasGear ? 1 : 0 ) ) )
        return false;
    std::string flags( LAP_BINS, '\0' );
    get( &flags[0], flags.size() );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        float v[VALUES];
        get( v, sizeof(v) );
        const int gear = hasGear ? (signed char)file[file.size() - LAP_BINS + i] : GEAR_UNKNOWN;
        if( !finite( v, VALUES ) || gear != GEAR_UNKNOWN && !validGear( gear ) )
            return false;
        if( !( flags[i] & FILLED ) )
            continue;
        RowData d;
        d.slip.vx = v[0]; d.slip.vy = v[1]; d.slip.yawRate = v[2]; d.slip.steer = v[3];
        d.gear = gear;
        d.extra = ( flags[i] & EXTRA ) != 0;
        d.throttle = v[4]; d.brake = v[5]; d.lat = v[6]; d.lon = v[7];
        if( flags[i] & DELTA )
            d.delta = v[8];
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
// Best and saved lap
// ---------------------------------------------------------------------------------------------

static const wchar_t* const BEST = L".best.lap";
static const wchar_t* const SAVED = L".saved.lap";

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
    return lapWrite( lapPath( folder, lap.track, lap.car, SAVED ), lap );
}

std::wstring LapStore::path( const wchar_t* extension ) const
{
    return lapPath( m_folder, m_track, m_car, extension );
}

void LapStore::write( const Lap& lap, const wchar_t* extension ) const
{
    if( !m_folder.empty() )
        SHCreateDirectoryExW( NULL, m_folder.c_str(), NULL );
    if( m_folder.empty() || !lapWrite( path( extension ), lap ) )
        printf( "laps: could not write %ls; the lap is kept until the track or car changes\n", fileName( path( extension ) ) );
}

void LapStore::load( const std::wstring& folder, const std::string& track, const std::string& car )
{
    m_folder = folder;
    m_track = track;
    m_car = car;
    m_version++;
    m_best = m_saved = Lap();
    if( folder.empty() || track.empty() || car.empty() )
        return;
    const auto read = [&]( Lap& to, const wchar_t* extension )
    {
        Lap lap;
        if( lapRead( path( extension ), lap ) && lap.track == track && lap.car == car )  // different names can become the same file name
            to = std::move( lap );
    };
    read( m_best, BEST );
    read( m_saved, SAVED );
}

const Lap* LapStore::best() const
{
    return m_best.time > 0 ? &m_best : NULL;
}

const Lap* LapStore::saved() const
{
    return m_saved.time > 0 ? &m_saved : NULL;
}

bool LapStore::offerBest( Lap lap )
{
    if( lap.track != m_track || m_car.empty() || ( best() && lap.time >= m_best.time ) )
        return false;
    lap.car = m_car;
    m_best = std::move( lap );
    if( !saved() )
        m_version++;
    write( m_best, BEST );
    return true;
}

bool LapStore::save( Lap lap )
{
    if( lap.track != m_track || m_car.empty() )
        return false;
    lap.car = m_car;
    m_saved = std::move( lap );
    m_version++;
    write( m_saved, SAVED );
    return true;
}

void LapStore::dropSaved()
{
    if( !saved() )
        return;
    m_saved = Lap();
    m_version++;
    if( !m_folder.empty() && !DeleteFileW( path( SAVED ).c_str() ) && GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND )
        printf( "laps: could not delete %ls (error %u)\n", fileName( path( SAVED ) ), (unsigned)GetLastError() );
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

std::string lapLabel( const Lap& lap, bool saved )
{
    return ( !lap.driver.empty() ? lap.driver : saved ? "My lap" : "My best lap" ) + " " + lapTimeText( lap.time );
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

static LapRecorder g_recorder;  // the user's
static LapStore    g_store;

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
        g_store.load( lapsFolder(), ir_session.trackName, car );
    }

    RowData d;
    if( status != ConnectionStatus::DRIVING || car.empty() || !localRowData( d ) )
    {
        g_recorder.interrupt();
        return;
    }
    if( g_recorder.add( team_myLapPos(), d, readSlipGeom( "OverlaySlipAngleFrontRear" ), ir_SessionTime.getDouble() ) )
        g_store.offerBest( *g_recorder.last() );
}

const Lap* laps_reference()
{
    return g_store.reference();
}

const Lap* laps_best()
{
    return g_store.best();
}

const Lap* laps_last()
{
    return g_recorder.last();
}

bool laps_isSaved()
{
    return g_store.saved() != NULL;
}

unsigned laps_version()
{
    return g_store.version();
}

std::string laps_referenceLabel()
{
    const Lap* lap = g_store.reference();
    return lap ? lapLabel( *lap, laps_isSaved() ) : std::string();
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

void laps_useBest()
{
    g_store.dropSaved();
}
