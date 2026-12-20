/*
MIT License

Copyright (c) 2021-2022 L. E. Spalt

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/


#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include <math.h>
#include "Overlay.h"
#include "Config.h"

using namespace Microsoft::WRL;

static const int ResizeBorderWidth = 25;
static const int MaxVrTextureSize = 4096;

static LRESULT CALLBACK windowProc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam )
{
    Overlay* o = (Overlay*)GetWindowLongPtr( hwnd, GWLP_USERDATA );

    if( !o || !o->isUiEditEnabled() )
        return DefWindowProc( hwnd, msg, wparam, lparam );

    switch( msg )
    {
        // handle moving/resizing
        case WM_NCHITTEST:
        {
            LRESULT hit = DefWindowProc( hwnd, msg, wparam, lparam );
            if( hit == HTCLIENT )
            {
                // check if we hit the corner area of the window to allow resizing despite having no border
                RECT r;
                GetWindowRect( hwnd, &r );
                const int cur_x = GET_X_LPARAM( lparam ) - r.left;
                const int cur_y = GET_Y_LPARAM( lparam ) - r.top;
                const int w = r.right - r.left;
                const int h = r.bottom - r.top;
                const int border = ResizeBorderWidth;
                /*  Disabled these corners because using them doesn't let us update the window contents
                    fast enough for some reason, leading to a weird window-wobble appearance when resizing.
                if( cur_x < border && cur_y < border )
                    return HTTOPLEFT;
                if( cur_x > w-border && cur_y < border )
                    return HTTOPRIGHT;
                if( cur_x < border && cur_y > h-border )
                    return HTBOTTOMLEFT;
                */
                if( cur_x > w-border && cur_y > h-border )
                    return HTBOTTOMRIGHT;

                // say we hit the caption to allow dragging the window from the client area
                hit = HTCAPTION;
            }
            return hit;
        }
        case WM_MOVING:
        case WM_SIZE:
        {
            if( o )
            {
                RECT r;
                GetWindowRect( hwnd, &r );
                const int x = r.left;
                const int y = r.top;
                const int w = r.right - r.left;
                const int h = r.bottom - r.top;
                o->setWindowPosAndSize( x, y, w, h, false );
                o->saveWindowPosAndSize();
                o->update(); // draw window content while moving/resizing
            }
            break;
        }
    }
    return DefWindowProc( hwnd, msg, wparam, lparam );
}

static void createTargetAndBrush( ID2D1Factory2* factory, IDXGISurface* surface, ComPtr<ID2D1RenderTarget>& rt, ComPtr<ID2D1SolidColorBrush>& brush )
{
    D2D1_RENDER_TARGET_PROPERTIES targetProperties = {};
    targetProperties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    targetProperties.pixelFormat.format = DXGI_FORMAT_UNKNOWN;
    targetProperties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    HRCHECK(factory->CreateDxgiSurfaceRenderTarget( surface, &targetProperties, &rt ));
    HRCHECK(rt->CreateSolidColorBrush( float4(0,0,0,1), &brush ));
}


//
// Overlay
//

Overlay::Overlay( const std::string name )
    : m_name( name )
{}

Overlay::~Overlay()
{
    enable( false );
}

std::string Overlay::getName() const
{
    return m_name;
}

void Overlay::migrateConfig()
{
    // Before screen and VR were separate, "enabled" switched both
    bool on = true;
    if( g_cfg.takeBool( m_name, "enabled", &on ) )
    {
        g_cfg.setBool( m_name, "screen_enabled", on );
        if( !on && canShowInVr() )
            g_cfg.setBool( m_name, "vr_enabled", false );
    }
}

bool Overlay::wantsScreen()
{
    migrateConfig();
    return g_cfg.getBool( m_name, "screen_enabled", true );
}

bool Overlay::wantsVr()
{
    if( !canShowInVr() )
        return false;
    migrateConfig();
    return g_cfg.getBool( m_name, "vr_enabled", true );
}

void Overlay::enable( bool on )
{
    if( on && !m_enabled )
    {
#ifdef _DEBUG
        const bool isdebug = true;
#else
        const bool isdebug = false;
#endif

        // Device and factories shared by the screen window and the VR surface
        HRCHECK(D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &m_d3dDevice, NULL, NULL ));

        D2D1_FACTORY_OPTIONS factoryOptions = {};
        factoryOptions.debugLevel = isdebug ? D2D1_DEBUG_LEVEL_INFORMATION : D2D1_DEBUG_LEVEL_NONE;
        HRCHECK(D2D1CreateFactory( D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(m_d2dFactory), &factoryOptions, &m_d2dFactory ));

        HRCHECK(DWriteCreateFactory( DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_dwriteFactory.GetAddressOf()) ));

        m_enabled = true;
        onEnable();
    }
    else if( !on && m_enabled )
    {
        onDisable();

        destroyVr();  // tells the layer to hide the quad
        destroyScreen();

        m_renderTarget.Reset();
        m_brush.Reset();
        m_dwriteFactory.Reset();
        m_d2dFactory.Reset();
        m_d3dDevice.Reset();

        m_enabled = false;
    }
}

bool Overlay::isEnabled() const
{
    return m_enabled;
}

void Overlay::createScreen()
{
    const char* const wndclassName = "overlay";
    WNDCLASSEX wndclass = {};
    if( !GetClassInfoEx( 0, wndclassName, &wndclass ) )  // only the first overlay we open registers the window class
    {
        wndclass.cbSize = sizeof(WNDCLASSEX);
        wndclass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
        wndclass.lpfnWndProc = windowProc;
        wndclass.lpszClassName = wndclassName;
        wndclass.hbrBackground = CreateSolidBrush(0);
        RegisterClassEx(&wndclass);
    }

    // Shown by the first setWindowPosAndSize() call
    m_hwnd = CreateWindowEx( WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP, wndclassName, m_name.c_str(), WS_POPUP, CW_USEDEFAULT, CW_USEDEFAULT, 500, 400, NULL, NULL, NULL, NULL );
    SetWindowLongPtr( m_hwnd, GWLP_USERDATA, (LONG_PTR)this );

    RECT r;
    GetWindowRect( m_hwnd, &r );
    const int width = r.right - r.left;
    const int height = r.bottom - r.top;

    //
    // Create the unsettling amount of stuff that's needed to get a window to
    // properly alpha-blend our Direct2D rendering into the desktop.
    // See: https://docs.microsoft.com/en-us/archive/msdn-magazine/2014/june/windows-with-c-high-performance-window-layering-using-the-windows-composition-engine
    //

#ifdef _DEBUG
    const bool isdebug = true;
#else
    const bool isdebug = false;
#endif

    ComPtr<IDXGIDevice> dxgiDevice;
    HRCHECK(m_d3dDevice.As(&dxgiDevice));

    ComPtr<IDXGIFactory2> dxgiFactory;
    HRCHECK(CreateDXGIFactory2( isdebug ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&dxgiFactory) ));

    DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
    swapChainDesc.Width            = width;
    swapChainDesc.Height           = height;
    swapChainDesc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    swapChainDesc.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    swapChainDesc.BufferCount      = 2;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.AlphaMode        = DXGI_ALPHA_MODE_PREMULTIPLIED;
    HRCHECK(dxgiFactory->CreateSwapChainForComposition( dxgiDevice.Get(), &swapChainDesc, NULL, &m_swapChain ));
    HRCHECK(dxgiFactory->MakeWindowAssociation( m_hwnd, DXGI_MWA_NO_ALT_ENTER ));

    ComPtr<IDXGISurface2> dxgiSurface;
    HRCHECK(m_swapChain->GetBuffer( 0, IID_PPV_ARGS(&dxgiSurface) ));
    createTargetAndBrush( m_d2dFactory.Get(), dxgiSurface.Get(), m_screen.renderTarget, m_screen.brush );
    m_screen.width = width;
    m_screen.height = height;

    HRCHECK(DCompositionCreateDevice( dxgiDevice.Get(), IID_PPV_ARGS(&m_compositionDevice) ));
    HRCHECK(m_compositionDevice->CreateTargetForHwnd( m_hwnd, true, &m_compositionTarget ));
    HRCHECK(m_compositionDevice->CreateVisual( &m_compositionVisual ));
    HRCHECK(m_compositionVisual->SetContent(m_swapChain.Get()));
    HRCHECK(m_compositionTarget->SetRoot(m_compositionVisual.Get()));
    HRCHECK(m_compositionDevice->Commit());
}

void Overlay::destroyScreen()
{
    if( !m_hwnd )
        return;

    m_screen = Surface();
    m_compositionVisual.Reset();
    m_compositionTarget.Reset();
    m_compositionDevice.Reset();
    m_swapChain.Reset();

    DestroyWindow( m_hwnd );
    m_hwnd = 0;
}

void Overlay::createVrSurface( int w, int h )
{
    m_vrSurface = Surface();
    m_vrTexture.Reset();

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRCHECK(m_d3dDevice->CreateTexture2D( &desc, NULL, &m_vrTexture ));

    ComPtr<IDXGISurface> surface;
    HRCHECK(m_vrTexture.As( &surface ));
    createTargetAndBrush( m_d2dFactory.Get(), surface.Get(), m_vrSurface.renderTarget, m_vrSurface.brush );
    m_vrSurface.width = w;
    m_vrSurface.height = h;
}

void Overlay::destroyVr()
{
    delete m_vr;  // tells the layer to hide the quad
    m_vr = nullptr;
    m_vrSurface = Surface();
    m_vrTexture.Reset();
}

void Overlay::loadVrPlacement( VrPlacement& p )
{
    const VrPlacement def;
    p.posX     = g_cfg.getFloat( m_name, "vr_pos_x", def.posX );
    p.posY     = g_cfg.getFloat( m_name, "vr_pos_y", def.posY );
    p.posZ     = g_cfg.getFloat( m_name, "vr_pos_z", def.posZ );
    p.yawDeg   = g_cfg.getFloat( m_name, "vr_yaw", def.yawDeg );
    p.pitchDeg = g_cfg.getFloat( m_name, "vr_pitch", def.pitchDeg );
    p.widthM   = std::max( 0.02f, g_cfg.getFloat( m_name, "vr_width", def.widthM ) );
    p.heightM  = g_cfg.getFloat( m_name, "vr_height", def.heightM );

    // <= 0: take the aspect ratio of the screen window's configured size
    if( p.heightM <= 0 )
    {
        const float2 defSize = getDefaultSize();
        const float winW = (float)g_cfg.getInt( m_name, "window_size_x", (int)defSize.x );
        const float winH = (float)g_cfg.getInt( m_name, "window_size_y", (int)defSize.y );
        p.heightM = p.widthM * std::max( 1.0f, winH ) / std::max( 1.0f, winW );
    }
}

// The VR panel renders at its own resolution: vr_res_x pixels wide, and as tall as the panel's
// width/height in meters calls for, so its pixels are never stretched.
static void vrResolution( const std::string& name, const VrPlacement& p, int defaultResX, int* w, int* h )
{
    const int resX = std::min( MaxVrTextureSize, std::max( 32, g_cfg.getInt( name, "vr_res_x", defaultResX ) ) );
    *w = resX;
    *h = std::min( MaxVrTextureSize, std::max( 32, (int)lroundf( resX * p.heightM / std::max( 0.001f, p.widthM ) ) ) );
}

void Overlay::enableUiEdit( bool on )
{
    m_uiEditEnabled = on;
    update();
}

bool Overlay::isUiEditEnabled() const
{
    return m_uiEditEnabled;
}

void Overlay::configChanged()
{
    if( !m_enabled )
        return;

    // Screen window
    if( wantsScreen() )
    {
        if( !m_hwnd )
            createScreen();

        // Somewhat silly way to ensure the default positions of the overlays aren't all on top of each other.
        const unsigned hash = MurmurHash2(m_name.c_str(),(int)m_name.length(),0x1234);
        const int defaultX = (hash % 100) * 15;
        const int defaultY = (hash % 80) * 10;

        const float2 defaultSize = getDefaultSize();

        // Position/dimensions might have changed
        const int x = g_cfg.getInt(m_name,"window_pos_x", defaultX);
        const int y = g_cfg.getInt(m_name,"window_pos_y", defaultY);
        const int w = g_cfg.getInt(m_name,"window_size_x", (int)defaultSize.x);
        const int h = g_cfg.getInt(m_name,"window_size_y", (int)defaultSize.y);
        setWindowPosAndSize( x, y, w, h );
    }
    else
        destroyScreen();

    // VR panel
    if( wantsVr() )
    {
        loadVrPlacement( m_vrPlacement );

        if( !m_vr )
        {
            m_vr = new VrPublisher();
            if( !m_vr->isValid() )
            {
                delete m_vr;
                m_vr = nullptr;
            }
        }

        if( m_vr )
        {
            // Default resolution: as wide as the screen window, which is what VR used to mirror
            int w, h;
            vrResolution( m_name, m_vrPlacement, g_cfg.getInt( m_name, "window_size_x", (int)getDefaultSize().x ), &w, &h );
            if( !m_vrTexture || w != m_vrSurface.width || h != m_vrSurface.height )
                createVrSurface( w, h );
        }
    }
    else
        destroyVr();

    onConfigChanged();
}

void Overlay::sessionChanged()
{
    onSessionChanged();
}

void Overlay::drawSurface( Surface& s, bool isScreen )
{
    m_width = s.width;
    m_height = s.height;
    m_renderTarget = s.renderTarget;
    m_brush = s.brush;

    const float w = (float)m_width;
    const float h = (float)m_height;
    const float cornerRadius = g_cfg.getFloat( m_name, "corner_radius", 6.0f );

    // Clear/draw background
    if( !hasCustomBackground() )
    {
        m_renderTarget->BeginDraw();
        m_renderTarget->Clear( float4(0,0,0,0) );
        D2D1_ROUNDED_RECT rr;
        rr.rect = { 0.5f, 0.5f, w-0.5f, h-0.5f };
        rr.radiusX = cornerRadius;
        rr.radiusY = cornerRadius;
        m_brush->SetColor( g_cfg.getFloat4( m_name, "background_col", float4(0,0,0,0.7f) ) );
        m_renderTarget->FillRoundedRectangle( &rr, m_brush.Get() );
        m_renderTarget->EndDraw();
    }

    // Overlay-specific rendering
    onUpdate();

    if( m_uiEditEnabled )
    {
        // Draw highlight frame (both surfaces, so edit mode is visible in the headset) and resize corner indicator (screen only)
        m_renderTarget->BeginDraw();
        D2D1_ROUNDED_RECT rr;
        rr.rect = { 0.5f, 0.5f, w-0.5f, h-0.5f };
        rr.radiusX = cornerRadius;
        rr.radiusY = cornerRadius;
        m_brush->SetColor( float4(1,1,1,0.7f) );
        m_renderTarget->DrawRoundedRectangle( &rr, m_brush.Get(), 2 );
        if( isScreen )
        {
            m_renderTarget->DrawLine( float2(w-0.5f,h-0.5f-ResizeBorderWidth), float2(w-0.5f-ResizeBorderWidth,h-0.5f-ResizeBorderWidth), m_brush.Get(), 2 );
            m_renderTarget->DrawLine( float2(w-0.5f-ResizeBorderWidth,h-0.5f), float2(w-0.5f-ResizeBorderWidth,h-0.5f-ResizeBorderWidth), m_brush.Get(), 2 );
        }
        m_renderTarget->EndDraw();
    }

    // Don't keep references to the surface (the swap chain can't resize while its back buffer is referenced)
    m_renderTarget.Reset();
    m_brush.Reset();
}

void Overlay::update()
{
    if( !m_enabled )
        return;

    const bool vr = m_vr && m_vrTexture;
    if( !m_hwnd && !vr )
        return;

    onTick();

    if( vr )
    {
        drawSurface( m_vrSurface, false );
        m_vr->publish( m_d3dDevice.Get(), m_vrTexture.Get(), m_vrSurface.width, m_vrSurface.height, m_vrPlacement );
    }

    if( m_hwnd )
    {
        drawSurface( m_screen, true );
        HRCHECK(m_swapChain->Present( 1, 0 ));
    }
    else
    {
        // No Present to submit the work: flush, or the VR copy (and its completion query) never reaches the GPU
        ComPtr<ID3D11DeviceContext> ctx;
        m_d3dDevice->GetImmediateContext( &ctx );
        ctx->Flush();
    }
}

int Overlay::getMaxSurfaceWidth() const
{
    int w = 0;
    if( m_hwnd )
        w = std::max( w, m_screen.width );
    if( m_vrTexture )
        w = std::max( w, m_vrSurface.width );
    return w;
}

void Overlay::setWindowPosAndSize( int x, int y, int w, int h, bool callSetWindowPos )
{
    if( !m_hwnd )
        return;

    w = std::max( w, 30 );
    h = std::max( h, 30 );

    if( callSetWindowPos )
        SetWindowPos( m_hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE|SWP_SHOWWINDOW );

    m_xpos = x;
    m_ypos = y;

    if( w == m_screen.width && h == m_screen.height && m_screen.renderTarget )
        return;

    // Need to release all references to the swap chain's back buffers before calling ResizeBuffers
    m_screen.renderTarget.Reset();
    m_screen.brush.Reset();
    m_renderTarget.Reset();
    m_brush.Reset();

    HRCHECK(m_swapChain->ResizeBuffers( 0, w, h, DXGI_FORMAT_UNKNOWN, 0 ));

    ComPtr<IDXGISurface2> dxgiSurface;
    HRCHECK(m_swapChain->GetBuffer( 0, IID_PPV_ARGS(&dxgiSurface) ));
    createTargetAndBrush( m_d2dFactory.Get(), dxgiSurface.Get(), m_screen.renderTarget, m_screen.brush );
    m_screen.width = w;
    m_screen.height = h;
}

void Overlay::saveWindowPosAndSize()
{
    if( !m_hwnd )
        return;

    g_cfg.setInt( m_name, "window_pos_x", m_xpos );
    g_cfg.setInt( m_name, "window_pos_y", m_ypos );
    g_cfg.setInt( m_name, "window_size_x", m_screen.width );
    g_cfg.setInt( m_name, "window_size_y", m_screen.height );

    g_cfg.save();
}

bool Overlay::nudgeVr( float dx, float dy, float dz, float dw, float dh, float dpitch, float dyaw )
{
    if( !canShowInVr() )
        return false;

    // Start from the config, not m_vrPlacement, which is only loaded while the VR panel is on.
    // loadVrPlacement() resolves a height of 0 (follow the window's aspect), so width and height
    // resize independently from here on.
    VrPlacement& p = m_vrPlacement;
    loadVrPlacement( p );
    p.posX    += dx;
    p.posY    += dy;
    p.posZ     = std::min( -0.05f, p.posZ + dz );  // keep it in front of you
    p.pitchDeg = std::min( 90.0f, std::max( -90.0f, p.pitchDeg + dpitch ) );
    p.pitchDeg = roundf( p.pitchDeg * 10.0f ) / 10.0f;
    p.yawDeg   = std::min( 90.0f, std::max( -90.0f, p.yawDeg + dyaw ) );
    p.yawDeg   = roundf( p.yawDeg * 10.0f ) / 10.0f;
    if( dw != 0 || dh != 0 )
    {
        p.widthM  = std::max( 0.02f, p.widthM + dw );
        p.heightM = std::max( 0.02f, p.heightM + dh );
    }

    // Round so repeated steps don't drift (e.g. 0.29999)
    auto r = []( float v ) { return roundf( v * 1000.0f ) / 1000.0f; };
    p.posX = r(p.posX); p.posY = r(p.posY); p.posZ = r(p.posZ); p.widthM = r(p.widthM);
    if( dw != 0 || dh != 0 )
        p.heightM = r(p.heightM);

    g_cfg.setFloat( m_name, "vr_pos_x", p.posX );
    g_cfg.setFloat( m_name, "vr_pos_y", p.posY );
    g_cfg.setFloat( m_name, "vr_pos_z", p.posZ );
    g_cfg.setFloat( m_name, "vr_width", p.widthM );
    if( dw != 0 || dh != 0 || g_cfg.getFloat( m_name, "vr_height", 0.0f ) > 0 )  // keep a 0 (follow the window) until resized
        g_cfg.setFloat( m_name, "vr_height", p.heightM );
    g_cfg.setFloat( m_name, "vr_pitch", p.pitchDeg );
    g_cfg.setFloat( m_name, "vr_yaw", p.yawDeg );

    // The panel's aspect ratio may have changed: follow it with the VR surface's resolution
    if( m_enabled && m_vrTexture )
    {
        int w, h;
        vrResolution( m_name, p, m_vrSurface.width, &w, &h );
        if( w != m_vrSurface.width || h != m_vrSurface.height )
            createVrSurface( w, h );
    }

    printf( "VR panel: x %.3f  y %.3f  z %.3f  width %.3f  height %.3f m  pitch %.1f  yaw %.1f deg\n", p.posX, p.posY, p.posZ, p.widthM, p.heightM, p.pitchDeg, p.yawDeg );
    return true;
}

bool Overlay::canEnableWhileNotDriving() const
{
    return false;
}

bool Overlay::canEnableWhileDisconnected() const
{
    return false;
}

void Overlay::onEnable() {}
void Overlay::onDisable() {}
void Overlay::onTick() {}
void Overlay::onUpdate() {}
void Overlay::onConfigChanged() {}
void Overlay::onSessionChanged() {}
float2 Overlay::getDefaultSize() { return float2(400,300); }
bool Overlay::hasCustomBackground() { return false; }
bool Overlay::canShowInVr() const { return false; }

