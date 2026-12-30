#pragma once

// How the side of the reference (SidePosition.h) is shown: the strip at the top of a panel ("referenceSide"). A bar goes from
// the middle toward the reference, and chevrons from the middle to where the user points compared with it. Uses no overlay and
// not the runtime half of SidePosition.h, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include <vector>
#include "CornerDisplay.h"
#include "SidePosition.h"

static const unsigned SIDE_BACKGROUND = 0x1b1f26, SIDE_MIDDLE = 0x8b939e;
static const float SIDE_LEAST = 0.2f, SIDE_FULL = 3, SIDE_LONGEST = 0.7f;               // meters: no bar below the first, a full one from the second on, which is this part of the half
static const float HEADING_EQUAL = 0.4f, HEADING_COLOR = 2, HEADING_FULL = 12;          // degrees: parallel up to the first, full color and longest chevrons from the others on
static const int   DEFAULT_SIDE_SIZE = 150;     // percent, with the limits of the corner delta's size and cornerStripHeight()

// How far the bar goes from the middle: to the right if positive. 0 = none.
inline float sideBar( const Side& s, float half )
{
    if( !s.known || !s.headingKnown || fabsf( s.offset ) < SIDE_LEAST )
        return 0;
    return copysignf( std::min( fabsf( s.offset ) / SIDE_FULL, 1.0f ) * SIDE_LONGEST * half, s.offset );
}

// 0xRRGGBB of the bar: green if the user points toward the reference, red if away from it, orange if neither
inline unsigned sideColor( const Side& s )
{
    const float t = ( fabsf( s.heading ) - HEADING_EQUAL ) / ( HEADING_COLOR - HEADING_EQUAL );
    return mixColor( 0xffa033, ( s.heading > 0 ) == ( s.offset > 0 ) ? 0x22e04a : 0xff3030, std::min( 1.0f, std::max( 0.0f, t ) ) );
}

// Of the dark outline around the chevrons
inline float sideOutline( float height )
{
    return std::max( 1.0f, height / 16 );
}

// The corners of each chevron: x from the middle of the strip, y from its top. None if the user is about parallel.
// With their outlines they stay within `half` and `height`.
inline std::vector<std::vector<IconPoint>> sideChevrons( float heading, float half, float height )
{
    std::vector<std::vector<IconPoint>> list;
    if( fabsf( heading ) < HEADING_EQUAL )
        return list;
    const float least = std::min( half, 0.8f * height ), step = std::min( half, 0.62f * height ), edge = sideOutline( height );
    const float length = least + std::min( fabsf( heading ) / HEADING_FULL, 1.0f ) * ( half - least );
    const int count = std::max( 1, (int)( length / step ) );
    const float top = std::max( edge, 0.15f * height ), way = heading > 0 ? 1.0f : -1.0f;
    for( int i = 0; i < count; ++i )
    {
        const float from = i * step + edge, to = ( i + 1 ) * step - edge, arm = 0.45f * ( to - from );
        list.push_back( { { way * from, top }, { way * ( from + arm ), top }, { way * to, height / 2 }, { way * ( from + arm ), height - top },
                          { way * from, height - top }, { way * ( to - arm ), height / 2 } } );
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
    s.heading = -6 * (float)cos( seconds / 2 );
    return s;
}
