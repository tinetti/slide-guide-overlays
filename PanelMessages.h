#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp).

#include <stdint.h>
#include <string>
#include <utility>
#include <vector>
#include "Bell.h"
#include "CornerDisplay.h"
#include "Corners.h"
#include "Layouts.h"
#include "Opacity.h"
#include "ReferenceLap.h"
#include "SideDisplay.h"

struct PanelCommand
{
    enum Type { Toggle, MoveResize, Monitors, Vr, ChangingPedals, Duration, Zoom, TextSize, Opacity, CornerSize, SideSize, ShowText, CornerRule, CornerMarkerAt, CornerFlash, CornerBell, BellVolume, TeamName, TeamKey, Reference, UseLap, ImportLap, ImportGarage61, UseImported, CloseImport, VrLayer, AddPanel, MovePanel, PlacePanel, PlaceWidget, RemovePanel, DropMetric, SetMate, OpenLayout, NewLayout, DuplicateLayout, UndoLayout, RenameLayout, DeleteLayout, ExportLayout, ImportLayout, CheckUpdate, InstallUpdate, WindowSize, RecordSessions, SessionsMaxGb, PickSessionsFolder, SessionsFolderDefault, LoadSettings, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Monitors, Vr, ChangingPedals, ShowText, CornerBell, RecordSessions. VrLayer: install, else remove. MovePanel: up, else down. CornerMarkerAt: the brake point, else the lift
    float       seconds = 0;    // Duration: MIN_DURATION to MAX_DURATION
    bool        zoomVr = false; // Zoom: in VR, else on screen
    int         zoom = 0;   // Zoom: percent, within the limits in Zoom.h
    bool        textVr = false; // TextSize: in VR, else on screen
    int         textSize = 0;   // TextSize: percent, within the limits in TextSize.h
    OpacityOf   opacityOf = OpacityOf::Panels;
    int         opacity = 0;    // Opacity: percent, within the limits in Opacity.h
    int         cornerSize = 0; // CornerSize: percent, within the limits in CornerDisplay.h
    int         sideSize = 0;   // SideSize: the same
    int         rule = 0;       // CornerRule: position in CORNER_RULES
    int         ruleValue = 0;  // CornerRule: within its limits
    int         bellVolume = 0; // BellVolume: percent, from MIN_BELL_VOLUME
    int         flashMs = 0;    // CornerFlash: from MIN_FLASH_MS to MAX_FLASH_MS
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name. UseLap: the teammate, empty for the others. SetMate: the teammate, empty = nobody. RenameLayout: as layoutName() gives it. TeamKey: 64 hex characters, never print it
    std::string from;       // UseLap: "mine" or "teammate"
    std::string preset;     // Reference: one of PRESETS. The teammate of "mateOptimum" is in `text`.
    Metric      metric;     // DropMetric
    DropAt      dropAt = DropAt::Front; // DropMetric, PlaceWidget
    std::string widget;     // PlaceWidget: an id from WIDGETS
    int         panel = 0;  // MovePanel, PlacePanel, RemovePanel (also a widget's), AddPanel next to one, DropMetric unless `at` is "new" or "remove": Panel::id. Whether it exists isn't checked
    int         source = 0; // DropMetric: the panel it is dragged out of, 0 = a new metric
    int         next = 0;   // PlacePanel and PlaceWidget, unless `at` is "new": the Panel::id it goes above or below
    std::string at;         // AddPanel: "new" (a new stack), or "above" or "below" `panel`. PlacePanel, PlaceWidget: the same, but `next`. DropMetric: as sent, "new" is a new stack here too
    int         layout = 0; // OpenLayout, RenameLayout, DeleteLayout: SavedLayout::id. Whether it exists isn't checked
    int         slot = 0;   // SetMate: position in Layout::mates
    int         import = 0, lap = 0;    // UseImported: PanelImport::id and position in its laps
    std::string session;    // UseImported: PanelImport::session that was shown, empty if not sent
    int         maxGb = 0;  // SessionsMaxGb: 0 to 10000, 0 = no limit
    int         width = 0, height = 0;  // WindowSize: client area at 96 dpi (WindowSize.h)
};

// Someone who can be a teammate, and what the user sees. UTF-8.
struct PersonEntry { std::string name, label; };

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
    // "none": nothing to say. "available", "downloading", "failed": installing it didn't work.
    // Only after the user asked: "checking", "current": there is no newer one, "unchecked": the check failed.
    std::string status = "none";
    std::string version;            // the newer one, empty if none is known
    int         checks = 0;         // finished ones that the user asked for
    int         percent = 0;        // while downloading
    std::string error;              // why it, or the check, failed, for the user
};

// The recorded sessions (SessionLog.h)
struct PanelSessions
{
    bool        on = false;
    std::string folder;             // UTF-8
    int         maxGb = 2;          // 0 = no limit
    int         usedMb = 0;         // by all of them
    std::string error;              // why nothing can be written, for the user, or empty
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
    bool        changingPedals = true;  // throttle and brake graphs only between 2 and 98%
    float       duration = 0;       // seconds that a graph shows; finite
    int         zoomScreen = 100, zoomVr = 100;     // percent
    int         textScreen = 100, textVr = 100;     // the same
    int         opacity = 100, gearTint = 20, slipFill = 75, border = 90;       // the same, Opacity.h
    int         cornerSize = DEFAULT_CORNER_SIZE;   // height of the strip for corners, percent
    int         sideSize = DEFAULT_SIDE_SIZE;       // and of the one for the side of the reference
    bool        showText = true;    // the titles and the readout, on screen and in VR
    CornerRules cornerRules;
    int         corners = 0;        // in the reference lap
    std::vector<std::string> needRestart;   // floating widgets for which iRacing's VR layer has no slot until iRacing is started again
    bool        markerAtBrake = false;  // its third flash is at the brake point, not at the lift
    int         flashMs = DEFAULT_FLASH_MS;
    bool        cornerBell = true;      // rings with each flash
    int         bellVolume = DEFAULT_BELL_VOLUME;
    std::string teamName;           // as set by the user, UTF-8
    Layout      layout;
    Layouts     layouts;
    bool        canUndo = false;    // a change to the open layout
    std::string layoutNote;         // what happened to a layout file, UTF-8, or empty
    std::vector<PersonEntry> people;
    bool        heardFromMate = false;
    std::string reference;          // label of the lap that is shown as the reference, UTF-8; empty without one
    std::string preset;             // the chosen one, which can be empty while another lap is shown
    std::string presetMate;         // the teammate, if that is "mateOptimum"
    std::vector<PresetEntry> presets;
    PanelImport import;
    PanelSessions sessions;
    std::string version;            // of this app
    PanelUpdate update;
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleFrontRear","on":true}      all panels and widgets, the only one there is
//   {"cmd":"moveResize","on":true}
//   {"cmd":"monitors","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"changingPedals","on":true}
//   {"cmd":"duration","value":40}           seconds that a graph shows
//   {"cmd":"zoom","where":"screen","value":75}      or "vr"; percent, whole numbers from 25 to 200
//   {"cmd":"textSize","where":"screen","value":120}  or "vr"; percent, whole numbers from 50 to 300
//   {"cmd":"opacity","where":"panels","value":80}  percent, whole numbers from 10 to 100. Or "gearTint", "slipFill" or "border", from 0
//   {"cmd":"cornerSize","value":150}        percent, whole numbers from 100 to 300
//   {"cmd":"sideSize","value":150}          the same
//   {"cmd":"showText","on":true}
//   {"cmd":"cornerRule","rule":"full","value":1000}     or "off" or "border"; whole numbers within the limits in Corners.h
//   {"cmd":"cornerMarkerAt","at":"lift"}    or "brake"
//   {"cmd":"cornerFlash","value":250}       milliseconds, whole numbers from 100 to 2000
//   {"cmd":"cornerBell","on":true}
//   {"cmd":"bellVolume","value":80}         percent, whole numbers from 5 to 100. The bell rings once with it
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"teamKey","value":"<64 hex characters>"}      spaces and line breaks around it are ignored
//   {"cmd":"addPanel","at":"new"}       a new stack
//   {"cmd":"addPanel","at":"above","panel":3}       or "below"; panel: a whole number > 0
//   {"cmd":"movePanel","panel":3,"up":true}
//   {"cmd":"placePanel","panel":3,"at":"above","next":4}      or "below"; next: any other panel, also in another stack
//   {"cmd":"placePanel","panel":3,"at":"new"}       to a stack of its own
//   {"cmd":"placeWidget","widget":"cornerList","at":"above","next":4}     or "below"; next: any panel or other widget. Adds it, or moves the one that is there
//   {"cmd":"placeWidget","widget":"cornerList","at":"new"}      lets it float
//   {"cmd":"removePanel","panel":3}     a panel or a widget, as in movePanel and placePanel
//   {"cmd":"dropMetric","graph":"slip","who":"mate1","from":3,"at":"front","panel":4}
//       from: the panel it is dragged out of; without it, a new metric. at: "front", "back", "above", "below", or for a
//       strip "stripAbove" or "stripBelow" (all with panel), "new" (a new stack) or "remove"
//   {"cmd":"setMate","slot":1,"name":"Austin"}      slot: 1 or 2; name: up to 128 bytes, empty = nobody
//   {"cmd":"openLayout","layout":2}
//   {"cmd":"newLayout"}                 "New layout", with one slip angle panel, and opens it
//   {"cmd":"duplicateLayout"}           copies the open layout and opens the copy
//   {"cmd":"undoLayout"}                takes back the latest change to the open layout
//   {"cmd":"renameLayout","layout":2,"name":"Race wet"}      name: 1 to 32 characters; one that is in use gets a number
//   {"cmd":"deleteLayout","layout":2}
//   {"cmd":"exportLayout"}              the panels in use, to a file
//   {"cmd":"importLayout"}              choose a layout file
//   {"cmd":"reference","preset":"sessionOptimum"}       one of PRESETS
//   {"cmd":"reference","preset":"mateOptimum","name":"Pauly"}   only this one has a name: 1 to 128 bytes
//   {"cmd":"useLap","from":"mine"}      saves the user's last lap and chooses the saved lap as the reference
//   {"cmd":"useLap","from":"teammate","name":"Pauly"}     their last lap; name: 1 to 128 bytes
//   {"cmd":"importLap"}                 choose an .ibt file
//   {"cmd":"importGarage61"}            choose a Garage 61 .csv file
//   {"cmd":"useImported","import":1,"lap":0,"session":"..."}      PanelImport::id, position in its laps; session: only for a Garage 61 file
//   {"cmd":"closeImport"}
//   {"cmd":"vrLayer","install":true}
//   {"cmd":"checkUpdate"}
//   {"cmd":"installUpdate","version":"2026.12.28"}      the one that the user confirmed
//   {"cmd":"recordSessions","on":true}
//   {"cmd":"sessionsMaxGb","value":20}      whole numbers from 0 (no limit) to 10000
//   {"cmd":"pickSessionsFolder"}        choose the folder for sessions
//   {"cmd":"sessionsFolderDefault"}
//   {"cmd":"windowSize","w":960,"h":1000}       the user resized the window; whole numbers from 100 to 10000
//   {"cmd":"loadSettings"}              read config.json again, without saving. Only the smoke tests send it.
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

// A command for the log: its first 200 bytes, but nothing of one with a team key, also if that is mistyped
std::string loggedCommand( const std::string& json );

// The panel commands above. `panel` is ignored for a new stack.
std::string addPanelJson( const std::string& at, int panel = 0 );
std::string movePanelJson( int panel, bool up );
std::string removePanelJson( int panel );
std::string placeWidgetJson( const std::string& widget, const std::string& at, int next = 0 );
bool        getDropAt( const std::string& at, DropAt& out );    // of that command. False: there is no such place
std::string dropMetricJson( const Metric& m, int from, const std::string& at, int panel = 0 );  // from: 0 = a new metric
std::string setMateJson( int slot, const std::string& name );   // slot: position in Layout::mates

std::string referenceCommandJson( const std::string& preset, const std::string& name = std::string() );

// The "useLap" command above; `name` only for "teammate"
std::string useLapCommandJson( const std::string& from, const std::string& name = std::string() );

// Whether anyone but the user is in `names`, the names heard from
bool        heardFromMate( const std::vector<std::string>& names, const std::string& myName );

std::string panelStateJson( const PanelState& s );

// Everyone who can be a teammate: the names heard from and those in the slots, sorted, then the user as echoed by the
// relay, if their name is known. Leaves out names that the command would reject.
std::vector<PersonEntry> peopleEntries( const std::vector<std::string>& names, const Layout& l, const std::string& myName );
