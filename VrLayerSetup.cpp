#include <stdio.h>
#include <vector>
#include "VrLayerSetup.h"
#include <shellapi.h>

static const wchar_t LAYERS_KEY[] = L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit";
static const std::wstring MANIFEST_FILE = L"XR_APILAYER_slideguide_overlay.json";
static const wchar_t INSTALL_ARG[] = L"--install-vr-layer", REMOVE_ARG[] = L"--remove-vr-layer";

static bool isOurs( const std::wstring& name )
{
    return name.size() >= MANIFEST_FILE.size() &&
           _wcsicmp( name.c_str() + name.size() - MANIFEST_FILE.size(), MANIFEST_FILE.c_str() ) == 0;
}

static bool fileExists( const std::wstring& path )
{
    const DWORD a = GetFileAttributesW( path.c_str() );
    return a != INVALID_FILE_ATTRIBUTES && !( a & FILE_ATTRIBUTE_DIRECTORY );
}

bool vrLayerEntryCounts( const VrLayerEntry& e, const std::function<bool(const std::wstring&)>& exists )
{
    return e.type == REG_DWORD && e.value == 0 && isOurs( e.name ) && exists( e.name );
}

std::function<bool()> vrLayerReader( const std::string& appVersion, const std::string& testValue )
{
    if( appVersion == "dev" && ( testValue == "1" || testValue == "0" ) )
        return [testValue]() { return testValue == "1"; };
    return vrLayerRegistered;
}

bool vrLayerRegistered()
{
    HKEY key;
    if( RegOpenKeyExW( HKEY_LOCAL_MACHINE, LAYERS_KEY, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key ) != ERROR_SUCCESS )
        return false;

    std::vector<wchar_t> name( 16384 );  // the longest a value name can be, with its terminator
    bool found = false;
    for( DWORD i = 0; !found; ++i )
    {
        VrLayerEntry e = { std::wstring(), REG_NONE, 0 };
        DWORD nameLen = (DWORD)name.size(), size = sizeof(e.value);
        const LSTATUS r = RegEnumValueW( key, i, name.data(), &nameLen, NULL, &e.type, (BYTE*)&e.value, &size );
        if( r == ERROR_MORE_DATA )  // longer than a DWORD, so not a layer
            continue;
        if( r != ERROR_SUCCESS )
            break;
        e.name.assign( name.data(), nameLen );
        found = vrLayerEntryCounts( e, fileExists );
    }
    RegCloseKey( key );
    return found;
}

// Removes the values of our layer except keep. True if there was nothing to remove.
static bool removeEntries( HKEY root, const std::wstring& keep )
{
    HKEY key;
    const LSTATUS opened = RegOpenKeyExW( root, LAYERS_KEY, 0, KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, &key );
    if( opened != ERROR_SUCCESS )
        return opened == ERROR_FILE_NOT_FOUND;

    std::vector<std::wstring> names;  // first all of them: deleting shifts the indexes
    std::vector<wchar_t> name( 16384 );
    LSTATUS r;
    for( DWORD i = 0; ; ++i )
    {
        DWORD len = (DWORD)name.size();
        r = RegEnumValueW( key, i, name.data(), &len, NULL, NULL, NULL, NULL );
        if( r != ERROR_SUCCESS )
            break;
        const std::wstring n( name.data(), len );
        if( isOurs( n ) && _wcsicmp( n.c_str(), keep.c_str() ) != 0 )
            names.push_back( n );
    }
    bool ok = r == ERROR_NO_MORE_ITEMS;
    for( const std::wstring& n : names )
        ok = RegDeleteValueW( key, n.c_str() ) == ERROR_SUCCESS && ok;
    RegCloseKey( key );
    return ok;
}

bool vrLayerWrite( HKEY machine, HKEY user, const std::wstring& manifest, bool install )
{
    if( !install )
    {
        const bool ok = removeEntries( machine, L"" );
        return removeEntries( user, L"" ) && ok;
    }

    HKEY key;
    if( RegCreateKeyExW( machine, LAYERS_KEY, 0, NULL, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &key, NULL ) != ERROR_SUCCESS )
        return false;
    const DWORD enabled = 0;
    const LSTATUS r = RegSetValueExW( key, manifest.c_str(), 0, REG_DWORD, (const BYTE*)&enabled, sizeof(enabled) );
    RegCloseKey( key );
    return r == ERROR_SUCCESS && removeEntries( machine, manifest );
}

static std::wstring exePath()
{
    std::vector<wchar_t> path( 32768 );
    const DWORD n = GetModuleFileNameW( NULL, path.data(), (DWORD)path.size() );
    return n > 0 && n < path.size() ? std::wstring( path.data(), n ) : std::wstring();
}

HANDLE vrLayerLaunch( bool install )
{
    const std::wstring exe = exePath();
    std::wstring cmd = L"\"" + exe + L"\" " + (install ? INSTALL_ARG : REMOVE_ARG);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if( exe.empty() || !CreateProcessW( exe.c_str(), &cmd[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi ) )
    {
        printf( "VR layer: could not start the setup process (error %lu)\n", GetLastError() );
        return NULL;
    }
    // Lets the administrator prompt come to the front
    AllowSetForegroundWindow( pi.dwProcessId );
    CloseHandle( pi.hThread );
    return pi.hProcess;
}

static bool isElevated()
{
    HANDLE token;
    if( !OpenProcessToken( GetCurrentProcess(), TOKEN_QUERY, &token ) )
        return false;
    TOKEN_ELEVATION e = {};
    DWORD size = sizeof(e);
    const bool ok = GetTokenInformation( token, TokenElevation, &e, sizeof(e), &size ) && e.TokenIsElevated;
    CloseHandle( token );
    return ok;
}

// Starts this exe again with administrator rights and waits for it. False if the user declined.
static bool runElevated( const std::wstring& exe, const wchar_t* arg )
{
    SHELLEXECUTEINFOW ei = { sizeof(ei) };
    ei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    ei.lpVerb = L"runas";
    ei.lpFile = exe.c_str();
    ei.lpParameters = arg;
    ei.nShow = SW_SHOWNORMAL;
    if( !ShellExecuteExW( &ei ) || !ei.hProcess )
        return false;
    WaitForSingleObject( ei.hProcess, INFINITE );
    DWORD code = 1;
    GetExitCodeProcess( ei.hProcess, &code );
    CloseHandle( ei.hProcess );
    return code == 0;
}

bool vrLayerCommandLine( int& exitCode )
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW( GetCommandLineW(), &argc );
    const std::wstring arg = argv && argc == 2 ? argv[1] : L"";
    LocalFree( argv );
    const bool install = arg == INSTALL_ARG;
    if( !install && arg != REMOVE_ARG )
        return false;

    exitCode = 1;
    const std::wstring exe = exePath();
    const std::wstring folder = exe.substr( 0, exe.find_last_of( L'\\' ) + 1 );
    if( folder.empty() || ( install && !( fileExists( folder + MANIFEST_FILE ) && fileExists( folder + L"slide-guide-xr-layer.dll" ) ) ) )
        return true;
    const bool ok = isElevated() ? vrLayerWrite( HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER, folder + MANIFEST_FILE, install )
                                 : runElevated( exe, arg.c_str() );
    exitCode = ok ? 0 : 1;
    return true;
}

VrLayerSetup::VrLayerSetup( const std::function<HANDLE(bool install)>& launch, const std::function<bool()>& readRegistered )
    : m_launch( launch ), m_readRegistered( readRegistered )
{
    m_installed = m_inSim = m_readRegistered();
}

VrLayerSetup::~VrLayerSetup()
{
    if( m_process )
        CloseHandle( m_process );  // a process that still runs finishes by itself
}

bool VrLayerSetup::run( bool install )
{
    if( m_process )
        return false;
    m_unchanged = true;  // until the registration has changed

    m_process = m_launch( install );
    return true;
}

void VrLayerSetup::tick( bool simRunning )
{
    if( m_process && WaitForSingleObject( m_process, 0 ) != WAIT_TIMEOUT )
    {
        CloseHandle( m_process );
        m_process = NULL;
        // The registry says more than the exit code: something else may have changed it too
        const bool now = m_readRegistered();
        m_unchanged = now == m_installed;
        m_installed = now;
        printf( "VR layer: %s%s\n", now ? "registered" : "not registered", m_unchanged ? ", not changed" : "" );
    }
    if( !simRunning )
        m_inSim = m_installed;
}

const char* VrLayerSetup::status() const
{
    return m_process ? "running" : m_unchanged ? "unchanged" : m_installed != m_inSim ? "restart" : "idle";
}
