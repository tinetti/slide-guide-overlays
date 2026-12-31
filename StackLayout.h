#pragma once

// Where a stack goes. What is saved always describes its anchor row (Layout.h); the whole window and VR
// panel are calculated from it here. StackShape.h says how high the parts of a stack are. No Overlay,
// config or Windows dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <functional>
#include <math.h>

struct RowRect { int x, y, w, h; };

// Placement of the overlay's quad in VR (see VrSharedHeader in VrShared.h for the coordinate conventions)
struct VrPlacement
{
    float posX = 0.0f;
    float posY = -0.25f;
    float posZ = -0.6f;
    float yawDeg = 0.0f;
    float pitchDeg = 20.0f;
    float widthM = 0.4f;
    float heightM = 0.0f;  // <= 0: follow the shape of the saved row
};

static const int MIN_ROW_HEIGHT = 30;

// Every panel has a border, and rounded corners outside of it. In pixels of what is drawn, whatever the zoom.
static const int PANEL_BORDER = 2;
static const int PANEL_RADIUS = 8;

// What a panel of this size has for its graphs, titles and gears. Never empty, and never outside the panel.
inline RowRect insidePanel( int width, int height )
{
    const int x = std::min( PANEL_BORDER, (width - 1) / 2 ), y = std::min( PANEL_BORDER, (height - 1) / 2 );
    return { x, y, std::max( 1, width - 2 * PANEL_BORDER ), std::max( 1, height - 2 * PANEL_BORDER ) };
}

// Lets 60 updates a second through, however often it is asked. For a stack that only shows in VR: nothing
// there waits for a monitor.
struct FramePace
{
    double next = 0;    // ms

    bool due( double nowMs )
    {
        const double period = 1000.0 / 60;
        if( nowMs < next )
            return false;
        // A call that is a bit late or early costs no update, but after a pause it doesn't catch up
        next = nowMs - next > 2 * period ? nowMs + period : next + period;
        return true;
    }
};

// Of a whole stack, for one size of its rows: from its top to the anchor row, and all of it. In pixels.
// `before` can be negative, or more than `height`: then nothing is in the anchor row.
struct StackSpan { int before, height; };

// The anchor row -> the whole window
inline RowRect stackWindow( RowRect row, StackSpan s )
{
    return { row.x, row.y - s.before, row.w, s.height };
}

// The whole window -> the anchor row. rowH: from rowHeightFor(), and s for that height
inline RowRect stackRow( RowRect window, int rowH, StackSpan s )
{
    return { window.x, window.y + s.before, window.w, rowH };
}

// The largest height of a row with which the stack still fits in a window this high. What is left over stays at the bottom.
// total: the stack's height for a row's, which grows with it. minHeight: of a row, lower when they show smaller than saved (Zoom.h)
inline int rowHeightFor( int windowH, const std::function<int( int )>& total, int minHeight )
{
    int fits = minHeight, over = std::max( windowH, minHeight ) + 1;    // a row is never higher than its stack
    while( over - fits > 1 )
    {
        const int h = fits + ( over - fits ) / 2;
        if( total( h ) <= windowH )
            fits = h;
        else
            over = h;
    }
    return fits;
}

// What is beside the panels (the gear box, Gear.h). It makes the window wider and never counts in what is saved.
struct SideBox { int width = 0; bool left = false; };   // width in pixels as shown

inline RowRect addBox( RowRect window, SideBox box )
{
    return { window.x - ( box.left ? box.width : 0 ), window.y, window.w + box.width, window.h };
}

inline RowRect removeBox( RowRect window, SideBox box )
{
    return { window.x + ( box.left ? box.width : 0 ), window.y, window.w - box.width, window.h };
}

// Where the box goes. window: without it. On the right, unless it only fits on the left.
inline bool boxOnLeft( RowRect window, int width, int screenLeft, int screenRight )
{
    return window.x + window.w + width > screenRight && window.x - width >= screenLeft;
}

// Moves it along its own up direction, by so many meters (see placementOrientation in xr_layer/layer.cpp)
inline void moveVrUp( VrPlacement& p, float up )
{
    const float d2r = 3.14159265f / 180.0f;
    const float pitch = p.pitchDeg * d2r;
    const float yaw = p.yawDeg * d2r;
    p.posX += up * -sinf( pitch ) * sinf( yaw );
    p.posY += up * cosf( pitch );
    p.posZ += up * -sinf( pitch ) * cosf( yaw );
}

// Placement of the anchor row -> placement of the whole VR panel, so that the anchor row doesn't move.
// s: for a row of rowPxH
inline VrPlacement stackVr( const VrPlacement& row, float rowPxW, float rowPxH, StackSpan s )
{
    VrPlacement p = row;
    if( s.before == 0 && (float)s.height == rowPxH )
        return p;

    const float rowHeight = row.heightM > 0 ? row.heightM : row.widthM * rowPxH / rowPxW;
    p.heightM = rowHeight * s.height / rowPxH;

    // OpenXR places the panel by its center
    moveVrUp( p, rowHeight * ( s.before + rowPxH / 2 - s.height / 2.0f ) / rowPxH );
    return p;
}

// After stackVr(): the panel gets wider by the box, and what was there stays in its place. rowPxW: a row's width as shown
inline VrPlacement addBoxVr( const VrPlacement& panel, float rowPxW, SideBox box )
{
    VrPlacement p = panel;
    if( box.width == 0 )
        return p;
    const float grow = panel.widthM * box.width / rowPxW;
    p.widthM += grow;

    // The center moves along the panel's right direction (see placementOrientation in xr_layer/layer.cpp)
    const float yaw = panel.yawDeg * 3.14159265f / 180.0f;
    const float right = box.left ? -grow / 2 : grow / 2;
    p.posX += right * cosf( yaw );
    p.posZ -= right * sinf( yaw );
    return p;
}
