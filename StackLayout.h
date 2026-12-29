#pragma once

// Where the rows of a stack go. What is saved always describes its anchor row (Layout.h); the whole
// window and VR panel are calculated from it here. No Overlay, config or Windows dependency, so
// tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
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

// The anchor row -> the whole window. minHeight: of a row, lower when they show smaller than saved (Zoom.h)
inline RowRect stackWindow( RowRect row, int above, int below, int minHeight = MIN_ROW_HEIGHT )
{
    const int h = std::max( row.h, minHeight );
    return { row.x, row.y - above * h, row.w, h * (above + 1 + below) };
}

// The whole window -> the anchor row
inline RowRect stackRow( RowRect window, int above, int below, int minHeight = MIN_ROW_HEIGHT )
{
    const int h = std::max( window.h / (above + 1 + below), minHeight );
    return { window.x, window.y + above * h, window.w, h };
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

// Placement of the anchor row -> placement of the whole VR panel, so that the anchor row doesn't move
// One side can be negative: the panel is then on the other side of the row, and the sum can be 0 although it has moved
inline VrPlacement stackVr( const VrPlacement& row, float rowPxW, float rowPxH, int above, int below )
{
    VrPlacement p = row;
    if( above == 0 && below == 0 )
        return p;

    const float rowHeight = row.heightM > 0 ? row.heightM : row.widthM * rowPxH / rowPxW;
    p.heightM = rowHeight * (above + 1 + below);

    // OpenXR places the panel by its center: move that along the panel's up direction (see placementOrientation in xr_layer/layer.cpp)
    const float d2r = 3.14159265f / 180.0f;
    const float pitch = row.pitchDeg * d2r;
    const float yaw = row.yawDeg * d2r;
    const float up = rowHeight * (above - below) / 2.0f;
    p.posX += up * -sinf( pitch ) * sinf( yaw );
    p.posY += up * cosf( pitch );
    p.posZ += up * -sinf( pitch ) * cosf( yaw );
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
