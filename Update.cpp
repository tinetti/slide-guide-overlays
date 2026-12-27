#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <winhttp.h>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <thread>
#include "Update.h"
#include "picojson.h"

const char* const UPDATE_PUBLIC_KEY =
    "0000000000000000000000000000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000000000000000000000000000";

static const char* const RELEASES_URL = "https://github.com/tinetti/slide-guide-overlays/releases";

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
    for( const uint8_t b : hash )
        for( const int digit : { b >> 4, b & 15 } )
            info.sha256 += "0123456789abcdef"[digit];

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
// The check
// ---------------------------------------------------------------------------------------------

struct Updater::Job
{
    std::string       url;
    std::atomic<bool> done{ false };
    std::string       text, error;      // the thread's until `done`
};

// Any thread. Fails on more than `limit` bytes. http is for tests: only an overridden address can have it, and
// WinHTTP doesn't follow a redirect from https to http.
static bool download( const std::string& url, size_t limit, std::string& out, std::string& error )
{
    struct Handle
    {
        HINTERNET h = NULL;
        ~Handle() { if( h ) WinHttpCloseHandle( h ); }
    } session, connection, request;     // closed in reverse order
    const auto fail = [&]( const char* what )
    {
        const DWORD code = GetLastError();  // before anything else can change it
        error = std::string( what ) + " (error " + std::to_string( code ) + ")";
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

    std::string text( limit + 1, '\0' );  // one more, to notice a longer one
    size_t have = 0;
    while( have < text.size() )
    {
        DWORD n = 0;
        if( !WinHttpReadData( request.h, &text[have], (DWORD)( text.size() - have ), &n ) )
            return fail( "can't read the answer" );
        if( n == 0 )
            break;
        have += n;
    }
    if( have > limit )
    {
        error = "the answer is too long";
        return false;
    }
    text.resize( have );
    out = text;
    return true;
}

void Updater::start( const UpdateSource& source )
{
    m_source = source;
    if( !source.enabled )
    {
        printf( "update: not checking: %s\n", source.why.c_str() );
        return;
    }
    m_job = std::make_shared<Job>();
    m_job->url = source.baseUrl + "/latest/download/update.signed";
    // Detached: a dead proxy or server must not keep the app from exiting
    std::thread( []( std::shared_ptr<Job> job )
    {
        download( job->url, MAX_SIGNED_UPDATE, job->text, job->error );
        job->done = true;
    }, m_job ).detach();
}

void Updater::tick()
{
    if( !m_job || !m_job->done )
        return;
    const std::shared_ptr<Job> job = std::move( m_job );
    m_job.reset();

    UpdateInfo info;
    std::string error = job->error;
    if( !error.empty() || !parseSignedUpdate( job->text, m_source.publicKey, info, error ) )
    {
        printf( "update: check failed: %s\n", error.c_str() );
        return;
    }
    if( compareVersions( info.version, m_source.version ) <= 0 )
    {
        printf( "update: up to date\n" );
        return;
    }
    m_state.status = "available";
    m_state.version = info.version;
    printf( "update: %s is available\n", info.version.c_str() );
}
