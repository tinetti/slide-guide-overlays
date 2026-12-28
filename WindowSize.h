#pragma once

// The size of the Slide Guide window. Saved and compared at 96 dpi, always the size of its client area. No window
// dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>

struct WindowSize { int w, h; };    // 0 = nothing saved

static const WindowSize PANEL_DEFAULT_SIZE = { 960, 1000 }, PANEL_MIN_SIZE = { 560, 600 };

// A side that can be saved. Anything else, for example from a file edited by hand, counts as nothing saved.
inline bool validWindowSide( int side )
{
    return side >= 100 && side <= 10000;
}

// What the user wants, whatever fits on the screen now
inline WindowSize panelWantedSize( WindowSize saved )
{
    if( !validWindowSide( saved.w ) || !validWindowSide( saved.h ) )
        return PANEL_DEFAULT_SIZE;
    return { std::max( saved.w, PANEL_MIN_SIZE.w ), std::max( saved.h, PANEL_MIN_SIZE.h ) };
}

// For a screen with this dpi, in its pixels. workW, workH: the room for the client area there, which counts more than
// the smallest size.
inline WindowSize panelClientSize( WindowSize saved, int workW, int workH, int dpi )
{
    const WindowSize s = panelWantedSize( saved );
    return { std::min( ( s.w * dpi + 48 ) / 96, workW ), std::min( ( s.h * dpi + 48 ) / 96, workH ) };
}

// The size to save after the user resized the window from `before` to `after`, both in pixels. A side that stayed the
// same can be one that was cut to fit the screen, so what is saved of it stays.
inline WindowSize panelResized( WindowSize saved, WindowSize before, WindowSize after, int dpi )
{
    WindowSize s = panelWantedSize( saved );
    if( after.w != before.w )
        s.w = ( after.w * 96 + dpi / 2 ) / dpi;
    if( after.h != before.h )
        s.h = ( after.h * 96 + dpi / 2 ) / dpi;
    return s;
}
