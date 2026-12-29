#pragma once

// The saved layouts: named copies of the panels, next to Layout.stacks, which holds the panels in use. A layout has
// unsaved changes when the panels in use differ from its copy. Pure code like Layout.h, so tests/telemetry_tests.cpp
// can exercise it. Main thread only.

#include <string>
#include <vector>
#include "Layout.h"

static const size_t MAX_LAYOUTS = 20, MAX_LAYOUT_NAME = 32;     // characters

struct SavedLayout
{
    int                id = 0;  // unique, > 0
    std::string        name;    // UTF-8, unique, see layoutName()
    std::vector<Stack> stacks;  // never empty
};

struct Layouts
{
    std::vector<SavedLayout> all;       // never empty after ensureLayouts()
    int                      open = 0;  // the id of one of them
};

// The config values Layout.saved and Layout.open. Leaves out whatever is invalid, there twice or over the limit, and never
// throws. leftOut: how many. An `open` that isn't there becomes the first.
Layouts         layoutsFromJson( const picojson::value& saved, const picojson::value& open, size_t* leftOut = nullptr );
picojson::value layoutsToJson( const Layouts& l );      // Layout.saved: [{"id":1,"name":"Race","stacks":[...]}]

// Without any: "My layout" with the panels in use. True if it changed something.
bool ensureLayouts( Layouts& l, const Layout& inUse );

const SavedLayout* findLayout( const Layouts& l, int id );      // null for an unknown id

// Compares what would be in the file. The teammates don't count: they are the same in all layouts.
bool hasUnsaved( const Layouts& l, const Layout& inUse );

// Trimmed. Empty if it can't be a name: without text, too long, or with control characters.
std::string layoutName( const std::string& text );

// "Race", or "Race (2)" and so on if that is taken. Cut to the limit, with its number.
std::string freeLayoutName( const Layouts& l, const std::string& wanted );

// These return false and change nothing when it's impossible (unknown id, not a name, at the limit)
bool saveLayout( Layouts& l, const Layout& inUse );             // the open one
bool openLayout( Layouts& l, int id, Layout& inUse );           // also Reset, with the open one. Leaves inUse.mates alone.
bool addLayout( Layouts& l, const std::string& name, const std::vector<Stack>& stacks );    // as the last one, without opening it. A name in use gets a number.
bool renameLayout( Layouts& l, int id, const std::string& name );                           // here too
bool deleteLayout( Layouts& l, int id, Layout& inUse );         // the open one opens the one before it, or else the next. Not the only one.
