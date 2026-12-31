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
#include "Clock.h"
#include "Config.h"
#include "OverlaySlipAngleFrontRear.h"
#include "ReferenceLap.h"
#include "SessionLog.h"
#include "SidePosition.h"
#include "TeamTelemetry.h"
#include "ControlPanel.h"
#include "Garage61File.h"
#include "LapImport.h"
#include "LayoutFile.h"
#include "Layouts.h"
#include "PanelMessages.h"
#include "Update.h"
#include "Version.h"
#include "VrLayerSetup.h"

enum class Hotkey
{
    UiEdit,
    SlipAngleFR,
    ScrollFaster,
    ScrollSlower,
    Exit,

    // Only registered while UI edit mode is on. The nudge keys take the arrow keys from every app.
    SelectStack,
    VrFirst = 100,
    ZoomFirst = 200
};

// UI edit mode keys for the selected stack in VR: arrows move it, ctrl-up/down move it away/closer,
// shift-left/right change its width, shift-up/down its height, shift-ctrl-up/down tilt it
// (up = face turns upward, top away from you) and shift-ctrl-left/right turn it (right = face
// turns to the right, left edge away from you)
struct VrNudgeKey { UINT mod; UINT vk; float dx, dy, dz, dw, dh, dpitch, dyaw; const char* label; };
static const VrNudgeKey VrNudgeKeys[] =
{
    { 0,                     VK_LEFT,  -1, 0, 0, 0, 0, 0, 0,  "left" },
    { 0,                     VK_RIGHT,  1, 0, 0, 0, 0, 0, 0,  "right" },
    { 0,                     VK_UP,     0, 1, 0, 0, 0, 0, 0,  "up" },
    { 0,                     VK_DOWN,   0,-1, 0, 0, 0, 0, 0,  "down" },
    { MOD_CONTROL,           VK_UP,     0, 0,-1, 0, 0, 0, 0,  "ctrl-up" },
    { MOD_CONTROL,           VK_DOWN,   0, 0, 1, 0, 0, 0, 0,  "ctrl-down" },
    { MOD_SHIFT,             VK_RIGHT,  0, 0, 0, 1, 0, 0, 0,  "shift-right" },
    { MOD_SHIFT,             VK_LEFT,   0, 0, 0,-1, 0, 0, 0,  "shift-left" },
    { MOD_SHIFT,             VK_UP,     0, 0, 0, 0, 1, 0, 0,  "shift-up" },
    { MOD_SHIFT,             VK_DOWN,   0, 0, 0, 0,-1, 0, 0,  "shift-down" },
    { MOD_SHIFT|MOD_CONTROL, VK_UP,     0, 0, 0, 0, 0, 1, 0,  "shift-ctrl-up" },
    { MOD_SHIFT|MOD_CONTROL, VK_DOWN,   0, 0, 0, 0, 0,-1, 0,  "shift-ctrl-down" },
    { MOD_SHIFT|MOD_CONTROL, VK_RIGHT,  0, 0, 0, 0, 0, 0, 1,  "shift-ctrl-right" },
    { MOD_SHIFT|MOD_CONTROL, VK_LEFT,   0, 0, 0, 0, 0, 0,-1,  "shift-ctrl-left" },
};
static const int VrNudgeKeyCount = (int)(sizeof(VrNudgeKeys) / sizeof(VrNudgeKeys[0]));

// UI edit mode keys for the zoom of all stacks. By key code, because parseHotkey() takes + and - as separators.
struct ZoomKey { UINT mod; UINT vk; bool vr, in; const char* label; };
static const ZoomKey ZoomKeys[] =
{
    { MOD_CONTROL,           VK_OEM_PLUS,  false, true,  "ctrl and +" },
    { MOD_CONTROL,           VK_OEM_MINUS, false, false, "ctrl and -" },
    { MOD_CONTROL,           VK_ADD,       false, true,  "ctrl and + on the number pad" },
    { MOD_CONTROL,           VK_SUBTRACT,  false, false, "ctrl and - on the number pad" },
    { MOD_SHIFT|MOD_CONTROL, VK_OEM_PLUS,  true,  true,  "shift-ctrl and +" },
    { MOD_SHIFT|MOD_CONTROL, VK_OEM_MINUS, true,  false, "shift-ctrl and -" },
    { MOD_SHIFT|MOD_CONTROL, VK_ADD,       true,  true,  "shift-ctrl and + on the number pad" },
    { MOD_SHIFT|MOD_CONTROL, VK_SUBTRACT,  true,  false, "shift-ctrl and - on the number pad" },
};
static const int ZoomKeyCount = (int)(sizeof(ZoomKeys) / sizeof(ZoomKeys[0]));

static void registerUiEditHotkeys( bool on )
{
    for( int i = 0; i < ZoomKeyCount; ++i )
    {
        UnregisterHotKey( NULL, (int)Hotkey::ZoomFirst + i );
        // Repeats too
        if( on && !RegisterHotKey( NULL, (int)Hotkey::ZoomFirst + i, ZoomKeys[i].mod, ZoomKeys[i].vk ) )
            printf( "Could not register %s for the zoom (in use by another app?)\n", ZoomKeys[i].label );
    }

    for( int i = 0; i < VrNudgeKeyCount; ++i )
    {
        UnregisterHotKey( NULL, (int)Hotkey::VrFirst + i );
        // No MOD_NOREPEAT: holding a key keeps nudging
        if( on && !RegisterHotKey( NULL, (int)Hotkey::VrFirst + i, VrNudgeKeys[i].mod, VrNudgeKeys[i].vk ) )
            printf( "Could not register %s for VR panel adjustment (in use by another app?)\n", VrNudgeKeys[i].label );
    }

    UnregisterHotKey( NULL, (int)Hotkey::SelectStack );
    UINT vk, mod;
    const std::string select = g_cfg.getString( "General", "vr_select_hotkey", "ctrl-shift-n" );
    if( on && parseHotkey( select, &mod, &vk ) && !RegisterHotKey( NULL, (int)Hotkey::SelectStack, mod, vk ) )
        printf( "Could not register %s for selecting what the arrow keys move (in use by another app?)\n", select.c_str() );
}

static void registerHotkeys()
{
    UnregisterHotKey( NULL, (int)Hotkey::UiEdit );
    UnregisterHotKey( NULL, (int)Hotkey::SlipAngleFR );
    UnregisterHotKey( NULL, (int)Hotkey::ScrollFaster );
    UnregisterHotKey( NULL, (int)Hotkey::ScrollSlower );
    UnregisterHotKey( NULL, (int)Hotkey::Exit );

    UINT vk, mod;

    if( parseHotkey( g_cfg.getString("General","ui_edit_hotkey","ctrl-shift-m"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::UiEdit, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","toggle_hotkey","shift-ctrl-s"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::SlipAngleFR, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","scroll_faster_hotkey","shift-ctrl-]"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::ScrollFaster, mod, vk );

    if( parseHotkey( g_cfg.getString("OverlaySlipAngleFrontRear","scroll_slower_hotkey","shift-ctrl-["),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::ScrollSlower, mod, vk );

    if( parseHotkey( g_cfg.getString("General","exit_hotkey","ctrl-shift-w"),&mod,&vk) )
        RegisterHotKey( NULL, (int)Hotkey::Exit, mod, vk );
}

// Make the graphs show less time, so they scroll faster, or more
static void stepDuration( bool faster )
{
    const float step = g_cfg.getFloat( "OverlaySlipAngleFrontRear", "duration_step_s", 2 );
    const float next = OverlaySlipAngleFrontRear::readDuration() + (faster ? -step : step);
    OverlaySlipAngleFrontRear::writeDuration( next );
    printf( "Graphs show %.1f s\n", OverlaySlipAngleFrontRear::readDuration() );
}

static_assert( PANEL_MAX_TEXT == MAX_LAYOUT_FILE, "The window must read enough of a layout file" );

// The change that a window command asks for, in memory only. False, without a change, when it's impossible.
static bool changeLayout( const PanelCommand& cmd )
{
    Layout layout = OverlaySlipAngleFrontRear::readLayout();
    bool ok = false;
    switch( cmd.type )
    {
    case PanelCommand::AddPanel:
    {
        const Metric m = { "slip", "me" };
        ok = cmd.at == "new" ? addStack( layout, m, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) )
                             : addPanel( layout, cmd.panel, cmd.at == "above", m );
        break;
    }
    case PanelCommand::MovePanel:
        ok = movePanel( layout, cmd.panel, cmd.on );
        break;
    case PanelCommand::PlacePanel:
        ok = cmd.at == "new" ? splitPanel( layout, cmd.panel, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) )
                             : placePanel( layout, cmd.panel, cmd.at == "above", cmd.next );
        break;
    case PanelCommand::PlaceWidget:
        ok = placeWidget( layout, cmd.widget, cmd.dropAt, cmd.next, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
        break;
    case PanelCommand::RemovePanel:
        ok = removePanel( layout, cmd.panel );
        break;
    case PanelCommand::DropMetric:
    {
        const DropResult r = dropMetric( layout, cmd.metric, cmd.source, cmd.dropAt, cmd.panel, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
        ok = r == DropResult::Done || r == DropResult::WentToBack || r == DropResult::Promoted;
        break;
    }
    case PanelCommand::SetMate:
        ok = setMate( layout, cmd.slot, cmd.text );
        break;
    }
    if( ok )
        OverlaySlipAngleFrontRear::writeLayout( layout );
    return ok;
}

static bool isLayoutCommand( const PanelCommand& cmd )
{
    return cmd.type == PanelCommand::AddPanel || cmd.type == PanelCommand::MovePanel ||
           cmd.type == PanelCommand::PlacePanel || cmd.type == PanelCommand::PlaceWidget || cmd.type == PanelCommand::RemovePanel ||
           cmd.type == PanelCommand::DropMetric || cmd.type == PanelCommand::SetMate;
}

static picojson::value savedValue( const char* section, const char* key )
{
    return g_cfg.getValue( section, key );
}

// Settings from before a panel could have several metrics. Must run before anything reads the layout, because old panels
// count as invalid there.
static void convertLayout()
{
    g_cfg.keepOldFile( needsConversion( savedValue ) );     // before anything here saves
    const std::string myName = teamMyName( g_cfg.getString( "General", "team_name", "" ), "", g_cfg.getString( "General", "iracing_name", "" ), 0 );
    Layout layout;
    std::vector<std::string> leftOut;
    if( !convertOldLayout( g_cfg.getValue( "Layout", "stacks" ), myName, layout, leftOut ) )
        return;
    OverlaySlipAngleFrontRear::writeLayout( layout );
    g_cfg.save();
    std::string names;
    for( const std::string& name : leftOut )
        names += ( names.empty() ? "" : ", " ) + name;
    printf( "layout: converted%s%s\n", names.empty() ? "" : ", left out panels for ", names.c_str() );
}

// The saved layouts, as in Layout.saved and Layout.open
static Layouts g_layouts;

// The changes to the open one that can be taken back
static LayoutUndo g_undo;

// In memory only: callers save
static void setLayouts( const Layouts& l )
{
    g_layouts = l;
    g_cfg.setValue( "Layout", "saved", layoutsToJson( l ) );
    g_cfg.setValue( "Layout", "open", picojson::value( (double)l.open ) );
}

// Puts what the user changed into the open layout. Whatever changes the stacks must call this, but never from a window
// procedure, which runs many times during a drag. keys: with the VR keys. In memory only: callers save.
static void keepLayout( bool keys = false )
{
    Layouts l = g_layouts;
    if( keepChange( l, OverlaySlipAngleFrontRear::readLayout(), g_undo, keys, GetTickCount64() / 1000.0 ) )
        setLayouts( l );
}

// Settings from before the corner list and marker were widgets: they had a place for all layouts, so every layout gets them.
// Then their switches are off, which is why this happens once.
static void convertOldWidgets( Layouts& l, Layout& inUse )
{
    const std::vector<OldWidget> widgets = oldWidgets( savedValue, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
    if( widgets.empty() )
        return;
    OverlaySlipAngleFrontRear::readDuration();  // it can depend on whether there were stacks
    convertWidgets( l, inUse, widgets );
    setLayouts( l );
    OverlaySlipAngleFrontRear::writeLayout( inUse );
    g_cfg.setValue( "CornerList", "enabled", picojson::value( false ) );
    g_cfg.setValue( "CornerMarker", "enabled", picojson::value( false ) );
    g_cfg.save();
    printf( "layout: converted the corner list and marker\n" );
}

// Settings from when Reference Side was a strip in a panel, with a size for all of them. Reading the layouts made it a widget
// already, with the height that it had at 100%. The setting is 100 from here on, in every config, or a widget that is added later
// would grow at the next start. It is saved together with the layouts, so that nothing is multiplied twice.
static void convertOldSideSize( Layouts& l, Layout& inUse )
{
    const int percent = OverlaySlipAngleFrontRear::readOldSideSize();
    OverlaySlipAngleFrontRear::clearOldSideSize();
    if( percent == 100 || !convertSideSize( l, inUse, percent ) )
        return;
    OverlaySlipAngleFrontRear::readDuration();  // it can depend on whether there were stacks
    setLayouts( l );
    OverlaySlipAngleFrontRear::writeLayout( inUse );
    g_cfg.save();
    printf( "layout: converted the size of Reference Side\n" );
}

// Makes the panels in use and the open layout the same. Doesn't save that: until something else is saved, the next start
// does the same. Must run after convertLayout().
static void loadLayouts()
{
    g_undo = LayoutUndo();
    const bool converted = needsConversion( savedValue );
    size_t leftOut = 0;
    bool openFound = false;
    Layouts l = layoutsFromJson( g_cfg.getValue( "Layout", "saved" ), g_cfg.getValue( "Layout", "open" ), &leftOut, &openFound );
    if( leftOut )
        printf( "layouts: left out %d in config.json that can't be used\n", (int)leftOut );
    // Not readLayout(): its start layout would replace a good one
    Layout inUse = layoutFromJson( g_cfg.getValue( "Layout", "stacks" ), g_cfg.getValue( "Layout", "mates" ) );
    const std::string before = layoutToJson( inUse ).serialize();
    const bool first = l.all.empty();
    if( !settleLayouts( l, openFound, inUse ) )
        printf( "layouts: left out the panels in use, which belong to no layout: there is no room for another one\n" );
    setLayouts( l );
    if( converted )     // also if reading them was the only change, or they would count as old at every start
        OverlaySlipAngleFrontRear::readDuration();  // it can depend on whether there were stacks
    if( converted || !first && layoutToJson( inUse ).serialize() != before )    // not the start layout: readDuration() checks whether there are stacks
        OverlaySlipAngleFrontRear::writeLayout( inUse );
    convertOldWidgets( l, inUse );
    convertOldSideSize( l, inUse );
}

static bool isLayoutsCommand( const PanelCommand& cmd )
{
    return cmd.type == PanelCommand::OpenLayout || cmd.type == PanelCommand::NewLayout || cmd.type == PanelCommand::DuplicateLayout ||
           cmd.type == PanelCommand::UndoLayout || cmd.type == PanelCommand::RenameLayout || cmd.type == PanelCommand::DeleteLayout;
}

// What a window command asks for, in memory only. opened: another layout is open now. False, without a change,
// when it's impossible.
static bool changeLayouts( const PanelCommand& cmd, bool& opened )
{
    keepLayout();   // whatever came before, so that nothing is lost
    Layouts l = g_layouts;
    Layout inUse = OverlaySlipAngleFrontRear::readLayout();
    bool ok = false;
    switch( cmd.type )
    {
    case PanelCommand::OpenLayout:
        ok = openLayout( l, cmd.layout, inUse );
        break;
    case PanelCommand::NewLayout:
        ok = addLayout( l, "New layout", orStartLayout( Layout() ).stacks ) && openLayout( l, l.all.back().id, inUse );
        break;
    case PanelCommand::DuplicateLayout:
    {
        const SavedLayout from = *findLayout( l, l.open );
        ok = addLayout( l, from.name, from.stacks ) && openLayout( l, l.all.back().id, inUse );
        break;
    }
    case PanelCommand::UndoLayout:
        ok = undoChange( l, inUse, g_undo );
        break;
    case PanelCommand::RenameLayout:
        ok = renameLayout( l, cmd.layout, cmd.text );
        break;
    case PanelCommand::DeleteLayout:
        ok = deleteLayout( l, cmd.layout, inUse );
        break;
    }
    if( !ok )
        return false;
    opened = l.open != g_layouts.open;
    if( opened )
        g_undo = LayoutUndo();
    setLayouts( l );
    if( opened || cmd.type == PanelCommand::UndoLayout )
        OverlaySlipAngleFrontRear::writeLayout( inUse );
    return true;
}

static const char* const NO_ROOM_FOR_LAYOUT = "Delete a layout first";

// The panels in use, under the open layout's name
static PortableLayout portableLayout()
{
    PortableLayout p;
    p.name = findLayout( g_layouts, g_layouts.open )->name;
    p.screenW = GetSystemMetrics( SM_CXSCREEN );
    p.screenH = GetSystemMetrics( SM_CYSCREEN );
    p.stacks = OverlaySlipAngleFrontRear::readLayout().stacks;
    return p;
}

static void exportLayout()
{
    const PortableLayout p = portableLayout();
    panel_saveFile( layoutFileName( p.name ), layoutFileText( p ) );
}

// Adds a layout from elsewhere without opening it, so that nothing is lost. In memory only. False if there is no room.
// note: what happened, for the user.
static bool addPortableLayout( PortableLayout p, std::string& note )
{
    Layouts l = g_layouts;
    centerStacks( p.stacks, p.screenW, p.screenH, GetSystemMetrics( SM_CXSCREEN ), GetSystemMetrics( SM_CYSCREEN ) );
    if( !addLayout( l, p.name, p.stacks ) )
    {
        note = NO_ROOM_FOR_LAYOUT;
        return false;
    }
    setLayouts( l );
    note = "\"" + l.all.back().name + "\" added";
    return true;
}

// The overlay that the arrow keys move in VR. Not a setting. NULL = none yet.
static Overlay* g_selected = nullptr;

static Overlay* findStackOverlay( const std::vector<Overlay*>& overlays, int id )
{
    for( Overlay* o : overlays )
    {
        const OverlaySlipAngleFrontRear* stack = dynamic_cast<OverlaySlipAngleFrontRear*>( o );
        if( stack && stack->stackId() == id )
            return o;
    }
    return nullptr;
}

// One overlay for each stack in the layout. Returns the new ones. Not from a window procedure: a drag runs
// a message loop of its own, inside the overlay that could be deleted here.
static std::vector<Overlay*> syncStacks( std::vector<Overlay*>& overlays )
{
    const Layout layout = OverlaySlipAngleFrontRear::readLayout();
    std::vector<int> existing;
    uint32_t usedSlots = 0;
    for( size_t i = 0; i < overlays.size(); )
    {
        const OverlaySlipAngleFrontRear* o = dynamic_cast<OverlaySlipAngleFrontRear*>( overlays[i] );
        const Stack* stack = findStack( layout, o->stackId() );
        // With panels it has any slot for those, else the one of its widgets. Another slot and another kind of window need a new overlay.
        const int slot = stack ? widgetSlot( *stack ) : -1;
        const bool same = slot < 0 ? o->getVrSlot() < (int)MAX_STACKS : o->getVrSlot() == slot;
        if( !stack || !same || o->isClickThrough() != OverlaySlipAngleFrontRear::letsClicksThrough( *stack ) )
        {
            if( o == g_selected )
                g_selected = nullptr;   // a new one can get the same address
            delete o;
            overlays.erase( overlays.begin() + i );
            continue;
        }
        existing.push_back( o->stackId() );
        usedSlots |= 1u << o->getVrSlot();
        ++i;
    }

    // A stack keeps its VR slot until it is deleted. All of those have hidden theirs by now.
    static_assert( MAX_STACKS <= VR_SHARED_STACK_SLOTS, "Every stack needs a VR slot" );
    std::vector<Overlay*> added;
    for( const Stack& stack : layout.stacks )
    {
        if( std::find( existing.begin(), existing.end(), stack.id ) != existing.end() )
            continue;
        const int fixed = widgetSlot( stack );
        const int slot = fixed < 0 ? vrFreeSlot( usedSlots ) : fixed;
        usedSlots |= 1u << slot;
        added.push_back( new OverlaySlipAngleFrontRear( stack.id, slot, OverlaySlipAngleFrontRear::letsClicksThrough( stack ) ) );
    }
    overlays.insert( overlays.end(), added.begin(), added.end() );
    return added;
}

// What can be selected: the stacks, in the order of the layout. Only after syncStacks(), which leaves at least one.
static std::vector<Overlay*> selectable( const std::vector<Overlay*>& overlays )
{
    std::vector<Overlay*> all;
    for( const Stack& stack : OverlaySlipAngleFrontRear::readLayout().stacks )
        if( Overlay* o = findStackOverlay( overlays, stack.id ) )
            all.push_back( o );
    return all;
}

// Selects this one, or the first one if it can't be. With only one there is nothing to mark.
static void selectOverlay( const std::vector<Overlay*>& overlays, Overlay* wanted )
{
    const std::vector<Overlay*> all = selectable( overlays );
    g_selected = std::find( all.begin(), all.end(), wanted ) != all.end() ? wanted : all[0];
    for( Overlay* o : overlays )
        o->setSelected( o == g_selected && all.size() > 1 );
}

static void selectNextOverlay( const std::vector<Overlay*>& overlays )
{
    const std::vector<Overlay*> all = selectable( overlays );
    const size_t next = std::find( all.begin(), all.end(), g_selected ) - all.begin() + 1;
    selectOverlay( overlays, next < all.size() ? all[next] : nullptr );
}

// uiEdit: in move & resize mode every switched-on overlay is shown, whatever iRacing is doing
static void handleConfigChange( std::vector<Overlay*>& overlays, ConnectionStatus status, bool uiEdit )
{
    const std::vector<Overlay*> added = syncStacks( overlays );
    selectOverlay( overlays, g_selected );

    registerHotkeys();

    laps_handleConfigChange();
    sessions_handleConfigChange();
    team_init();

    const bool somewhere = Overlay::isMonitorOn() || Overlay::isVrOn();
    for( Overlay* o : overlays )
    {
        const bool shows = somewhere || !o->canShowInVr();  // these switches are only for overlays with a VR slot
        o->enable( o->isSwitchedOn() && (
            uiEdit ||
            shows && (
                status == ConnectionStatus::DRIVING ||
                status == ConnectionStatus::CONNECTED && o->canEnableWhileNotDriving()
            )));
        o->configChanged();
    }

    // Only now that they are in place: this shows them
    if( uiEdit )
        for( Overlay* o : added )
            o->enableUiEdit( true );
}

// config.json is in the working directory. When it isn't writable, as
// when the app is started from its install folder in Program Files, switch to
// %APPDATA%\SlideGuideOverlays instead. A writable working directory (e.g. the build output
// folder) keeps working as before.
static void chooseConfigFolder()
{
    HANDLE h = CreateFileA( "slide-guide-write-test.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL );
    if( h != INVALID_HANDLE_VALUE )
    {
        CloseHandle( h );
        return;
    }

    char appdata[MAX_PATH];
    const DWORD n = GetEnvironmentVariableA( "APPDATA", appdata, MAX_PATH );
    if( n == 0 || n >= MAX_PATH )
        return;

    const std::string dir = std::string( appdata ) + "\\SlideGuideOverlays";
    CreateDirectoryA( dir.c_str(), NULL );
    if( !SetCurrentDirectoryA( dir.c_str() ) )
        printf( "Could not use %s for settings.\n", dir.c_str() );
}

// One copy at a time. If another one runs, bring up its window and return false. The mutex is owned
// (and released by Windows on exit), so starting the app while an old copy is still exiting works.
static bool claimSingleInstance()
{
    HANDLE mutex = CreateMutexA( NULL, TRUE, "Local\\SlideGuideOverlays" );
    if( mutex && GetLastError() != ERROR_ALREADY_EXISTS )
        return true;

    // The other copy may still be starting: look for its window for 2 s
    for( int i = 0; i < 20; ++i )
    {
        if( HWND hwnd = FindWindowA( PANEL_WINDOW_CLASS, NULL ) )
        {
            DWORD pid = 0;
            GetWindowThreadProcessId( hwnd, &pid );
            AllowSetForegroundWindow( pid );
            PostMessageA( hwnd, PANEL_WM_SHOW, 0, 0 );
            return false;
        }
        if( !mutex )
            Sleep( 100 );
        else if( WaitForSingleObject( mutex, 100 ) != WAIT_TIMEOUT )
            return true;
    }
    return false;
}

// There is no console
static void openLog()
{
    wchar_t path[MAX_PATH + 40];
    const DWORD n = GetTempPathW( MAX_PATH, path );
    if( n > 0 && n < MAX_PATH )
        wcscat( path, L"slide-guide-overlays.log" );
    if( n == 0 || n >= MAX_PATH || !_wfreopen( path, L"w", stdout ) )
        freopen( "NUL", "w", stdout );
    setvbuf( stdout, NULL, _IONBF, 0 );
}

static std::string wideToUtf8( const std::wstring& w )
{
    std::string s( WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL ), '\0' );
    WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), NULL, NULL );
    return s;
}

// For the window. Every change of a setting tries again, so it goes when the reason does.
static std::string notSavedText()
{
    if( g_cfg.notSaved().empty() )
        return std::string();
    wchar_t folder[MAX_PATH] = L"";
    GetCurrentDirectoryW( MAX_PATH, folder );
    return "Your changes aren't being saved, and are lost when you exit: " + g_cfg.notSaved() + ". Check that the disk isn't full and that the app can write to " +
           wideToUtf8( folder ) + ". Then change any setting to try again.";
}

// Names the current session's track and car, for laps that don't say which they are for. Empty without a session: the
// names in ir_session stay after iRacing closes.
static std::string lapSession( ConnectionStatus status )
{
    if( status != ConnectionStatus::CONNECTED && status != ConnectionStatus::DRIVING || ir_session.trackName.empty() || ir_session.carPath.empty() )
        return std::string();
    return lapFileStem( ir_session.trackName, ir_session.carPath );
}

static std::string buildPanelState( ConnectionStatus status, bool uiEdit, const VrLayerSetup& vrLayer, const LapImport& lapImport,
                                    const std::string& layoutNote, const std::string& version, const Updater& updater )
{
    PanelState s;
    s.iracing = status == ConnectionStatus::DRIVING ? "driving" : status == ConnectionStatus::CONNECTED ? "connected" : "disconnected";
    s.teamSetUp = team_isSetUp();
    s.teammate = team_teammateName();
    s.outdated = team_outdated( version );
    s.overlays.push_back( std::make_pair( "OverlaySlipAngleFrontRear", g_cfg.getBool( "OverlaySlipAngleFrontRear", "enabled", true ) ) );
    s.moveResize = uiEdit;
    s.monitors = Overlay::isMonitorOn();
    s.vr = g_cfg.getBool( "OverlaySlipAngleFrontRear", "vr_enabled", true );
    s.vrLayerInstalled = vrLayer.installed();
    s.vrLayerStatus = vrLayer.status();
    s.changingPedals = g_cfg.getBool( "OverlaySlipAngleFrontRear", "only_changing_pedals", true );
    s.duration = OverlaySlipAngleFrontRear::readDuration();
    s.zoomScreen = OverlaySlipAngleFrontRear::readZoom( false );
    s.zoomVr = OverlaySlipAngleFrontRear::readZoom( true );
    s.textScreen = OverlaySlipAngleFrontRear::readTextSize( false );
    s.textVr = OverlaySlipAngleFrontRear::readTextSize( true );
    s.opacity = OverlaySlipAngleFrontRear::readOpacity();
    s.gearTint = OverlaySlipAngleFrontRear::readGearTint();
    s.slipFill = OverlaySlipAngleFrontRear::readSlipFill();
    s.border = OverlaySlipAngleFrontRear::readBorder();
    s.cornerSize = OverlaySlipAngleFrontRear::readCornerSize();
    s.showText = g_cfg.getBool( "OverlaySlipAngleFrontRear", "show_text", true );
    s.cornerRules = corners_readRules();
    s.corners = (int)corners_board().corners().size();
    s.markerAtBrake = CornerMarkers::readAtBrake();
    s.flashMs = CornerMarkers::readFlashMs();
    s.cornerBell = CornerMarkers::readBell();
    s.bellVolume = CornerMarkers::readBellVolume();
    s.teamName = g_cfg.getString( "General", "team_name", "" );
    s.layout = OverlaySlipAngleFrontRear::readLayout();
    for( const Stack& stack : s.layout.stacks )
        if( widgetSlot( stack ) >= 0 && Overlay::isVrOn() && !VrPublisher::hasSlot( widgetSlot( stack ) ) )
            for( const Panel& widget : stack.panels )
                s.needRestart.push_back( widget.widget );
    s.layouts = g_layouts;
    s.canUndo = !g_undo.steps.empty();
    s.notSaved = notSavedText();
    s.layoutNote = layoutNote;
    const std::vector<std::string> names = team_names();
    s.people = peopleEntries( names, s.layout, team_myName() );
    s.heardFromMate = heardFromMate( names, team_myName() );
    s.reference = laps_referenceLabel();
    s.preset = laps_chosen();
    s.presetMate = laps_chosenMate();
    s.presets = laps_presets();
    s.import = lapImport.state();
    if( s.import.garage61 )
    {
        s.import.session = lapSession( status );
        s.import.sessionTrack = ir_session.trackDisplayName + ( ir_session.trackConfigName.empty() ? "" : " (" + ir_session.trackConfigName + ")" );
        s.import.sessionCar = ir_session.carScreenName;
        s.import.sameTrack = garage61SameName( s.import.track, s.import.sessionTrack );
        s.import.sameCar = garage61SameName( s.import.car, s.import.sessionCar );
    }
    const SessionSettings sessions = sessions_settings();
    s.sessions.on = sessions.on;
    s.sessions.folder = wideToUtf8( sessions.folder );
    s.sessions.maxGb = sessions.maxGb;
    s.sessions.usedMb = (int)( sessions_used() / ( 1024 * 1024 ) );
    s.sessions.error = sessions_error();
    s.version = version;
    s.update = updater.state();
    return panelStateJson( s );
}

// Where to look for a newer version
static UpdateSource chooseUpdateSource()
{
    return updateSource( appVersion(), UPDATE_PUBLIC_KEY, []( const char* name )
    {
        const char* value = getenv( name );
        return std::string( value ? value : "" );
    } );
}

// The window's saved width or height, 0 if there is none. WindowSize.h judges the number.
static int savedWindowSide( const char* key )
{
    const picojson::value v = g_cfg.getValue( "General", key );
    return v.is<double>() && v.get<double>() >= 1 && v.get<double>() <= 100000 ? (int)v.get<double>() : 0;
}

int main()
{
    int exitCode;
    if( vrLayerCommandLine( exitCode ) || updateCommandLine( exitCode ) )
        return exitCode;
    if( !claimSingleInstance() )
        return 0;
    openLog();
    chooseConfigFolder();

    g_cfg.load();
    convertLayout();
    loadLayouts();
    team_init();

    // Once per start: a changed setting counts from the next one
    printf( "Version %s\n", appVersion() );
    const UpdateSource updates = chooseUpdateSource();
    Updater updater( updateFolder() );
    updater.start( updates, g_cfg.getBool( "General", "check_updates", true ) );

    // High priority used to be the default (inherited from iRon, to get time from the sim), but
    // in VR iRacing is often CPU bound and we shouldn't compete with it. Opt-in, read at startup.
    if( g_cfg.getBool( "General", "high_priority", false ) )
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    // Register global hotkeys
    registerHotkeys();

    printf("\n====================================================================================\n");
    printf("Welcome to slide-guide-overlays! This app provides overlays for iRacing.\n");
    printf("Based on iRon by L. E. Spalt (https://github.com/lespalt/iRon)\n\n");
    printf("NOTE: Most overlays are only active when iRacing is running and the car is on track.\n\n");
    printf("Current hotkeys:\n");
    printf("    Move & resize:                %s\n", g_cfg.getString("General","ui_edit_hotkey","").c_str() );
    printf("      (in this mode, select:      %s chooses what the next keys move in VR)\n", g_cfg.getString("General","vr_select_hotkey","ctrl-shift-n").c_str() );
    printf("      (in this mode, VR panel:    arrows move, ctrl-up/down away/closer, shift-left/right width, shift-up/down height, shift-ctrl-up/down tilt, shift-ctrl-left/right turn)\n" );
    printf("      (in this mode, zoom:        ctrl and + or - for all stacks on screen, shift-ctrl and + or - in VR)\n" );
    printf("    Toggle slip F/R overlay:      %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","toggle_hotkey","").c_str() );
    printf("    Scroll faster (less time):    %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","scroll_faster_hotkey","").c_str() );
    printf("    Scroll slower (more time):    %s\n", g_cfg.getString("OverlaySlipAngleFrontRear","scroll_slower_hotkey","").c_str() );
    printf("    Exit:                         %s\n", g_cfg.getString("General","exit_hotkey","").c_str() );
    printf("    Graphs show %.1f s\n", OverlaySlipAngleFrontRear::readDuration() );
    {
        char cwd[MAX_PATH] = {};
        GetCurrentDirectoryA( MAX_PATH, cwd );
        printf("\nYour settings are stored in \'config.json\' in %s\n"\
               "(created the first time a setting is saved). Exit the app before you\n"\
               "edit the file: it is only read at startup, and saving a setting overwrites it.\n\n", cwd);
    }
    printf("To exit, press %s, or use Exit in the Slide Guide window or its icon near the clock.\n\n", g_cfg.getString("General","exit_hotkey","").c_str() );
    printf("Original iRon project: https://github.com/lespalt/iRon\n\n");
    printf("\nHappy Racing!\n");
    printf("====================================================================================\n\n");

    // One for each stack in the layout, made by handleConfigChange()
    std::vector<Overlay*> overlays;

    ConnectionStatus  status   = ConnectionStatus::UNKNOWN;
    bool              uiEdit   = false;
    bool              keysUnsaved = false;  // VR panel moved or zoom changed by keys in edit mode, but not yet saved
    bool              quit     = false;
    unsigned          frameCnt = 0;
    std::string       panelState;
    std::string       layoutNote;        // what happened to a layout file, until the next layout command
    ULONGLONG         nextPanelState = 0;

    // After a lap was saved, so that it is also the one that is shown
    const auto chooseSavedLap = [&]()
    {
        g_cfg.setValue( "General", "reference", picojson::value( PRESETS[PRESET_SAVED] ) );
        g_cfg.save();
        keysUnsaved = false;   // saved too
        handleConfigChange( overlays, status, uiEdit );
    };

    const auto exitApp = [&]()
    {
        if( keysUnsaved )
            g_cfg.save();  // don't lose VR panel placement and zoom made in move & resize mode
        quit = true;
    };

    const auto setUiEdit = [&]( bool on )
    {
        if( on == uiEdit )
            return;
        uiEdit = on;

        // Create and place overlays that are only shown for this mode before turning it on for them
        if( on )
            handleConfigChange( overlays, status, uiEdit );

        for( Overlay* o : overlays )
            o->enableUiEdit( on );

        registerUiEditHotkeys( on );

        if( on )
        {
            printf( "Move & resize mode: arrows move the selected stack in VR, ctrl-up/down move it away/closer, shift-left/right set its width, shift-up/down its height, shift-ctrl-up/down tilt it, shift-ctrl-left/right turn it. ctrl and + or - zoom all stacks on screen, with shift in VR\n" );
            return;
        }

        // Persist VR panel nudges and the zoom once, on leaving edit mode, instead of writing the file on every key press
        if( keysUnsaved )
        {
            g_cfg.save();
            keysUnsaved = false;
        }
        handleConfigChange( overlays, status, uiEdit );

        // Attempt to make iRacing the foreground window again for best perf without the user having
        // to manually click into iRacing.
        giveFocusToIracing();
    };

    // Shows the layout that was just opened. New overlays for all of its stacks: ids are the same in a layout and its
    // copy, and an overlay that stays would keep its curves. Only from the main loop, like syncStacks().
    const auto openPanels = [&]()
    {
        for( Overlay* o : overlays )
            delete o;
        overlays.clear();
        g_selected = nullptr;
        handleConfigChange( overlays, status, uiEdit );
    };

    // appVersion(), not updates.version, which a test can change
    const char* testClock = getenv( "SLIDE_GUIDE_TEST_CLOCK" );
    clock_open( testClockName( appVersion(), testClock ? testClock : "" ) );

    const char* testLayer = getenv( "SLIDE_GUIDE_TEST_VR_LAYER" );
    VrLayerSetup vrLayer( vrLayerLaunch, vrLayerReader( appVersion(), testLayer ? testLayer : "" ) );
    Overlay::setVrAvailable( vrLayer.installed() );
    LapImport lapImport;

    panel_start( savedWindowSide( "window_w" ), savedWindowSide( "window_h" ) );

    std::string myName;  // last known
    bool showsDrivers = false;

    while( !quit )
    {
        ConnectionStatus prevStatus       = status;

        // Refresh connection and session info
        status = ir_tick();
        clock_latch();
        team_tick( status, updates.version );
        laps_tick( status );
        side_tick( status );
        corners_tick( status );
        sessions_tick( status );
        const bool simRunning = status != ConnectionStatus::DISCONNECTED;
        const bool hadVrLayer = vrLayer.installed();
        vrLayer.tick( simRunning );
        if( vrLayer.installed() != hadVrLayer )
        {
            Overlay::setVrAvailable( vrLayer.installed() );
            handleConfigChange( overlays, status, uiEdit );
        }
        // The strip and the box for who is quickest come and go with the lap that is shown, which can change by itself
        if( OverlaySlipAngleFrontRear::showsDrivers() != showsDrivers )
        {
            showsDrivers = !showsDrivers;
            handleConfigChange( overlays, status, uiEdit );
        }
        if( status != prevStatus )
        {
            if( status == ConnectionStatus::DISCONNECTED )
                printf("Waiting for iRacing connection...\n");
            else
                printf("iRacing connected (%s)\n", ConnectionStatusStr[(int)status]);

            // Which overlays may show depends on the connection
            handleConfigChange( overlays, status, uiEdit );
        }

        // My relayed data is saved under my name, so it moves along when that changes
        const std::string newName = team_myName();
        if( !newName.empty() && newName != myName )
        {
            Layout layout = OverlaySlipAngleFrontRear::readLayout();
            if( renameMate( layout, myName, newName ) )
            {
                OverlaySlipAngleFrontRear::writeLayout( layout );
                g_cfg.save();
                handleConfigChange( overlays, status, uiEdit );
            }
            myName = newName;
        }

        // Not a part of the overlays: the bell rings once, whichever side of the marker shows
        const auto showsMarker = []( const Overlay* o ) { return o->isEnabled() && dynamic_cast<const OverlaySlipAngleFrontRear*>( o )->hasMarker(); };
        CornerMarkers::now().tick( std::any_of( overlays.begin(), overlays.end(), showsMarker ), uiEdit );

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

        // Stacks that were moved or resized. A drag keeps this loop waiting, so it has ended.
        bool placed = false;
        for( Overlay* o : overlays )
            placed |= o->applySavedPos();
        if( placed )
        {
            keepLayout();
            g_cfg.save();
            keysUnsaved = false;   // saved too
        }

        // A file to import laps or a layout from, or the folder for sessions
        PickedFile picked;
        if( panel_pickedFile( picked ) )
        {
            PortableLayout p;
            std::string note;
            if( picked.what == PickFor::SessionsFolder )
            {
                g_cfg.setValue( "General", "sessions_folder", picojson::value( wideToUtf8( picked.path ) ) );
                g_cfg.save();
                keysUnsaved = false;   // saved too
                handleConfigChange( overlays, status, uiEdit );
            }
            else if( picked.what != PickFor::Layout )
                lapImport.start( picked.path, readSlipGeom( "OverlaySlipAngleFrontRear" ) );
            else if( !picked.error.empty() )
                layoutNote = picked.error;
            else
            {
                if( parseLayoutFile( picked.text, p, note ) && addPortableLayout( p, note ) )
                {
                    g_cfg.save();
                    keysUnsaved = false;   // saved too
                }
                layoutNote = note;
            }
        }
        std::string saveError;
        if( panel_savedFile( saveError ) )
            layoutNote = saveError.empty() ? "Layout exported" : saveError;
        lapImport.tick();

        const std::string knownUpdate = updater.state().version;
        updater.tick();
        if( updater.state().version != knownUpdate )
            panel_setTrayUpdate( updater.state().version.empty() ? "" : "Update to " + updater.state().version + "..." );
        if( updater.startPackage( simRunning ) )
            exitApp();  // the updater replaces the exe and starts it again

        // Commands from the management window
        std::string json;
        while( panel_poll( json ) )
        {
            PanelCommand cmd;
            bool opened = false;
            if( !parsePanelCommand( json, cmd ) || isLayoutCommand( cmd ) && !changeLayout( cmd ) || isLayoutsCommand( cmd ) && !changeLayouts( cmd, opened ) )
            {
                printf( "Ignored an invalid window command: %s\n", loggedCommand( json ).c_str() );
            }
            else if( isLayoutCommand( cmd ) )
            {
                keepLayout();
                g_cfg.save();
                handleConfigChange( overlays, status, uiEdit );
                if( cmd.at == "new" )
                {
                    selectOverlay( overlays, findStackOverlay( overlays, OverlaySlipAngleFrontRear::readLayout().stacks.back().id ) );  // likely the next one to be placed
                    setUiEdit( true );  // to drag it to where it should be
                }
            }
            else if( isLayoutsCommand( cmd ) )
            {
                layoutNote = "";
                g_cfg.save();
                keysUnsaved = false;   // saved too
                if( opened )
                    openPanels();
                else if( cmd.type == PanelCommand::UndoLayout )
                    handleConfigChange( overlays, status, uiEdit );     // not openPanels(): the curves and the selected stack stay
            }
            else if( cmd.type == PanelCommand::ExportLayout )  // changes no setting
            {
                layoutNote = "";
                exportLayout();
            }
            else if( cmd.type == PanelCommand::ImportLayout )
            {
                const bool room = g_layouts.all.size() < MAX_LAYOUTS;
                layoutNote = room ? "" : NO_ROOM_FOR_LAYOUT;
                if( room )
                    panel_pickFile( PickFor::Layout );
            }
            else if( cmd.type == PanelCommand::Exit )
            {
                exitApp();
            }
            else if( cmd.type == PanelCommand::LoadSettings )  // a damaged file changes nothing
            {
                if( g_cfg.load() )
                {
                    convertLayout();
                    loadLayouts();
                    handleConfigChange( overlays, status, uiEdit );
                }
            }
            else if( cmd.type == PanelCommand::MoveResize )
            {
                setUiEdit( cmd.on );
            }
            else if( cmd.type == PanelCommand::UseLap )
            {
                if( laps_useLast( cmd.text ) )
                    chooseSavedLap();
            }
            else if( cmd.type == PanelCommand::ImportLap || cmd.type == PanelCommand::ImportGarage61 )
            {
                panel_pickFile( cmd.type == PanelCommand::ImportGarage61 ? PickFor::Garage61 : PickFor::Ibt );
            }
            else if( cmd.type == PanelCommand::PickSessionsFolder )  // changes no setting yet
            {
                panel_pickFile( PickFor::SessionsFolder );
            }
            else if( cmd.type == PanelCommand::UseImported )
            {
                const bool garage61 = lapImport.state().garage61;
                const auto save = [garage61]( const Lap& lap )
                {
                    if( !garage61 )
                        return laps_saveImported( lap );
                    Lap copy = lap;  // its file has only display names
                    copy.track = ir_session.trackName;
                    copy.car = ir_session.carPath;
                    return laps_saveImported( copy );
                };
                if( garage61 && ( cmd.session.empty() || cmd.session != lapSession( status ) ) )
                    printf( "Ignored a lap for a session that isn't the current one\n" );
                else if( !lapImport.use( cmd.import, cmd.lap, save ) )
                    printf( "Ignored a lap that isn't in the list any more\n" );
                else if( !lapImport.state().saveFailed )
                    chooseSavedLap();
            }
            else if( cmd.type == PanelCommand::CloseImport )
            {
                lapImport.close();
            }
            else if( cmd.type == PanelCommand::VrLayer )  // changes the registry, not settings
            {
                if( !vrLayer.run( cmd.on ) )
                    printf( "Ignored a VR layer command: the last one is still running\n" );
            }
            else if( cmd.type == PanelCommand::WindowSize )  // nothing else follows it
            {
                g_cfg.setValue( "General", "window_w", picojson::value( (double)cmd.width ) );
                g_cfg.setValue( "General", "window_h", picojson::value( (double)cmd.height ) );
                g_cfg.save();
            }
            else if( cmd.type == PanelCommand::CheckUpdate )    // changes no setting
            {
                if( !updater.check() )
                    printf( "Ignored an update check: an update is being downloaded\n" );
            }
            else if( cmd.type == PanelCommand::InstallUpdate )  // nor does this
            {
                if( simRunning || !updater.install( cmd.text ) )
                    printf( "Ignored an update command: %s\n", simRunning ? "iRacing is running" : "that version isn't on offer, or it is being downloaded" );
            }
            else
            {
                // The getters insert the section, which setBool and setFloat need to exist
                switch( cmd.type )
                {
                case PanelCommand::Toggle:
                    g_cfg.setValue( cmd.overlay, "enabled", picojson::value( cmd.on ) );
                    break;
                case PanelCommand::Monitors:
                    g_cfg.getBool( "OverlaySlipAngleFrontRear", "monitor_enabled", true );
                    g_cfg.setBool( "OverlaySlipAngleFrontRear", "monitor_enabled", cmd.on );
                    break;
                case PanelCommand::Vr:
                    g_cfg.getBool( "OverlaySlipAngleFrontRear", "vr_enabled", true );
                    g_cfg.setBool( "OverlaySlipAngleFrontRear", "vr_enabled", cmd.on );
                    break;
                case PanelCommand::ChangingPedals:
                    g_cfg.getBool( "OverlaySlipAngleFrontRear", "only_changing_pedals", true );
                    g_cfg.setBool( "OverlaySlipAngleFrontRear", "only_changing_pedals", cmd.on );
                    break;
                case PanelCommand::Duration:
                    OverlaySlipAngleFrontRear::writeDuration( cmd.seconds );
                    break;
                case PanelCommand::Zoom:
                    OverlaySlipAngleFrontRear::writeZoom( cmd.zoomVr, cmd.zoom );
                    break;
                case PanelCommand::TextSize:
                    OverlaySlipAngleFrontRear::writeTextSize( cmd.textVr, cmd.textSize );
                    break;
                case PanelCommand::Opacity:
                    OverlaySlipAngleFrontRear::writeOpacity( cmd.opacityOf, cmd.opacity );
                    break;
                case PanelCommand::CornerSize:
                    OverlaySlipAngleFrontRear::writeCornerSize( cmd.cornerSize );
                    break;
                case PanelCommand::ShowText:
                    g_cfg.getBool( "OverlaySlipAngleFrontRear", "show_text", true );
                    g_cfg.setBool( "OverlaySlipAngleFrontRear", "show_text", cmd.on );
                    break;
                case PanelCommand::CornerRule:
                    corners_writeRule( cmd.rule, cmd.ruleValue );
                    break;
                case PanelCommand::CornerMarkerAt:
                    g_cfg.setValue( "General", "corner_marker_at", picojson::value( cmd.on ? "brake" : "lift" ) );
                    break;
                case PanelCommand::CornerFlash:
                    g_cfg.setValue( "General", "corner_flash_ms", picojson::value( (double)cmd.flashMs ) );
                    break;
                case PanelCommand::CornerBell:
                    g_cfg.setValue( "General", "corner_bell", picojson::value( cmd.on ) );
                    break;
                case PanelCommand::BellVolume:
                    g_cfg.setValue( "General", "corner_bell_volume", picojson::value( (double)cmd.bellVolume ) );
                    bell_ring( true, cmd.bellVolume );  // to hear it without driving
                    break;
                case PanelCommand::Reference:
                    g_cfg.setValue( "General", "reference", picojson::value( cmd.preset ) );
                    if( !cmd.text.empty() )
                        g_cfg.setValue( "General", "reference_mate", picojson::value( cmd.text ) );
                    break;
                case PanelCommand::RecordSessions:
                    g_cfg.setValue( "General", "record_sessions", picojson::value( cmd.on ) );
                    break;
                case PanelCommand::SessionsMaxGb:
                    g_cfg.setValue( "General", "sessions_max_gb", picojson::value( (double)cmd.maxGb ) );
                    break;
                case PanelCommand::SessionsFolderDefault:
                    g_cfg.setValue( "General", "sessions_folder", picojson::value( std::string() ) );
                    break;
                case PanelCommand::TeamName:
                    g_cfg.setString( "General", "team_name", cmd.text );
                    break;
                case PanelCommand::TeamKey:
                    g_cfg.setString( "General", "team_key", cmd.text );
                    break;
                }

                g_cfg.save();
                handleConfigChange( overlays, status, uiEdit );
            }
        }

        // Tell the window what changed, at most 4 times a second
        if( GetTickCount64() >= nextPanelState )
        {
            nextPanelState = GetTickCount64() + 250;
            const std::string s = buildPanelState( status, uiEdit, vrLayer, lapImport, layoutNote, updates.version, updater );
            if( s != panelState )
            {
                panelState = s;
                panel_setState( s );
            }
        }

        // Message pump
        MSG msg = {};
        while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            // Handle hotkeys
            if( msg.message == WM_HOTKEY )
            {
                if( msg.wParam == (int)Hotkey::Exit )
                {
                    exitApp();
                    break;
                }
                else if( msg.wParam == (int)Hotkey::UiEdit )
                {
                    setUiEdit( !uiEdit );
                }
                else if( msg.wParam == (int)Hotkey::SelectStack )  // changes no setting
                {
                    selectNextOverlay( overlays );
                }
                else if( msg.wParam >= (int)Hotkey::VrFirst && msg.wParam < (int)Hotkey::VrFirst + VrNudgeKeyCount )
                {
                    const VrNudgeKey& k = VrNudgeKeys[msg.wParam - (int)Hotkey::VrFirst];
                    const float move = g_cfg.getFloat( "General", "vr_move_step", 0.01f );
                    const float size = g_cfg.getFloat( "General", "vr_resize_step", 0.01f );
                    const float turn = g_cfg.getFloat( "General", "vr_rotate_step", 1.0f );
                    keepLayout();   // a drag that has just ended is a step of its own
                    if( g_selected && g_selected->nudgeVr( k.dx * move, k.dy * move, k.dz * move, k.dw * size, k.dh * size, k.dpitch * turn, k.dyaw * turn ) )
                        keysUnsaved = true;
                    keepLayout( true );
                }
                else if( msg.wParam >= (int)Hotkey::ZoomFirst && msg.wParam < (int)Hotkey::ZoomFirst + ZoomKeyCount )
                {
                    const ZoomKey& k = ZoomKeys[msg.wParam - (int)Hotkey::ZoomFirst];
                    const int zoom = OverlaySlipAngleFrontRear::readZoom( k.vr );
                    const int next = stepZoom( zoom, k.in );
                    if( uiEdit && next != zoom )  // the key can arrive after the mode has ended
                    {
                        OverlaySlipAngleFrontRear::writeZoom( k.vr, next );
                        keysUnsaved = true;
                        handleConfigChange( overlays, status, uiEdit );
                    }
                }
                else
                {
                    switch( msg.wParam )
                    {
                    case (int)Hotkey::SlipAngleFR:
                        g_cfg.setBool( "OverlaySlipAngleFrontRear", "enabled", !g_cfg.getBool("OverlaySlipAngleFrontRear","enabled",true) );
                        break;
                    case (int)Hotkey::ScrollFaster:
                        stepDuration( true );
                        break;
                    case (int)Hotkey::ScrollSlower:
                        stepDuration( false );
                        break;
                    }

                    g_cfg.save();
                    handleConfigChange( overlays, status, uiEdit );
                }
            }

            TranslateMessage(&msg);
            DispatchMessage(&msg);            

            // A drag has ended by now. Before the next message, which may be an arrow key.
            if( Overlay* pressed = Overlay::takePressed() )
                selectOverlay( overlays, pressed );
        }

        frameCnt++;
        clock_done();
    }

    printf( "Exiting.\n" );

    panel_stop();

    // Closes the overlay windows and tells the VR layer to hide the panels
    for( Overlay* o : overlays )
        delete o;

    sessions_shutdown();
    team_shutdown();
}
