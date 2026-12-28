#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp).

#include <string>
#include <utility>
#include <vector>
#include "Layout.h"

// Same limits as OverlaySlipAngleFrontRear, which the tests can't include. main.cpp checks that they match.
static constexpr float PANEL_MIN_SCROLL_SPEED = 0.1f;
static constexpr float PANEL_MAX_SCROLL_SPEED = 8.0f;

// A panel's first foreground metric in the form of the driver and graph lists in its menu.
// who: "me", "reference" or "mate". name: only for "mate", empty for a slot that isn't set.
struct PanelShow { std::string graph, who, name; };

struct PanelCommand
{
    enum Type { Toggle, MoveResize, Monitors, Vr, ScrollSpeed, TeamName, TeamKey, UseLap, ImportLap, ImportGarage61, UseImported, CloseImport, VrLayer, AddPanel, SetPanel, MovePanel, PlacePanel, RemovePanel, DropMetric, SetMate, InstallUpdate, WindowSize, LoadSettings, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Monitors, Vr. VrLayer: install, else remove. MovePanel: up, else down
    float       speed = 0;  // ScrollSpeed: within the limits above
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name. UseLap: the teammate, empty for the others. SetMate: the teammate, empty = nobody. TeamKey: 64 hex characters, never print it
    std::string from;       // UseLap: "best", "mine" or "teammate"
    PanelShow   show;       // SetPanel
    Metric      metric;     // DropMetric
    DropAt      dropAt = DropAt::Front; // DropMetric
    int         panel = 0;  // SetPanel, MovePanel, PlacePanel, RemovePanel, AddPanel next to one, DropMetric unless `at` is "new" or "remove": Panel::id. Whether it exists isn't checked
    int         source = 0; // DropMetric: the panel it is dragged out of, 0 = a new metric
    int         next = 0;   // PlacePanel, unless `at` is "new": the Panel::id it goes above or below
    std::string at;         // AddPanel: "new" (a new stack), or "above" or "below" `panel`. PlacePanel: the same, but `next`. DropMetric: as sent, "new" is a new stack here too
    int         slot = 0;   // SetMate: position in Layout::mates
    int         import = 0, lap = 0;    // UseImported: PanelImport::id and position in its laps
    std::string session;    // UseImported: PanelImport::session that was shown, empty if not sent
    int         width = 0, height = 0;  // WindowSize: client area at 96 dpi (WindowSize.h)
};

// Someone who can be a teammate, and what the user sees. UTF-8.
struct PersonEntry { std::string name, label; };

// Someone in the driver list of a panel's menu: PanelShow::who and PanelShow::name, and what the user sees. UTF-8.
struct DriverEntry { std::string who, name, label; };

// The laps of an .ibt or Garage 61 file (LapImport.h)
struct PanelImport
{
    int         id = 0;             // another one for every file
    std::string status;             // "reading", "failed", "done", or empty: nothing to show
    int         percent = 0;        // while reading
    std::string file, error;        // UTF-8
    std::string driver, track, car; // UTF-8
    std::vector<std::string> laps;  // their times
    int         fastest = -1;       // position in `laps`
    int         saved = -1;         // the one saved last, -1 = none
    bool        saveFailed = false;
    bool        garage61 = false;   // a Garage 61 file: its lap is saved for the session's track and car

    // The current session, filled in by buildPanelState(), only for a Garage 61 file
    std::string session;            // lapFileStem() of its track and car; empty = not in a session
    std::string sessionTrack, sessionCar;   // as iRacing shows them, UTF-8
    bool        sameTrack = false, sameCar = false;     // as `track` and `car`
};

// Whether there is a newer version (Update.h)
struct PanelUpdate
{
    std::string status = "none";    // or "available", "downloading", "failed": installing it didn't work and can be tried again
    std::string version;            // the newer one
    int         percent = 0;        // while downloading
    std::string error;              // why it failed, for the user
};

struct PanelState
{
    std::string iracing;            // "disconnected", "connected" or "driving"
    bool        teamSetUp = false;
    std::string teammate;           // UTF-8, empty when nobody is driving
    std::vector<std::string> outdated;  // teammates with an older version than this one, UTF-8
    std::vector<std::pair<std::string,bool>> overlays;
    bool        moveResize = false;
    bool        monitors = true;    // where the panels show, while they are switched on
    bool        vr = false;
    bool        vrLayerInstalled = false;
    std::string vrLayerStatus;      // VrLayerSetup::status()
    float       scrollSpeed = 0;    // finite
    std::string teamName;           // as set by the user, UTF-8
    Layout      layout;
    std::vector<PersonEntry> people;
    bool        heardFromMate = false;
    std::string reference;          // label of the reference lap, UTF-8; empty without one
    PanelImport import;
    std::string version;            // of this app
    PanelUpdate update;
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleFrontRear","on":true}
//   {"cmd":"moveResize","on":true}
//   {"cmd":"monitors","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"scrollSpeed","value":0.35}
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"teamKey","value":"<64 hex characters>"}      spaces and line breaks around it are ignored
//   {"cmd":"addPanel","at":"new"}       a new stack
//   {"cmd":"addPanel","at":"above","panel":3}       or "below"; panel: a whole number > 0
//   {"cmd":"setPanel","panel":3,"graph":"brake","who":"mate","name":"Pauly"}        name: 1 to 128 bytes, ignored for "me" and "reference"
//   {"cmd":"movePanel","panel":3,"up":true}
//   {"cmd":"placePanel","panel":3,"at":"above","next":4}      or "below"; next: any other panel, also in another stack
//   {"cmd":"placePanel","panel":3,"at":"new"}       to a stack of its own
//   {"cmd":"removePanel","panel":3}
//   {"cmd":"dropMetric","graph":"slip","who":"mate1","from":3,"at":"front","panel":4}
//       from: the panel it is dragged out of; without it, a new metric. at: "front", "back", "above" or "below" (with panel),
//       "new" (a new stack) or "remove"
//   {"cmd":"setMate","slot":1,"name":"Austin"}      slot: 1 or 2; name: up to 128 bytes, empty = nobody
//   {"cmd":"useLap","from":"best"}      or "mine": the user's last lap
//   {"cmd":"useLap","from":"teammate","name":"Pauly"}     their last lap; name: 1 to 128 bytes
//   {"cmd":"importLap"}                 choose an .ibt file
//   {"cmd":"importGarage61"}            choose a Garage 61 .csv file
//   {"cmd":"useImported","import":1,"lap":0,"session":"..."}      PanelImport::id, position in its laps; session: only for a Garage 61 file
//   {"cmd":"closeImport"}
//   {"cmd":"vrLayer","install":true}
//   {"cmd":"installUpdate"}
//   {"cmd":"windowSize","w":960,"h":1000}       the user resized the window; whole numbers from 100 to 10000
//   {"cmd":"loadSettings"}              read config.json again, without saving. Only the smoke tests send it.
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

// A command for the log: its first 200 bytes, but nothing of one with a team key, also if that is mistyped
std::string loggedCommand( const std::string& json );

// The panel commands above. `panel` is ignored for a new stack.
std::string addPanelJson( const std::string& at, int panel = 0 );
std::string setPanelJson( int panel, const PanelShow& show );
std::string movePanelJson( int panel, bool up );
std::string removePanelJson( int panel );
std::string dropMetricJson( const Metric& m, int from, const std::string& at, int panel = 0 );  // from: 0 = a new metric
std::string setMateJson( int slot, const std::string& name );   // slot: position in Layout::mates

// The "useLap" command above; `name` only for "teammate"
std::string useLapCommandJson( const std::string& from, const std::string& name = std::string() );

// Whether anyone but the user is in `names`, the names heard from
bool        heardFromMate( const std::vector<std::string>& names, const std::string& myName );

std::string panelStateJson( const PanelState& s );

// Everyone who can be a teammate: the names heard from and those in the slots, sorted, then the user as echoed by the
// relay, if their name is known. Leaves out names that the command would reject.
std::vector<PersonEntry> peopleEntries( const std::vector<std::string>& names, const Layout& l, const std::string& myName );

// For the driver list of a panel's menu: the user, everyone who can be a teammate, then the reference lap
std::vector<DriverEntry> driverEntries( const std::vector<PersonEntry>& people, const std::string& myName );

// What a panel's first foreground metric shows, and the change that "setPanel" asks for. A teammate gets the slot they have,
// else an empty one, else the first, also in every other panel. False, without a change, if the panel is gone, has that
// metric already, or if it clashes with another one in the foreground.
PanelShow   panelShow( const Layout& l, const Panel& p );
bool        setPanelShow( Layout& l, int panelId, const PanelShow& show );
