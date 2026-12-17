#pragma once

// Protocol shared between the overlay exe (producer) and the OpenXR API layer DLL that is
// loaded into iRacing (consumer). Kept free of any project headers so both sides can include it.
//
// The exe owns a named file mapping holding a VrSharedHeader, plus a named, NT-handle-shared
// D3D11 texture (B8G8R8A8_UNORM, premultiplied alpha, guarded by a keyed mutex using key 0).
// Each frame the exe copies its rendered overlay into the texture and bumps frameSeq. The layer
// copies the texture into an XrSwapchain and submits it as a quad layer in iRacing's LOCAL space.

#include <stdint.h>

#define VR_SHARED_MAPPING_NAME   L"Local\\SlideGuideOverlaysVR"
#define VR_SHARED_MAGIC          0x52565347u   // 'GSVR'
#define VR_SHARED_VERSION        1u
#define VR_SHARED_TEXNAME_LEN    96

#pragma pack(push, 8)
struct VrSharedHeader
{
    uint32_t magic;
    uint32_t version;

    volatile uint64_t heartbeatMs;   // GetTickCount64() of the producer's last update; stale => hide
    volatile uint32_t frameSeq;      // bumped after each new frame is copied into the texture
    volatile uint32_t textureGen;    // bumped whenever the texture is recreated (e.g. resize)

    // Valid for the current textureGen
    uint32_t texWidth;
    uint32_t texHeight;
    wchar_t  texName[VR_SHARED_TEXNAME_LEN];  // for ID3D11Device1::OpenSharedResourceByName

    // Placement, re-read by the layer every frame. Meters/degrees in the app's LOCAL reference
    // space: +x right, +y up, -z forward, origin at the recentered head position.
    uint32_t visible;
    float    posX, posY, posZ;
    float    yawDeg;     // rotation about +y; positive turns the panel's face toward +x (use it for a panel placed to your left)
    float    pitchDeg;   // positive tilts the top of the panel away from you, so a panel below eye level faces up at you
    float    widthM;     // panel width

    // Added after v1 shipped; fields are only ever appended (an older layer just ignores them),
    // and the exe sizes the mapping VR_SHARED_MAPPING_SIZE so newer layers can always map it.
    float    heightM;    // panel height; <= 0 means follow the texture's aspect ratio
};
#pragma pack(pop)

#define VR_SHARED_MAPPING_SIZE 4096
static_assert( sizeof(VrSharedHeader) <= VR_SHARED_MAPPING_SIZE, "VrSharedHeader outgrew the mapping" );
