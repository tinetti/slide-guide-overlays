#pragma once

// Installs and removes the OpenXR layer. The app starts itself for that, because asking for administrator
// rights blocks until the user answers: a first process asks, and a second one with the rights writes to
// the registry. Main thread only.

#include <functional>
#include <string>
#include <windows.h>

struct VrLayerEntry
{
    std::wstring name;              // path of a layer's manifest
    DWORD        type, value;       // REG_DWORD 0 is enabled
};

// Whether this registry value is our layer, enabled, and its file is there
bool vrLayerEntryCounts( const VrLayerEntry& e, const std::function<bool(const std::wstring&)>& fileExists );

// Reads the registry
bool vrLayerRegistered();

// How the app finds that out. Only a dev build takes a fixed answer from SLIDE_GUIDE_TEST_VR_LAYER, "1" or "0", so that
// the smoke tests don't depend on the PC.
std::function<bool()> vrLayerReader( const std::string& appVersion, const std::string& testValue );

// Registers this manifest in machine (HKLM) instead of our layer in any other folder, or removes every
// registration of our layer from machine and user (HKCU). False if anything failed.
bool vrLayerWrite( HKEY machine, HKEY user, const std::wstring& manifest, bool install );

// Starts the first process. NULL if that failed.
HANDLE vrLayerLaunch( bool install );

// What those processes do. False if the app wasn't started for that.
bool vrLayerCommandLine( int& exitCode );

class VrLayerSetup
{
public:
    VrLayerSetup( const std::function<HANDLE(bool install)>& launch, const std::function<bool()>& readRegistered );
    ~VrLayerSetup();
    VrLayerSetup( const VrLayerSetup& ) = delete;
    VrLayerSetup& operator=( const VrLayerSetup& ) = delete;

    bool        run( bool install );        // returns at once; false while a process is running
    void        tick( bool simRunning );    // every frame
    bool        installed() const { return m_installed; }

    // "running", else "unchanged": the last process changed nothing, else "restart": iRacing was started
    // with the other registration, else "idle"
    const char* status() const;

private:
    std::function<HANDLE(bool)> m_launch;
    std::function<bool()>       m_readRegistered;
    HANDLE                      m_process = NULL;
    bool                        m_installed = false;
    bool                        m_inSim = false;      // the registration iRacing was started with
    bool                        m_unchanged = false;
};
