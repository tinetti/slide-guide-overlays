#pragma once

// The size of the text on the panels, on screen and in VR, and of the image that is drawn for VR. A setting of this PC,
// like the zoom, but not changed by it. No Overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>

static const int MIN_TEXT_SIZE = 50, MAX_TEXT_SIZE = 300;   // percent
static const float TEXT_PX = 16;                            // at 100%, on screen
static const float TITLE_PX = 28;                           // height of a title with its margins, for text of TEXT_PX
static const float VR_PX_PER_M = 2500;                      // TEXT_PX is 6.4 mm
static const int MAX_VR_IMAGE = 4096;                       // pixels on a side

// A setting that may have been edited by hand -> a text size
inline int limitTextSize( double percent )
{
    return (int)lround( std::min( (double)MAX_TEXT_SIZE, std::max( (double)MIN_TEXT_SIZE, percent ) ) );
}

// Smaller when the title wouldn't fit in the row
inline float fitTextPx( float px, float rowH )
{
    return std::max( 1.0f, std::min( px, rowH * TEXT_PX / TITLE_PX ) );
}

struct VrImageSize { int w, h; };

// For a panel of this size in the headset, in whole rows. Coarser when it would get too large.
inline VrImageSize vrImageSize( float widthM, float heightM, int rows )
{
    const float scale = std::min( VR_PX_PER_M, MAX_VR_IMAGE / std::max( widthM, heightM ) );
    const auto length = []( float px, int most ) { return std::min( most, std::max( 1, (int)lround( px ) ) ); };
    return { length( widthM * scale, MAX_VR_IMAGE ), rows * length( heightM * scale / rows, MAX_VR_IMAGE / rows ) };
}

// Always the same size in the headset, also while the image doesn't have the size for the panel yet
inline float vrTextPx( int imageW, float widthM, int percent )
{
    return TEXT_PX / VR_PX_PER_M * percent / 100 * imageW / widthM;
}

// Another size means new shared textures, here and in iRacing. So while a key changes the panel's size step by step,
// the image keeps its own, stretched, until the panel has had the same size for a moment.
struct VrImageSettle
{
    VrImageSize now = { 0, 0 }, next = { 0, 0 };
    double since = 0;   // ms
    int rowsNow = 0;

    VrImageSize due( double nowMs, VrImageSize wanted, int rows )
    {
        if( wanted.w != next.w || wanted.h != next.h )
        {
            next = wanted;
            since = nowMs;
        }
        if( rows != rowsNow || nowMs - since >= 500 )    // another number of rows is no such step
            now = next;
        rowsNow = rows;
        return now;
    }
};
