#pragma once

// JSON messages between the management window's page (ui/panel.html) and the main loop. No window or
// iRacing dependencies, so tests/telemetry_tests.cpp can exercise it. Main thread only: picojson's
// number format is a process-wide global (see TeamTelemetry.cpp).

#include <string>
#include <utility>
#include <vector>

struct PanelCommand
{
    enum Type { Toggle, Exit } type = Toggle;
    std::string overlay;    // Toggle: config section name
    bool        on = false;
};

struct PanelState
{
    std::string iracing;            // "disconnected", "connected" or "driving"
    bool        teamSetUp = false;
    std::string teammate;           // UTF-8, empty when nobody is driving
    std::vector<std::pair<std::string,bool>> overlays;
};

// {"cmd":"toggle","overlay":"OverlaySlipAngleRemote","on":true} or {"cmd":"exit"}; false on anything else
bool        parsePanelCommand( const std::string& json, PanelCommand& out );

std::string panelStateJson( const PanelState& s );
