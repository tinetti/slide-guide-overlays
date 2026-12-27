#pragma once

// The layout: up to 4 stacks of 1 to 5 panels each, and what can be done with them. No Overlay, iRacing
// or window dependency, so tests/telemetry_tests.cpp can exercise it. Main thread only, like all picojson use.
//
// Anchor rule: a stack saves where one row is, on screen and in VR, and the row number of its first
// panel relative to it. Adding, moving and removing panels changes only that number, never the saved
// placement: config.json has 2 decimals, so calculating a tilted placement again each time would drift.
// The anchor row itself may be without a panel.

#include <vector>
#include "Rows.h"
#include "StackLayout.h"
#include "picojson.h"

static const size_t MAX_STACKS = 4, MAX_PANELS = 5;
static const int MAX_LAYOUT_ID = 100000;    // the largest whole number that parsePanelCommand() accepts

struct Panel
{
    int   id = 0;       // unique in the layout, > 0
    Place show;
};

struct Stack
{
    int                id = 0;                      // unique among the stacks, > 0
    RowRect            row = { 0, 0, 800, 200 };    // the anchor row on screen
    VrPlacement        vr;                          // the anchor row in VR
    int                top = 0;                     // row number of panels[0]; the anchor row is 0
    std::vector<Panel> panels;                      // top to bottom, never empty

    // Rows on each side of the anchor row, for StackLayout.h. One of them can be negative.
    int above() const { return -top; }
    int below() const { return (int)panels.size() - 1 + top; }
};

struct Layout { std::vector<Stack> stacks; };

// The config value Layout.stacks. Leaves out whatever is invalid or over the limits, and never throws.
Layout          layoutFromJson( const picojson::value& v );
picojson::value layoutToJson( const Layout& l );

// There is always a panel: without any stack, one with my slip angle, the same every time
Layout orStartLayout( Layout l );

// Null for an unknown id
const Stack* findStack( const Layout& l, int stackId );
const Panel* findPanel( const Layout& l, int panelId, const Stack** stack = nullptr );

// These return false and change nothing when it's impossible (unknown id, at the limit, already first or last)
bool addStack( Layout& l, const Place& show, int screenW, int screenH );            // in a free spot
bool addPanel( Layout& l, int panelId, bool above, const Place& show );             // next to that panel
bool setPanel( Layout& l, int panelId, const Place& show );
bool setLinedUp( Layout& l, int panelId, bool on );                                 // only for a teammate's panel
bool movePanel( Layout& l, int panelId, bool up );                                  // swaps two neighbours
bool placePanel( Layout& l, int panelId, bool above, int nextId );                  // to directly above or below that panel, in any stack; false if it's there already
bool splitPanel( Layout& l, int panelId, int screenW, int screenH );                // to a new stack in a free spot; not a stack's only panel
bool removePanel( Layout& l, int panelId );                                         // a stack's last one removes the stack; the only one of all stays
