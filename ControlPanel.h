#pragma once

// The management window ("Slide Guide"): a WebView2 page plus a tray icon, on a thread of its own so
// dragging it, its menus and web view startup never stall the main loop. The window thread only passes
// opaque UTF-8 JSON strings along (see PanelMessages.h); settings, team, iRacing and overlay state and
// picojson belong to the main thread. Neither thread may block on the other, except in panel_stop().

#include <string>
#include <vector>
#include <windows.h>

extern const char* const PANEL_WINDOW_CLASS;     // "SlideGuidePanel"
static const UINT PANEL_WM_SHOW = WM_APP + 1;    // posted by a second copy of the app to bring up the first one's window

void panel_start();                              // create the thread and show the window
void panel_setState( const std::string& json );  // main thread: latest state for the page
bool panel_poll( std::string& json );            // main thread: next command from the page or tray

// One submenu of the overlay's menu: Off, Above and Below, sent back as a "stack" command for `name`.
// An empty name makes it a single disabled line. UTF-8.
struct StackMenuItem { std::string name, label, pos; };
void panel_showStackMenu( const std::vector<StackMenuItem>& items );  // main thread: opens it at the mouse; returns at once

// Main thread, while handling a mouse button press: whether that press (also) closed an open menu
bool panel_closedMenuWithClick();

void giveFocusToIracing();                       // any thread

void panel_stop();                               // close the window, remove the tray icon, join
