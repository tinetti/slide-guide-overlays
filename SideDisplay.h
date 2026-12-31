#pragma once

// How the side of the reference (SidePosition.h) is shown: the strip at the top of a panel ("referenceSide"). The middle is the
// reference's line. Chevrons are on the side where the user's car is, and point to where it has to turn more, or there is a dash
// if it turns like the reference. Uses no overlay and not the runtime half of SidePosition.h, so tests/telemetry_tests.cpp can
// exercise it.

#include <algorithm>
#include <math.h>
#include <vector>
#include "CornerDisplay.h"
#include "SidePosition.h"

static const unsigned SIDE_BACKGROUND = 0x1b1f26, SIDE_MIDDLE = 0x8b939e;
static const float SIDE_FULL = 3;                       // meters: from here on the chevrons are in the middle of their half
static const float TURN_LEAST = 2, TURN_FULL = 20;      // degrees per second: none below the first, the longest row from the second on
static const int   DEFAULT_SIDE_SIZE = 150;     // percent, with the limits of the corner delta's size and cornerStripHeight()

// Where the middle of the chevrons or the dash is, from the middle of the strip: to the right if the user is right of the
// reference. 0 while that isn't known.
inline float sidePlace( const Side& s, float half )
{
    return s.known ? std::min( 1.0f, std::max( -1.0f, -s.offset / SIDE_FULL ) ) * half / 2 : 0.0f;
}

// Of the dark outline around the chevrons
inline float sideOutline( float height )
{
    return std::max( 1.0f, height / 16 );
}

// The corners of each chevron: x from the middle of the strip, y from its top. None if the user turns about like the reference.
// With their outlines they stay within the strip, and at SIDE_FULL within their half.
inline std::vector<std::vector<IconPoint>> sideChevrons( const Side& s, float half, float height )
{
    std::vector<std::vector<IconPoint>> list;
    if( !s.headingKnown || fabsf( s.turn ) < TURN_LEAST )
        return list;
    const float least = std::min( half, 0.8f * height ), step = std::min( half, 0.62f * height ), edge = sideOutline( height );
    const float length = least + std::min( fabsf( s.turn ) / TURN_FULL, 1.0f ) * ( half - least );
    const int count = std::max( 1, (int)( length / step ) );
    const float top = std::max( edge, 0.15f * height ), way = s.turn > 0 ? 1.0f : -1.0f, middle = sidePlace( s, half );
    for( int i = 0; i < count; ++i )
    {
        const float from = ( i - count / 2.0f ) * step + edge, to = from + step - 2 * edge, arm = 0.45f * ( to - from );
        const auto at = [&]( float x ) { return middle + way * x; };
        list.push_back( { { at( from ), top }, { at( from + arm ), top }, { at( to ), height / 2 }, { at( from + arm ), height - top },
                          { at( from ), height - top }, { at( to - arm ), height / 2 } } );
    }
    return list;
}

// The heights of the strips at the top of a panel, 0 for one that isn't there. Both get lower if they need more than `room`,
// but not below the 4 pixels that every strip has.
struct TopStrips { float side, corners; };
inline TopStrips limitTopStrips( float side, float corners, float room )
{
    if( side + corners <= room )
        return { side, corners };
    const float lower = side > 0 ? std::max( 4.0f, floorf( room * side / ( side + corners ) ) ) : 0;
    return { lower, corners > 0 ? std::max( 4.0f, std::min( corners, floorf( room - lower ) ) ) : 0 };
}

// Made up for Move & resize: the user goes from one side of the reference to the other, over and over
inline Side sampleSide( double seconds )
{
    Side s;
    s.known = s.headingKnown = true;
    s.offset = 2.8f * (float)sin( seconds / 2 );
    s.turn = 15 * (float)sin( seconds / 3 );
    return s;
}
