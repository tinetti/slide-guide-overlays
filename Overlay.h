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
#include <functional>
#include <string>
#include <dxgi1_6.h>
#include <d3d11_4.h>
#include <d2d1_3.h>
#include <dcomp.h>
#include <dwrite.h>
#include <wrl.h>
#include "util.h"
#include "StackLayout.h"
#include "VrPublisher.h"
#include "Zoom.h"
#include "TextSize.h"

// What is saved about where an overlay is: its row on screen (StackLayout.h) and in VR
struct OverlayPlacement { RowRect row; VrPlacement vr; };

// The section with the switches for everything that can show in VR: "enabled" ("Hide panels"), "monitor_enabled" and "vr_enabled"
static const char* const PANELS_SECTION = "OverlaySlipAngleFrontRear";

class Overlay
{
    public:

                        Overlay( const std::string name );
        virtual         ~Overlay();

        std::string     getName() const;
        virtual bool    canEnableWhileNotDriving() const;

        virtual bool    isSwitchedOn() const;    // in the settings, wherever it shows
        bool            canShowInVr() const;     // then the switches for monitors and VR are for it too

        void            enable( bool on );
        bool            isEnabled() const;

        void            enableUiEdit( bool on );
        bool            isUiEditEnabled() const;

        void            configChanged();

        // Whether anything can show overlays in VR on this PC. Without it nothing is drawn for that. Takes effect with configChanged().
        static void     setVrAvailable( bool on ) { vrAvailable() = on; }
        static bool     isVrOn();                // available, and switched on in the settings
        static bool     isMonitorOn();           // switched on there too

        void            update();

        // Buttons drawn by the overlay, in client coordinates. They work in and outside of Move & resize.
        virtual bool    isButton( int x, int y ) const { return false; }
        virtual void    onButton( int x, int y, bool down ) {}  // pressed or released on one

        void            setWindowPosAndSize( int x, int y, int w, int h, bool callSetWindowPos=true );
        // The user moved or resized the window to `window`: saves the anchor row, not the whole window
        void            placedByUser( const RECT& window, bool resized );
        bool            isPlacing() const;       // the app places the window itself: nothing to save
        bool            applySavedPos();         // after a drag: whole rows, and what depends on the size. False if there was none. Not from the window procedure.

        // The mouse was pressed on it in Move & resize. Called from its window procedure, so it only takes note of it.
        void            onSelect() { if( canShowInVr() ) pressed() = this; }
        static Overlay* takePressed();           // the last one, for the main loop right after the message. NULL = none since the last call.
        void            setSelected( bool on );  // marked in Move & resize as the one that the arrow keys move in VR

        // Move the VR panel by (dx,dy,dz) meters, grow it by dw (width) / dh (height) meters, tilt it by
        // dpitch degrees and turn it by dyaw degrees (positive = face turns right). Updates the in-memory config only (caller saves). Returns false if this overlay isn't shown in VR.
        bool            nudgeVr( float dx, float dy, float dz, float dw, float dh, float dpitch, float dyaw );

    protected:

        static bool&    vrAvailable() { static bool on = false; return on; }
        static Overlay*& pressed() { static Overlay* o = nullptr; return o; }

        virtual void    onDisable();
        virtual void    onSample();           // once in each update, before anything is drawn
        virtual void    onUpdate();           // draws into m_renderTarget: in one update for the window, for VR or for both
        virtual void    onConfigChanged();
        virtual float2  getDefaultSize();
        virtual OverlayPlacement getDefaultPlacement();
        virtual bool    hasCustomBackground();
        // From a row's width and height, and the zoom in percent that they have already, to the whole stack with rows like that,
        // as g_cfg has it now. Here only the row.
        virtual std::function<StackSpan( int, int, int )> getStack() const;
        virtual int     getLeastRow() const { return MIN_ROW_HEIGHT; }     // height of the anchor row as saved, from g_cfg
        virtual int     getPartCount() const { return 1; }  // how many rows and strips are drawn
        int             windowRowHeight() const;    // of the rows in the window
        virtual int     getSideBox() const;   // width of what is beside the rows, in pixels as shown, from g_cfg. 0 = nothing
        int             rowLeft() const;      // where the rows are in what is drawn now: all of it but the box
        int             rowWidth() const;
        virtual OverlayPlacement readPlacement();                        // from g_cfg, here from the section m_name
        virtual void    writePlacement( const OverlayPlacement& p );     // to g_cfg, in memory only: callers save
        virtual bool    isClickThrough() const { return false; }     // outside of Move & resize the window never takes the mouse. Never changes, because the window is made for it.
        virtual int     getVrSlot() const;    // its own slot in VrShared.h, mirrored into VR via the OpenXR layer. -1 = not shown in VR.
        virtual int     getZoom( bool vr ) const;    // percent, on screen or in VR
        virtual int     getTextSize( bool vr ) const;    // the same
        int             minRowHeight() const;        // of the rows in the window
        void            draw();               // everything, into m_renderTarget
        bool            prepareVrImage( const VrPlacement& whole );     // false: there is none to draw into
        void            updateOnMonitors();   // shows or hides the window; in Move & resize it always shows

        std::string     m_name;
        VrPublisher*    m_vr = nullptr;
        VrPlacement     m_vrPlacement;        // as saved, without the zoom
        RowRect         m_savedRow = {};      // the same
        RowRect         m_placedRow = {};     // what it was when configChanged() placed the window: a drag is calculated from there
        int             m_zoomScreen = 100;   // since configChanged()
        int             m_zoomVr = 100;
        int             m_textScreen = 100;   // percent, the same
        int             m_textVr = 100;
        HWND            m_hwnd = 0;
        bool            m_enabled = false;
        bool            m_uiEditEnabled = false;
        bool            m_onMonitors = true;  // false: only drawn for VR, the window is hidden
        FramePace       m_vrPace;             // used then
        bool            m_selected = false;
        bool            m_posSaved = false;  // since applySavedPos()
        bool            m_placing = false;   // see isPlacing()
        int             m_xpos = 0;
        int             m_ypos = 0;
        int             m_width = 0;
        int             m_height = 0;
        bool            m_drawVr = false;  // what onUpdate() draws now: the image for VR, else the window
        int             m_drawWidth = 0;   // its size
        int             m_drawHeight = 0;
        SideBox         m_drawBox;         // m_box, in its pixels
        float           m_textPx = TEXT_PX;
        VrImageSettle   m_vrSettle;
        VrImageSize     m_vrImage = { 0, 0 };
        int             m_vrImageText = 0; // m_textVr when the image was last logged
        int             m_leastRow = MIN_ROW_HEIGHT;    // getLeastRow()
        std::function<StackSpan( int, int, int )> m_stack = Overlay::getStack();   // getStack(), that m_ypos and m_height include
        SideBox         m_box;             // that m_xpos and m_width include

        Microsoft::WRL::ComPtr<ID3D11Device>            m_d3dDevice;
        Microsoft::WRL::ComPtr<IDXGISwapChain1>         m_swapChain;
        Microsoft::WRL::ComPtr<ID2D1Factory2>           m_d2dFactory;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget>       m_renderTarget;     // one of the next two; the window's except while drawing for VR
        Microsoft::WRL::ComPtr<ID2D1RenderTarget>       m_windowTarget;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget>       m_vrTarget;
        Microsoft::WRL::ComPtr<ID3D11Texture2D>         m_vrTexture;
        Microsoft::WRL::ComPtr<IDCompositionDevice>     m_compositionDevice;
        Microsoft::WRL::ComPtr<IDCompositionTarget>     m_compositionTarget;
        Microsoft::WRL::ComPtr<IDCompositionVisual>     m_compositionVisual;
        Microsoft::WRL::ComPtr<IDWriteFactory>          m_dwriteFactory;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>    m_brush;
};
