#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>
#include <winhttp.h>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <thread>
#include <vector>
#include "Update.h"
#include "picojson.h"

const char* const UPDATE_PUBLIC_KEY =
    "bcabfa6891b1d0bd43f1d7afa4408ac7866772adacb583203d5557978fe91c87"
    "b8939ee2340b5875010a168b851e25e215d78bfbaec61258236dd9c2225eefb3";

static const char* const    RELEASES_URL = "https://github.com/tinetti/slide-guide-overlays/releases";
static const wchar_t* const PACKAGE_FILE = L"\\SlideGuideOverlays.msi";
static const wchar_t* const UPDATER_FILE = L"\\slide-guide-updater.exe";   // a copy of this exe
static const wchar_t* const UPDATE_ARG   = L"--install-update";

// ---------------------------------------------------------------------------------------------
// Pure code
// ---------------------------------------------------------------------------------------------

bool parseVersion( const std::string& s, int out[4] )
{
    static const int LOWEST[4] = { 2000, 1, 1, 1 }, HIGHEST[4] = { 9999, 12, 31, 999 };
    int v[4] = {};
    size_t at = 0;
    int parts = 0;
    for( ; parts < 4; ++parts )
    {
        const size_t first = at;
        while( at < s.size() && s[at] >= '0' && s[at] <= '9' && at - first < 5 )  // 5: no overflow, and too many anyway
            v[parts] = v[parts] * 10 + ( s[at++] - '0' );
        if( at == first || s[first] == '0' || v[parts] < LOWEST[parts] || v[parts] > HIGHEST[parts] )
            return false;
        if( at == s.size() )
            break;
        if( s[at++] != '.' )
            return false;
    }
    if( parts != 2 && parts != 3 )  // the last one's position
        return false;
    memcpy( out, v, sizeof(v) );
    return true;
}

int compareVersions( const std::string& a, const std::string& b )
{
    int va[4] = {}, vb[4] = {};
    parseVersion( a, va );
    parseVersion( b, vb );
    for( int i = 0; i < 4; ++i )
        if( va[i] != vb[i] )
            return va[i] < vb[i] ? -1 : 1;
    return 0;
}

static int hexDigit( char c )
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// False unless it is exactly n bytes
static bool unhex( const std::string& hex, uint8_t* out, size_t n )
{
    if( hex.size() != 2 * n )
        return false;
    for( size_t i = 0; i < n; ++i )
    {
        const int high = hexDigit( hex[2 * i] ), low = hexDigit( hex[2 * i + 1] );
        if( high < 0 || low < 0 )
            return false;
        out[i] = (uint8_t)( high << 4 | low );
    }
    return true;
}

static std::string sha256Hex( const uint8_t hash[32] )
{
    std::string hex;
    for( size_t i = 0; i < 32; ++i )
        for( const int digit : { hash[i] >> 4, hash[i] & 15 } )
            hex += "0123456789abcdef"[digit];
    return hex;
}

// ECDSA P-256 over the SHA-256 of the body. key: X then Y. signature: r then s.
static bool verifySignature( const std::string& body, const uint8_t key[64], const uint8_t signature[64] )
{
    uint8_t hash[32];
    if( !BCRYPT_SUCCESS( BCryptHash( BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)body.data(), (ULONG)body.size(), hash, sizeof(hash) ) ) )
        return false;

    uint8_t blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    const BCRYPT_ECCKEY_BLOB header = { BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 };
    memcpy( blob, &header, sizeof(header) );
    memcpy( blob + sizeof(header), key, 64 );
    BCRYPT_KEY_HANDLE h = NULL;
    if( !BCRYPT_SUCCESS( BCryptImportKeyPair( BCRYPT_ECDSA_P256_ALG_HANDLE, NULL, BCRYPT_ECCPUBLIC_BLOB, &h, blob, sizeof(blob), 0 ) ) )
        return false;  // also if it isn't a point on the curve
    const bool ok = BCRYPT_SUCCESS( BCryptVerifySignature( h, NULL, hash, sizeof(hash), (PUCHAR)signature, 64, 0 ) );
    BCryptDestroyKey( h );
    return ok;
}

bool parseSignedUpdate( const std::string& text, const std::string& publicKeyHex, UpdateInfo& out, std::string& error )
{
    const auto fail = [&]( const char* why ) { error = why; return false; };

    if( text.size() > MAX_SIGNED_UPDATE )
        return fail( "the file is too long" );
    uint8_t key[64], signature[64];
    if( !unhex( publicKeyHex, key, sizeof(key) ) )
        return fail( "the public key isn't valid" );
    if( text.size() < 129 || text[128] != '\n' || !unhex( text.substr( 0, 128 ), signature, sizeof(signature) ) )
        return fail( "the file doesn't start with a signature" );
    const std::string body = text.substr( 129 );
    if( !verifySignature( body, key, signature ) )
        return fail( "the signature doesn't match" );

    picojson::value v;
    std::string parseError;
    const char* last = body.data() + body.size();
    const char* end = NULL;
    try
    {
        end = picojson::parse( v, body.data(), last, &parseError );
    }
    catch( const std::overflow_error& )  // picojson throws on numbers like 1e999
    {
        return fail( "the content isn't valid JSON" );
    }
    if( !parseError.empty() || end != last || !v.is<picojson::object>() )
        return fail( "the content isn't valid JSON" );

    UpdateInfo info;
    const picojson::value& version = v.get( "version" );
    int numbers[4];
    if( !version.is<std::string>() || !parseVersion( version.get<std::string>(), numbers ) )
        return fail( "the version isn't valid" );
    info.version = version.get<std::string>();

    const picojson::value& size = v.get( "size" );
    if( !size.is<double>() || !( size.get<double>() >= 1 && size.get<double>() <= (double)MAX_PACKAGE_SIZE ) || size.get<double>() != std::floor( size.get<double>() ) )
        return fail( "the size isn't valid" );
    info.size = (uint64_t)size.get<double>();

    const picojson::value& sha256 = v.get( "sha256" );
    uint8_t hash[32];
    if( !sha256.is<std::string>() || !unhex( sha256.get<std::string>(), hash, sizeof(hash) ) )
        return fail( "the checksum isn't valid" );
    info.sha256 = sha256Hex( hash );

    out = info;
    error.clear();
    return true;
}

UpdateSource updateSource( const std::string& appVersion, const std::string& builtInKey, const std::function<std::string(const char*)>& env )
{
    UpdateSource s;
    s.version = appVersion;
    s.baseUrl = RELEASES_URL;
    s.publicKey = builtInKey;
    if( appVersion == "dev" )
    {
        const std::string version = env( "SLIDE_GUIDE_TEST_VERSION" ), url = env( "SLIDE_GUIDE_TEST_UPDATE_URL" ), key = env( "SLIDE_GUIDE_TEST_UPDATE_KEY" );
        if( version.empty() || url.empty() || key.empty() )
        {
            s.why = "this is a dev build";
            return s;
        }
        s.version = version;
        s.baseUrl = url;
        s.publicKey = key;
    }

    int numbers[4];
    if( !parseVersion( s.version, numbers ) )
        s.why = "this app's version isn't valid";
    else if( s.publicKey.find_first_not_of( '0' ) == std::string::npos )
        s.why = "this build has no public key";
    s.enabled = s.why.empty();
    return s;
}

// ---------------------------------------------------------------------------------------------
// Threads
// ---------------------------------------------------------------------------------------------

struct Updater::Job
{
    std::string       url;
    std::wstring      path;             // of the package
    UpdateInfo        info;
    std::atomic<bool> done{ false };
    std::atomic<int>  percent{ 0 };
    // The thread's until `done`
    std::string       text, error;      // error: for the log
    std::string       message;          // why the package can't be installed, for the user
    HANDLE            package = INVALID_HANDLE_VALUE;   // openPackage()

    ~Job() { if( package != INVALID_HANDLE_VALUE ) CloseHandle( package ); }
};

static const char* const DOWNLOAD_FAILED = "the download failed";
static const char* const DAMAGED         = "the download was damaged";

static std::string withCode( const std::string& what, DWORD code )
{
    return what + " (error " + std::to_string( code ) + ")";
}

static const char* const BLOCKED = "Windows blocked the update, check your antivirus software";

static bool isVirusError( DWORD code )
{
    return code == ERROR_VIRUS_INFECTED || code == ERROR_VIRUS_DELETED;
}

// For the user: why Windows didn't open, read or start the package
static std::string startError( DWORD code )
{
    if( isVirusError( code ) || code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND )
        return BLOCKED;
    return withCode( "the update could not start", code );
}

// Any thread. Passes the answer on in pieces to `sink`, which returns false to stop, with `error` set. http is for
// tests: only an overridden address can have it, and WinHTTP doesn't follow a redirect from https to http.
static bool download( const std::string& url, const std::function<bool(const char*, DWORD)>& sink, std::string& error )
{
    struct Handle
    {
        HINTERNET h = NULL;
        ~Handle() { if( h ) WinHttpCloseHandle( h ); }
    } session, connection, request;     // closed in reverse order
    const auto fail = [&]( const char* what )
    {
        const DWORD code = GetLastError();  // before anything else can change it
        error = withCode( what, code );
        return false;
    };

    const std::wstring wide( url.begin(), url.end() );  // ASCII
    URL_COMPONENTS parts = { sizeof(parts) };
    parts.dwSchemeLength = parts.dwHostNameLength = parts.dwUrlPathLength = (DWORD)-1;  // pointers into `wide`
    if( !WinHttpCrackUrl( wide.c_str(), 0, 0, &parts ) )
        return fail( "the address isn't valid" );
    const std::wstring host( parts.lpszHostName, parts.dwHostNameLength );

    session.h = WinHttpOpen( L"slide-guide-overlays", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if( !session.h || !WinHttpSetTimeouts( session.h, 10000, 10000, 10000, 10000 ) )
        return fail( "can't use the network" );
    connection.h = WinHttpConnect( session.h, host.c_str(), parts.nPort, 0 );
    if( !connection.h )
        return fail( "can't use the network" );
    request.h = WinHttpOpenRequest( connection.h, L"GET", parts.lpszUrlPath, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0 );
    if( !request.h || !WinHttpSendRequest( request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0 ) || !WinHttpReceiveResponse( request.h, NULL ) )
        return fail( "can't reach the server" );

    DWORD status = 0, size = sizeof(status);
    if( !WinHttpQueryHeaders( request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX ) )
        return fail( "can't read the answer" );
    if( status != 200 )
    {
        error = "the server answered " + std::to_string( status );
        return false;
    }

    std::vector<char> piece( 65536 );
    while( true )
    {
        DWORD n = 0;
        if( !WinHttpReadData( request.h, piece.data(), (DWORD)piece.size(), &n ) )
            return fail( "can't read the answer" );
        if( n == 0 )
            return true;
        if( !sink( piece.data(), n ) )
            return false;
    }
}

static bool downloadText( const std::string& url, size_t limit, std::string& out, std::string& error )
{
    return download( url, [&]( const char* data, DWORD n )
    {
        if( out.size() + n > limit )
        {
            error = "the answer is too long";
            return false;
        }
        out.append( data, n );
        return true;
    }, error );
}

static bool downloadFile( const std::string& url, const std::wstring& path, uint64_t size, std::atomic<int>& percent, std::string& message, std::string& error )
{
    message = DOWNLOAD_FAILED;
    const auto fileError = [&]( const char* what )
    {
        const DWORD code = GetLastError();
        if( isVirusError( code ) )
            message = BLOCKED;
        error = withCode( what, code );
        return false;
    };
    const std::wstring folder = path.substr( 0, path.find_last_of( L'\\' ) );
    CreateDirectoryW( folder.substr( 0, folder.find_last_of( L'\\' ) ).c_str(), NULL );  // these fail if they are there
    CreateDirectoryW( folder.c_str(), NULL );
    const HANDLE file = CreateFileW( path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if( file == INVALID_HANDLE_VALUE )
        return fileError( "can't create the file" );
    uint64_t have = 0;
    const bool ok = download( url, [&]( const char* data, DWORD n )
    {
        have += n;
        if( have > size )
        {
            message = DAMAGED;
            error = "it is longer than signed";
            return false;
        }
        DWORD written = 0;
        if( !WriteFile( file, data, n, &written, NULL ) || written != n )
            return fileError( "can't write the file" );
        percent = (int)( have * 100 / size );
        return true;
    }, error );
    CloseHandle( file );  // openPackage() lets nobody have it open for writing
    return ok;
}

// The SHA-256 of an open file from where it is, or "" with the reason in `code`
static std::string hashFile( HANDLE file, DWORD& code )
{
    code = ERROR_INTERNAL_ERROR;
    BCRYPT_HASH_HANDLE h = NULL;
    if( !BCRYPT_SUCCESS( BCryptCreateHash( BCRYPT_SHA256_ALG_HANDLE, &h, NULL, 0, NULL, 0, 0 ) ) )
        return std::string();
    std::vector<uint8_t> piece( 65536 );
    uint8_t hash[32];
    DWORD n = 0;
    bool ok = true;
    do
    {
        ok = ReadFile( file, piece.data(), (DWORD)piece.size(), &n, NULL );
        if( !ok )
            code = GetLastError();
        ok = ok && BCRYPT_SUCCESS( BCryptHashData( h, piece.data(), n, 0 ) );
    }
    while( ok && n > 0 );
    ok = ok && BCRYPT_SUCCESS( BCryptFinishHash( h, hash, sizeof(hash), 0 ) );
    BCryptDestroyHash( h );
    return ok ? sha256Hex( hash ) : std::string();
}

HANDLE openPackage( const std::wstring& path, const UpdateInfo& info, std::string& message, std::string& detail )
{
    const HANDLE file = CreateFileW( path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if( file == INVALID_HANDLE_VALUE )
    {
        const DWORD code = GetLastError();
        message = startError( code );
        detail = withCode( "can't open the package", code );
        return file;
    }
    const auto reject = [&]( const std::string& why, const std::string& log )
    {
        CloseHandle( file );
        message = why;
        detail = log;
        return INVALID_HANDLE_VALUE;
    };
    LARGE_INTEGER size = {};
    if( !GetFileSizeEx( file, &size ) )
    {
        const DWORD code = GetLastError();
        return reject( startError( code ), withCode( "can't read the package", code ) );
    }
    if( (uint64_t)size.QuadPart != info.size )
        return reject( DAMAGED, "it has " + std::to_string( size.QuadPart ) + " bytes, not " + std::to_string( info.size ) );
    DWORD code = 0;
    const std::string hash = hashFile( file, code );
    if( hash.empty() )
        return reject( startError( code ), withCode( "can't read the package", code ) );
    if( hash != info.sha256 )
        return reject( DAMAGED, "its checksum is wrong" );
    message.clear();
    detail.clear();
    return file;
}

// ---------------------------------------------------------------------------------------------
// The updater: a copy of this exe that runs while the app is closed, because Windows Installer replaces the app's files
// ---------------------------------------------------------------------------------------------

static std::wstring exePath()
{
    std::vector<wchar_t> path( 32768 );
    const DWORD n = GetModuleFileNameW( NULL, path.data(), (DWORD)path.size() );
    return n > 0 && n < path.size() ? std::wstring( path.data(), n ) : std::wstring();
}

static HANDLE startProcess( const std::wstring& exe, std::wstring cmd )
{
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if( !CreateProcessW( exe.c_str(), &cmd[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi ) )
        return NULL;
    AllowSetForegroundWindow( pi.dwProcessId );  // lets the administrator prompt come to the front
    CloseHandle( pi.hThread );
    return pi.hProcess;
}

// Starts the updater, which inherits a handle of this process and the package, so that nobody can change the package
// until it is installed. False with the reason in `code`.
static bool startUpdater( const std::wstring& updater, const std::wstring& package, HANDLE packageHandle, DWORD& code )
{
    const std::wstring exe = exePath();
    HANDLE self = NULL;
    if( exe.empty() || !CopyFileW( exe.c_str(), updater.c_str(), FALSE ) ||
        !DuplicateHandle( GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE, TRUE, 0 ) )
    {
        code = GetLastError();
        return false;
    }

    // Only these two: the app's sockets and files stay its own
    HANDLE inherited[2] = { self, packageHandle };
    SIZE_T size = 0;
    InitializeProcThreadAttributeList( NULL, 1, 0, &size );
    std::vector<uint8_t> buffer( size );
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof(si);
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)buffer.data();
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + updater + L"\" " + UPDATE_ARG + L" " + std::to_wstring( (uintptr_t)self ) + L" \"" + package + L"\" \"" + exe + L"\"";
    bool ok = InitializeProcThreadAttributeList( si.lpAttributeList, 1, 0, &size );
    if( ok )
    {
        ok = SetHandleInformation( packageHandle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT ) &&
             UpdateProcThreadAttribute( si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), NULL, NULL ) &&
             CreateProcessW( updater.c_str(), &cmd[0], NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &si.StartupInfo, &pi );
        code = GetLastError();
        DeleteProcThreadAttributeList( si.lpAttributeList );
    }
    else
        code = GetLastError();
    CloseHandle( self );
    if( !ok )
        return false;
    AllowSetForegroundWindow( pi.dwProcessId );
    CloseHandle( pi.hThread );
    CloseHandle( pi.hProcess );
    return true;
}

bool updateCommandLine( int& exitCode )
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW( GetCommandLineW(), &argc );
    const std::vector<std::wstring> args( argv, argv + ( argv ? argc : 0 ) );
    LocalFree( argv );
    if( args.size() != 5 || args[1] != UPDATE_ARG )
        return false;

    exitCode = 1;
    const HANDLE app = (HANDLE)(uintptr_t)_wcstoui64( args[2].c_str(), NULL, 10 );
    if( WaitForSingleObject( app, 30000 ) != WAIT_OBJECT_0 )
        return true;  // it still runs

    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW( system, MAX_PATH );
    const std::wstring msiexec = std::wstring( system ) + L"\\msiexec.exe";
    // Shows its progress and errors, and asks nothing but for administrator rights
    if( const HANDLE installer = startProcess( msiexec, L"\"" + msiexec + L"\" /i \"" + args[3] + L"\" /passive /norestart" ) )
    {
        WaitForSingleObject( installer, INFINITE );
        DWORD code = 1;
        GetExitCodeProcess( installer, &code );
        exitCode = (int)code;
        CloseHandle( installer );
    }
    // Whatever happened: the new version, or the old one, which then offers the update again
    if( const HANDLE started = startProcess( args[4], L"\"" + args[4] + L"\"" ) )
        CloseHandle( started );
    return true;
}

// ---------------------------------------------------------------------------------------------
// Main thread
// ---------------------------------------------------------------------------------------------

std::wstring updateFolder()
{
    std::wstring dir;
    PWSTR local = NULL;
    if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_LocalAppData, 0, NULL, &local ) ) )
        dir = std::wstring( local ) + L"\\SlideGuideOverlays\\update";
    CoTaskMemFree( local );
    return dir;
}

void Updater::start( const UpdateSource& source, bool automatic )
{
    m_source = source;
    if( !m_folder.empty() )
    {
        DeleteFileW( ( m_folder + PACKAGE_FILE ).c_str() );
        DeleteFileW( ( m_folder + UPDATER_FILE ).c_str() );  // fails while it still runs: then the next start does it
        RemoveDirectoryW( m_folder.c_str() );                // nothing else is ever put there
    }
    if( !source.enabled || !automatic )
        printf( "update: not checking: %s\n", source.enabled ? "check_updates is off in config.json" : source.why.c_str() );
    else
        request();
}

bool Updater::check()
{
    if( m_state.status == "downloading" )
        return false;
    m_state.error.clear();
    if( !m_source.enabled )
    {
        m_state.status = "unchecked";
        m_state.error = "can't check for updates: " + m_source.why;
        ++m_state.checks;
        printf( "update: not checking: %s\n", m_source.why.c_str() );
        return true;
    }
    m_state.status = "checking";
    m_asked = true;
    if( !m_job )    // else the check at the start is still running, and its answer will do
        request();
    return true;
}

void Updater::request()
{
    m_job = std::make_shared<Job>();
    m_job->url = m_source.baseUrl + "/latest/download/update-msi.signed";
    // Detached: a dead proxy or server must not keep the app from exiting
    std::thread( []( std::shared_ptr<Job> job )
    {
        downloadText( job->url, MAX_SIGNED_UPDATE, job->text, job->error );
        job->done = true;
    }, m_job ).detach();
}

void Updater::tick()
{
    if( !m_job )
        return;
    if( m_state.status == "downloading" )
    {
        m_state.percent = m_job->percent;
        if( m_job->done && m_job->package == INVALID_HANDLE_VALUE )
            fail( m_job->message, m_job->error );
        return;  // startPackage() does the rest
    }
    if( !m_job->done )
        return;
    const std::shared_ptr<Job> job = std::move( m_job );
    m_job.reset();
    const bool asked = m_asked;     // else a check that finds nothing says so only in the log
    m_asked = false;
    if( asked )
        ++m_state.checks;

    UpdateInfo info;
    std::string error = job->error;
    if( !error.empty() || !parseSignedUpdate( job->text, m_source.publicKey, info, error ) )
    {
        printf( "update: check failed: %s\n", error.c_str() );
        if( asked )
        {
            m_state.status = "unchecked";   // the version stays: one that was found before is still there
            m_state.error = "couldn't check for updates, try again later";
        }
        return;
    }
    if( compareVersions( info.version, m_source.version ) <= 0 )
    {
        printf( "update: up to date\n" );
        m_state.version.clear();
        m_state.status = asked ? "current" : "none";
        return;
    }
    m_info = info;
    m_state.status = "available";
    m_state.version = info.version;
    printf( "update: %s is available\n", info.version.c_str() );
}

bool Updater::install( const std::string& version )
{
    if( m_state.status != "available" || version != m_info.version )
        return false;
    m_state.status = "downloading";
    m_state.percent = 0;
    m_state.error.clear();
    printf( "update: downloading %s\n", m_info.version.c_str() );
    if( m_folder.empty() )
    {
        fail( DOWNLOAD_FAILED, "there is no folder for it" );
        return true;
    }

    m_job = std::make_shared<Job>();
    m_job->url = m_source.baseUrl + "/download/v" + m_info.version + "/SlideGuideOverlays.msi";
    m_job->path = m_folder + PACKAGE_FILE;
    m_job->info = m_info;
    std::thread( []( std::shared_ptr<Job> job )  // detached, like the check
    {
        if( downloadFile( job->url, job->path, job->info.size, job->percent, job->message, job->error ) )
            job->package = openPackage( job->path, job->info, job->message, job->error );
        job->done = true;
    }, m_job ).detach();
    return true;
}

bool Updater::startPackage( bool simRunning )
{
    if( m_state.status != "downloading" || !m_job || !m_job->done )
        return false;
    const std::shared_ptr<Job> job = std::move( m_job );  // closes the package at the end, after the updater has it
    m_job.reset();
    if( simRunning )
    {
        m_state.status = "available";
        printf( "update: not installed, because iRacing was started\n" );
        return false;
    }

    DWORD code = 0;
    if( !startUpdater( m_folder + UPDATER_FILE, job->path, job->package, code ) )
    {
        fail( startError( code ), withCode( "can't start the updater", code ) );
        return false;
    }
    printf( "update: installing %s\n", m_info.version.c_str() );
    return true;
}

void Updater::fail( const std::string& error, const std::string& detail )
{
    m_state.status = "failed";
    m_state.error = error;
    printf( "update: %s%s%s\n", error.c_str(), detail.empty() ? "" : ": ", detail.c_str() );
    m_job.reset();  // last: the texts can be the job's
}
