#pragma once

// Protocol shared between the overlay exe (producer) and the OpenXR API layer DLL that is
// loaded into iRacing (consumer). Kept free of any project headers so both sides can include it.
//
// The exe owns a named file mapping with VR_SHARED_SLOTS slots, one for each overlay in VR. A slot
// is a VrSharedHeader, plus two named, NT-handle-shared D3D11 textures (B8G8R8A8_UNORM, premultiplied
// alpha, each guarded by a keyed mutex using key 0). The exe copies a rendered overlay into one texture,
// waits (without blocking) for that copy to finish on the GPU, then publishes it via latestTex and
// frameSeq. The layer copies the latest texture into an XrSwapchain and submits it as a quad layer in
// iRacing's LOCAL space.
//
// The exe and the layer can be different builds. Slot 0 is where the only header used to be: an older
// layer shows just that one, and an older exe leaves the other slots empty. The first four are where the
// slots were when there were no more: only stacks use them, so a layer from then shows every stack. The
// mapping lives as long as anyone holds it, so after an update of the exe, iRacing's layer can still hold
// one of an old size. Both sides map what there is (vrMap()) and never touch a slot beyond that.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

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

    // Double buffering (added after heightM). The producer writes into the texture that is not
    // the latest one and only publishes it (latestTex, then frameSeq) once its GPU copy has
    // finished, so the layer never makes iRacing's GPU wait on the producer's work. Valid only
    // while bufferedGen == textureGen: an older producer bumps textureGen without touching these,
    // and must then be treated as single-buffered (texName only, the layer copies whenever
    // frameSeq changes).
    wchar_t  texName2[VR_SHARED_TEXNAME_LEN];  // second texture, same size and format as texName
    volatile uint32_t latestTex;     // 0 => texName, 1 => texName2 holds frame frameSeq
    volatile uint32_t bufferedGen;   // == textureGen when texName2 / latestTex are valid
};
#pragma pack(pop)

#define VR_SHARED_MAPPING_SIZE      12288    // whole pages
#define VR_SHARED_MAPPING_SIZE_8    8192     // of builds with eight slots
#define VR_SHARED_OLD_MAPPING_SIZE  4096     // of builds with four
#define VR_SHARED_SLOTS             9
#define VR_SHARED_STACK_SLOTS       4        // the first ones
#define VR_SHARED_SLOT_STRIDE       1024     // never change: other builds look for the slots there
#define VR_SHARED_STALE_MS          1000

// A live widget that floats has one of its own
#define VR_SLOT_CORNER_LIST         4
#define VR_SLOT_CORNER_MARKER_LEFT  5
#define VR_SLOT_CORNER_MARKER_RIGHT 6
#define VR_SLOT_REFERENCE_SIDE      7
#define VR_SLOT_CORNER_TIME         8

static_assert( sizeof(VrSharedHeader) <= VR_SHARED_SLOT_STRIDE, "VrSharedHeader outgrew its slot" );
static_assert( VR_SHARED_SLOTS * VR_SHARED_SLOT_STRIDE <= VR_SHARED_MAPPING_SIZE, "The slots outgrew the mapping" );
static_assert( VR_SHARED_STACK_SLOTS * VR_SHARED_SLOT_STRIDE <= VR_SHARED_OLD_MAPPING_SIZE, "Every mapping must have the slots for stacks" );

// Fields are only ever appended (then update the size): these must stay where other builds expect them
static_assert( offsetof(VrSharedHeader, heartbeatMs) == 8 && offsetof(VrSharedHeader, texName) == 32 &&
               offsetof(VrSharedHeader, visible) == 224 && offsetof(VrSharedHeader, heightM) == 252 &&
               offsetof(VrSharedHeader, latestTex) == 448 && offsetof(VrSharedHeader, bufferedGen) == 452 &&
               sizeof(VrSharedHeader) == 456, "The layout of VrSharedHeader changed" );

// base = start of the mapping, slot = 0 to VR_SHARED_SLOTS - 1
inline VrSharedHeader* vrSlot( void* base, int slot )
{
    return (VrSharedHeader*)((char*)base + slot * VR_SHARED_SLOT_STRIDE);
}

inline const VrSharedHeader* vrSlot( const void* base, int slot )
{
    return (const VrSharedHeader*)((const char*)base + slot * VR_SHARED_SLOT_STRIDE);
}

// How many slots there are in a mapping of this size
inline int vrMappedSlots( size_t bytes )
{
    return bytes < VR_SHARED_SLOTS * VR_SHARED_SLOT_STRIDE ? (int)(bytes / VR_SHARED_SLOT_STRIDE) : VR_SHARED_SLOTS;
}

// Maps all slots, or those that an older mapping has. map( bytes ): MapViewOfFile() for so many bytes, which fails if there
// are fewer. NULL if all fail. slots: how many are mapped.
template<class Map> void* vrMap( const Map& map, int& slots )
{
    const size_t sizes[] = { VR_SHARED_MAPPING_SIZE, VR_SHARED_MAPPING_SIZE_8, VR_SHARED_OLD_MAPPING_SIZE };
    for( const size_t bytes : sizes )
    {
        slots = vrMappedSlots( bytes );
        if( void* base = map( bytes ) )
            return base;
    }
    slots = 0;
    return nullptr;
}

// The slot of a live widget (its id in Layout.h) while it floats, -1 for an unknown one
inline int vrSlotOf( const char* widget )
{
    return !strcmp( widget, "cornerList" )        ? VR_SLOT_CORNER_LIST
         : !strcmp( widget, "cornerMarkerLeft" )  ? VR_SLOT_CORNER_MARKER_LEFT
         : !strcmp( widget, "cornerMarkerRight" ) ? VR_SLOT_CORNER_MARKER_RIGHT
         : !strcmp( widget, "referenceSide" )     ? VR_SLOT_REFERENCE_SIDE
         : !strcmp( widget, "cornerTime" )        ? VR_SLOT_CORNER_TIME
         : -1;
}

// The lowest slot for a stack with panels that isn't in use (bit n = slot n), -1 if there is none
inline int vrFreeSlot( uint32_t used )
{
    for( int slot = 0; slot < VR_SHARED_STACK_SLOTS; ++slot )
        if( !(used & (1u << slot)) )
            return slot;
    return -1;
}

// False for a slot that was never used, that the exe hid, or that a crash or exit left behind
inline bool vrSlotShowing( const VrSharedHeader& h, uint64_t nowMs )
{
    const uint64_t beat = h.heartbeatMs;    // read once: the exe can update it at any time, also after nowMs was taken
    return h.magic == VR_SHARED_MAGIC && h.version == VR_SHARED_VERSION && h.visible && beat != 0 &&
           (beat >= nowMs || nowMs - beat <= VR_SHARED_STALE_MS);
}

// How many of the wanted quads fit in a frame next to iRacing's own layers
inline int vrQuadRoom( uint32_t appLayers, uint32_t maxLayers, int wanted )
{
    if( wanted <= 0 || appLayers >= maxLayers )
        return 0;
    const uint32_t room = maxLayers - appLayers;
    return room < (uint32_t)wanted ? (int)room : wanted;
}
