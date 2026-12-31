#pragma once

// The layout: up to 4 stacks of 1 to 5 panels each, and what can be done with them. No Overlay, iRacing
// or window dependency, so tests/telemetry_tests.cpp can exercise it. Main thread only, like all picojson use.
//
// Anchor rule: a stack saves where one row is, on screen and in VR, and the row number of its first
// panel relative to it. Adding, moving and removing panels changes only that number, never the saved
// placement: config.json has 2 decimals, so calculating a tilted placement again each time would drift.
// The anchor row itself may be without a panel. A panel is a row and the strips above and below it (StackShape.h).

#include <vector>
#include "Rows.h"
#include "StackLayout.h"
#include "picojson.h"

static const size_t MAX_STACKS = 4, MAX_PANELS = 5;
static const int MAX_LAYOUT_ID = 100000;    // the largest whole number that parsePanelCommand() accepts

static const size_t MAX_FRONT = 5, MAX_BACK = 5;    // curves of a panel
static const size_t MAX_STRIPS = 5;                 // on each side of it

struct Panel
{
    int                 id = 0;         // unique in the layout, > 0
    std::vector<Metric> front, back;    // curves. front is never empty, and none clash there (metricsClash()).
    std::vector<Metric> above, below;   // strips (isStrip()), top to bottom. No metric is twice in a panel.
};

// Everything in a panel: what is in front first, the strips last
inline std::vector<Metric> metricsOf( const Panel& p )
{
    std::vector<Metric> all;
    for( const std::vector<Metric>* list : { &p.front, &p.back, &p.above, &p.below } )
        all.insert( all.end(), list->begin(), list->end() );
    return all;
}

struct Stack
{
    int                id = 0;                      // unique among the stacks, > 0
    RowRect            row = { 0, 0, 1000, 120 };   // the anchor row on screen
    VrPlacement        vr;                          // the anchor row in VR
    int                top = 0;                     // row number of panels[0]; the anchor row is 0
    std::vector<Panel> panels;                      // top to bottom, never empty
};

struct Layout
{
    std::vector<Stack> stacks;
    std::string        mates[2];    // who "mate1" and "mate2" are. UTF-8, empty = nobody yet. Never the same person.
};

// The config values Layout.stacks and Layout.mates. Leaves out whatever is invalid or over the limits, and never throws.
// In older layouts the strips are among the curves. They are moved: the corner delta above the panel, gears below it.
Layout          layoutFromJson( const picojson::value& stacks, const picojson::value& mates );
picojson::value layoutToJson( const Layout& l );    // the stacks
picojson::value matesToJson( const Layout& l );     // ["Austin",""]
picojson::value metricsToJson( const std::vector<Metric>& metrics );    // [{"graph":"slip","who":"me"}]

// Layout.stacks from before a panel could have several metrics: "graph", "who", "name" and "lined_up" in each panel.
// The first two teammates become mate1 and mate2; the user's own name (relayed data) only if there is room.
// Panels for anyone else are left out, and the names returned. False, without a change, if there is nothing to convert.
bool convertOldLayout( const picojson::value& stacks, const std::string& myName, Layout& out, std::vector<std::string>& leftOut );

// The "id" of a stack, panel or saved layout, 0 when it isn't a valid one
int getLayoutId( const picojson::object& o );

// A new one: the largest id + 1, or the first free one if that is over the limit (a file edited by hand)
template<typename Used>
int nextLayoutId( int largest, const Used& used )
{
    if( largest < MAX_LAYOUT_ID )
        return largest + 1;
    int id = 1;
    while( used( id ) )
        ++id;
    return id;
}

// There is always a panel: without any stack, one with my slip angle, the same every time
Layout orStartLayout( Layout l );

// Null for an unknown id
const Stack* findStack( const Layout& l, int stackId );
const Panel* findPanel( const Layout& l, int panelId, const Stack** stack = nullptr );

// These return false and change nothing when it's impossible (unknown id, at the limit, already first or last).
// m: a curve, because a strip can't be a panel.
bool addStack( Layout& l, const Metric& m, int screenW, int screenH );              // in a free spot
bool addPanel( Layout& l, int panelId, bool above, const Metric& m );               // next to that panel
bool movePanel( Layout& l, int panelId, bool up );                                  // swaps two neighbours
bool placePanel( Layout& l, int panelId, bool above, int nextId );                  // to directly above or below that panel, in any stack; false if it's there already
bool splitPanel( Layout& l, int panelId, int screenW, int screenH );                // to a new stack in a free spot; not a stack's only panel
bool removePanel( Layout& l, int panelId );                                         // a stack's last one removes the stack; the only one of all stays
bool setMate( Layout& l, int slot, const std::string& name );                       // slot 0 or 1, name empty = nobody; false if the other slot has them
bool renameMate( Layout& l, const std::string& name, const std::string& newName );  // the same person under another name. False if no slot has them.

// Where a metric is dropped. Above and Below make a new panel there. Panel ids are ignored for NewStack and Remove.
// Strips can only go to StripAbove and StripBelow of a panel, as the outermost one there, and curves never.
enum class DropAt { Front, Back, Above, Below, StripAbove, StripBelow, NewStack, Remove };

// The first three are done. The others change nothing.
enum class DropResult
{
    Done,
    WentToBack,         // it clashes with one in the foreground. From the background it returns there, as the last one.
    Promoted,           // a panel's first background metric moved up, because its foreground became empty
    AlreadyHere,
    Full,
    Clash,              // it clashes in the foreground, and the background is full
    NeedsForeground,
    TooManyPanels,
    TooManyStacks,
    LastMetric,         // there is always a panel
    Invalid
};

// What dragging a metric does. from: the panel it is dragged out of, 0 = a new metric.
// The page follows the same rules: testdata/metric_drops.json has the cases for both.
DropResult dropMetric( Layout& l, const Metric& m, int from, DropAt at, int panel, int screenW, int screenH );
