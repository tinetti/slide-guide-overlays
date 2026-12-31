#pragma once

// How big all stacks show on this PC, on screen and in VR. It sits between what is saved, which never changes with it,
// and what is shown. No Overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include "StackLayout.h"

static const int MIN_ZOOM = 25, MAX_ZOOM = 200, ZOOM_STEP = 5;     // percent

// A setting that may have been edited by hand -> a zoom
inline int limitZoom( double percent )
{
    return (int)lround( std::min( (double)MAX_ZOOM, std::max( (double)MIN_ZOOM, percent ) ) );
}

// One step in or out, to a multiple of ZOOM_STEP
inline int stepZoom( int percent, bool in )
{
    const int next = in ? percent / ZOOM_STEP + 1 : (percent + ZOOM_STEP - 1) / ZOOM_STEP - 1;
    return limitZoom( next * ZOOM_STEP );
}

inline int zoomLength( int length, int percent )
{
    return (int)lround( length * (percent / 100.0) );
}

// A row's smallest height when it shows, and a window's smallest width: 8 pixels at 25%. least: of the saved one
inline int minShownRow( int percent, int least = MIN_ROW_HEIGHT )
{
    return zoomLength( least, percent );
}

// Around the middle of the screen. The row may get lower than `least`, which counts for the saved one.
inline RowRect zoomRow( RowRect saved, int percent, int screenW, int screenH, int least = MIN_ROW_HEIGHT )
{
    const auto place = [percent]( int at, int screen ) { return (int)lround( screen / 2.0 + (at - screen / 2.0) * (percent / 100.0) ); };
    return { place( saved.x, screenW ), place( saved.y, screenH ),
             zoomLength( std::max( saved.w, MIN_ROW_HEIGHT ), percent ), zoomLength( std::max( saved.h, least ), percent ) };
}

// After a drag. A move changes only x and y of `saved`, a resize also w and h. What still shows as it was stays exactly
// as saved: at a small zoom a pixel on screen stands for several saved ones. The limits are those of a saved layout.
inline RowRect unzoomRow( RowRect shown, bool resized, RowRect saved, int percent, int screenW, int screenH, int least = MIN_ROW_HEIGHT )
{
    const RowRect was = zoomRow( saved, percent, screenW, screenH, least );
    const auto limited = []( double v, int low, int high ) { return (int)lround( std::min( (double)high, std::max( (double)low, v ) ) ); };
    const auto place = [&]( int at, int screen ) { return limited( screen / 2.0 + (at - screen / 2.0) * 100 / percent, -100000, 100000 ); };
    const auto length = [&]( int v, int low ) { return limited( v * 100.0 / percent, low, 16384 ); };
    if( shown.x != was.x )
        saved.x = place( shown.x, screenW );
    if( shown.y != was.y )
        saved.y = place( shown.y, screenH );
    if( resized && shown.w != was.w )
        saved.w = length( shown.w, MIN_ROW_HEIGHT );
    if( resized && shown.h != was.h )
        saved.h = length( shown.h, least );
    return saved;
}

// The VR layer takes a width or height up to 1 cm as not set, and would show the panel 30 cm wide or in another shape
static const float MIN_VR_SIZE = 0.011f;

// Sideways and up around the default place (VrPlacement()); the distance and the turns stay.
inline VrPlacement zoomVr( VrPlacement saved, int percent )
{
    if( percent == 100 )
        return saved;   // not even rounded
    const VrPlacement center;
    const float by = percent / 100.0f;
    saved.posX = center.posX + (saved.posX - center.posX) * by;
    saved.posY = center.posY + (saved.posY - center.posY) * by;
    saved.widthM = std::max( MIN_VR_SIZE, saved.widthM * by );
    if( saved.heightM > 0 )     // 0 follows the row's shape
        saved.heightM = std::max( MIN_VR_SIZE, saved.heightM * by );
    return saved;
}
