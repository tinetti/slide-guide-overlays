#pragma once

// The layout: stacks of graph panels and live widgets, and what can be done with them. No Overlay, iRacing
// or window dependency, so tests/telemetry_tests.cpp can exercise it. Main thread only, like all picojson use.
//
// Anchor rule: a stack with panels saves where one row is, on screen and in VR, and the row number of its first
// item relative to it. Adding, moving and removing items changes only that number, never the saved
// placement: config.json has 2 decimals, so calculating a tilted placement again each time would drift.
// The anchor row itself may be without an item. A panel is a row and the strips above and below it (StackShape.h).
//
// A stack without panels is how widgets float. Its anchor row is one of its widgets, so it is placed again when
// that one goes. Zoom, text size and show_text don't count for it.

#include <string>
#include <vector>
#include "Rows.h"
#include "StackLayout.h"
#include "picojson.h"

static const size_t MAX_STACKS = 4, MAX_PANELS = 5;     // stacks with panels, and panels in one. Widgets don't count.
static const int MAX_LAYOUT_ID = 100000;    // the largest whole number that parsePanelCommand() accepts

static const size_t MAX_FRONT = 5, MAX_BACK = 5;    // curves of a panel
static const size_t MAX_STRIPS = 5;                 // on each side of it

// What a stack can show besides panels. Each of them is in a layout once at most.
struct WidgetKind
{
    const char* id;
    const char* name;
    int         w, h;       // at first, in pixels
    int         minH;       // the lowest it can get
    float       vrWidth;    // while it floats at first, in meters
};

static const WidgetKind WIDGETS[] =
{
    { "cornerList",        "Corner List",         320, 260, MIN_ROW_HEIGHT, 0.25f },
    { "cornerMarkerLeft",  "Corner Marker Left",  220, 220, MIN_ROW_HEIGHT, 0.15f },
    { "cornerMarkerRight", "Corner Marker Right", 220, 220, MIN_ROW_HEIGHT, 0.15f },
    { "referenceSide",     "Reference Side",      512, 24,  4,              0.4f },     // as low as it could be as a strip in a panel
    { "cornerTime",        "Corner Time",         200, 56,  MIN_ROW_HEIGHT, 0.12f },
};

inline const WidgetKind* widgetKind( const std::string& id )     // null for an unknown one
{
    for( const WidgetKind& k : WIDGETS )
        if( id == k.id )
            return &k;
    return nullptr;
}

inline bool isCornerMarker( const std::string& widget ) { return widget == "cornerMarkerLeft" || widget == "cornerMarkerRight"; }

// An item of a stack: a graph panel or a live widget
struct Panel
{
    int                 id = 0;         // unique in the layout, for both kinds together, > 0
    std::string         widget;         // empty = a panel, else an id from WIDGETS
    int                 w = 0, h = 0;   // of a widget, in pixels at 100%
    std::vector<Metric> front, back;    // of a panel: its curves. front is never empty, and none clash there (metricsClash()).
    std::vector<Metric> above, below;   // strips (isStrip()), top to bottom. No metric is twice in a panel.

    bool isWidget() const { return !widget.empty(); }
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
    RowRect            row = { 0, 0, 1000, 120 };   // the anchor row on screen. Without panels as wide as the widest widget and as high as the one in it.
    VrPlacement        vr;                          // the anchor row in VR
    int                top = 0;                     // row number of panels[0]; the anchor row is 0
    std::vector<Panel> panels;                      // panels and widgets, top to bottom, never empty
};

// The graph panels
inline size_t panelCount( const Stack& s )
{
    size_t n = 0;
    for( const Panel& p : s.panels )
        n += !p.isWidget();
    return n;
}

struct Layout
{
    std::vector<Stack> stacks;
    std::string        mates[2];    // who "mate1" and "mate2" are. UTF-8, empty = nobody yet. Never the same person.
};

// Whether there is room for another stack with panels, and for another panel in this stack of the layout. The first panel in a
// stack of widgets makes it one with panels.
bool canAddStack( const Layout& l );
bool canAddPanel( const Layout& l, const Stack& s );

// The lowest that the anchor row can be
int leastRowHeight( const Stack& s );

// The VR slot of a stack without panels: the lowest one of its widgets. -1 for a stack with panels, which gets any for those.
int widgetSlot( const Stack& s );

// The config values Layout.stacks and Layout.mates. Leaves out whatever is invalid or over the limits, and never throws.
// In older layouts the strips are among the curves. They are moved: the corner delta above the panel, gears below it. And there
// Reference Side is a metric, which becomes the widget above its panel; if no panel is left, there is the one of orStartLayout().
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

// There is always a panel: without any, a stack with my slip angle, the same every time
Layout orStartLayout( Layout l );

// Null for an unknown id. These find widgets too.
const Stack* findStack( const Layout& l, int stackId );
const Panel* findPanel( const Layout& l, int panelId, const Stack** stack = nullptr );
const Panel* findWidget( const Layout& l, const std::string& widget, const Stack** stack = nullptr );

// These return false and change nothing when it's impossible (unknown id, at the limit, already first or last).
// m: a curve, because a strip can't be a panel.
bool addStack( Layout& l, const Metric& m, int screenW, int screenH );              // in a free spot
bool addPanel( Layout& l, int panelId, bool above, const Metric& m );               // next to that panel, not to a widget

// Of a panel or a widget
bool movePanel( Layout& l, int id, bool up );                                       // swaps two neighbours
bool placePanel( Layout& l, int id, bool above, int nextId );                       // to directly above or below that one, in any stack; false if it's there already
bool splitPanel( Layout& l, int id, int screenW, int screenH );                     // to a new stack, the last one: a panel in a free spot, a widget at its usual place. Not a stack's only item.
bool removePanel( Layout& l, int id );                                              // a stack's last one removes the stack; the only panel of all stays

// The usual place of a widget of this size that floats, on a main screen of that size
struct WidgetPlace { RowRect row; VrPlacement vr; };
WidgetPlace floatingPlace( const WidgetKind& kind, int w, int h, int screenW, int screenH );
void addFloating( Layout& l, const std::string& widget, const WidgetPlace& place );     // in a new stack, the last one. The layout must not have it yet.

// The user made a stack without panels this large: all of its widgets grow with it. from: what it was before.
void resizeWidgets( Stack& s, const Stack& from, RowRect row );

// Makes a widget higher or lower. Where it floats, its middle stays, and it grows in VR too. False if it isn't in the layout.
bool scaleWidget( Layout& l, const std::string& widget, int percent );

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

// Adds a widget, or moves the one that is there: Above or Below that panel or widget, or NewStack, where it floats.
// False, without a change, if it's impossible or there already.
bool placeWidget( Layout& l, const std::string& widget, DropAt at, int next, int screenW, int screenH );
