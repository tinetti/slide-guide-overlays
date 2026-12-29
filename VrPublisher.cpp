#include "VrPublisher.h"
#include <stdio.h>
#include <dxgi1_6.h>

using namespace Microsoft::WRL;

VrPublisher::VrPublisher( int slot )
    : m_slot( slot )
{
    m_mapping = CreateFileMappingW( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, VR_SHARED_MAPPING_SIZE, VR_SHARED_MAPPING_NAME );
    if( !m_mapping )
    {
        printf( "VR: could not create shared memory (error %lu); VR output disabled\n", GetLastError() );
        return;
    }

    int slots;
    m_base = vrMap( [&]( size_t bytes ) { return MapViewOfFile( m_mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes ); }, slots );
    if( !m_base || m_slot >= slots )
    {
        static uint32_t logged = 0;     // each slot once: it is tried again with every change of a setting
        if( !m_base )
            printf( "VR: could not map shared memory (error %lu); VR output disabled\n", GetLastError() );
        else if( !( logged & 1u << m_slot ) )
        {
            logged |= 1u << m_slot;
            printf( "VR slot %d: iRacing still holds the shared memory of an older version, with %d slots. Restart iRacing to see this overlay in VR\n", m_slot, slots );
        }
        if( m_base )
            UnmapViewOfFile( m_base );
        m_base = nullptr;
        CloseHandle( m_mapping );
        m_mapping = NULL;
        return;
    }

    // The mapping is new (all zero), or other publishers or the layer in iRacing hold it open.
    // Keep counting textureGen up from where the last user of this slot left it, so the layer
    // never mistakes a new texture for the one it already has open.
    m_header = vrSlot( m_base, m_slot );
    const uint32_t gen = m_header->magic == VR_SHARED_MAGIC ? m_header->textureGen : 0;
    ZeroMemory( m_header, sizeof(VrSharedHeader) );
    m_header->magic = VR_SHARED_MAGIC;
    m_header->version = VR_SHARED_VERSION;
    m_header->textureGen = gen;
    m_header->bufferedGen = gen;
}

bool VrPublisher::hasSlot( int slot )
{
    const HANDLE mapping = OpenFileMappingW( FILE_MAP_READ, FALSE, VR_SHARED_MAPPING_NAME );
    if( !mapping )
        return true;    // the next publisher makes one with all slots
    int slots;
    if( void* base = vrMap( [&]( size_t bytes ) { return MapViewOfFile( mapping, FILE_MAP_READ, 0, 0, bytes ); }, slots ) )
        UnmapViewOfFile( base );
    CloseHandle( mapping );
    return slot < slots;
}

VrPublisher::~VrPublisher()
{
    if( m_header )
    {
        m_header->visible = 0;
        m_header->heartbeatMs = 0;
        UnmapViewOfFile( m_base );
    }
    if( m_mapping )
        CloseHandle( m_mapping );
    releaseTextures();
}

void VrPublisher::releaseTextures()
{
    for( int i = 0; i < 2; ++i )
    {
        m_mutex[i].Reset();
        m_tex[i].Reset();
        if( m_texHandle[i] )
            CloseHandle( m_texHandle[i] );
        m_texHandle[i] = NULL;
    }
    m_copyDone.Reset();
    m_latest = -1;
    m_pending = -1;
}

bool VrPublisher::recreateTextures( ID3D11Device* device, int w, int h )
{
    releaseTextures();
    m_device = device;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;

    const uint32_t gen = m_header->textureGen + 1;
    wchar_t names[2][VR_SHARED_TEXNAME_LEN];
    for( int i = 0; i < 2; ++i )
    {
        swprintf( names[i], VR_SHARED_TEXNAME_LEN, L"Local\\SlideGuideOverlaysVR_Tex_%lu_%d_%u_%d", GetCurrentProcessId(), m_slot, gen, i );  // each slot counts its own generations

        ComPtr<IDXGIResource1> res;
        if( FAILED(device->CreateTexture2D( &desc, NULL, &m_tex[i] )) ||
            FAILED(m_tex[i].As( &res )) ||
            FAILED(res->CreateSharedHandle( NULL, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, names[i], &m_texHandle[i] )) ||
            FAILED(m_tex[i].As( &m_mutex[i] )) )
        {
            printf( "VR slot %d: could not create shared texture\n", m_slot );
            releaseTextures();
            return false;
        }
    }

    D3D11_QUERY_DESC qd = { D3D11_QUERY_EVENT, 0 };
    if( FAILED(device->CreateQuery( &qd, &m_copyDone )) )
    {
        printf( "VR slot %d: could not create GPU query\n", m_slot );
        releaseTextures();
        return false;
    }

    m_texWidth = w;
    m_texHeight = h;

    // Describe the textures first, then publish the new generation for the layer to pick up.
    // bufferedGen first too, so a layer that sees the new textureGen also sees it double buffered.
    m_header->texWidth = w;
    m_header->texHeight = h;
    wcsncpy( m_header->texName, names[0], VR_SHARED_TEXNAME_LEN );
    wcsncpy( m_header->texName2, names[1], VR_SHARED_TEXNAME_LEN );
    m_header->latestTex = 0;
    m_header->bufferedGen = gen;
    MemoryBarrier();
    m_header->textureGen = gen;
    return true;
}

void VrPublisher::publish( ID3D11Device* device, ID3D11Texture2D* src, int w, int h, const VrPlacement& p )
{
    if( !m_header || !src || w <= 0 || h <= 0 )
        return;

    if( !m_tex[0] || w != m_texWidth || h != m_texHeight || device != m_device.Get() )
    {
        if( !recreateTextures( device, w, h ) )
            return;
    }

    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext( &ctx );
    m_statCalls++;

    // Publish last frame's copy once the GPU has finished it (never blocks; Overlay::update() flushed it)
    if( m_pending >= 0 )
    {
        if( ctx->GetData( m_copyDone.Get(), NULL, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH ) == S_OK )
        {
            m_latest = m_pending;
            m_pending = -1;
            m_header->latestTex = (uint32_t)m_latest;
            MemoryBarrier();
            m_header->frameSeq = m_header->frameSeq + 1;
            m_statPublished++;
        }
        else
            m_statGpuBusy++;
    }

    // Copy this frame into the texture the layer isn't reading. Only one copy in flight at a time.
    if( m_pending < 0 )
    {
        const int idx = m_latest == 0 ? 1 : 0;
        // Short timeout: the layer only holds a texture for the length of a copy command
        if( m_mutex[idx]->AcquireSync( 0, 2 ) == S_OK )
        {
            ctx->CopyResource( m_tex[idx].Get(), src );
            m_mutex[idx]->ReleaseSync( 0 );
            ctx->End( m_copyDone.Get() );
            m_pending = idx;
        }
        else
            m_statMutexBusy++;
    }

    m_header->posX = p.posX;
    m_header->posY = p.posY;
    m_header->posZ = p.posZ;
    m_header->yawDeg = p.yawDeg;
    m_header->pitchDeg = p.pitchDeg;
    m_header->widthM = p.widthM;
    m_header->heightM = p.heightM;
    m_header->visible = 1;
    m_header->heartbeatMs = GetTickCount64();

    printStats();
}

void VrPublisher::printStats()
{
    const ULONGLONG now = GetTickCount64();
    if( !m_statsStartMs )
        m_statsStartMs = now;
    if( now - m_statsStartMs < StatsIntervalMs )
        return;

    const double secs = (now - m_statsStartMs) / 1000.0;
    printf( "VR slot %d: %.0f updates/s, %.0f frames/s published to the headset; previous copy still on GPU %u times, texture busy %u times\n",
        m_slot, m_statCalls / secs, m_statPublished / secs, m_statGpuBusy, m_statMutexBusy );

    m_statsStartMs = now;
    m_statCalls = m_statPublished = m_statGpuBusy = m_statMutexBusy = 0;
}
