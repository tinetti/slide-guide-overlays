#pragma once

// A layout on its own, for a file or a teammate: its name, its stacks and the screen it was made on. Never the teammates
// or other settings. Pure code like Layouts.h, so tests/telemetry_tests.cpp can exercise it. Main thread only.

#include <string>
#include <vector>
#include "Layout.h"

static const size_t MAX_LAYOUT_FILE = 64 * 1024;    // bytes

struct PortableLayout
{
    std::string        name;                    // UTF-8, see layoutName()
    int                screenW = 0, screenH = 0;    // of the main screen, in the units of Stack::row. 0 = not known.
    std::vector<Stack> stacks;                  // never empty when it was read
};

// {"slide_guide_layout":1,"name":"Race","screen":[2560,1440],"stacks":[...]}      stacks: as in Layout.stacks
std::string layoutFileText( const PortableLayout& p );

// False, without a change to `out`, if it can't be used. error: why, for the user. Never throws.
bool parseLayoutFile( const std::string& text, PortableLayout& out, std::string& error );

// A side of [width, height], 0 if it isn't there or impossible
int screenSide( const picojson::value& screen, size_t i );

// Keeps the distance to the middle of the screen. Moves, never resizes, and leaves VR alone. Does nothing if a size isn't known.
void centerStacks( std::vector<Stack>& stacks, int fromW, int fromH, int toW, int toH );

// "Race.sglayout", without what Windows doesn't allow in a file name
std::string layoutFileName( const std::string& name );
