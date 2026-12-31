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
#include "Clock.h"
#include "Config.h"

using namespace Microsoft::WRL;

static const int ResizeBorderWidth = 25;

static LRESULT CALLBACK windowProc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam )
{
    Overlay* o = (Overlay*)GetWindowLongPtr( hwnd, GWLP_USERDATA );

    if( o && (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) && o->isButton( GET_X_LPARAM( lparam ), GET_Y_LPARAM( lparam ) ) )
    {
        o->onButton( GET_X_LPARAM( lparam ), GET_Y_LPARAM( lparam ), msg == WM_LBUTTONDOWN );
        return 0;
    }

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

                if( o->isButton( cur_x, cur_y ) )
                    return HTCLIENT;

                // say we hit the caption to allow dragging the window from the client area
                hit = HTCAPTION;
            }
            return hit;
        }
        case WM_MOVING:  // to this place, where the window isn't yet
            o->placedByUser( *(const RECT*)lparam, false );
            break;
        case WM_SIZE:
            if( !o->isPlacing() )
            {
                RECT r;
                GetWindowRect( hwnd, &r );
                o->placedByUser( r, true );
            }
            break;
        case WM_NCLBUTTONDOWN:  // the title or corner above. WM_ENTERSIZEMOVE doesn't come for a click without a drag.
            o->onSelect();
            break;
    }
    return DefWindowProc( hwnd, msg, wparam, lparam );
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

void Overlay::enable( bool on )
{
    if( on && !m_hwnd )  // enable
    {
        //
        // Create window
        //

        const char* const wndclassName = "overlay";
        WNDCLASSEX wndclass = {};
        if( !GetClassInfoEx( 0, wndclassName, &wndclass ) )  // only the first overlay we open registers the window class
        {
            wndclass.cbSize = sizeof(WNDCLASSEX);
            wndclass.style = CS_HREDRAW | CS_VREDRAW;   // no CS_OWNDC, which layered windows can't have
            wndclass.lpfnWndProc = windowProc;
            wndclass.lpszClassName = wndclassName;
            wndclass.hbrBackground = CreateSolidBrush(0);
            RegisterClassEx(&wndclass);
        }

        // Only a layered window lets clicks through to other programs
        const DWORD clickThrough = isClickThrough() ? WS_EX_LAYERED : 0;
        m_hwnd = CreateWindowEx( WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP|clickThrough, wndclassName, m_name.c_str(), WS_POPUP|WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 500, 400, NULL, NULL, NULL, NULL );
        SetWindowLongPtr( m_hwnd, GWLP_USERDATA, (LONG_PTR)this );
        if( clickThrough )
            SetLayeredWindowAttributes( m_hwnd, 0, 255, LWA_ALPHA );    // it doesn't show without this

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

        // D3D11 device
        HRCHECK(D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &m_d3dDevice, NULL, NULL ));

        // DXGI device
        ComPtr<IDXGIDevice> dxgiDevice;
        HRCHECK(m_d3dDevice.As(&dxgiDevice));

        // DXGI factory
        ComPtr<IDXGIFactory2> dxgiFactory;
        HRCHECK(CreateDXGIFactory2( isdebug ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&dxgiFactory) ));

        // DXGI Swap chain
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

        // DXGI surface
        ComPtr<IDXGISurface2> dxgiSurface;
        HRCHECK(m_swapChain->GetBuffer( 0, IID_PPV_ARGS(&dxgiSurface) ));

        // D2D factory
        D2D1_FACTORY_OPTIONS factoryOptions = {};
        factoryOptions.debugLevel = isdebug ? D2D1_DEBUG_LEVEL_INFORMATION : D2D1_DEBUG_LEVEL_NONE;
        HRCHECK(D2D1CreateFactory( D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(m_d2dFactory), &factoryOptions, &m_d2dFactory ));

        // D2D render target
        D2D1_RENDER_TARGET_PROPERTIES targetProperties = {};
        targetProperties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
        targetProperties.pixelFormat.format = DXGI_FORMAT_UNKNOWN;
        targetProperties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        HRCHECK(m_d2dFactory->CreateDxgiSurfaceRenderTarget( dxgiSurface.Get(), &targetProperties, &m_windowTarget ));
        m_renderTarget = m_windowTarget;

        // Composition stuff
        HRCHECK(DCompositionCreateDevice( dxgiDevice.Get(), IID_PPV_ARGS(&m_compositionDevice) ));
        HRCHECK(m_compositionDevice->CreateTargetForHwnd( m_hwnd, true, &m_compositionTarget ));
        HRCHECK(m_compositionDevice->CreateVisual( &m_compositionVisual ));
        HRCHECK(m_compositionVisual->SetContent(m_swapChain.Get()));
        HRCHECK(m_compositionTarget->SetRoot(m_compositionVisual.Get()));
        HRCHECK(m_compositionDevice->Commit());

        // DirectWrite factory
        HRCHECK(DWriteCreateFactory( DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_dwriteFactory.GetAddressOf()) ));

        // Default brush
        HRCHECK(m_renderTarget->CreateSolidColorBrush( float4(0,0,0,1), &m_brush ));

        //
        // Finalize enable
        //

        m_enabled = true;
    }
    else if( !on && m_hwnd ) // disable
    {
        onDisable();

        delete m_vr;  // tells the layer to hide the quad
        m_vr = nullptr;

        m_dwriteFactory.Reset();
        m_compositionVisual.Reset();
        m_compositionTarget.Reset();
        m_compositionDevice.Reset();
        m_renderTarget.Reset();
        m_windowTarget.Reset();
        m_vrTarget.Reset();
        m_vrTexture.Reset();
        m_vrImage = { 0, 0 };
        m_vrSettle = VrImageSettle();
        m_d2dFactory.Reset();
        m_swapChain.Reset();
        m_d3dDevice.Reset();

        DestroyWindow( m_hwnd );
        m_hwnd = 0;
        m_enabled = false;
    }
}

bool Overlay::isSwitchedOn() const
{
    return g_cfg.getBool( m_name, "enabled", true );
}

bool Overlay::isEnabled() const
{
    return m_enabled;
}

void Overlay::enableUiEdit( bool on )
{
    m_uiEditEnabled = on;
    updateOnMonitors();
    update();
}

bool Overlay::isUiEditEnabled() const
{
    return m_uiEditEnabled;
}

void Overlay::setSelected( bool on )
{
    m_selected = on;
}

void Overlay::configChanged()
{
    if( !m_enabled )
        return;

    updateOnMonitors();

    // Position/dimensions might have changed
    const OverlayPlacement placement = readPlacement();
    m_stack = getStack();
    m_zoomScreen = getZoom( false );
    m_zoomVr = getZoom( true );
    m_textScreen = getTextSize( false );
    m_textVr = getTextSize( true );
    m_savedRow = m_placedRow = placement.row;
    const RowRect row = zoomRow( placement.row, m_zoomScreen, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
    RowRect window = stackWindow( row, m_stack( row.h ) );
    m_box.width = getSideBox();
    const RECT panels = { window.x, window.y, window.x + window.w, window.y + window.h };
    MONITORINFO monitor = { sizeof(monitor) };
    m_box.left = m_box.width > 0 && GetMonitorInfo( MonitorFromRect( &panels, MONITOR_DEFAULTTONEAREST ), &monitor )
                 && boxOnLeft( window, m_box.width, monitor.rcMonitor.left, monitor.rcMonitor.right );
    window = addBox( window, m_box );
    setWindowPosAndSize( window.x, window.y, window.w, window.h );

    // VR mirroring
    if( canShowInVr() )
    {
        m_vrPlacement = placement.vr;

        const bool vrOn = isVrOn();
        if( vrOn && !m_vr )
        {
            m_vr = new VrPublisher( getVrSlot() );
            if( !m_vr->isValid() )
            {
                delete m_vr;
                m_vr = nullptr;
            }
        }
        else if( !vrOn && m_vr )
        {
            delete m_vr;
            m_vr = nullptr;
        }
    }

    onConfigChanged();
}

bool Overlay::isVrOn()
{
    const bool on = g_cfg.getBool( PANELS_SECTION, "vr_enabled", true );  // reading adds a missing key to the settings
    return on && vrAvailable();
}

bool Overlay::isMonitorOn()
{
    return g_cfg.getBool( PANELS_SECTION, "monitor_enabled", true );
}

Overlay* Overlay::takePressed()
{
    Overlay* const o = pressed();
    pressed() = nullptr;
    return o;
}

void Overlay::updateOnMonitors()
{
    if( !m_enabled )
        return;
    if( isClickThrough() )
    {
        const LONG_PTR style = GetWindowLongPtr( m_hwnd, GWL_EXSTYLE );
        SetWindowLongPtr( m_hwnd, GWL_EXSTYLE, m_uiEditEnabled ? style & ~WS_EX_TRANSPARENT : style | WS_EX_TRANSPARENT );
    }
    m_onMonitors = m_uiEditEnabled || !canShowInVr() || isMonitorOn();
    if( !IsWindowVisible( m_hwnd ) == m_onMonitors )  // showing it again could put it over an open menu
    {
        m_placing = true;
        ShowWindow( m_hwnd, m_onMonitors ? SW_SHOWNOACTIVATE : SW_HIDE );
        m_placing = false;
    }
}

void Overlay::update()
{
    if( !m_enabled )
        return;

    if( !m_onMonitors && !m_vrPace.due( 1000 * clock_sec() ) )
        return;

    onSample();
    if( clock_skipping() )  // drawing would take a frame of the monitor for each step
        return;

    if( m_onMonitors )
    {
        m_drawWidth = m_width;
        m_drawHeight = m_height;
        m_drawBox = m_box;
        m_textPx = TEXT_PX * m_textScreen / 100;
        draw();
    }

    // VR gets an image of its own, so neither the window's size nor its text matter there
    if( m_vr )
    {
        // The shape of the saved row and its strips, not of the window: the zoom on screen changes that by rounding
        VrPlacement vr = m_vrPlacement;
        if( vr.heightM <= 0 )
            vr.heightM = vr.widthM * m_savedRow.h / m_savedRow.w;
        vr = stackVr( zoomVr( vr, m_zoomVr ), (float)m_savedRow.w, (float)m_savedRow.h, m_stack( m_savedRow.h ) );
        vr = addBoxVr( vr, (float)( m_width - m_box.width ), m_box );
        if( prepareVrImage( vr ) )
        {
            m_drawVr = true;
            m_renderTarget = m_vrTarget;
            m_drawWidth = m_vrImage.w;
            m_drawHeight = m_vrImage.h;
            m_drawBox = { (int)lround( (double)m_vrImage.w * m_box.width / m_width ), m_box.left };    // the same share as in the window
            m_textPx = vrTextPx( m_vrImage.w, vr.widthM, m_textVr );
            draw();
            m_renderTarget = m_windowTarget;
            m_drawVr = false;
            m_vr->publish( m_d3dDevice.Get(), m_vrTexture.Get(), m_vrImage.w, m_vrImage.h, vr );
        }
    }

    if( m_onMonitors )
    {
        HRCHECK(m_swapChain->Present( 1, 0 ));
        return;
    }

    // Nothing takes frames from the swap chain of a hidden window, but the copy for VR still has to be sent to the GPU
    ComPtr<ID3D11DeviceContext> ctx;
    m_d3dDevice->GetImmediateContext( &ctx );
    ctx->Flush();
}

void Overlay::draw()
{
    const float w = (float)m_drawWidth;
    const float h = (float)m_drawHeight;
    const float cornerRadius = (float)PANEL_RADIUS;

    // Clear/draw background
    if( !hasCustomBackground() )
    {
        m_renderTarget->BeginDraw();
        m_renderTarget->Clear( float4(0,0,0,0) );
        D2D1_ROUNDED_RECT rr;
        rr.rect = { rowLeft()+0.5f, 0.5f, rowLeft()+rowWidth()-0.5f, h-0.5f };  // the box draws its own, where there is one
        rr.radiusX = cornerRadius;
        rr.radiusY = cornerRadius;
        m_brush->SetColor( g_cfg.getFloat4( m_name, "background_col", float4(0,0,0,0.7f) ) );
        m_renderTarget->FillRoundedRectangle( &rr, m_brush.Get() );
        m_renderTarget->EndDraw();
    }

    // Overlay-specific logic and rendering
    onUpdate();

    if( m_uiEditEnabled )
    {
        // Draw highlight frame and resize corner indicators
        m_renderTarget->BeginDraw();
        D2D1_ROUNDED_RECT rr;
        rr.rect = { 0.5f, 0.5f, w-0.5f, h-0.5f };
        rr.radiusX = cornerRadius;
        rr.radiusY = cornerRadius;
        m_brush->SetColor( float4(1,1,1,0.7f) );
        m_renderTarget->DrawRoundedRectangle( &rr, m_brush.Get(), 2 );
        if( m_selected )
        {
            const float line = 6;  // all of it inside the window
            rr.rect = { line/2, line/2, w-line/2, h-line/2 };
            m_brush->SetColor( float4(1,0.5f,0,1) );
            m_renderTarget->DrawRoundedRectangle( &rr, m_brush.Get(), line );
            m_brush->SetColor( float4(1,1,1,0.7f) );
        }
        m_renderTarget->DrawLine( float2(w-0.5f,h-0.5f-ResizeBorderWidth), float2(w-0.5f-ResizeBorderWidth,h-0.5f-ResizeBorderWidth), m_brush.Get(), 2 );
        m_renderTarget->DrawLine( float2(w-0.5f-ResizeBorderWidth,h-0.5f), float2(w-0.5f-ResizeBorderWidth,h-0.5f-ResizeBorderWidth), m_brush.Get(), 2 );
        m_renderTarget->EndDraw();
    }
}

void Overlay::drawOutline( IDWriteTextLayout* text, float2 pos, float px )
{
    const float by = std::min( MAX_OUTLINE, std::max( 1.0f, px / 16 ) );
    m_brush->SetColor( float4( 0, 0, 0, 0.6f ) );   // it overlaps itself, so it ends up darker
    for( int y = -1; y <= 1; ++y )
        for( int x = -1; x <= 1; ++x )
            if( x != 0 || y != 0 )
                m_renderTarget->DrawTextLayout( float2( pos.x + x * by, pos.y + y * by ), text, m_brush.Get() );
}

bool Overlay::prepareVrImage( const VrPlacement& whole )
{
    const VrImageSize size = m_vrSettle.due( (double)GetTickCount64(), vrImageSize( whole.widthM, whole.heightM ), getPartCount() );
    const bool same = size.w == m_vrImage.w && size.h == m_vrImage.h;
    if( !same )
    {
        m_vrImage = size;  // also if it fails: not again for each frame
        m_vrTarget.Reset();
        m_vrTexture.Reset();

        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = size.w;
        desc.Height = size.h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        D2D1_RENDER_TARGET_PROPERTIES targetProperties = {};
        targetProperties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
        targetProperties.pixelFormat.format = DXGI_FORMAT_UNKNOWN;
        targetProperties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;

        ComPtr<IDXGISurface> surface;
        if( FAILED(m_d3dDevice->CreateTexture2D( &desc, NULL, &m_vrTexture )) ||
            FAILED(m_vrTexture.As( &surface )) ||
            FAILED(m_d2dFactory->CreateDxgiSurfaceRenderTarget( surface.Get(), &targetProperties, &m_vrTarget )) )
        {
            printf( "VR slot %d: could not create an image of %dx%d\n", getVrSlot(), size.w, size.h );
            m_vrTarget.Reset();
        }
    }
    if( m_vrTarget && ( !same || m_vrImageText != m_textVr ) )
    {
        m_vrImageText = m_textVr;
        printf( "VR slot %d: image %dx%d, text %.1f px\n", getVrSlot(), size.w, size.h, vrTextPx( size.w, whole.widthM, m_textVr ) );
    }
    return m_vrTarget != nullptr;
}

void Overlay::setWindowPosAndSize( int x, int y, int w, int h, bool callSetWindowPos )
{
    const int most = 16384;  // the largest texture, which a zoom can exceed
    w = std::min( most, std::max( w, minRowHeight() + m_box.width ) );
    h = std::min( most, std::max( h, minRowHeight() ) );

    if( callSetWindowPos )
    {
        m_placing = true;
        SetWindowPos( m_hwnd, NULL, x, y, w, h, SWP_NOZORDER|SWP_NOACTIVATE );  // topmost since it was created. Raised again, it would cover an open menu.
        m_placing = false;
    }

    m_xpos = x;
    m_ypos = y;
    m_width = w;
    m_height = h;

    m_windowTarget.Reset();
    m_renderTarget.Reset();  // need to release all references to swap chain's back buffers before calling ResizeBuffers

    HRCHECK(m_swapChain->ResizeBuffers( 0, w, h, DXGI_FORMAT_UNKNOWN, 0 ));

    // Recreate render target
    ComPtr<IDXGISurface2> dxgiSurface;
    HRCHECK(m_swapChain->GetBuffer( 0, IID_PPV_ARGS(&dxgiSurface) ));
    D2D1_RENDER_TARGET_PROPERTIES targetProperties = {};
    targetProperties.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
    targetProperties.pixelFormat.format = DXGI_FORMAT_UNKNOWN;
    targetProperties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    HRCHECK(m_d2dFactory->CreateDxgiSurfaceRenderTarget( dxgiSurface.Get(), &targetProperties, &m_windowTarget ));
    m_renderTarget = m_windowTarget;
}

bool Overlay::isPlacing() const
{
    return m_placing;
}

void Overlay::placedByUser( const RECT& r, bool resized )
{
    m_xpos = r.left;
    m_ypos = r.top;
    if( resized )
        setWindowPosAndSize( r.left, r.top, r.right - r.left, r.bottom - r.top, false );

    OverlayPlacement p = readPlacement();  // the VR part stays as it is
    const int rowH = windowRowHeight();     // strips are as high as it makes them, so the anchor row can be elsewhere in the window now
    const RowRect shown = stackRow( removeBox( { m_xpos, m_ypos, m_width, m_height }, m_box ), rowH, m_stack( rowH ) );
    p.row = m_savedRow = unzoomRow( shown, resized, m_placedRow, m_zoomScreen, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
    writePlacement( p );

    g_cfg.save();
    m_posSaved = true;
    update();  // draw window content while moving/resizing
}

bool Overlay::applySavedPos()
{
    if( !m_posSaved )
        return false;
    m_posSaved = false;
    configChanged();
    return true;
}

OverlayPlacement Overlay::getDefaultPlacement()
{
    // Somewhat silly way to ensure the default positions of the overlays aren't all on top of each other.
    const unsigned hash = MurmurHash2(m_name.c_str(),(int)m_name.length(),0x1234);
    const float2 size = getDefaultSize();
    return { { (int)(hash % 100) * 15, (int)(hash % 80) * 10, (int)size.x, (int)size.y }, VrPlacement() };
}

OverlayPlacement Overlay::readPlacement()
{
    OverlayPlacement p = getDefaultPlacement();
    p.row.x = g_cfg.getInt( m_name, "window_pos_x", p.row.x );
    p.row.y = g_cfg.getInt( m_name, "window_pos_y", p.row.y );
    p.row.w = g_cfg.getInt( m_name, "window_size_x", p.row.w );
    p.row.h = g_cfg.getInt( m_name, "window_size_y", p.row.h );
    if( canShowInVr() )  // reading adds missing keys to the settings
    {
        p.vr.posX     = g_cfg.getFloat( m_name, "vr_pos_x", p.vr.posX );
        p.vr.posY     = g_cfg.getFloat( m_name, "vr_pos_y", p.vr.posY );
        p.vr.posZ     = g_cfg.getFloat( m_name, "vr_pos_z", p.vr.posZ );
        p.vr.yawDeg   = g_cfg.getFloat( m_name, "vr_yaw", p.vr.yawDeg );
        p.vr.pitchDeg = g_cfg.getFloat( m_name, "vr_pitch", p.vr.pitchDeg );
        p.vr.widthM   = std::max( 0.02f, g_cfg.getFloat( m_name, "vr_width", p.vr.widthM ) );
        p.vr.heightM  = g_cfg.getFloat( m_name, "vr_height", p.vr.heightM );  // <= 0: follow the window's aspect ratio
    }
    return p;
}

void Overlay::writePlacement( const OverlayPlacement& p )
{
    g_cfg.setInt( m_name, "window_pos_x", p.row.x );
    g_cfg.setInt( m_name, "window_pos_y", p.row.y );
    g_cfg.setInt( m_name, "window_size_x", p.row.w );
    g_cfg.setInt( m_name, "window_size_y", p.row.h );
    if( canShowInVr() )
    {
        g_cfg.setFloat( m_name, "vr_pos_x", p.vr.posX );
        g_cfg.setFloat( m_name, "vr_pos_y", p.vr.posY );
        g_cfg.setFloat( m_name, "vr_pos_z", p.vr.posZ );
        g_cfg.setFloat( m_name, "vr_yaw", p.vr.yawDeg );
        g_cfg.setFloat( m_name, "vr_pitch", p.vr.pitchDeg );
        g_cfg.setFloat( m_name, "vr_width", p.vr.widthM );
        g_cfg.setFloat( m_name, "vr_height", p.vr.heightM );
    }
}

bool Overlay::nudgeVr( float dx, float dy, float dz, float dw, float dh, float dpitch, float dyaw )
{
    if( !canShowInVr() )
        return false;

    // Start from the config, not m_vrPlacement, which is only loaded while the overlay is enabled
    OverlayPlacement placement = readPlacement();
    VrPlacement& p = placement.vr;
    p.posX += dx;
    p.posY += dy;
    p.posZ = std::min( -0.05f, p.posZ + dz );  // keep it in front of you
    p.pitchDeg = std::min( 90.0f, std::max( -90.0f, p.pitchDeg + dpitch ) );
    p.pitchDeg = roundf( p.pitchDeg * 10.0f ) / 10.0f;
    p.yawDeg = std::min( 90.0f, std::max( -90.0f, p.yawDeg + dyaw ) );
    p.yawDeg = roundf( p.yawDeg * 10.0f ) / 10.0f;

    if( dw != 0 || dh != 0 )
    {
        // Width and height resize independently, so pin the height first if it was following the aspect ratio
        if( p.heightM <= 0 )
            p.heightM = p.widthM * placement.row.h / std::max( 1.0f, (float)placement.row.w );
        p.widthM  = std::max( 0.02f, p.widthM + dw );
        p.heightM = std::max( 0.02f, p.heightM + dh );
    }

    // Round so repeated steps don't drift (e.g. 0.29999)
    auto r = []( float v ) { return roundf( v * 1000.0f ) / 1000.0f; };
    p.posX = r(p.posX); p.posY = r(p.posY); p.posZ = r(p.posZ); p.widthM = r(p.widthM);
    if( p.heightM > 0 )
        p.heightM = r(p.heightM);

    writePlacement( placement );
    m_vrPlacement = p;

    if( p.heightM > 0 )
        printf( "VR slot %d: x %.3f  y %.3f  z %.3f  width %.3f  height %.3f m  pitch %.1f  yaw %.1f deg\n", getVrSlot(), p.posX, p.posY, p.posZ, p.widthM, p.heightM, p.pitchDeg, p.yawDeg );
    else
        printf( "VR slot %d: x %.3f  y %.3f  z %.3f  width %.3f m (height follows window)  pitch %.1f  yaw %.1f deg\n", getVrSlot(), p.posX, p.posY, p.posZ, p.widthM, p.pitchDeg, p.yawDeg );
    return true;
}

bool Overlay::canEnableWhileNotDriving() const
{
    return false;
}

void Overlay::onDisable() {}
void Overlay::onSample() {}
void Overlay::onUpdate() {}
void Overlay::onConfigChanged() {}
float2 Overlay::getDefaultSize() { return float2(400,300); }
bool Overlay::hasCustomBackground() { return false; }
std::function<StackSpan( int )> Overlay::getStack() const { return []( int rowH ) { return StackSpan{ 0, rowH }; }; }
int Overlay::windowRowHeight() const { return rowHeightFor( m_height, [this]( int h ) { return m_stack( h ).height; }, minRowHeight() ); }
int Overlay::getSideBox() const { return 0; }
int Overlay::rowLeft() const { return m_drawBox.left ? m_drawBox.width : 0; }
int Overlay::rowWidth() const { return m_drawWidth - m_drawBox.width; }
int Overlay::getVrSlot() const { return -1; }
int Overlay::getZoom( bool vr ) const { return 100; }
int Overlay::getTextSize( bool vr ) const { return 100; }
int Overlay::minRowHeight() const { return minShownRow( m_zoomScreen ); }
bool Overlay::canShowInVr() const { return getVrSlot() >= 0; }

