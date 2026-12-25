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
    enum Type { Toggle, MoveResize, Vr, ScrollSpeed, TeamName, SetPlace, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Vr
    float       speed = 0;  // ScrollSpeed: within the limits above
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name.
    std::string place;      // SetPlace: one of PLACE_IDS
    Place       row;        // SetPlace: what it shows, or off
};

// Someone whose data a place can show: Place::who and Place::name, and what the user sees. UTF-8.
struct DriverEntry { std::string who, name, label; };

struct PanelState
{
    std::string iracing;            // "disconnected", "connected" or "driving"
    bool        teamSetUp = false;
    std::string teammate;           // UTF-8, empty when nobody is driving
    std::vector<std::pair<std::string,bool>> overlays;
    bool        moveResize = false;
    bool        vr = false;
    float       scrollSpeed = 0;    // finite
    std::string teamName;           // as set by the user, UTF-8
    std::array<Place,4> places;     // in the order of PLACE_IDS
    std::vector<DriverEntry> drivers;
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleFrontRear","on":true}
//   {"cmd":"moveResize","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"scrollSpeed","value":0.35}
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"place","place":"above1","graph":"brake","who":"mate","name":"Pauly"}     name: 1 to 128 bytes, ignored for "me"
//   {"cmd":"place","place":"above1","graph":"off"}
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

// The "place" command above, for one of PLACE_IDS
std::string placeCommandJson( const std::string& id, const Place& p );

std::string panelStateJson( const PanelState& s );

// Everyone a place can show: the user, then the names heard from and those in the places sorted by name,
// then the user as echoed by the relay, if their name is known. Leaves out names that the command would reject.
std::vector<DriverEntry> driverEntries( const std::vector<std::string>& names, const std::array<Place,4>& places, const std::string& myName );
