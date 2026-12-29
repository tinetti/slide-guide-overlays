#pragma once

#include <windows.h>
#include <d3d11_4.h>
#include <wrl.h>
#include "VrShared.h"

// Placement of the overlay's quad in VR (see VrSharedHeader for the coordinate conventions)
struct VrPlacement
{
    float posX = 0.0f;
    float posY = -0.25f;
    float posZ = -0.6f;
    float yawDeg = 0.0f;
    float pitchDeg = 20.0f;
    float widthM = 0.4f;
    float heightM = 0.0f;  // <= 0: follow the shape of the saved row
};

// Publishes one overlay's rendered frames to the OpenXR API layer (xr_layer/) through its slot in a
// named file mapping and two named shared D3D11 textures (double buffered, see VrShared.h).
// Only one publisher can use a slot at a time.
class VrPublisher
{
public:

    explicit VrPublisher( int slot );
    ~VrPublisher();

    bool isValid() const { return m_header != nullptr; }

    // False if the layer in iRacing holds shared memory from an older version, which ends before this slot. It does until
    // iRacing is started again.
    static bool hasSlot( int slot );

    // Copy 'src' (B8G8R8A8_UNORM, w x h, created on 'device') into a shared texture.
    // Call after all drawing for the frame is finished and before Present().
    void publish( ID3D11Device* device, ID3D11Texture2D* src, int w, int h, const VrPlacement& placement );

private:

    bool recreateTextures( ID3D11Device* device, int w, int h );
    void releaseTextures();
    void printStats();

    const int       m_slot;
    HANDLE          m_mapping = NULL;
    void*           m_base = nullptr;    // start of the mapping
    VrSharedHeader* m_header = nullptr;  // our slot in it
    int             m_texWidth = 0;
    int             m_texHeight = 0;

    Microsoft::WRL::ComPtr<ID3D11Device>        m_device;
    Microsoft::WRL::ComPtr<ID3D11Query>         m_copyDone;  // event query issued after each copy
    Microsoft::WRL::ComPtr<ID3D11Texture2D>     m_tex[2];
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex>     m_mutex[2];
    HANDLE          m_texHandle[2] = { NULL, NULL };
    int             m_latest = -1;   // texture last published to the layer
    int             m_pending = -1;  // texture copied into, waiting for the GPU to finish

    // Stats, printed every StatsIntervalMs
    static const ULONGLONG StatsIntervalMs = 30000;
    ULONGLONG       m_statsStartMs = 0;
    unsigned        m_statCalls = 0;
    unsigned        m_statPublished = 0;
    unsigned        m_statGpuBusy = 0;    // previous copy not finished on the GPU yet
    unsigned        m_statMutexBusy = 0;  // layer held the texture we wanted to write
};
