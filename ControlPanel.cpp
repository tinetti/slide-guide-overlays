#include <stdio.h>
#include <atomic>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>
#include <wrl/event.h>
#include "ControlPanel.h"
#include "WindowSize.h"
#include "webview2/WebView2.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

const char* const PANEL_WINDOW_CLASS = "SlideGuidePanel";

namespace
{
    const UINT WM_PANEL_STATE    = WM_APP + 2;   // new state from the main thread
    const UINT WM_PANEL_TRAY     = WM_APP + 3;   // tray icon callback
    const UINT WM_PANEL_FAILED   = WM_APP + 4;   // web view didn't start, wParam = HRESULT
    const UINT WM_PANEL_RECREATE = WM_APP + 5;   // web view process died, wParam = its generation
    const UINT WM_PANEL_QUIT     = WM_APP + 6;
    const UINT WM_PANEL_STACK    = WM_APP + 7;   // show the overlay's menu
    const UINT WM_PANEL_PICK     = WM_APP + 8;   // show the file picker, wParam = PickFor
    const UINT WM_PANEL_SAVE     = WM_APP + 9;   // ask where to save a layout

    const UINT  TRAY_ID    = 1;
    const UINT_PTR QUIT_TIMER = 1;
    const DWORD STYLE      = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME;
    const COLORREF GROUND  = RGB( 0x2a, 0x30, 0x3b );

    // On the heap, and never freed if the process ends through exit() (HRCHECK): static destructors
    // would pull it from under the running window thread, and a joinable std::thread would abort.
    struct Panel
    {
        std::thread             thread;
        std::mutex              mutex;           // guards state, commands, stackMenu, picked, toSave, saved and trayUpdate
        std::string             state;
        std::deque<std::string> commands;
        std::vector<MenuEntry>  stackMenu;
        PickedFile              picked;          // no path = none
        std::string             toSaveName, toSave;  // for the save dialog
        bool                    saved = false;   // there is a result, in saveError
        std::string             saveError;
        std::string             trayUpdate;      // line in the tray menu, empty = none
        HWND                    hwnd = NULL;     // set before panel_start() returns
        std::atomic<bool>       menuOpen = false;
        std::atomic<ULONGLONG>  menuClosedAt = 0;    // GetTickCount64()

        // Window thread only
        UINT                    taskbarCreated = 0;
        HICON                   smallIcon = NULL;
        ComPtr<ICoreWebView2Controller> controller;
        ComPtr<ICoreWebView2>   webview;
        unsigned                gen = 0;         // bumped on every create and close, so late callbacks can tell
        int                     pending = 0;     // creation callbacks still to come
        bool                    active = false;  // web view exists or is being created
        bool                    loaded = false;  // page is ready for messages
        bool                    recreated = false;
        bool                    failedBoxOpen = false;
        HWND                    menuOwner = NULL;    // never shown, see showStackMenu()
        ComPtr<IFileDialog>     picker;          // while it is open, also to save a file
        WindowSize              size = {};       // as saved; the window is smaller if that doesn't fit the screen
        WindowSize              sizeBefore = {}; // client area in pixels when the user started moving or resizing
        bool                    resizing = false;
    };
    Panel* g_panel = nullptr;
}

static std::wstring utf8ToWide( const std::string& s )
{
    std::wstring w( MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0 ), L'\0' );
    MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size() );
    return w;
}

static std::string wideToUtf8( const std::wstring& w )
{
    std::string s( WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL ), '\0' );
    WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), NULL, NULL );
    return s;
}

static void queueCommand( const std::string& json )
{
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    g_panel->commands.push_back( json );
}

// The page (ui/panel.html), embedded by app.rc
static std::wstring loadPage()
{
    HRSRC res = FindResourceA( NULL, "PANEL_HTML", (LPCSTR)RT_RCDATA );
    HGLOBAL data = res ? LoadResource( NULL, res ) : NULL;
    if( !data )
        return std::wstring();
    return utf8ToWide( std::string( (const char*)LockResource( data ), SizeofResource( NULL, res ) ) );
}

// By full path: the default search order includes the working directory, which is user-writable
static HMODULE loadLoader()
{
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW( NULL, path, MAX_PATH );
    if( n == 0 || n >= MAX_PATH )
        return NULL;
    std::wstring dll( path );
    dll.resize( dll.find_last_of( L'\\' ) + 1 );
    dll += L"WebView2Loader.dll";
    return LoadLibraryExW( dll.c_str(), NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32 );
}

// Not beside the exe: Program Files is read-only
static std::wstring dataFolder()
{
    std::wstring dir;
    PWSTR local = NULL;
    if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_LocalAppData, 0, NULL, &local ) ) )
        dir = std::wstring( local ) + L"\\SlideGuideOverlays\\WebView2";
    CoTaskMemFree( local );
    if( !dir.empty() )
        SHCreateDirectoryExW( NULL, dir.c_str(), NULL );
    return dir;
}

static void sendState()
{
    Panel* p = g_panel;
    if( !p->loaded )
        return;
    std::string json;
    {
        std::lock_guard<std::mutex> lock( p->mutex );
        json = p->state;
    }
    if( !json.empty() )
        p->webview->PostWebMessageAsJson( utf8ToWide( json ).c_str() );
}

// Ends the browser processes too, once the last reference is gone
static void closeWebView()
{
    Panel* p = g_panel;
    p->gen++;
    p->active = false;
    p->loaded = false;
    p->webview.Reset();
    if( p->controller )
        p->controller->Close();
    p->controller.Reset();
}

static void resizeWebView()
{
    RECT r;
    if( g_panel->controller && GetClientRect( g_panel->hwnd, &r ) )
        g_panel->controller->put_Bounds( r );
}

static HRESULT setupWebView( ICoreWebView2Controller* controller )
{
    Panel* p = g_panel;
    const unsigned gen = p->gen;
    p->controller = controller;
    HRESULT hr = controller->get_CoreWebView2( &p->webview );
    if( FAILED(hr) )
        return hr;

    ComPtr<ICoreWebView2Controller2> controller2;
    if( SUCCEEDED( p->controller.As( &controller2 ) ) )
        controller2->put_DefaultBackgroundColor( { 255, GetRValue(GROUND), GetGValue(GROUND), GetBValue(GROUND) } );  // no white flash

    ComPtr<ICoreWebView2Settings> settings;
    if( SUCCEEDED( p->webview->get_Settings( &settings ) ) )
    {
        settings->put_AreDefaultContextMenusEnabled( FALSE );
        settings->put_IsStatusBarEnabled( FALSE );
        settings->put_IsZoomControlEnabled( FALSE );
        ComPtr<ICoreWebView2Settings5> settings5;
        if( SUCCEEDED( settings.As( &settings5 ) ) )
            settings5->put_IsPinchZoomEnabled( FALSE );
    }

    EventRegistrationToken token;
    p->webview->add_WebMessageReceived( Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        []( ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args ) -> HRESULT
        {
            LPWSTR json = NULL;
            if( SUCCEEDED( args->get_WebMessageAsJson( &json ) ) && json )
                queueCommand( wideToUtf8( json ) );
            CoTaskMemFree( json );
            return S_OK;
        } ).Get(), &token );

    // The page itself (NavigateToString) is the only navigation allowed
    p->webview->add_NavigationStarting( Callback<ICoreWebView2NavigationStartingEventHandler>(
        [p]( ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args ) -> HRESULT
        {
            return p->loaded ? args->put_Cancel( TRUE ) : S_OK;
        } ).Get(), &token );
    p->webview->add_NewWindowRequested( Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        []( ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args ) -> HRESULT
        {
            return args->put_Handled( TRUE );
        } ).Get(), &token );

    p->webview->add_NavigationCompleted( Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [p, gen]( ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* ) -> HRESULT
        {
            if( gen != p->gen )
                return S_OK;
            p->loaded = true;
            sendState();
            return S_OK;
        } ).Get(), &token );

    p->webview->add_ProcessFailed( Callback<ICoreWebView2ProcessFailedEventHandler>(
        [p, gen]( ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args ) -> HRESULT
        {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_UNKNOWN_PROCESS_EXITED;
            args->get_ProcessFailedKind( &kind );
            printf( "window: web view process failed (kind %d)\n", (int)kind );
            // The runtime restarts its other processes (GPU, utility...) by itself
            if( kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED )
                PostMessageA( p->hwnd, WM_PANEL_RECREATE, gen, 0 );
            return S_OK;
        } ).Get(), &token );

    resizeWebView();
    hr = p->webview->NavigateToString( loadPage().c_str() );
    if( SUCCEEDED(hr) && GetForegroundWindow() == p->hwnd )
        controller->MoveFocus( COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC );
    return hr;
}

// Reported through a message, because a message box inside a WebView2 callback would block its events
static void webViewFailed( HRESULT hr )
{
    closeWebView();
    PostMessageA( g_panel->hwnd, WM_PANEL_FAILED, (WPARAM)(DWORD)hr, 0 );
}

static void createWebView()
{
    Panel* p = g_panel;
    const unsigned gen = ++p->gen;
    p->active = true;

    typedef HRESULT (STDAPICALLTYPE *CreateEnvFn)( PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* );
    static HMODULE loader = NULL;
    if( !loader )
        loader = loadLoader();
    CreateEnvFn createEnv = loader ? (CreateEnvFn)GetProcAddress( loader, "CreateCoreWebView2EnvironmentWithOptions" ) : NULL;
    if( !createEnv )
    {
        webViewFailed( HRESULT_FROM_WIN32( GetLastError() ) );
        return;
    }

    p->pending++;
    HRESULT hr = createEnv( NULL, dataFolder().c_str(), NULL, Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [p, gen]( HRESULT hr, ICoreWebView2Environment* env ) -> HRESULT
        {
            p->pending--;
            if( gen != p->gen )  // hidden again in the meantime
                return S_OK;
            if( FAILED(hr) || !env )
            {
                webViewFailed( hr );
                return S_OK;
            }
            p->pending++;
            hr = env->CreateCoreWebView2Controller( p->hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [p, gen]( HRESULT hr, ICoreWebView2Controller* controller ) -> HRESULT
                {
                    p->pending--;
                    if( gen != p->gen )
                    {
                        if( controller )
                            controller->Close();
                        return S_OK;
                    }
                    if( SUCCEEDED(hr) )
                        hr = controller ? setupWebView( controller ) : E_FAIL;
                    if( FAILED(hr) )
                        webViewFailed( hr );
                    return S_OK;
                } ).Get() );
            if( FAILED(hr) )
            {
                p->pending--;
                webViewFailed( hr );
            }
            return S_OK;
        } ).Get() );
    if( FAILED(hr) )
    {
        p->pending--;
        webViewFailed( hr );
    }
}

static SIZE frameSize( UINT dpi )
{
    RECT r = {};
    AdjustWindowRectExForDpi( &r, STYLE, FALSE, 0, dpi );
    return { r.right - r.left, r.bottom - r.top };
}

static RECT workArea( HWND hwnd )
{
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoA( MonitorFromWindow( hwnd, MONITOR_DEFAULTTONEAREST ), &mi );
    return mi.rcWork;
}

// The whole window on the screen it is on
static SIZE windowSize( HWND hwnd, WindowSize wanted, UINT dpi )
{
    const SIZE frame = frameSize( dpi );
    const RECT work = workArea( hwnd );
    const WindowSize s = panelClientSize( wanted, work.right - work.left - frame.cx, work.bottom - work.top - frame.cy, dpi );
    return { s.w + frame.cx, s.h + frame.cy };
}

static WindowSize clientSize( HWND hwnd )
{
    RECT r = {};
    GetClientRect( hwnd, &r );
    return { r.right, r.bottom };
}

// The saved size, and all of it on the screen, which can be another one than when the window was closed
static void fitWindow( HWND hwnd )
{
    const UINT dpi = GetDpiForWindow( hwnd );
    const SIZE s = windowSize( hwnd, g_panel->size, dpi );
    const RECT work = workArea( hwnd );
    const LONG border = frameSize( dpi ).cx / 2;    // invisible, so a window at the edge of the screen reaches past it
    RECT r = {};
    GetWindowRect( hwnd, &r );
    const LONG x = std::max( work.left - border, std::min( r.left, work.right + border - s.cx ) );
    const LONG y = std::max( work.top, std::min( r.top, work.bottom + border - s.cy ) );
    SetWindowPos( hwnd, NULL, x, y, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE );
}

static void showWindow()
{
    Panel* p = g_panel;
    const bool hidden = !IsWindowVisible( p->hwnd ), iconic = IsIconic( p->hwnd );
    if( hidden && !iconic )
        fitWindow( p->hwnd );
    ShowWindow( p->hwnd, iconic ? SW_RESTORE : SW_SHOW );
    // Right after hideWindow(), while the browser is still ending, Windows can leave the window hidden. The second call works.
    if( !IsWindowVisible( p->hwnd ) )
        ShowWindow( p->hwnd, SW_SHOW );
    if( hidden && iconic )  // a minimized window has no size to change
        fitWindow( p->hwnd );
    SetForegroundWindow( p->hwnd );
    p->recreated = false;
    if( !p->active )
        createWebView();
}

static void hideWindow()
{
    ShowWindow( g_panel->hwnd, SW_HIDE );
    closeWebView();
}

static void showFailure( HRESULT hr )
{
    Panel* p = g_panel;
    printf( "window: could not start WebView2 (0x%08x)\n", (unsigned)hr );
    hideWindow();
    if( p->failedBoxOpen )
        return;
    p->failedBoxOpen = true;
    char text[512];
    sprintf( text, "The Slide Guide window can't open: Microsoft Edge WebView2 is missing or didn't start (error 0x%08x).\n\n"
                   "Your overlays and hotkeys still work, and the Slide Guide icon stays near the clock.\n\n"
                   "Open the WebView2 download page? Get the \"Evergreen\" version, then open Slide Guide again from its icon.", (unsigned)hr );
    const int answer = MessageBoxA( p->hwnd, text, "Slide Guide", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND );
    p->failedBoxOpen = false;
    if( answer == IDYES )
        ShellExecuteA( NULL, "open", "https://developer.microsoft.com/microsoft-edge/webview2/", NULL, NULL, SW_SHOWNORMAL );
}

static NOTIFYICONDATAA trayData()
{
    NOTIFYICONDATAA nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_panel->hwnd;
    nid.uID = TRAY_ID;
    return nid;
}

static void addTrayIcon()
{
    NOTIFYICONDATAA nid = trayData();
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_PANEL_TRAY;
    nid.hIcon = g_panel->smallIcon;
    strcpy( nid.szTip, "Slide Guide" );
    nid.uVersion = NOTIFYICON_VERSION_4;
    if( !Shell_NotifyIconA( NIM_ADD, &nid ) )
        printf( "window: could not add the tray icon\n" );
    Shell_NotifyIconA( NIM_SETVERSION, &nid );
}

// Returns the id of the chosen item, or 0. Messages for wndProc keep arriving while the menu is open.
static int trackMenu( HWND owner, HMENU menu, int x, int y )
{
    SetForegroundWindow( owner );  // or the menu wouldn't close on a click elsewhere
    g_panel->menuOpen = true;
    SetLastError( 0 );
    const int cmd = TrackPopupMenu( menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, owner, NULL );
    const DWORD error = cmd ? 0 : GetLastError();  // 0 without an error: closed without a choice
    g_panel->menuClosedAt = GetTickCount64();      // before menuOpen, for panel_closedMenuWithClick()
    g_panel->menuOpen = false;
    if( error )
        printf( "window: could not show a menu (error %u)\n", (unsigned)error );
    DestroyMenu( menu );  // and its submenus
    return cmd;
}

static void showTrayMenu( int x, int y )
{
    if( g_panel->menuOpen )
        return;
    HMENU menu = CreatePopupMenu();
    AppendMenuA( menu, MF_STRING, 1, "Open Slide Guide" );
    std::string update;
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        update = g_panel->trayUpdate;
    }
    if( !update.empty() )
        AppendMenuW( menu, MF_STRING, 3, utf8ToWide( update ).c_str() );
    AppendMenuA( menu, MF_STRING, 2, "Exit" );
    SetMenuDefaultItem( menu, 1, FALSE );
    const int cmd = trackMenu( g_panel->hwnd, menu, x, y );
    if( cmd == 1 || cmd == 3 )
        showWindow();
    else if( cmd == 2 )
        queueCommand( "{\"cmd\":\"exit\"}" );
}

void giveFocusToIracing()
{
    HWND hwnd = FindWindowA( "SimWinClass", NULL );
    if( hwnd )
        SetForegroundWindow( hwnd );
}

// Adds the entries and their submenus. An entry's command goes to `commands`, and its id is that position + 1.
static void fillMenu( HMENU menu, const std::vector<MenuEntry>& entries, std::vector<std::string>& commands )
{
    for( const MenuEntry& e : entries )
    {
        if( e.separatorBefore )
            AppendMenuW( menu, MF_SEPARATOR, 0, NULL );

        std::wstring label;
        for( const wchar_t c : utf8ToWide( e.label ) )
            label += c == L'&' ? std::wstring( L"&&" ) : std::wstring( 1, c );  // a single & underlines the next letter

        if( !e.children.empty() )
        {
            HMENU sub = CreatePopupMenu();
            if( !sub )
            {
                printf( "window: could not create a submenu (error %u)\n", (unsigned)GetLastError() );
                continue;
            }
            fillMenu( sub, e.children, commands );
            AppendMenuW( menu, MF_POPUP, (UINT_PTR)sub, label.c_str() );
            continue;
        }
        if( e.command.empty() )
        {
            AppendMenuW( menu, MF_STRING | MF_GRAYED | (e.checked ? MF_CHECKED : 0), 0, label.c_str() );
            continue;
        }
        commands.push_back( e.command );
        AppendMenuW( menu, MF_STRING | (e.checked ? MF_CHECKED : 0), commands.size(), label.c_str() );
        const UINT pos = GetMenuItemCount( menu ) - 1;
        if( e.checked && e.radio )
            CheckMenuRadioItem( menu, pos, pos, pos, MF_BYPOSITION );
    }
}

// Asked for by the overlay's button. Here and not on the main thread, which a menu would block.
static void showStackMenu()
{
    if( g_panel->menuOpen )
        return;
    std::vector<MenuEntry> entries;
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        entries = g_panel->stackMenu;
    }

    HMENU menu = CreatePopupMenu();
    if( !menu )
    {
        printf( "window: could not create the overlay's menu (error %u)\n", (unsigned)GetLastError() );
        return;
    }
    std::vector<std::string> commands;
    fillMenu( menu, entries, commands );

    // Read here: this thread is DPI aware and the overlay's isn't
    POINT pt = {};
    GetCursorPos( &pt );
    // Not owned by the Slide Guide window: a menu's owner comes to the front, which would cover iRacing
    const int cmd = trackMenu( g_panel->menuOwner, menu, pt.x, pt.y );
    if( cmd > 0 )
        queueCommand( commands[cmd - 1] );

    // Not if the menu was closed by clicking another program
    DWORD pid = 0;
    GetWindowThreadProcessId( GetForegroundWindow(), &pid );
    if( pid == GetCurrentProcessId() )
        giveFocusToIracing();
}

static std::wstring knownFolder( REFKNOWNFOLDERID id )
{
    PWSTR path = NULL;
    const std::wstring folder = SUCCEEDED( SHGetKnownFolderPath( id, 0, NULL, &path ) ) ? path : L"";
    CoTaskMemFree( path );
    return folder;
}

// Lets the user choose a file, to open or to save. Empty if they didn't. folder: where to start, empty = where Windows was
// last. name: suggestion for a file to save. Here and not on the main thread, which the dialog would block.
static std::wstring chooseFile( bool save, const COMDLG_FILTERSPEC& type, const wchar_t* title, const std::wstring& folder, const std::wstring& name = L"" )
{
    Panel* p = g_panel;
    if( p->picker )
        return std::wstring();
    HRESULT hr = CoCreateInstance( save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS( &p->picker ) );
    if( FAILED(hr) )
    {
        printf( "window: could not open the file picker (0x%08x)\n", (unsigned)hr );
        return std::wstring();
    }
    p->picker->SetFileTypes( 1, &type );
    p->picker->SetTitle( title );
    DWORD options = 0;
    p->picker->GetOptions( &options );
    // The working directory must stay: it is the settings folder
    p->picker->SetOptions( options | FOS_NOCHANGEDIR | FOS_FORCEFILESYSTEM | ( save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST ) );
    if( save )
    {
        p->picker->SetDefaultExtension( type.pszSpec + 2 );     // after "*."
        p->picker->SetFileName( name.c_str() );
    }
    ComPtr<IShellItem> start;
    if( !folder.empty() && SUCCEEDED( SHCreateItemFromParsingName( folder.c_str(), NULL, IID_PPV_ARGS( &start ) ) ) )
        p->picker->SetFolder( start.Get() );

    hr = p->picker->Show( p->hwnd );  // messages for wndProc keep arriving
    std::wstring chosen;
    ComPtr<IShellItem> item;
    PWSTR path = NULL;
    if( SUCCEEDED(hr) && SUCCEEDED( p->picker->GetResult( &item ) ) && SUCCEEDED( item->GetDisplayName( SIGDN_FILESYSPATH, &path ) ) )
        chosen = path;
    CoTaskMemFree( path );
    p->picker.Reset();
    return chosen;
}

static const COMDLG_FILTERSPEC LAYOUT_FILES = { L"Slide Guide layout (*.sglayout)", L"*.sglayout" };

// Here too, because a network drive can be slow. Only the main thread looks at what is in it.
static void readPicked( PickedFile& f )
{
    FILE* file = _wfopen( f.path.c_str(), L"rb" );
    bool ok = file != NULL;
    if( file )
    {
        f.text.resize( PANEL_MAX_TEXT + 1 );
        f.text.resize( fread( &f.text[0], 1, f.text.size(), file ) );
        ok = !ferror( file );
        fclose( file );
    }
    if( !ok )
        f.error = "The file couldn't be read";
}

// First next to it, so that a full disk doesn't leave half a file
static bool writeWhole( const std::wstring& path, const std::string& text )
{
    const std::wstring temp = path + L".tmp";
    FILE* f = _wfopen( temp.c_str(), L"wb" );
    if( !f )
        return false;
    const bool written = fwrite( text.data(), 1, text.size(), f ) == text.size();
    const bool closed = fclose( f ) == 0;
    if( written && closed && MoveFileExW( temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING ) )
        return true;
    DeleteFileW( temp.c_str() );
    return false;
}

static void showPicker( PickFor what )
{
    PickedFile f;
    f.what = what;
    // The folder every time: that is where the files are
    if( what == PickFor::Ibt )
        f.path = chooseFile( false, { L"iRacing telemetry (*.ibt)", L"*.ibt" }, L"Import a lap", knownFolder( FOLDERID_Documents ) + L"\\iRacing\\telemetry" );
    else if( what == PickFor::Garage61 )
        f.path = chooseFile( false, { L"Garage 61 lap (*.csv)", L"*.csv" }, L"Import a Garage 61 lap", knownFolder( FOLDERID_Downloads ) );
    else
        f.path = chooseFile( false, LAYOUT_FILES, L"Import a layout", knownFolder( FOLDERID_Downloads ) );
    if( f.path.empty() )
        return;
    if( what == PickFor::Layout )
        readPicked( f );
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    g_panel->picked = f;
}

static void showSaveDialog()
{
    std::string name, text;     // copies: another command can replace them while the dialog is open
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        name = g_panel->toSaveName;
        text = g_panel->toSave;
    }
    const std::wstring path = chooseFile( true, LAYOUT_FILES, L"Export a layout", L"", utf8ToWide( name ) );
    if( path.empty() )
        return;
    const bool ok = writeWhole( path, text );
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    g_panel->saved = true;
    g_panel->saveError = ok ? "" : "The file couldn't be saved";
}

static LRESULT CALLBACK wndProc( HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
    Panel* p = g_panel;
    if( msg == p->taskbarCreated && msg )  // Explorer restarted
    {
        addTrayIcon();
        return 0;
    }

    switch( msg )
    {
    case PANEL_WM_SHOW:
        showWindow();
        return 0;
    case WM_PANEL_STATE:
        sendState();
        return 0;
    case WM_PANEL_FAILED:
        showFailure( (HRESULT)wParam );
        return 0;
    case WM_PANEL_RECREATE:
        if( (unsigned)wParam != p->gen )
            return 0;
        if( p->recreated )
        {
            hideWindow();  // failed twice: leave it closed until it's opened again
            return 0;
        }
        p->recreated = true;
        closeWebView();
        createWebView();
        return 0;
    case WM_PANEL_TRAY:
        switch( LOWORD(lParam) )
        {
        case NIN_SELECT:
        case NIN_KEYSELECT:
            showWindow();
            break;
        case WM_CONTEXTMENU:
            showTrayMenu( GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam) );
            break;
        }
        return 0;
    case WM_PANEL_STACK:
        showStackMenu();
        return 0;
    case WM_PANEL_PICK:
        showPicker( (PickFor)wParam );
        return 0;
    case WM_PANEL_SAVE:
        showSaveDialog();
        return 0;
    case WM_CANCELMODE:
        EndMenu();  // whichever window owns it
        break;
    case WM_TIMER:
        if( wParam == QUIT_TIMER )
        {
            KillTimer( hwnd, QUIT_TIMER );
            PostMessageA( hwnd, WM_PANEL_QUIT, 0, 0 );
        }
        return 0;
    case WM_PANEL_QUIT:
        if( p->picker )  // it runs inside chooseFile(), which has to return first
        {
            // Its Close() only works in its own callbacks. Again until it's gone: it can have a message box open.
            const HWND popup = GetLastActivePopup( hwnd );
            if( popup != hwnd )
                PostMessageA( popup, WM_COMMAND, IDCANCEL, 0 );
            // The question whether to replace a file is a task dialog without Cancel. Not to the file dialog itself,
            // where this number is another message.
            if( popup != hwnd && GetWindow( popup, GW_OWNER ) != hwnd )
                PostMessageA( popup, TDM_CLICK_BUTTON, IDNO, 0 );
            SetTimer( hwnd, QUIT_TIMER, 100, NULL );
            return 0;
        }
        closeWebView();
        DestroyWindow( hwnd );
        return 0;

    case WM_SIZE:
        resizeWebView();
        return 0;
    case WM_GETMINMAXINFO:  // also comes before p->hwnd is set
    {
        const SIZE s = windowSize( hwnd, PANEL_MIN_SIZE, GetDpiForWindow( hwnd ) );
        ((MINMAXINFO*)lParam)->ptMinTrackSize = { s.cx, s.cy };
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        p->resizing = false;
        p->sizeBefore = clientSize( hwnd );
        return 0;
    case WM_SIZING:  // not while it is only moved
        p->resizing = true;
        break;
    case WM_EXITSIZEMOVE:
    {
        const WindowSize old = p->size, now = clientSize( hwnd );
        if( p->resizing && ( now.w != p->sizeBefore.w || now.h != p->sizeBefore.h ) )
        {
            p->size = panelResized( old, p->sizeBefore, now, GetDpiForWindow( hwnd ) );
            if( p->size.w != old.w || p->size.h != old.h )
                queueCommand( "{\"cmd\":\"windowSize\",\"w\":" + std::to_string( p->size.w ) + ",\"h\":" + std::to_string( p->size.h ) + "}" );
        }
        p->resizing = false;
        return 0;
    }
    case WM_SETFOCUS:
        if( p->controller )
            p->controller->MoveFocus( COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC );
        return 0;
    case WM_DPICHANGED:
    {
        const RECT* r = (const RECT*)lParam;
        const SIZE s = p->resizing ? SIZE{ r->right - r->left, r->bottom - r->top } : windowSize( hwnd, p->size, HIWORD(wParam) );
        SetWindowPos( hwnd, NULL, r->left, r->top, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE );
        return 0;
    }
    case WM_CLOSE:
        hideWindow();
        return 0;
    case WM_DESTROY:
    {
        NOTIFYICONDATAA nid = trayData();
        Shell_NotifyIconA( NIM_DELETE, &nid );
        PostQuitMessage( 0 );
        return 0;
    }
    }
    return DefWindowProcA( hwnd, msg, wParam, lParam );
}

static HWND createWindow()
{
    HINSTANCE inst = GetModuleHandleA( NULL );
    WNDCLASSEXA wc = { sizeof(wc) };
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA( inst, MAKEINTRESOURCEA(1) );
    wc.hIconSm = g_panel->smallIcon = (HICON)LoadImageA( inst, MAKEINTRESOURCEA(1), IMAGE_ICON,
        GetSystemMetricsForDpi( SM_CXSMICON, GetDpiForSystem() ), GetSystemMetricsForDpi( SM_CYSMICON, GetDpiForSystem() ), LR_DEFAULTCOLOR );
    wc.hCursor = LoadCursorA( NULL, (LPCSTR)IDC_ARROW );
    wc.hbrBackground = CreateSolidBrush( GROUND );
    wc.lpszClassName = PANEL_WINDOW_CLASS;
    RegisterClassExA( &wc );
    return CreateWindowExA( 0, PANEL_WINDOW_CLASS, "Slide Guide", STYLE, CW_USEDEFAULT, CW_USEDEFAULT, PANEL_DEFAULT_SIZE.w, PANEL_DEFAULT_SIZE.h, NULL, NULL, inst, NULL );
}

static void panelThread( std::promise<HWND>* created )
{
    Panel* p = g_panel;
    CoInitializeEx( NULL, COINIT_APARTMENTTHREADED );
    // This thread only: a DPI aware process would move and resize everyone's overlays
    SetThreadDpiAwarenessContext( DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 );
    p->taskbarCreated = RegisterWindowMessageA( "TaskbarCreated" );

    const HWND hwnd = createWindow();
    p->hwnd = hwnd;
    p->menuOwner = CreateWindowExA( WS_EX_TOOLWINDOW, "Static", "", WS_POPUP, 0, 0, 0, 0, NULL, NULL, NULL, NULL );
    created->set_value( hwnd );
    if( hwnd )
    {
        const SIZE s = windowSize( hwnd, p->size, GetDpiForWindow( hwnd ) );
        const RECT work = workArea( hwnd );
        SetWindowPos( hwnd, NULL, (work.left + work.right - s.cx) / 2, (work.top + work.bottom - s.cy) / 2, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE );
        addTrayIcon();
        showWindow();

        MSG msg;
        while( GetMessageA( &msg, NULL, 0, 0 ) > 0 )
        {
            TranslateMessage( &msg );
            DispatchMessageA( &msg );
        }

        // Let a web view that was still being created arrive, so its callback can close it
        const ULONGLONG deadline = GetTickCount64() + 5000;
        while( p->pending && GetTickCount64() < deadline )
        {
            MsgWaitForMultipleObjects( 0, NULL, FALSE, 100, QS_ALLINPUT );
            while( PeekMessageA( &msg, NULL, 0, 0, PM_REMOVE ) )
                DispatchMessageA( &msg );
        }
    }
    CoUninitialize();
}

void panel_start( int savedW, int savedH )
{
    g_panel = new Panel();
    g_panel->size = { savedW, savedH };
    std::promise<HWND> created;
    std::future<HWND> hwnd = created.get_future();
    g_panel->thread = std::thread( panelThread, &created );
    if( !hwnd.get() )  // the thread has only created the window by then, nothing slow
        printf( "Could not create the Slide Guide window. Overlays and hotkeys still work.\n" );
}

void panel_setState( const std::string& json )
{
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        g_panel->state = json;
    }
    if( g_panel->hwnd )
        PostMessageA( g_panel->hwnd, WM_PANEL_STATE, 0, 0 );
}

void panel_setTrayUpdate( const std::string& label )
{
    // No message: the menu is built each time it opens
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    g_panel->trayUpdate = label;
}

void panel_showStackMenu( const std::vector<MenuEntry>& menu )
{
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        g_panel->stackMenu = menu;
    }
    if( g_panel->hwnd )
        PostMessageA( g_panel->hwnd, WM_PANEL_STACK, 0, 0 );
}

void panel_pickFile( PickFor what )
{
    if( g_panel->hwnd )
        PostMessageA( g_panel->hwnd, WM_PANEL_PICK, (WPARAM)what, 0 );
}

bool panel_pickedFile( PickedFile& f )
{
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    if( g_panel->picked.path.empty() )
        return false;
    f = std::move( g_panel->picked );
    g_panel->picked = PickedFile();
    return true;
}

void panel_saveFile( const std::string& name, const std::string& text )
{
    {
        std::lock_guard<std::mutex> lock( g_panel->mutex );
        g_panel->toSaveName = name;
        g_panel->toSave = text;
    }
    if( g_panel->hwnd )
        PostMessageA( g_panel->hwnd, WM_PANEL_SAVE, 0, 0 );
}

bool panel_savedFile( std::string& error )
{
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    if( !g_panel->saved )
        return false;
    g_panel->saved = false;
    error = g_panel->saveError;
    return true;
}

bool panel_closedMenuWithClick()
{
    if( g_panel->menuOpen )
        return true;
    const DWORD age = GetTickCount() - (DWORD)GetMessageTime();
    return g_panel->menuClosedAt && GetTickCount64() - age <= g_panel->menuClosedAt;
}

bool panel_poll( std::string& json )
{
    std::lock_guard<std::mutex> lock( g_panel->mutex );
    if( g_panel->commands.empty() )
        return false;
    json = g_panel->commands.front();
    g_panel->commands.pop_front();
    return true;
}

void panel_stop()
{
    if( g_panel->hwnd )
    {
        PostMessageA( g_panel->hwnd, WM_CANCELMODE, 0, 0 );  // closes an open menu, which would keep the thread busy
        PostMessageA( g_panel->hwnd, WM_PANEL_QUIT, 0, 0 );
    }

    // Windows may send activation messages to our overlay windows while the panel closes, so keep
    // answering sent messages until the thread is done
    HANDLE thread = (HANDLE)g_panel->thread.native_handle();
    while( MsgWaitForMultipleObjects( 1, &thread, FALSE, INFINITE, QS_SENDMESSAGE ) == WAIT_OBJECT_0 + 1 )
    {
        MSG msg;
        PeekMessageA( &msg, NULL, 0, 0, PM_NOREMOVE );
    }
    g_panel->thread.join();
    delete g_panel;
    g_panel = nullptr;
}
