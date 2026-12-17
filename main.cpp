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

#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"dcomp.lib")
#pragma comment(lib,"dwrite.lib")


#include <stdlib.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <windows.h>
#include "iracing.h"
#include "Config.h"
#include "OverlayDebug.h"
#include "OverlaySlipAngleFrontRear.h"

enum class Hotkey
{
    UiEdit,
    SlipAngleFR,
    ScrollFaster,
    ScrollSlower
};

static void registerHotkeys()
{
    UnregisterHotKey( NULL, (int)Hotkey::UiEdit );
    UnregisterHotKey( NULL, (int)Hotkey::SlipAngleFR );
    UnregisterHotKey( NULL, (int)Hotkey::ScrollFaster );
    UnregisterHotKey( NULL, (int)Hotkey::ScrollSlower );

    UINT vk, mod;

    if( parseHotkey( g_cfg.getString("General","ui_edit_hotkey","shift-ctrl-r"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::UiEdit, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","toggle_hotkey","shift-ctrl-s"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::SlipAngleFR, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","scroll_faster_hotkey","shift-ctrl-]"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::ScrollFaster, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","scroll_slower_hotkey","shift-ctrl-["),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::ScrollSlower, mod, vk );
}

// Step the slip overlay's scroll speed (pixels per frame) up or down by a small fixed amount
static void stepScrollSpeed( bool faster )
{
    const float step = g_cfg.getFloat( "OverlaySlipAngleFrontRear", "scroll_speed_step", 0.05f );
    const float cur  = g_cfg.getFloat( "OverlaySlipAngleFrontRear", "scroll_speed", OverlaySlipAngleFrontRear::DEFAULT_SCROLL_SPEED );

    float next = cur + (faster ? step : -step);
    next = roundf( next * 1000.0f ) / 1000.0f;  // keep repeated steps from drifting (e.g. 0.9999)
    next = std::min( OverlaySlipAngleFrontRear::MAX_SCROLL_SPEED, std::max( OverlaySlipAngleFrontRear::MIN_SCROLL_SPEED, next ) );

    g_cfg.setFloat( "OverlaySlipAngleFrontRear", "scroll_speed", next );
    printf( "Slip overlay scroll_speed: %.3f px/frame\n", next );
}

static void handleConfigChange( std::vector<Overlay*> overlays, ConnectionStatus status )
{
    registerHotkeys();

    ir_handleConfigChange();

    for( Overlay* o : overlays )
    {
        o->enable( g_cfg.getBool(o->getName(),"enabled",true) && (
            status == ConnectionStatus::DRIVING ||
            status == ConnectionStatus::CONNECTED && o->canEnableWhileNotDriving() ||
            status == ConnectionStatus::DISCONNECTED && o->canEnableWhileDisconnected()
            ));
        o->configChanged();
    }
}

static void giveFocusToIracing()
{
    HWND hwnd = FindWindow( "SimWinClass", NULL );
    if( hwnd )
        SetForegroundWindow( hwnd );
}

int main()
{
    // Bump priority up so we get time from the sim
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    // Load the config and watch it for changes
    g_cfg.load();
    g_cfg.watchForChanges();

    // Register global hotkeys
    registerHotkeys();

    printf("\n====================================================================================\n");
    printf("Welcome to slide-guide-overlays! This app provides overlays for iRacing.\n");
    printf("Based on iRon by L. E. Spalt (https://github.com/lespalt/iRon)\n\n");
    printf("NOTE: Most overlays are only active when iRacing is running and the car is on track.\n\n");
    printf("Current hotkeys:\n");
    printf("    Move and resize overlays:     %s\n", g_cfg.getString("General","ui_edit_hotkey","").c_str() );
    printf("    Toggle slip F/R overlay:      %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","toggle_hotkey","").c_str() );
    printf("    Scroll slip overlay faster:   %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","scroll_faster_hotkey","").c_str() );
    printf("    Scroll slip overlay slower:   %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","scroll_slower_hotkey","").c_str() );
    printf("    Current slip overlay scroll_speed: %.3f px/frame\n", g_cfg.getFloat("OverlaySlipAngleFrontRear","scroll_speed",OverlaySlipAngleFrontRear::DEFAULT_SCROLL_SPEED) );
    printf("\nThis app will generate a file called \'config.json\' in its current directory. This file\n"\
           "stores your settings. You can edit the file at any time, even while running,\n"\
           "to customize your overlays and hotkeys.\n\n");
    printf("To exit, simply close this console window.\n\n");
    printf("Original iRon project: https://github.com/lespalt/iRon\n\n");
    printf("\nHappy Racing!\n");
    printf("====================================================================================\n\n");

    // Create overlays
    std::vector<Overlay*> overlays;
    overlays.push_back( new OverlaySlipAngleFrontRear() );
#ifdef _DEBUG
    overlays.push_back( new OverlayDebug() );
#endif

    ConnectionStatus  status   = ConnectionStatus::UNKNOWN;
    bool              uiEdit   = false;
    unsigned          frameCnt = 0;

    while( true )
    {
        ConnectionStatus prevStatus       = status;
        SessionType      prevSessionType  = ir_session.sessionType;

        // Refresh connection and session info
        status = ir_tick();
        if( status != prevStatus )
        {
            if( status == ConnectionStatus::DISCONNECTED )
                printf("Waiting for iRacing connection...\n");
            else
                printf("iRacing connected (%s)\n", ConnectionStatusStr[(int)status]);

            // Enable user-selected overlays, but only if we're driving
            handleConfigChange( overlays, status );
        }

        if( ir_session.sessionType != prevSessionType )
        {
            for( Overlay* o : overlays )
                o->sessionChanged();
        }

        dbg( "connection status: %s, session type: %s, session state: %d, pace mode: %d, on track: %d, flags: 0x%X", ConnectionStatusStr[(int)status], SessionTypeStr[(int)ir_session.sessionType], ir_SessionState.getInt(), ir_PaceMode.getInt(), (int)ir_IsOnTrackCar.getBool(), ir_SessionFlags.getInt() );

        // Update/render overlays
        {
            if( !g_cfg.getBool("General", "performance_mode_30hz", false) )
            {
                // Update everything every frame, roughly every 16ms (~60Hz)
                for( Overlay* o : overlays )
                    o->update();
            }
            else
            {
                // To save perf, update half of the (enabled) overlays on even frames and the other half on odd, for ~30Hz overall
                int cnt = 0;
                for( Overlay* o : overlays )
                {
                    if( o->isEnabled() )
                        cnt++;

                    if( (cnt & 1) == (frameCnt & 1) )
                        o->update();
                }
            }
        }

        // Watch for config change signal
        if( g_cfg.hasChanged() )
        {
            g_cfg.load();
            handleConfigChange( overlays, status );
        }

        // Message pump
        MSG msg = {};
        while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            // Handle hotkeys
            if( msg.message == WM_HOTKEY )
            {
                if( msg.wParam == (int)Hotkey::UiEdit )
                {
                    uiEdit = !uiEdit;
                    for( Overlay* o : overlays )
                        o->enableUiEdit( uiEdit );

                    // When we're exiting edit mode, attempt to make iRacing the foreground window again for best perf
                    // without the user having to manually click into iRacing.
                    if( !uiEdit )
                        giveFocusToIracing();
                }
                else
                {
                    switch( msg.wParam )
                    {
                    case (int)Hotkey::SlipAngleFR:
                        g_cfg.setBool( "OverlaySlipAngleFrontRear", "enabled", !g_cfg.getBool("OverlaySlipAngleFrontRear","enabled",true) );
                        break;
                    case (int)Hotkey::ScrollFaster:
                        stepScrollSpeed( true );
                        break;
                    case (int)Hotkey::ScrollSlower:
                        stepScrollSpeed( false );
                        break;
                    }

                    g_cfg.save();
                    handleConfigChange( overlays, status );
                }
            }

            TranslateMessage(&msg);
            DispatchMessage(&msg);            
        }

        frameCnt++;
    }

    for( Overlay* o : overlays )
        delete o;
}
