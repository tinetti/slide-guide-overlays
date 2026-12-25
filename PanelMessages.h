#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp).

#include <string>
#include <utility>
#include <vector>

// Same limits as OverlaySlipAngleFrontRear, which the tests can't include. main.cpp checks that they match.
static constexpr float PANEL_MIN_SCROLL_SPEED = 0.1f;
static constexpr float PANEL_MAX_SCROLL_SPEED = 8.0f;

struct PanelCommand
{
    enum Type { Toggle, MoveResize, Vr, ScrollSpeed, TeamName, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false; // Toggle, MoveResize, Vr
    float       speed = 0;  // ScrollSpeed: within the limits above
    std::string text;       // TeamName: UTF-8, trimmed; empty = the iRacing name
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
};

// False on anything but these:
//   {"cmd":"toggle","overlay":"OverlaySlipAngleRemote","on":true}
//   {"cmd":"moveResize","on":true}
//   {"cmd":"vr","on":true}
//   {"cmd":"scrollSpeed","value":0.35}
//   {"cmd":"teamName","value":"Jane"}
//   {"cmd":"exit"}
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

std::string panelStateJson( const PanelState& s );
