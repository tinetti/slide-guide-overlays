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

#pragma once

#include <windows.h>
#include <string>
#include <dxgi1_6.h>
#include <d3d11_4.h>
#include <d2d1_3.h>
#include <dcomp.h>
#include <dwrite.h>
#include <wrl.h>
#include "util.h"
#include "VrPublisher.h"

class Overlay
{
    public:

                        Overlay( const std::string name );
        virtual         ~Overlay();

        std::string     getName() const;
        virtual bool    canEnableWhileNotDriving() const;
        virtual bool    canEnableWhileDisconnected() const;

        // The desktop window ("screen_enabled") and the VR panel ("vr_enabled") are switched on and
        // off independently, each with its own size and position.
        bool            wantsScreen();
        bool            wantsVr();

        // On while the connection state allows it and at least one of screen/VR is wanted.
        // configChanged() then creates or destroys the screen window and the VR surface.
        void            enable( bool on );
        bool            isEnabled() const;

        void            enableUiEdit( bool on );
        bool            isUiEditEnabled() const;

        void            configChanged();
        void            sessionChanged();

        void            update();

        void            setWindowPosAndSize( int x, int y, int w, int h, bool callSetWindowPos=true );
        void            saveWindowPosAndSize();

        // Move the VR panel by (dx,dy,dz) meters, grow it by dw (width) / dh (height) meters, tilt it by
        // dpitch degrees and turn it by dyaw degrees (positive = face turns right). Updates the in-memory config only (caller saves). Returns false if this overlay can't be shown in VR.
        bool            nudgeVr( float dx, float dy, float dz, float dw, float dh, float dpitch, float dyaw );

    protected:

        virtual void    onEnable();
        virtual void    onDisable();
        virtual void    onTick();    // once per frame, before drawing: advance state (telemetry, history)
        virtual void    onUpdate();  // draw; called once per surface (screen, VR), with m_renderTarget/m_brush/m_width/m_height set for it
        virtual void    onConfigChanged();
        virtual void    onSessionChanged();
        virtual float2  getDefaultSize();
        virtual bool    hasCustomBackground();
        virtual bool    canShowInVr() const;  // true => can be shown in VR via the OpenXR layer (only one overlay may return true)

        // Widest of the active surfaces, in pixels (e.g. to size a scrolling history)
        int             getMaxSurfaceWidth() const;

        struct Surface
        {
            int width = 0;
            int height = 0;
            Microsoft::WRL::ComPtr<ID2D1RenderTarget>       renderTarget;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>    brush;
        };

        std::string     m_name;
        bool            m_enabled = false;
        bool            m_uiEditEnabled = false;

        // Current draw target, valid only inside onUpdate()
        int             m_width = 0;
        int             m_height = 0;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget>       m_renderTarget;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>    m_brush;

        // Shared by both surfaces
        Microsoft::WRL::ComPtr<ID3D11Device>            m_d3dDevice;
        Microsoft::WRL::ComPtr<ID2D1Factory2>           m_d2dFactory;
        Microsoft::WRL::ComPtr<IDWriteFactory>          m_dwriteFactory;

        // Screen: a layered desktop window
        Surface         m_screen;
        HWND            m_hwnd = 0;
        int             m_xpos = 0;
        int             m_ypos = 0;
        Microsoft::WRL::ComPtr<IDXGISwapChain1>         m_swapChain;
        Microsoft::WRL::ComPtr<IDCompositionDevice>     m_compositionDevice;
        Microsoft::WRL::ComPtr<IDCompositionTarget>     m_compositionTarget;
        Microsoft::WRL::ComPtr<IDCompositionVisual>     m_compositionVisual;

        // VR: an offscreen texture, published to the OpenXR layer
        Surface         m_vrSurface;
        VrPublisher*    m_vr = nullptr;
        VrPlacement     m_vrPlacement;   // heightM always resolved (> 0)
        Microsoft::WRL::ComPtr<ID3D11Texture2D>         m_vrTexture;

    private:

        void            createScreen();
        void            destroyScreen();
        void            createVrSurface( int w, int h );
        void            destroyVr();
        void            loadVrPlacement( VrPlacement& p );
        void            drawSurface( Surface& s, bool isScreen );
        void            migrateConfig();
};
