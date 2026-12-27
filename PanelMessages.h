#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp).

#include <array>
#include <string>
#include <utility>
#include <vector>
#include "Rows.h"

// Same limits as OverlaySlipAngleFrontRear, which the tests can't include. main.cpp checks that they match.
static constexpr float PANEL_MIN_SCROLL_SPEED = 0.1f;
static constexpr float PANEL_MAX_SCROLL_SPEED = 8.0f;

struct PanelCommand
{
    enum Type { Toggle, MoveResize, Vr, ScrollSpeed, TeamName, SetPlace, LineUp, UseLap, ImportLap, UseImported, CloseImport, VrLayer, AddPanel, SetPanel, MovePanel, RemovePanel, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Vr, LineUp. VrLayer: install, else remove. MovePanel: up, else down
    float       speed = 0;  // ScrollSpeed: within the limits above
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name. UseLap: the teammate, empty for the others
    std::string from;       // UseLap: "best", "mine" or "teammate"
    std::string place;      // SetPlace, LineUp: one of PLACE_IDS. Empty for a LineUp with `panel`
    Place       row;        // SetPlace: what it shows, or off. SetPanel: what it shows
    int         panel = 0;  // SetPanel, LineUp, MovePanel, RemovePanel, AddPanel next to one: Panel::id. Whether it exists isn't checked
    std::string at;         // AddPanel: "new" (a new stack), or "above" or "below" `panel`
    int         import = 0, lap = 0;    // UseImported: PanelImport::id and position in its laps
};

// Someone whose data a place can show: Place::who and Place::name, and what the user sees. UTF-8.
struct DriverEntry { std::string who, name, label; };

// The laps of an .ibt file (LapImport.h)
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
};

struct PanelState
{
    std::string iracing;            // "disconnected", "connected" or "driving"
    bool        teamSetUp = false;
    std::string teammate;           // UTF-8, empty when nobody is driving
    std::vector<std::pair<std::string,bool>> overlays;
    bool        moveResize = false;
    bool        vr = false;
    bool        vrLayerInstalled = false;
    std::string vrLayerStatus;      // VrLayerSetup::status()
    float       scrollSpeed = 0;    // finite
    std::string teamName;           // as set by the user, UTF-8
    std::array<Place,4> places;     // in the order of PLACE_IDS
    std::vector<DriverEntry> drivers;
    bool        heardFromMate = false;
    std::string reference;          // label of the reference lap, UTF-8; empty without one
    PanelImport import;
    std::string myName;             // not sent: only places with someone else get a "linedUp"
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleFrontRear","on":true}
//   {"cmd":"moveResize","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"scrollSpeed","value":0.35}
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"place","place":"above1","graph":"brake","who":"mate","name":"Pauly"}     name: 1 to 128 bytes, ignored for "me" and "reference"
//   {"cmd":"place","place":"above1","graph":"off"}
//   {"cmd":"lineUp","place":"above1","on":false}
//   {"cmd":"addPanel","at":"new"}       a new stack
//   {"cmd":"addPanel","at":"above","panel":3}       or "below"; panel: a whole number > 0
//   {"cmd":"setPanel","panel":3,"graph":"brake","who":"mate","name":"Pauly"}        name: as for "place"
//   {"cmd":"lineUp","panel":3,"on":false}           "panel" or "place", not both
//   {"cmd":"movePanel","panel":3,"up":true}
//   {"cmd":"removePanel","panel":3}
//   {"cmd":"useLap","from":"best"}      or "mine": the user's last lap
//   {"cmd":"useLap","from":"teammate","name":"Pauly"}     their last lap; name: 1 to 128 bytes
//   {"cmd":"importLap"}                 choose an .ibt file
//   {"cmd":"useImported","import":1,"lap":0}      PanelImport::id, position in its laps
//   {"cmd":"closeImport"}
//   {"cmd":"vrLayer","install":true}
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

// The "place" command above, for one of PLACE_IDS
std::string placeCommandJson( const std::string& id, const Place& p );

// The "lineUp" command above, for one of PLACE_IDS
std::string lineUpCommandJson( const std::string& id, bool on );

// The panel commands above. `panel` is ignored for a new stack.
std::string addPanelJson( const std::string& at, int panel = 0 );
std::string setPanelJson( int panel, const Place& p );
std::string lineUpPanelJson( int panel, bool on );
std::string movePanelJson( int panel, bool up );
std::string removePanelJson( int panel );

// The "useLap" command above; `name` only for "teammate"
std::string useLapCommandJson( const std::string& from, const std::string& name = std::string() );

// Whether anyone but the user is in `names`, the names heard from
bool        heardFromMate( const std::vector<std::string>& names, const std::string& myName );

std::string panelStateJson( const PanelState& s );

// Everyone a place can show: the user, then the names heard from and those in the places sorted by name,
// then the user as echoed by the relay, if their name is known, then the reference lap. Leaves out names that the command would reject.
std::vector<DriverEntry> driverEntries( const std::vector<std::string>& names, const std::array<Place,4>& places, const std::string& myName );
