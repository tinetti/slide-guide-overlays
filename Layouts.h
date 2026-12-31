#pragma once

// The saved layouts: named copies of the panels, next to Layout.stacks, which holds the panels in use. Every change of
// those goes into the copy of the open layout too, see keepChange(). Pure code like Layout.h, so
// tests/telemetry_tests.cpp can exercise it. Main thread only.

#include <functional>
#include <string>
#include <vector>
#include "Layout.h"

static const size_t MAX_LAYOUTS = 20, MAX_LAYOUT_NAME = 32;     // characters

struct SavedLayout
{
    int                id = 0;  // unique, > 0
    std::string        name;    // UTF-8, unique, see layoutName()
    std::vector<Stack> stacks;  // never without a panel
};

struct Layouts
{
    std::vector<SavedLayout> all;       // never empty after ensureLayouts()
    int                      open = 0;  // the id of one of them
};

// The config values Layout.saved and Layout.open. Leaves out whatever is invalid, there twice or over the limit, and never
// throws. leftOut: how many. An `open` that isn't there becomes the first. openFound: whether it was there.
Layouts         layoutsFromJson( const picojson::value& saved, const picojson::value& open, size_t* leftOut = nullptr, bool* openFound = nullptr );
picojson::value layoutsToJson( const Layouts& l );      // Layout.saved: [{"id":1,"name":"Race","stacks":[...]}]

// Without any: "My layout" with the panels in use. True if it changed something.
bool ensureLayouts( Layouts& l, const Layout& inUse );

// After reading the settings: makes the open layout and the panels in use the same, without losing either. openFound: from
// layoutsFromJson(). inUse: empty if there were no usable panels. False if the panels in use belonged to no layout and there
// was no room for another one: they are lost.
bool settleLayouts( Layouts& l, bool openFound, Layout& inUse );

// The corner list and both sides of the corner marker as they were before they were widgets: windows with a section each in the
// settings and with switches (CornerList.enabled and CornerMarker.enabled). Only what is on. get: a value from the settings.
// Missing ones are the usual place on a main screen of this size.
struct OldWidget { std::string widget; WidgetPlace place; };
std::vector<OldWidget> oldWidgets( const std::function<picojson::value( const char* section, const char* key )>& get, int screenW, int screenH );

// Whether these settings have something that older versions show and that is saved in another form from now on: a corner list or
// marker that is on, or a gear, a corner delta or Reference Side inside a panel. Older versions leave out the new form, and drop
// it from the file at their next save.
bool needsConversion( const std::function<picojson::value( const char* section, const char* key )>& get );

// Adds them, floating where they were, to the panels in use and to every saved layout, unless they are there already. After
// settleLayouts(), which has to see whether there are panels in use.
void convertWidgets( Layouts& l, Layout& inUse, const std::vector<OldWidget>& widgets );

// Reference Side had a size in the settings, percent. Its height in every layout and in the panels in use gets multiplied by it.
// False if no layout has it. After settleLayouts() too.
bool convertSideSize( Layouts& l, Layout& inUse, int percent );

const SavedLayout* findLayout( const Layouts& l, int id );      // null for an unknown id

// Whether the panels in use differ from the open layout. Compares what would be in the file. The teammates don't count: they
// are the same in all layouts.
bool hasUnsaved( const Layouts& l, const Layout& inUse );

// Trimmed. Empty if it can't be a name: without text, too long, or with control characters.
std::string layoutName( const std::string& text );

// "Race", or "Race (2)" and so on if that is taken. Cut to the limit, with its number.
std::string freeLayoutName( const Layouts& l, const std::string& wanted );

// These return false and change nothing when it's impossible (unknown id, not a name, at the limit)
bool saveLayout( Layouts& l, const Layout& inUse );             // the open one
bool openLayout( Layouts& l, int id, Layout& inUse );           // leaves inUse.mates alone
bool addLayout( Layouts& l, const std::string& name, const std::vector<Stack>& stacks );    // as the last one, without opening it. A name in use gets a number.
bool renameLayout( Layouts& l, int id, const std::string& name );                           // here too
bool deleteLayout( Layouts& l, int id, Layout& inUse );         // the open one opens the one before it, or else the next. Not the only one.

// ---- Undo ----

static const size_t MAX_UNDO = 50;
static const double KEYS_APART = 1;             // seconds. Key presses closer together are one step.
static const double NO_KEY = -1e9;              // long ago

// What the open layout was before each change since it was opened, the latest last. In memory only.
struct LayoutUndo
{
    std::vector<std::vector<Stack>> steps;
    double                          lastKey = NO_KEY;   // when the latest step got its last key press
};

// Puts the panels in use into the open layout if they differ, and what it had before into `undo`. keys: moved with the VR
// keys. now: in seconds, real time. False if there was nothing to keep.
bool keepChange( Layouts& l, const Layout& inUse, LayoutUndo& undo, bool keys, double now );

// Takes back the latest change, in the open layout and in the panels in use. Leaves inUse.mates alone. False without steps.
bool undoChange( Layouts& l, Layout& inUse, LayoutUndo& undo );
