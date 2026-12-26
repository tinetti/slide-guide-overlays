#pragma once

// Installs and removes the OpenXR layer by running the scripts beside the exe, which ask for
// administrator rights themselves. Main thread only.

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

class VrLayerSetup
{
public:
    VrLayerSetup( const std::wstring& scriptFolder, const std::function<bool()>& readRegistered );
    ~VrLayerSetup();
    VrLayerSetup( const VrLayerSetup& ) = delete;
    VrLayerSetup& operator=( const VrLayerSetup& ) = delete;

    bool        run( bool install );        // returns at once; false while a script is running
    void        tick( bool simRunning );    // every frame
    bool        installed() const { return m_installed; }

    // "running", else "unchanged": the last script changed nothing, else "restart": iRacing was started
    // with the other registration, else "idle"
    const char* status() const;

private:
    std::wstring          m_folder;
    std::function<bool()> m_readRegistered;
    HANDLE                m_process = NULL;
    bool                  m_installed = false;
    bool                  m_inSim = false;      // the registration iRacing was started with
    bool                  m_unchanged = false;
};
