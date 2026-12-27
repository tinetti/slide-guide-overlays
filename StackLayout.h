#pragma once

// Where the other rows go around the user's own row. What is saved always describes the user's
// own row; the whole window and VR panel are calculated from it here. No Overlay or config dependency,
// so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include "VrPublisher.h"

struct RowRect { int x, y, w, h; };

static const int MIN_ROW_HEIGHT = 30;

// The user's row -> the whole window
inline RowRect stackWindow( RowRect row, int above, int below )
{
    const int h = std::max( row.h, MIN_ROW_HEIGHT );
    return { row.x, row.y - above * h, row.w, h * (above + 1 + below) };
}

// The whole window -> the user's row
inline RowRect stackRow( RowRect window, int above, int below )
{
    const int h = std::max( window.h / (above + 1 + below), MIN_ROW_HEIGHT );
    return { window.x, window.y + above * h, window.w, h };
}

// Placement of the user's row -> placement of the whole panel, so that the user's row doesn't move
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
