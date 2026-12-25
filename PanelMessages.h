#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp). stackCommandJson() is the exception.

#include <map>
#include <string>
#include <utility>
#include <vector>

// Same limits as OverlaySlipAngleFrontRear, which the tests can't include. main.cpp checks that they match.
static constexpr float PANEL_MIN_SCROLL_SPEED = 0.1f;
static constexpr float PANEL_MAX_SCROLL_SPEED = 8.0f;

struct PanelCommand
{
    enum Type { Toggle, MoveResize, Vr, ScrollSpeed, TeamName, Stack, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Vr
    float       speed = 0;  // ScrollSpeed: within the limits above
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name. Stack: the teammate, not empty
    std::string pos;        // Stack: "off", "above" or "below"
};

// A teammate (or the user, as echoed by the relay) who can be stacked around the user's own graph
struct StackEntry
{
    std::string name;       // UTF-8
    std::string pos;        // "off", "above" or "below"
    bool        me = false;
};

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
    std::vector<StackEntry> stack;
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleFrontRear","on":true}
//   {"cmd":"moveResize","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"scrollSpeed","value":0.35}
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"stack","name":"Pauly","pos":"below"}     pos: off, above or below; name: 1 to 128 bytes
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

// The "stack" command above. Written without picojson, so the window thread may call it.
std::string stackCommandJson( const std::string& name, const std::string& pos );

std::string panelStateJson( const PanelState& s );

// Everyone who can be stacked: names heard from, saved names (name -> position) and the user's own, if
// known. Sorted by name, the user last. Leaves out saved names that the "stack" command would reject.
std::vector<StackEntry> stackEntries( const std::vector<std::string>& names, const std::map<std::string,std::string>& saved, const std::string& myName );
