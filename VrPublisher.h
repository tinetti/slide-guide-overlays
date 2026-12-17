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
    float widthM = 0.3f;
    float heightM = 0.0f;  // <= 0: follow the overlay window's aspect ratio
};

// Publishes one overlay's rendered frames to the OpenXR API layer (xr_layer/) through a named
// file mapping and a named shared D3D11 texture. Only one publisher can exist per process.
class VrPublisher
{
public:

    VrPublisher();
    ~VrPublisher();

    bool isValid() const { return m_header != nullptr; }

    // Copy 'src' (B8G8R8A8_UNORM, w x h, created on 'device') into the shared texture.
    // Call after all drawing for the frame is finished and before Present().
    void publish( ID3D11Device* device, ID3D11Texture2D* src, int w, int h, const VrPlacement& placement );

private:

    bool recreateTexture( ID3D11Device* device, int w, int h );

    HANDLE          m_mapping = NULL;
    VrSharedHeader* m_header = nullptr;
    HANDLE          m_texHandle = NULL;
    int             m_texWidth = 0;
    int             m_texHeight = 0;

    Microsoft::WRL::ComPtr<ID3D11Device>        m_device;
    Microsoft::WRL::ComPtr<ID3D11Texture2D>     m_tex;
    Microsoft::WRL::ComPtr<IDXGIKeyedMutex>     m_mutex;
};
