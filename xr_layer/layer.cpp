/*
OpenXR API layer that draws slide-guide-overlays' stacks of panels inside iRacing's VR view.

The OpenXR loader puts this DLL between iRacing and whatever OpenXR runtime is active (SteamVR,
Oculus/Meta, WMR, Pimax, Varjo...). The layer only does anything inside iRacing and only for
D3D11 sessions; everywhere else it just forwards calls. Each xrEndFrame it copies the texture of
each stack shared by slide-guide-overlays.exe (see VrShared.h) into a swapchain of its own and
appends a quad layer for each, placed in the app's LOCAL reference space, to the frame.
*/

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <wrl.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include <mutex>
#include <vector>

#define XR_NO_PROTOTYPES
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include "../openxr/openxr.h"
#include "../openxr/openxr_platform.h"
#include "../openxr/openxr_loader_negotiation.h"

#include "../VrShared.h"

using Microsoft::WRL::ComPtr;

#define LAYER_NAME "XR_APILAYER_slideguide_overlay"

// ---------------------------------------------------------------------------------------------
// Logging (only inside iRacing): %TEMP%\slide-guide-xr-layer.log, rewritten each time iRacing starts
// ---------------------------------------------------------------------------------------------

static FILE* g_log = nullptr;

static void logf( const char* fmt, ... )
{
    char buf[1024];
    va_list args;
    va_start( args, fmt );
    vsnprintf( buf, sizeof(buf), fmt, args );
    va_end( args );

    OutputDebugStringA( "[slide-guide-xr] " );
    OutputDebugStringA( buf );
    OutputDebugStringA( "\n" );
    if( g_log )
    {
        SYSTEMTIME t;
        GetLocalTime( &t );
        fprintf( g_log, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, buf );
        fflush( g_log );
    }
}

static void openLog()
{
    if( g_log )
        return;
    wchar_t path[MAX_PATH];
    if( GetTempPathW( MAX_PATH, path ) )
    {
        wcsncat( path, L"slide-guide-xr-layer.log", MAX_PATH - wcslen(path) - 1 );
        g_log = _wfopen( path, L"w" );
    }
}

// Only act inside iRacing (iRacingSim64DX11.exe); every other OpenXR app gets a pure pass-through
static bool isIracingProcess()
{
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW( NULL, path, MAX_PATH );
    const wchar_t* base = wcsrchr( path, L'\\' );
    base = base ? base + 1 : path;
    return _wcsnicmp( base, L"iRacingSim", 10 ) == 0;
}

// ---------------------------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------------------------

static std::mutex                   g_lock;
static bool                         g_active = false;
static XrInstance                   g_instance = XR_NULL_HANDLE;

static PFN_xrGetInstanceProcAddr            next_xrGetInstanceProcAddr = nullptr;
static PFN_xrDestroyInstance                next_xrDestroyInstance = nullptr;
static PFN_xrCreateSession                  next_xrCreateSession = nullptr;
static PFN_xrDestroySession                 next_xrDestroySession = nullptr;
static PFN_xrEndFrame                       next_xrEndFrame = nullptr;
static PFN_xrGetSystemProperties            next_xrGetSystemProperties = nullptr;
static PFN_xrCreateReferenceSpace           next_xrCreateReferenceSpace = nullptr;
static PFN_xrDestroySpace                   next_xrDestroySpace = nullptr;
static PFN_xrEnumerateSwapchainFormats      next_xrEnumerateSwapchainFormats = nullptr;
static PFN_xrCreateSwapchain                next_xrCreateSwapchain = nullptr;
static PFN_xrDestroySwapchain               next_xrDestroySwapchain = nullptr;
static PFN_xrEnumerateSwapchainImages       next_xrEnumerateSwapchainImages = nullptr;
static PFN_xrAcquireSwapchainImage          next_xrAcquireSwapchainImage = nullptr;
static PFN_xrWaitSwapchainImage             next_xrWaitSwapchainImage = nullptr;
static PFN_xrReleaseSwapchainImage          next_xrReleaseSwapchainImage = nullptr;

// One overlay's picture: its slot in the shared memory and what we show of it
struct SlotState
{
    XrSwapchain                     swapchain = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageD3D11KHR> images;
    uint32_t                        swapWidth = 0;
    uint32_t                        swapHeight = 0;
    bool                            hasImage = false;   // a frame has been released into the swapchain
    int                             acquiredIdx = -1;   // swapchain image acquired but not yet released
    bool                            imageReady = false; // ...and xrWaitSwapchainImage succeeded on it
    ULONGLONG                       nextSwapchainAttemptMs = 0;  // after an error

    // Producer side
    uint32_t                        openedGen = 0;
    uint32_t                        lastSeq = 0;
    bool                            buffered = false;   // producer double buffers (see VrShared.h)
    uint32_t                        texWidth = 0;
    uint32_t                        texHeight = 0;
    ComPtr<ID3D11Texture2D>         sharedTex[2];
    ComPtr<IDXGIKeyedMutex>         sharedMutex[2];

    bool                            loggedWaitError = false;
    bool                            loggedSwapchainError = false;
};

struct SessionState
{
    XrSession                       session = XR_NULL_HANDLE;
    ComPtr<ID3D11Device1>           device;
    ComPtr<ID3D11DeviceContext>     context;
    XrSpace                         space = XR_NULL_HANDLE;
    uint32_t                        maxLayers = 16;
    int64_t                         swapFormat = 0;
    bool                            failed = false;     // no usable swapchain format; stop trying

    HANDLE                          mapping = NULL;
    const void*                     base = nullptr;     // start of the mapping, read only
    int                             mappedSlots = 0;    // in it: fewer than VR_SHARED_SLOTS if an older exe made it
    ULONGLONG                       nextMapAttemptMs = 0;

    SlotState                       slots[VR_SHARED_SLOTS];

    bool                            loggedFirstSubmit = false;
};

static SessionState g_s;

static int slotNo( const SlotState& s )  // for the log
{
    return (int)(&s - g_s.slots);
}

// ---------------------------------------------------------------------------------------------
// Timing stats, logged every StatsIntervalMs while a session exists, so a log from a slow PC
// shows whether the layer itself costs iRacing time (compare with the exe not running).
// ---------------------------------------------------------------------------------------------

struct Stats
{
    ULONGLONG   startMs = 0;
    uint32_t    frames = 0;
    uint32_t    quads = 0;          // of all slots together, like the counts below
    uint32_t    copied = 0;
    uint32_t    imageNotReady = 0;  // xrWaitSwapchainImage timed out; retried next frame
    uint32_t    imageError = 0;     // acquire/wait/release failed
    uint32_t    texBusy = 0;        // the exe held the shared texture
    uint32_t    raced = 0;          // the exe published a newer frame while we were acquiring
    double      ourUs = 0, ourMaxUs = 0;        // our own work in xrEndFrame
    double      nextUs = 0, nextMaxUs = 0;      // the runtime's xrEndFrame (with our quads, if any)
};

static const ULONGLONG StatsIntervalMs = 10000;
static Stats g_stats;
static double g_qpcToUs = 0;

static double nowUs()
{
    if( g_qpcToUs == 0 )
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency( &f );
        g_qpcToUs = 1e6 / (double)f.QuadPart;
    }
    LARGE_INTEGER t;
    QueryPerformanceCounter( &t );
    return (double)t.QuadPart * g_qpcToUs;
}

static void logStats()
{
    const ULONGLONG now = GetTickCount64();
    if( !g_stats.startMs )
        g_stats.startMs = now;
    if( now - g_stats.startMs < StatsIntervalMs )
        return;

    const double secs = (now - g_stats.startMs) / 1000.0;
    const double n = g_stats.frames ? (double)g_stats.frames : 1.0;
    logf( "stats %.1fs: %.1f frames/s, %.2f quads/frame, overlay frames copied %u | skipped: image not ready %u, image error %u, texture busy %u, raced %u"
          " | layer avg %.0fus max %.0fus | runtime xrEndFrame avg %.0fus max %.0fus",
          secs, g_stats.frames / secs, g_stats.quads / n, g_stats.copied, g_stats.imageNotReady, g_stats.imageError, g_stats.texBusy, g_stats.raced,
          g_stats.ourUs / n, g_stats.ourMaxUs, g_stats.nextUs / n, g_stats.nextMaxUs );
    g_stats = Stats();
    g_stats.startMs = now;
}

static void destroySwapchain( SlotState& s )
{
    if( s.swapchain != XR_NULL_HANDLE )
        next_xrDestroySwapchain( s.swapchain );
    s.swapchain = XR_NULL_HANDLE;
    s.images.clear();
    s.swapWidth = s.swapHeight = 0;
    s.hasImage = false;
    s.acquiredIdx = -1;
    s.imageReady = false;
}

static void releaseSharedTextures( SlotState& s )
{
    for( int i = 0; i < 2; ++i )
    {
        s.sharedMutex[i].Reset();
        s.sharedTex[i].Reset();
    }
}

static void resetSessionState()
{
    for( SlotState& s : g_s.slots )
    {
        destroySwapchain( s );
        releaseSharedTextures( s );
    }
    if( g_s.space != XR_NULL_HANDLE )
        next_xrDestroySpace( g_s.space );
    if( g_s.base )
        UnmapViewOfFile( g_s.base );
    if( g_s.mapping )
        CloseHandle( g_s.mapping );
    g_s = SessionState();
    g_stats = Stats();
}

// ---------------------------------------------------------------------------------------------
// Frame preparation. An error in one slot leaves the others alone.
// ---------------------------------------------------------------------------------------------

static bool openMapping()
{
    if( g_s.base )
        return true;

    const ULONGLONG now = GetTickCount64();
    if( now < g_s.nextMapAttemptMs )
        return false;
    g_s.nextMapAttemptMs = now + 1000;  // the exe may not be running; don't retry every frame

    g_s.mapping = OpenFileMappingW( FILE_MAP_READ, FALSE, VR_SHARED_MAPPING_NAME );
    if( !g_s.mapping )
        return false;
    g_s.base = vrMap( []( size_t bytes ) { return MapViewOfFile( g_s.mapping, FILE_MAP_READ, 0, 0, bytes ); }, g_s.mappedSlots );
    if( !g_s.base )
    {
        CloseHandle( g_s.mapping );
        g_s.mapping = NULL;
        return false;
    }
    logf( "connected to slide-guide-overlays shared memory (multi-stack layer: %d slots)", g_s.mappedSlots );
    return true;
}

// After an error it isn't tried again for a second, and until then this returns false
static bool createSwapchain( SlotState& s, uint32_t w, uint32_t h )
{
    destroySwapchain( s );

    const ULONGLONG now = GetTickCount64();
    if( now < s.nextSwapchainAttemptMs )
        return false;

    if( g_s.swapFormat == 0 )
    {
        uint32_t n = 0;
        next_xrEnumerateSwapchainFormats( g_s.session, 0, &n, nullptr );
        std::vector<int64_t> formats( n );
        next_xrEnumerateSwapchainFormats( g_s.session, n, &n, formats.data() );

        // Our texture is B8G8R8A8_UNORM holding sRGB-encoded colors. Copying it into an _SRGB
        // swapchain image (same typeless family, so CopyResource is legal) makes the compositor
        // decode it correctly; plain UNORM works too but looks a little washed out.
        const int64_t preferred[] = { DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_TYPELESS };
        for( int64_t p : preferred )
        {
            for( int64_t f : formats )
                if( f == p ) { g_s.swapFormat = f; break; }
            if( g_s.swapFormat )
                break;
        }
        if( !g_s.swapFormat )
        {
            logf( "runtime offers no B8G8R8A8 swapchain format (%u formats); VR overlay disabled", n );
            g_s.failed = true;
            return false;
        }
        logf( "using swapchain format %lld", (long long)g_s.swapFormat );
    }

    XrSwapchainCreateInfo ci = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = g_s.swapFormat;
    ci.sampleCount = 1;
    ci.width = w;
    ci.height = h;
    ci.faceCount = 1;
    ci.arraySize = 1;
    ci.mipCount = 1;
    XrResult r = next_xrCreateSwapchain( g_s.session, &ci, &s.swapchain );
    if( XR_FAILED(r) )
    {
        if( !s.loggedSwapchainError )  // retried every second
            logf( "slot %d: xrCreateSwapchain(%ux%u) failed: %d", slotNo( s ), w, h, (int)r );
        s.loggedSwapchainError = true;
        s.swapchain = XR_NULL_HANDLE;
        s.nextSwapchainAttemptMs = now + 1000;
        return false;
    }

    s.loggedSwapchainError = false;

    uint32_t n = 0;
    next_xrEnumerateSwapchainImages( s.swapchain, 0, &n, nullptr );
    s.images.assign( n, { XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR } );
    next_xrEnumerateSwapchainImages( s.swapchain, n, &n, (XrSwapchainImageBaseHeader*)s.images.data() );

    s.swapWidth = w;
    s.swapHeight = h;
    logf( "slot %d: created %ux%u swapchain with %u images", slotNo( s ), w, h, n );
    return true;
}

static bool openOneTexture( SlotState& s, const volatile wchar_t* srcName, int i )
{
    wchar_t name[VR_SHARED_TEXNAME_LEN];
    memcpy( name, (const void*)srcName, sizeof(name) );
    name[VR_SHARED_TEXNAME_LEN-1] = 0;

    HRESULT hr = g_s.device->OpenSharedResourceByName( name, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, IID_PPV_ARGS(&s.sharedTex[i]) );
    if( FAILED(hr) || FAILED(s.sharedTex[i].As( &s.sharedMutex[i] )) )
    {
        logf( "slot %d: could not open shared texture (hr=0x%08X); is iRacing on the same GPU as slide-guide-overlays?", slotNo( s ), (unsigned)hr );
        return false;
    }
    return true;
}

static bool openSharedTexture( SlotState& s, const VrSharedHeader* h, uint32_t gen )
{
    releaseSharedTextures( s );
    s.openedGen = gen;

    const uint32_t w = h->texWidth, hh = h->texHeight;
    s.buffered = h->bufferedGen == gen && h->texName2[0] != 0;

    if( !openOneTexture( s, h->texName, 0 ) || (s.buffered && !openOneTexture( s, h->texName2, 1 )) )
    {
        releaseSharedTextures( s );
        return false;
    }

    D3D11_TEXTURE2D_DESC desc;
    s.sharedTex[0]->GetDesc( &desc );
    if( desc.Width != w || desc.Height != hh )
        logf( "slot %d: shared texture size %ux%u differs from header %ux%u", slotNo( s ), desc.Width, desc.Height, w, hh );
    s.texWidth = desc.Width;
    s.texHeight = desc.Height;

    // Wait for the exe to publish a frame written into the new texture(s) before copying
    s.hasImage = false;
    s.lastSeq = h->frameSeq;

    if( desc.Width != s.swapWidth || desc.Height != s.swapHeight )
        if( !createSwapchain( s, desc.Width, desc.Height ) )
            return false;

    logf( "slot %d: opened shared texture %ux%u (generation %u, %s)", slotNo( s ), desc.Width, desc.Height, gen, s.buffered ? "double buffered" : "single buffered, older exe" );
    return true;
}

// Copies the exe's latest frame (frameSeq 'seq') into the swapchain. Runs on iRacing's render
// thread, so nothing here may wait: whatever isn't ready is retried on the next frame, and the
// quad keeps showing the last frame released into the swapchain. The exception is waitNs, what
// is left of the time that all slots together may wait for the runtime in this frame.
static void copyLatestFrame( SlotState& s, const VrSharedHeader* h, uint32_t seq, XrDuration& waitNs )
{
    // 1. A swapchain image to write into. It stays acquired across frames until we can use it.
    if( s.acquiredIdx < 0 )
    {
        uint32_t idx = 0;
        XrSwapchainImageAcquireInfo ai = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
        if( XR_FAILED(next_xrAcquireSwapchainImage( s.swapchain, &ai, &idx )) || idx >= s.images.size() )
        {
            g_stats.imageError++;
            return;
        }
        s.acquiredIdx = (int)idx;
        s.imageReady = false;
    }
    if( !s.imageReady )
    {
        XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
        wi.timeout = waitNs;  // the image is normally free long before we come back to it
        const double t0 = nowUs();
        const XrResult r = next_xrWaitSwapchainImage( s.swapchain, &wi );
        waitNs = std::max<XrDuration>( 0, waitNs - (XrDuration)((nowUs() - t0) * 1000) );
        if( r == XR_TIMEOUT_EXPIRED )
        {
            waitNs = 0;
            g_stats.imageNotReady++;
            return;
        }
        if( XR_FAILED(r) )
        {
            if( !s.loggedWaitError )
                logf( "slot %d: xrWaitSwapchainImage failed: %d; recreating swapchain", slotNo( s ), (int)r );
            s.loggedWaitError = true;
            g_stats.imageError++;
            destroySwapchain( s );
            s.nextSwapchainAttemptMs = GetTickCount64() + 1000;
            return;
        }
        s.imageReady = true;
    }

    // 2. The exe's texture. Timeout 0, and in double-buffered mode the exe only publishes a
    // texture once its GPU work on it is done, so iRacing's GPU never waits on the exe.
    const int t = s.buffered ? (int)(h->latestTex & 1) : 0;
    if( s.sharedMutex[t]->AcquireSync( 0, 0 ) != S_OK )
    {
        g_stats.texBusy++;
        return;
    }
    if( s.buffered && h->frameSeq != seq )
    {
        // The exe published a newer frame meanwhile, so it may have rewritten texture t too
        s.sharedMutex[t]->ReleaseSync( 0 );
        g_stats.raced++;
        return;
    }
    g_s.context->CopyResource( s.images[s.acquiredIdx].texture, s.sharedTex[t].Get() );
    s.sharedMutex[t]->ReleaseSync( 0 );

    XrSwapchainImageReleaseInfo ri = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    const bool released = XR_SUCCEEDED(next_xrReleaseSwapchainImage( s.swapchain, &ri ));
    s.acquiredIdx = -1;
    s.imageReady = false;
    if( !released )
    {
        g_stats.imageError++;
        return;
    }
    s.hasImage = true;
    s.lastSeq = seq;
    g_stats.copied++;
}

// Returns true when the slot's swapchain holds a frame that should be shown. A slot that isn't
// showing keeps its swapchain, so that it can return without delay.
static bool prepareSlot( SlotState& s, const VrSharedHeader* h, ULONGLONG nowMs, XrDuration& waitNs )
{
    if( !vrSlotShowing( *h, nowMs ) )  // the exe hid it, or isn't running anymore
        return false;

    const uint32_t gen = h->textureGen;
    MemoryBarrier();
    if( gen == 0 )
        return false;
    if( gen != s.openedGen && !openSharedTexture( s, h, gen ) )
        return false;
    if( !s.sharedTex[0] )
        return false;
    if( s.swapchain == XR_NULL_HANDLE && !createSwapchain( s, s.texWidth, s.texHeight ) )
        return false;

    const uint32_t seq = h->frameSeq;
    MemoryBarrier();
    if( seq != s.lastSeq )
        copyLatestFrame( s, h, seq, waitNs );

    return s.hasImage;
}

static XrQuaternionf placementOrientation( float yawDeg, float pitchDeg )
{
    const float d2r = 3.14159265f / 180.0f;
    const float y = yawDeg * d2r * 0.5f;
    const float p = -pitchDeg * d2r * 0.5f;  // negative rotation about +x tilts the top away
    // q = qYaw(about +y) * qPitch(about +x)
    XrQuaternionf q;
    q.w = cosf(y) * cosf(p);
    q.x = cosf(y) * sinf(p);
    q.y = sinf(y) * cosf(p);
    q.z = -sinf(y) * sinf(p);
    return q;
}

static XrCompositionLayerQuad makeQuad( const SlotState& s, const VrSharedHeader* h )
{
    XrCompositionLayerQuad quad = { XR_TYPE_COMPOSITION_LAYER_QUAD };
    quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // texture alpha is premultiplied (the default)
    quad.space = g_s.space;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = s.swapchain;
    quad.subImage.imageRect.offset = { 0, 0 };
    quad.subImage.imageRect.extent = { (int32_t)s.swapWidth, (int32_t)s.swapHeight };
    quad.subImage.imageArrayIndex = 0;
    quad.pose.orientation = placementOrientation( h->yawDeg, h->pitchDeg );
    quad.pose.position = { h->posX, h->posY, h->posZ };
    const float widthM = h->widthM > 0.01f ? h->widthM : 0.3f;
    const float heightM = h->heightM > 0.01f ? h->heightM : widthM * (float)s.swapHeight / (float)s.swapWidth;
    quad.size = { widthM, heightM };
    return quad;
}

// The quads of all slots that are showing, in slot order. Slots beyond the room that the runtime
// has for layers cost no time. Returns how many there are.
static int prepareQuads( uint32_t appLayers, XrCompositionLayerQuad (&quads)[VR_SHARED_SLOTS] )
{
    if( g_s.failed || !g_s.device || g_s.space == XR_NULL_HANDLE || !openMapping() )
        return 0;

    const int room = vrQuadRoom( appLayers, g_s.maxLayers, g_s.mappedSlots );
    const ULONGLONG nowMs = GetTickCount64();
    XrDuration waitNs = 1000000;  // 1ms for all slots together
    int count = 0;
    for( int i = 0; i < g_s.mappedSlots && count < room; ++i )
    {
        const VrSharedHeader* h = vrSlot( g_s.base, i );
        if( prepareSlot( g_s.slots[i], h, nowMs, waitNs ) )
            quads[count++] = makeQuad( g_s.slots[i], h );
    }
    return count;
}

// ---------------------------------------------------------------------------------------------
// Hooked OpenXR functions
// ---------------------------------------------------------------------------------------------

static XrResult XRAPI_CALL hook_xrEndFrame( XrSession session, const XrFrameEndInfo* info )
{
    std::lock_guard<std::mutex> guard( g_lock );

    if( !g_active || session != g_s.session || !info )
        return next_xrEndFrame( session, info );

    const double t0 = nowUs();
    g_stats.frames++;

    // Not a vector: `layers` points into it
    XrCompositionLayerQuad quads[VR_SHARED_SLOTS];
    const int quadCount = prepareQuads( info->layerCount, quads );

    std::vector<const XrCompositionLayerBaseHeader*> layers;
    XrFrameEndInfo patched = *info;
    if( quadCount > 0 )
    {
        layers.reserve( info->layerCount + quadCount );
        layers.assign( info->layers, info->layers + info->layerCount );
        for( int i = 0; i < quadCount; ++i )
            layers.push_back( (const XrCompositionLayerBaseHeader*)&quads[i] );
        patched.layerCount = (uint32_t)layers.size();
        patched.layers = layers.data();
    }

    const double t1 = nowUs();
    const XrResult r = next_xrEndFrame( session, quadCount > 0 ? &patched : info );
    const double t2 = nowUs();
    g_stats.quads += quadCount;
    g_stats.ourUs += t1 - t0;  g_stats.ourMaxUs = std::max( g_stats.ourMaxUs, t1 - t0 );
    g_stats.nextUs += t2 - t1; g_stats.nextMaxUs = std::max( g_stats.nextMaxUs, t2 - t1 );
    logStats();

    if( quadCount > 0 && !g_s.loggedFirstSubmit )
    {
        logf( "first quad submitted (xrEndFrame result %d)", (int)r );
        g_s.loggedFirstSubmit = true;
    }
    return r;
}

static XrResult XRAPI_CALL hook_xrCreateSession( XrInstance instance, const XrSessionCreateInfo* info, XrSession* session )
{
    const XrResult r = next_xrCreateSession( instance, info, session );
    if( XR_FAILED(r) || !g_active )
        return r;

    std::lock_guard<std::mutex> guard( g_lock );

    const XrGraphicsBindingD3D11KHR* d3d = nullptr;
    for( const XrBaseInStructure* s = (const XrBaseInStructure*)info->next; s; s = s->next )
        if( s->type == XR_TYPE_GRAPHICS_BINDING_D3D11_KHR )
            d3d = (const XrGraphicsBindingD3D11KHR*)s;

    if( !d3d || !d3d->device )
    {
        logf( "session is not D3D11; VR overlay inactive" );
        return r;
    }

    resetSessionState();
    if( FAILED(d3d->device->QueryInterface( IID_PPV_ARGS(&g_s.device) )) )
    {
        logf( "ID3D11Device1 not available; VR overlay inactive" );
        g_s = SessionState();
        return r;
    }
    g_s.device->GetImmediateContext( &g_s.context );
    g_s.session = *session;

    XrSystemProperties props = { XR_TYPE_SYSTEM_PROPERTIES };
    if( XR_SUCCEEDED(next_xrGetSystemProperties( instance, info->systemId, &props )) )
    {
        g_s.maxLayers = props.graphicsProperties.maxLayerCount;
        logf( "system: %s (vendor 0x%X), max layers %u", props.systemName, props.vendorId, g_s.maxLayers );
    }

    XrReferenceSpaceCreateInfo sci = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    sci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    sci.poseInReferenceSpace.orientation.w = 1.0f;
    const XrResult sr = next_xrCreateReferenceSpace( *session, &sci, &g_s.space );
    if( XR_FAILED(sr) )
    {
        logf( "xrCreateReferenceSpace(LOCAL) failed: %d", (int)sr );
        g_s.space = XR_NULL_HANDLE;
    }
    else
        logf( "D3D11 session created; waiting for slide-guide-overlays" );

    return r;
}

static XrResult XRAPI_CALL hook_xrDestroySession( XrSession session )
{
    {
        std::lock_guard<std::mutex> guard( g_lock );
        if( session == g_s.session && g_s.session != XR_NULL_HANDLE )
        {
            resetSessionState();
            logf( "session destroyed" );
        }
    }
    return next_xrDestroySession( session );
}

static XrResult XRAPI_CALL hook_xrDestroyInstance( XrInstance instance )
{
    {
        std::lock_guard<std::mutex> guard( g_lock );
        if( g_s.session != XR_NULL_HANDLE )
            resetSessionState();  // the runtime frees the session's objects with the instance
        g_instance = XR_NULL_HANDLE;
    }
    return next_xrDestroyInstance( instance );
}

static XrResult XRAPI_CALL hook_xrGetInstanceProcAddr( XrInstance instance, const char* name, PFN_xrVoidFunction* function )
{
    if( !next_xrGetInstanceProcAddr )
        return XR_ERROR_HANDLE_INVALID;

    const XrResult r = next_xrGetInstanceProcAddr( instance, name, function );
    if( XR_FAILED(r) || !g_active || !name )
        return r;

    if( !strcmp( name, "xrGetInstanceProcAddr" ) ) *function = (PFN_xrVoidFunction)hook_xrGetInstanceProcAddr;
    else if( !strcmp( name, "xrEndFrame" ) )       *function = (PFN_xrVoidFunction)hook_xrEndFrame;
    else if( !strcmp( name, "xrCreateSession" ) )  *function = (PFN_xrVoidFunction)hook_xrCreateSession;
    else if( !strcmp( name, "xrDestroySession" ) ) *function = (PFN_xrVoidFunction)hook_xrDestroySession;
    else if( !strcmp( name, "xrDestroyInstance" ) )*function = (PFN_xrVoidFunction)hook_xrDestroyInstance;
    return r;
}

template<typename T>
static bool loadFn( XrInstance instance, const char* name, T& out )
{
    PFN_xrVoidFunction f = nullptr;
    if( XR_FAILED(next_xrGetInstanceProcAddr( instance, name, &f )) || !f )
    {
        logf( "missing %s", name );
        return false;
    }
    out = (T)f;
    return true;
}

static XrResult XRAPI_CALL layer_xrCreateApiLayerInstance( const XrInstanceCreateInfo* info, const XrApiLayerCreateInfo* layerInfo, XrInstance* instance )
{
    if( !layerInfo || !layerInfo->nextInfo || !layerInfo->nextInfo->nextCreateApiLayerInstance )
        return XR_ERROR_INITIALIZATION_FAILED;

    XrApiLayerCreateInfo nextLayerInfo = *layerInfo;
    nextLayerInfo.nextInfo = layerInfo->nextInfo->next;
    const XrResult r = layerInfo->nextInfo->nextCreateApiLayerInstance( info, &nextLayerInfo, instance );
    if( XR_FAILED(r) )
        return r;

    std::lock_guard<std::mutex> guard( g_lock );
    next_xrGetInstanceProcAddr = layerInfo->nextInfo->nextGetInstanceProcAddr;
    g_instance = *instance;

    g_active = isIracingProcess();
    if( !g_active )
        return r;

    openLog();
    logf( "loaded into %s, app '%s'", "iRacing", info->applicationInfo.applicationName );

    bool ok = true;
    ok &= loadFn( *instance, "xrDestroyInstance", next_xrDestroyInstance );
    ok &= loadFn( *instance, "xrCreateSession", next_xrCreateSession );
    ok &= loadFn( *instance, "xrDestroySession", next_xrDestroySession );
    ok &= loadFn( *instance, "xrEndFrame", next_xrEndFrame );
    ok &= loadFn( *instance, "xrGetSystemProperties", next_xrGetSystemProperties );
    ok &= loadFn( *instance, "xrCreateReferenceSpace", next_xrCreateReferenceSpace );
    ok &= loadFn( *instance, "xrDestroySpace", next_xrDestroySpace );
    ok &= loadFn( *instance, "xrEnumerateSwapchainFormats", next_xrEnumerateSwapchainFormats );
    ok &= loadFn( *instance, "xrCreateSwapchain", next_xrCreateSwapchain );
    ok &= loadFn( *instance, "xrDestroySwapchain", next_xrDestroySwapchain );
    ok &= loadFn( *instance, "xrEnumerateSwapchainImages", next_xrEnumerateSwapchainImages );
    ok &= loadFn( *instance, "xrAcquireSwapchainImage", next_xrAcquireSwapchainImage );
    ok &= loadFn( *instance, "xrWaitSwapchainImage", next_xrWaitSwapchainImage );
    ok &= loadFn( *instance, "xrReleaseSwapchainImage", next_xrReleaseSwapchainImage );
    if( !ok )
    {
        logf( "runtime is missing required functions; passing through" );
        g_active = false;
    }
    return r;
}

// ---------------------------------------------------------------------------------------------
// Loader entry point
// ---------------------------------------------------------------------------------------------

extern "C" __declspec(dllexport) XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
    const XrNegotiateLoaderInfo* loaderInfo, const char* layerName, XrNegotiateApiLayerRequest* request )
{
    if( !loaderInfo || !request ||
        loaderInfo->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO ||
        loaderInfo->structVersion != XR_LOADER_INFO_STRUCT_VERSION ||
        loaderInfo->structSize != sizeof(XrNegotiateLoaderInfo) ||
        request->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST ||
        request->structVersion != XR_API_LAYER_INFO_STRUCT_VERSION ||
        request->structSize != sizeof(XrNegotiateApiLayerRequest) ||
        loaderInfo->minInterfaceVersion > XR_CURRENT_LOADER_API_LAYER_VERSION ||
        loaderInfo->maxInterfaceVersion < XR_CURRENT_LOADER_API_LAYER_VERSION ||
        (layerName && strcmp( layerName, LAYER_NAME ) != 0) )
        return XR_ERROR_INITIALIZATION_FAILED;

    request->layerInterfaceVersion = XR_CURRENT_LOADER_API_LAYER_VERSION;
    // Only 1.0 core functions are used, so any API version the loader supports is fine
    request->layerApiVersion = loaderInfo->maxApiVersion < XR_CURRENT_API_VERSION ? loaderInfo->maxApiVersion : XR_CURRENT_API_VERSION;
    if( request->layerApiVersion < loaderInfo->minApiVersion )
        return XR_ERROR_INITIALIZATION_FAILED;
    request->getInstanceProcAddr = hook_xrGetInstanceProcAddr;
    request->createApiLayerInstance = layer_xrCreateApiLayerInstance;
    return XR_SUCCESS;
}
