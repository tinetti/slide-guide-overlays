#include "VrPublisher.h"
#include <stdio.h>
#include <dxgi1_6.h>

using namespace Microsoft::WRL;

VrPublisher::VrPublisher()
{
    m_mapping = CreateFileMappingW( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, VR_SHARED_MAPPING_SIZE, VR_SHARED_MAPPING_NAME );
    if( !m_mapping )
    {
        printf( "VR: could not create shared memory (error %lu); VR output disabled\n", GetLastError() );
        return;
    }
    const bool existed = GetLastError() == ERROR_ALREADY_EXISTS;  // the layer in iRacing may still hold it open

    m_header = (VrSharedHeader*)MapViewOfFile( m_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(VrSharedHeader) );
    if( !m_header )
    {
        printf( "VR: could not map shared memory (error %lu); VR output disabled\n", GetLastError() );
        CloseHandle( m_mapping );
        m_mapping = NULL;
        return;
    }

    // Keep counting textureGen up from where a previous run left it, so the layer never
    // mistakes a new texture for the one it already has open.
    const uint32_t gen = (existed && m_header->magic == VR_SHARED_MAGIC) ? m_header->textureGen : 0;
    ZeroMemory( m_header, sizeof(VrSharedHeader) );
    m_header->magic = VR_SHARED_MAGIC;
    m_header->version = VR_SHARED_VERSION;
    m_header->textureGen = gen;
}

VrPublisher::~VrPublisher()
{
    if( m_header )
    {
        m_header->visible = 0;
        m_header->heartbeatMs = 0;
        UnmapViewOfFile( m_header );
    }
    if( m_mapping )
        CloseHandle( m_mapping );
    if( m_texHandle )
        CloseHandle( m_texHandle );
}

bool VrPublisher::recreateTexture( ID3D11Device* device, int w, int h )
{
    m_mutex.Reset();
    m_tex.Reset();
    if( m_texHandle )
    {
        CloseHandle( m_texHandle );
        m_texHandle = NULL;
    }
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
    if( FAILED(device->CreateTexture2D( &desc, NULL, &m_tex )) )
    {
        printf( "VR: could not create shared texture\n" );
        return false;
    }

    const uint32_t gen = m_header->textureGen + 1;
    wchar_t name[VR_SHARED_TEXNAME_LEN];
    swprintf( name, VR_SHARED_TEXNAME_LEN, L"Local\\SlideGuideOverlaysVR_Tex_%lu_%u", GetCurrentProcessId(), gen );

    ComPtr<IDXGIResource1> res;
    if( FAILED(m_tex.As( &res )) ||
        FAILED(res->CreateSharedHandle( NULL, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, name, &m_texHandle )) ||
        FAILED(m_tex.As( &m_mutex )) )
    {
        printf( "VR: could not share texture\n" );
        m_tex.Reset();
        m_mutex.Reset();
        return false;
    }

    m_texWidth = w;
    m_texHeight = h;

    // Describe the texture first, then publish the new generation for the layer to pick up
    m_header->texWidth = w;
    m_header->texHeight = h;
    wcsncpy( m_header->texName, name, VR_SHARED_TEXNAME_LEN );
    MemoryBarrier();
    m_header->textureGen = gen;
    return true;
}

void VrPublisher::publish( ID3D11Device* device, ID3D11Texture2D* src, int w, int h, const VrPlacement& p )
{
    if( !m_header || !src || w <= 0 || h <= 0 )
        return;

    if( !m_tex || w != m_texWidth || h != m_texHeight || device != m_device.Get() )
    {
        if( !recreateTexture( device, w, h ) )
            return;
    }

    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext( &ctx );

    // Short timeout: if the layer is mid-copy we just skip this frame
    if( m_mutex->AcquireSync( 0, 2 ) == S_OK )
    {
        ctx->CopyResource( m_tex.Get(), src );
        m_mutex->ReleaseSync( 0 );
        m_header->frameSeq = m_header->frameSeq + 1;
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
}
