#include <stdio.h>
#include <vector>
#include "VrLayerSetup.h"

bool vrLayerEntryCounts( const VrLayerEntry& e, const std::function<bool(const std::wstring&)>& fileExists )
{
    static const std::wstring file = L"XR_APILAYER_slideguide_overlay.json";
    return e.type == REG_DWORD && e.value == 0 &&
           e.name.size() >= file.size() && _wcsicmp( e.name.c_str() + e.name.size() - file.size(), file.c_str() ) == 0 &&
           fileExists( e.name );
}

bool vrLayerRegistered()
{
    HKEY key;
    if( RegOpenKeyExW( HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit", 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key ) != ERROR_SUCCESS )
        return false;

    const auto fileExists = []( const std::wstring& path )
    {
        const DWORD a = GetFileAttributesW( path.c_str() );
        return a != INVALID_FILE_ATTRIBUTES && !( a & FILE_ATTRIBUTE_DIRECTORY );
    };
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

VrLayerSetup::VrLayerSetup( const std::wstring& scriptFolder, const std::function<bool()>& readRegistered )
    : m_folder( scriptFolder ), m_readRegistered( readRegistered )
{
    m_installed = m_inSim = m_readRegistered();
}

VrLayerSetup::~VrLayerSetup()
{
    if( m_process )
        CloseHandle( m_process );  // a script that still runs finishes by itself
}

bool VrLayerSetup::run( bool install )
{
    if( m_process )
        return false;
    m_unchanged = true;  // until the registration has changed

    wchar_t system[MAX_PATH];
    const UINT n = GetSystemDirectoryW( system, MAX_PATH );
    if( n == 0 || n >= MAX_PATH )
        return true;
    const std::wstring exe = std::wstring( system ) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring cmd = L"\"" + exe + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + m_folder +
                       (install ? L"\\install-vr-layer.ps1\"" : L"\\uninstall-vr-layer.ps1\"");

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if( !CreateProcessW( exe.c_str(), &cmd[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi ) )
    {
        printf( "VR layer: could not start PowerShell (error %lu)\n", GetLastError() );
        return true;
    }
    CloseHandle( pi.hThread );
    m_process = pi.hProcess;
    return true;
}

void VrLayerSetup::tick( bool simRunning )
{
    if( m_process && WaitForSingleObject( m_process, 0 ) != WAIT_TIMEOUT )
    {
        CloseHandle( m_process );
        m_process = NULL;
        // Not the exit code: the script doesn't pass on a failure of its elevated half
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
