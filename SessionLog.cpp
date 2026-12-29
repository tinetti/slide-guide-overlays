#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include "SessionLog.h"
#include "Config.h"
#include "ReferenceLap.h"
#include "TeamTelemetry.h"
#include "iracing.h"

#pragma comment(lib,"shlwapi.lib")

// ---------------------------------------------------------------------------------------------
// Format: "SGS1", session (int), started (int64), three floats of the geometry, then track, car and their display names with
// one byte for the length each. Then the samples: time in ms (4), position (float), incidents (2, -1 = not known), the
// eight values as 16-bit numbers in steps of 1 / SCALES, gear (1), and one byte: on pit road, `extra`, session number * 4.
// Change the magic when any of it changes.
// ---------------------------------------------------------------------------------------------

static const char    MAGIC[4] = { 'S', 'G', 'S', '1' };
static const size_t  MAX_TEXT = 128;
static const size_t  MAX_HEAD = 4 + 4 + 8 + 3 * 4 + 4 * ( 1 + MAX_TEXT );
static const wchar_t EXTENSION[] = L".sgsession";
static const int     VALUES = 8;
// vx, vy, yaw rate, steering, throttle, brake, lat, lon: up to 131 m/s, 16 rad/s, 16 rad, 109% and 13 g
static const float   SCALES[VALUES] = { 250, 250, 2000, 2000, 30000, 30000, 250, 250 };
enum { ON_PIT = 1, EXTRA = 2, SESSION_NUM = 4 };
static const int     MAX_SESSION_NUM = 63;
static const double  PART_GAP = 10;                     // seconds between two parts of a session, for the reader

template<typename T> static void put( std::string& out, const T& value )
{
    out.append( (const char*)&value, sizeof(T) );
}

static bool sameSession( const SessionInfo& a, const SessionInfo& b )
{
    return a.session == b.session && a.track == b.track && a.car == b.car;
}

static bool sameFile( const SessionBatch& a, const SessionBatch& b )
{
    return a.folder == b.folder && a.part == b.part && sameSession( a.info, b.info );
}

// At most MAX_TEXT bytes, without half a character at the end
static std::string cutText( const std::string& text )
{
    size_t n = std::min( text.size(), MAX_TEXT );
    while( n > 0 && n < text.size() && ( text[n] & 0xC0 ) == 0x80 )
        --n;
    return text.substr( 0, n );
}

static std::string headOf( const SessionInfo& info )
{
    std::string out( MAGIC, sizeof(MAGIC) );
    put( out, (int32_t)info.session );
    put( out, info.started );
    for( const float v : { info.geom.cgToFront, info.geom.cgToRear, info.geom.steeringRatio } )
        put( out, v );
    for( const std::string* text : { &info.track, &info.car, &info.trackName, &info.carName } )
    {
        const std::string s = cutText( *text );
        out += (char)s.size();
        out += s;
    }
    return out;
}

// `file`: at least its first MAX_HEAD bytes, or all of it. size: how much of that is the head.
static bool parseHead( const std::string& file, SessionInfo& out, size_t& size )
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

    SessionInfo info;
    char magic[4];
    int32_t session = 0;
    float geom[3];
    if( !get( magic, 4 ) || memcmp( magic, MAGIC, 4 ) != 0 || !get( &session, 4 ) || !get( &info.started, 8 ) || !get( geom, sizeof(geom) ) )
        return false;
    if( session < 0 || !isfinite( geom[0] ) || !isfinite( geom[1] ) || !isfinite( geom[2] ) )
        return false;
    info.session = session;
    info.geom.cgToFront = geom[0];
    info.geom.cgToRear = geom[1];
    info.geom.steeringRatio = geom[2];
    for( std::string* text : { &info.track, &info.car, &info.trackName, &info.carName } )
    {
        unsigned char len = 0;
        if( !get( &len, 1 ) || len > MAX_TEXT || file.size() - at < len )
            return false;
        text->assign( file, at, len );
        at += len;
    }
    if( info.track.empty() || info.car.empty() )
        return false;
    out = std::move( info );
    size = at;
    return true;
}

bool sessionRecord( const SessionSample& s, std::string& out )
{
    const float v[VALUES] = { s.row.slip.vx, s.row.slip.vy, s.row.slip.yawRate, s.row.slip.steer, s.row.throttle, s.row.brake, s.row.lat, s.row.lon };
    if( !s.pos.valid || !( s.pos.pct >= 0 && s.pos.pct < 1 ) || !( s.t >= 0 && s.t < 4e6 ) )    // ms in 32 bits: 49 days
        return false;
    for( const float value : v )
        if( !isfinite( value ) )
            return false;

    put( out, (uint32_t)llround( s.t * 1000 ) );
    put( out, s.pos.pct );
    put( out, (int16_t)std::max( -1, std::min( s.pos.incidents, 32767 ) ) );
    for( int i = 0; i < VALUES; ++i )
        put( out, (int16_t)lround( std::max( -32767.0f, std::min( v[i] * SCALES[i], 32767.0f ) ) ) );
    out += (char)( validGear( s.row.gear ) ? s.row.gear : GEAR_UNKNOWN );
    const int num = std::max( 0, std::min( s.sessionNum, MAX_SESSION_NUM ) );
    out += (char)( ( s.pos.onPit ? ON_PIT : 0 ) | ( s.row.extra ? EXTRA : 0 ) | num * SESSION_NUM );
    return true;
}

// False if it can't be one
static bool parseRecord( const char* data, SessionSample& s )
{
    // A power loss can leave zeros at the end of a file. All of them would be a valid sample.
    if( std::all_of( data, data + SESSION_RECORD, []( char c ) { return c == 0; } ) )
        return false;
    uint32_t ms;
    int16_t incidents, v[VALUES];
    memcpy( &ms, data, 4 );
    memcpy( &s.pos.pct, data + 4, 4 );
    memcpy( &incidents, data + 8, 2 );
    memcpy( v, data + 10, sizeof(v) );
    const int gear = (signed char)data[26];
    const int flags = (unsigned char)data[27];
    if( !( s.pos.pct >= 0 && s.pos.pct < 1 ) || incidents < -1 || gear != GEAR_UNKNOWN && !validGear( gear ) )
        return false;
    s.t = ms / 1000.0;
    s.pos.valid = true;
    s.pos.incidents = incidents;
    s.pos.onPit = ( flags & ON_PIT ) != 0;
    float* const to[VALUES] = { &s.row.slip.vx, &s.row.slip.vy, &s.row.slip.yawRate, &s.row.slip.steer, &s.row.throttle, &s.row.brake, &s.row.lat, &s.row.lon };
    for( int i = 0; i < VALUES; ++i )
        *to[i] = v[i] / SCALES[i];
    s.row.gear = gear;
    s.row.extra = ( flags & EXTRA ) != 0;
    s.sessionNum = flags / SESSION_NUM;
    return true;
}

bool sessionRead( const std::wstring& path, SessionInfo& info, std::vector<SessionSample>& samples )
{
    FILE* f = _wfopen( path.c_str(), L"rb" );   // also while it is being written
    if( !f )
        return false;
    std::string bytes( MAX_HEAD, '\0' );
    bytes.resize( fread( &bytes[0], 1, bytes.size(), f ) );
    SessionInfo head;
    size_t size = 0;
    if( !parseHead( bytes, head, size ) )
    {
        fclose( f );
        return false;
    }
    bytes.erase( 0, size );

    std::vector<SessionSample> all;
    double offset = 0, before = 0;  // before: the time in the file of the sample before
    std::string more( 64 * 1024, '\0' );
    for( ;; )
    {
        size_t at = 0;
        for( ; bytes.size() - at >= SESSION_RECORD; at += SESSION_RECORD )
        {
            SessionSample s;
            if( !parseRecord( bytes.data() + at, s ) )
                continue;
            s.pos.track = head.track;
            s.pos.car = validCar( head.car ) ? head.car : std::string();
            const double t = s.t;
            if( !all.empty() && ( t <= before || s.sessionNum != all.back().sessionNum ) )
                offset = all.back().t + PART_GAP - t;
            before = t;
            s.t = t + offset;
            all.push_back( std::move( s ) );
        }
        bytes.erase( 0, at );
        const size_t n = fread( &more[0], 1, more.size(), f );
        if( n == 0 )
            break;
        bytes.append( more, 0, n );
    }
    const bool ok = !ferror( f );
    fclose( f );
    if( !ok )
        return false;
    info = std::move( head );
    samples = std::move( all );
    return true;
}

// ---------------------------------------------------------------------------------------------
// Which file, and the limit
// ---------------------------------------------------------------------------------------------

namespace
{
    struct Found
    {
        std::wstring path;
        SessionInfo  info;
        size_t       head;      // bytes
        int64_t      size;
        uint64_t     written;   // when it was last written to
    };
}

// False if it isn't a session. Size and time come from the file itself: the folder can be behind while it is being written.
static bool inspect( const std::wstring& path, Found& out )
{
    const HANDLE f = CreateFileW( path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL );
    if( f == INVALID_HANDLE_VALUE )
        return false;
    std::string bytes( MAX_HEAD, '\0' );
    DWORD n = 0;
    LARGE_INTEGER size;
    FILETIME written;
    const bool ok = ReadFile( f, &bytes[0], (DWORD)bytes.size(), &n, NULL ) && GetFileSizeEx( f, &size ) && GetFileTime( f, NULL, NULL, &written );
    CloseHandle( f );
    bytes.resize( n );
    if( !ok || !parseHead( bytes, out.info, out.head ) )
        return false;
    out.path = path;
    out.size = size.QuadPart;
    out.written = (uint64_t)written.dwHighDateTime << 32 | written.dwLowDateTime;
    return true;
}

// The newest first
static std::vector<Found> findSessions( const std::wstring& folder )
{
    std::vector<Found> all;
    WIN32_FIND_DATAW d;
    const HANDLE h = FindFirstFileW( ( folder + L"\\*" + EXTENSION ).c_str(), &d );
    if( h == INVALID_HANDLE_VALUE )
        return all;
    do
    {
        // The pattern also finds longer extensions, through their short names
        const std::wstring name = d.cFileName;
        const size_t len = wcslen( EXTENSION );
        Found f;
        if( !( d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) && name.size() > len && _wcsicmp( name.c_str() + name.size() - len, EXTENSION ) == 0 &&
            inspect( folder + L"\\" + name, f ) )
            all.push_back( std::move( f ) );
    }
    while( FindNextFileW( h, &d ) );
    FindClose( h );
    std::sort( all.begin(), all.end(), []( const Found& a, const Found& b ) { return a.written != b.written ? a.written > b.written : a.path > b.path; } );
    return all;
}

static bool findToContinue( const std::wstring& folder, const SessionInfo& info, Found& out )
{
    if( info.session == 0 )
        return false;
    for( Found& f : findSessions( folder ) )
        if( sameSession( f.info, info ) )
        {
            out = std::move( f );
            return true;
        }
    return false;
}

std::wstring sessionToContinue( const std::wstring& folder, const SessionInfo& info )
{
    Found f;
    return findToContinue( folder, info, f ) ? f.path : std::wstring();
}

std::wstring sessionsLatest( const std::wstring& folder )
{
    const std::vector<Found> all = findSessions( folder );
    return all.empty() ? std::wstring() : all[0].path;
}

int64_t sessionsTrimBytes( const std::wstring& folder, int64_t maxBytes, const std::wstring& current )
{
    const std::vector<Found> all = findSessions( folder );
    int64_t left = 0;
    for( const Found& f : all )
        left += f.size;
    int deleted = 0;
    for( size_t i = all.size(); maxBytes > 0 && left > maxBytes && i-- > 0; )
        if( _wcsicmp( all[i].path.c_str(), current.c_str() ) != 0 && DeleteFileW( all[i].path.c_str() ) )
        {
            left -= all[i].size;
            ++deleted;
        }
    if( deleted )
        printf( "sessions: deleted the oldest %d, to stay below the limit\n", deleted );
    return left;
}

// ---------------------------------------------------------------------------------------------
// Writer
// ---------------------------------------------------------------------------------------------

static bool writeAll( HANDLE f, const std::string& bytes )
{
    DWORD n = 0;
    return WriteFile( f, bytes.data(), (DWORD)bytes.size(), &n, NULL ) && n == bytes.size();
}

void SessionWriter::release()
{
    if( m_file )
        CloseHandle( m_file );
    m_file = NULL;
}

// False while the drive or network share is gone, for example unplugged. Not with GetVolumePathNameW(): on a drive letter that
// stands for a folder it doesn't find the root.
static bool driveIsThere( const std::wstring& path )
{
    const wchar_t* afterRoot = PathSkipRootW( path.c_str() );
    return !afterRoot || GetFileAttributesW( path.substr( 0, afterRoot - path.c_str() ).c_str() ) != INVALID_FILE_ATTRIBUTES;
}

bool SessionWriter::open()
{
    const HANDLE f = CreateFileW( m_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if( f == INVALID_HANDLE_VALUE )
    {
        const DWORD error = GetLastError();
        // Without the drive the error is the same as without the folder, but the file will be back with it
        if( error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND && driveIsThere( m_path ) )
            m_path.clear();     // someone deleted it
        return false;
    }
    m_file = f;
    LARGE_INTEGER size, at;
    at.QuadPart = m_size;
    if( !GetFileSizeEx( f, &size ) )
    {
        release();
        return false;
    }
    if( size.QuadPart < m_size )    // someone changed it
    {
        release();
        m_path.clear();
        return false;
    }
    // Half a sample at the end would make everything after it unreadable
    if( !SetFilePointerEx( f, at, NULL, FILE_BEGIN ) || size.QuadPart > m_size && !SetEndOfFile( f ) )
    {
        release();
        return false;
    }
    return true;
}

bool SessionWriter::choose( const SessionBatch& b )
{
    release();
    m_path.clear();
    m_for = b;
    m_for.records.clear();

    Found f;
    if( findToContinue( b.folder, b.info, f ) )
    {
        m_path = f.path;
        m_size = f.head + ( f.size - f.head ) / SESSION_RECORD * SESSION_RECORD;
        if( !open() )
        {
            m_path.clear();
            return false;
        }
        printf( "sessions: continuing %ls\n", m_path.c_str() + m_path.find_last_of( L'\\' ) + 1 );
        return true;
    }

    SHCreateDirectoryExW( NULL, b.folder.c_str(), NULL );   // if it isn't there; creating the file says whether that worked
    const time_t started = (time_t)b.info.started;
    tm when = {};
    localtime_s( &when, &started );
    char date[32];
    strftime( date, sizeof(date), "%Y-%m-%d_%H-%M-%S", &when );
    // The head has the whole names; a path has room for 259 characters
    const std::string stem = std::string( date ) + "__" + lapFileStem( b.info.track, b.info.car ).substr( 0, 100 );
    const std::wstring path = b.folder + L"\\" + std::wstring( stem.begin(), stem.end() );  // ASCII
    HANDLE file = INVALID_HANDLE_VALUE;
    for( int i = 1; i < 100 && file == INVALID_HANDLE_VALUE; ++i )  // more than one in this second gets a number
    {
        m_path = path + ( i > 1 ? L"_" + std::to_wstring( i ) : L"" ) + EXTENSION;
        file = CreateFileW( m_path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, 0, NULL );
        if( file == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_EXISTS )
            break;
    }
    if( file == INVALID_HANDLE_VALUE )
    {
        m_path.clear();
        return false;
    }
    m_file = file;
    const std::string head = headOf( b.info );
    if( !writeAll( m_file, head ) )
    {
        release();
        DeleteFileW( m_path.c_str() );  // or a full disk would get one more at every try
        m_path.clear();
        return false;
    }
    m_size = head.size();
    printf( "sessions: recording to %ls\n", m_path.c_str() + m_path.find_last_of( L'\\' ) + 1 );
    return true;
}

bool SessionWriter::write( const SessionBatch& b, int64_t maxBytes )
{
    if( !m_path.empty() && !sameFile( b, m_for ) )
        m_path.clear();
    if( !m_path.empty() && !m_file && !open() && !m_path.empty() )
        return false;
    if( m_path.empty() )
    {
        if( !choose( b ) )
            return false;
        m_trimAt = 0;
    }
    if( !writeAll( m_file, b.records ) )
    {
        release();      // the next try cuts off what was written of it
        return false;
    }
    // Windows would only do this when the file is closed, and sessionsLatest() goes by it
    FILETIME now;
    GetSystemTimePreciseAsFileTime( &now );
    SetFileTime( m_file, NULL, NULL, &now );
    m_size += b.records.size();
    m_used += b.records.size();
    if( m_size >= m_trimAt || maxBytes != m_maxBytes )
    {
        m_used = sessionsTrimBytes( b.folder, maxBytes, m_path );
        m_trimAt = m_size + m_trimEvery;
        m_maxBytes = maxBytes;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
// Queue and thread
// ---------------------------------------------------------------------------------------------

struct SessionRecorder::State
{
    std::mutex               mutex;     // for everything here. Never held during anything with files.
    std::condition_variable  changed;   // `stop` or `done`
    bool                     stop = false, done = false;
    SessionSettings          settings;
    std::deque<SessionBatch> queue;
    int64_t                  used = 0;
    std::string              error;

    int count() const
    {
        size_t bytes = 0;
        for( const SessionBatch& b : queue )
            bytes += b.records.size();
        return (int)( bytes / SESSION_RECORD );
    }

    // Drops the oldest samples above the limit
    void limit()
    {
        for( size_t over = (size_t)std::max( 0, count() - SESSION_QUEUE ) * SESSION_RECORD; over > 0; )
        {
            std::string& records = queue.front().records;
            const size_t n = std::min( over, records.size() );
            records.erase( 0, n );
            over -= n;
            if( records.empty() )
                queue.pop_front();
        }
    }
};

void SessionRecorder::run( std::shared_ptr<State> state )
{
    typedef std::chrono::steady_clock Clock;
    SessionWriter writer;
    SessionSettings before;         // as of the last round
    bool measured = false, failed = false;
    Clock::time_point retryAt;      // if `failed`
    int64_t used = 0;

    std::unique_lock<std::mutex> lock( state->mutex );
    for( ;; )
    {
        state->changed.wait_for( lock, std::chrono::seconds( 1 ), [&]() { return state->stop; } );
        const bool stop = state->stop;
        const SessionSettings now = state->settings;
        const bool moved = !measured || now.folder != before.folder;
        if( failed && !stop && !moved && now.on == before.on && Clock::now() < retryAt )
            continue;
        std::deque<SessionBatch> batches;
        batches.swap( state->queue );
        lock.unlock();

        if( batches.empty() )
            writer.release();       // also so that the drive can be removed
        const bool hadFailed = failed;
        failed = false;
        bool wrote = false;
        while( !batches.empty() && !failed )
        {
            const SessionBatch& b = batches.front();
            if( writer.write( b, (int64_t)now.maxGb * 1024 * 1024 * 1024 ) )
                wrote = b.folder == now.folder;
            else if( now.on && b.folder == now.folder && !stop )
            {
                failed = true;      // try again later
                break;
            }
            else
                printf( "sessions: could not write the last samples\n" );   // nobody waits for this folder any more
            batches.pop_front();
        }
        if( failed )
        {
            retryAt = Clock::now() + std::chrono::seconds( 10 );
            if( !hadFailed || moved )
                printf( "sessions: the folder can't be written\n" );
        }
        if( wrote )
            used = writer.used();
        else if( moved )
            used = sessionsTrimBytes( now.folder, 0, std::wstring() );   // deletes nothing
        measured = true;
        before = now;

        lock.lock();
        state->queue.insert( state->queue.begin(), std::make_move_iterator( batches.begin() ), std::make_move_iterator( batches.end() ) );
        state->limit();
        state->used = used;
        state->error = failed ? "The folder for sessions can't be written" : "";
        if( stop )
        {
            state->done = true;
            state->changed.notify_all();
            return;
        }
    }
}

void SessionRecorder::configure( const SessionSettings& s )
{
    if( s.on && !m_settings.on )
        newPart();
    m_settings = s;
    if( m_state )
    {
        std::lock_guard<std::mutex> lock( m_state->mutex );
        m_state->settings = s;
        return;
    }
    m_state = std::make_shared<State>();
    m_state->settings = s;
    // Detached: a drive can hang, which must not keep the app from exiting
    std::thread( run, m_state ).detach();
}

void SessionRecorder::add( const SessionInfo& info, const SessionSample& s )
{
    std::string record;
    if( !m_settings.on || !sessionRecord( s, record ) )
        return;
    SessionBatch b;
    b.folder = m_settings.folder;
    b.part = m_part;
    b.info = info;
    std::lock_guard<std::mutex> lock( m_state->mutex );
    if( m_state->queue.empty() || !sameFile( m_state->queue.back(), b ) )
    {
        b.info.started = _time64( NULL );
        m_state->queue.push_back( std::move( b ) );
    }
    m_state->queue.back().records += record;
    m_state->limit();
}

void SessionRecorder::newPart()
{
    ++m_part;
}

void SessionRecorder::shutdown( int waitMs )
{
    if( !m_state )
        return;
    {
        std::unique_lock<std::mutex> lock( m_state->mutex );
        m_state->stop = true;
        m_state->changed.notify_all();
        if( !m_state->changed.wait_for( lock, std::chrono::milliseconds( waitMs ), [&]() { return m_state->done; } ) )
            printf( "sessions: the folder doesn't answer, so the last samples may be lost\n" );
    }
    m_state.reset();
    m_settings = SessionSettings();
}

int64_t SessionRecorder::used() const
{
    if( !m_state )
        return 0;
    std::lock_guard<std::mutex> lock( m_state->mutex );
    return m_state->used;
}

std::string SessionRecorder::error() const
{
    if( !m_state )
        return std::string();
    std::lock_guard<std::mutex> lock( m_state->mutex );
    return m_state->error;
}

int SessionRecorder::waiting() const
{
    if( !m_state )
        return 0;
    std::lock_guard<std::mutex> lock( m_state->mutex );
    return m_state->count();
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

static SessionRecorder g_sessions;

SessionSettings sessions_settings()
{
    SessionSettings s;
    const picojson::value on = g_cfg.getValue( "General", "record_sessions" );   // can be anything, like the others
    s.on = on.is<bool>() && on.get<bool>();
    const picojson::value gb = g_cfg.getValue( "General", "sessions_max_gb" );
    if( gb.is<double>() && gb.get<double>() >= 0 && gb.get<double>() <= 10000 && gb.get<double>() == floor( gb.get<double>() ) )
        s.maxGb = (int)gb.get<double>();
    const picojson::value folder = g_cfg.getValue( "General", "sessions_folder" );
    if( folder.is<std::string>() && !folder.get<std::string>().empty() )
    {
        const std::string custom = folder.get<std::string>();
        s.folder.resize( MultiByteToWideChar( CP_UTF8, 0, custom.data(), (int)custom.size(), NULL, 0 ) );
        MultiByteToWideChar( CP_UTF8, 0, custom.data(), (int)custom.size(), &s.folder[0], (int)s.folder.size() );
        return s;
    }
    PWSTR local = NULL;
    if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_LocalAppData, 0, NULL, &local ) ) )
        s.folder = std::wstring( local ) + L"\\SlideGuideOverlays\\sessions";
    CoTaskMemFree( local );
    return s;
}

void sessions_handleConfigChange()
{
    g_sessions.configure( sessions_settings() );
}

void sessions_tick( ConnectionStatus status )
{
    if( !g_sessions.on() )
        return;
    static ConnectionStatus last = ConnectionStatus::UNKNOWN;
    if( status == ConnectionStatus::DISCONNECTED && status != last )
        g_sessions.newPart();
    last = status;

    SessionSample s;
    // A name that doesn't fit in a file counts as unknown, like in laps_tick()
    if( status != ConnectionStatus::DRIVING || ir_session.carPath.empty() || ir_session.carPath.size() > MAX_TEXT || !localRowData( s.row ) )
        return;
    static double lastTime = -1;
    s.t = ir_SessionTime.getDouble();
    s.pos = team_myLapPos();
    if( !s.pos.valid || s.t == lastTime )
        return;
    lastTime = s.t;
    s.sessionNum = ir_SessionNum.getInt();

    SessionInfo info;
    info.track = ir_session.trackName;
    info.car = ir_session.carPath;
    info.trackName = ir_session.trackDisplayName + ( ir_session.trackConfigName.empty() ? "" : " (" + ir_session.trackConfigName + ")" );
    info.carName = ir_session.carScreenName;
    info.session = ir_session.subsessionId;
    info.geom = readSlipGeom( "OverlaySlipAngleFrontRear" );
    g_sessions.add( info, s );
}

int64_t sessions_used()
{
    return g_sessions.used();
}

std::string sessions_error()
{
    return g_sessions.error();
}

void sessions_shutdown()
{
    g_sessions.shutdown( 2000 );
}
