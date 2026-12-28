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

// Create the thread and show the window. The saved size of its client area at 96 dpi, 0 = none (WindowSize.h). A new
// one comes as a "windowSize" command.
void panel_start( int savedW, int savedH );
void panel_setState( const std::string& json );  // main thread: latest state for the page
bool panel_poll( std::string& json );            // main thread: next command from the page or tray

// One line of the overlay's menu, or a submenu if it has children. UTF-8.
struct MenuEntry
{
    std::string label, command;     // command: JSON for panel_poll() when chosen. No command and no children: a disabled line, which can be checked
    bool        checked = false, radio = false, separatorBefore = false;
    std::vector<MenuEntry> children;
};
void panel_showStackMenu( const std::vector<MenuEntry>& menu );  // main thread: opens it at the mouse; returns at once

// Main thread, while handling a mouse button press: whether that press (also) closed an open menu
bool panel_closedMenuWithClick();

void panel_pickFile( bool garage61 );            // main thread: lets the user choose an .ibt file, or a Garage 61 .csv file; returns at once
bool panel_pickedFile( std::wstring& path );     // main thread: the file they chose, once

void giveFocusToIracing();                       // any thread

// Main thread: the line about a newer version in the tray menu, which opens the window. UTF-8, empty = none.
void panel_setTrayUpdate( const std::string& label );

void panel_stop();                               // close the window, remove the tray icon, join
