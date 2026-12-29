#pragma once

// How a history of gears is shown: the sections of the strip at the bottom of a panel, where two drivers are in another
// gear, colors, texts and sizes. No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include <string>
#include <vector>
#include "Rows.h"

static const int GEAR_BOX_WIDTH = 48;                           // pixels, beside the panels, before the zoom
static const int SHORT_NEUTRAL = SAMPLES_PER_SECOND / 2;        // a shorter one is only a shift
static const int SHORT_DIFFERENCE = 18;                         // samples, 0.3 s: a shorter one is only a shift at another moment

// Adds `count` samples at the end and drops as many at the start. Not like addSamples(): there is nothing between two gears.
inline void addGears( std::vector<int>& gears, int gear, int count )
{
    count = std::min( count, (int)gears.size() );
    if( count <= 0 )
        return;
    gears.erase( gears.begin(), gears.begin() + count );
    gears.insert( gears.end(), count, gear );
}

struct GearSection { int from, to; int gear; };     // samples, both included

// Oldest first, without the samples that have no known gear. A short neutral belongs to the gear before it.
inline std::vector<GearSection> gearSections( const std::vector<int>& gears )
{
    std::vector<GearSection> sections;
    const int n = (int)gears.size();
    for( int i = 0; i < n; ++i )
    {
        if( !validGear( gears[i] ) )
            continue;
        GearSection s = { i, i, gears[i] };
        while( i + 1 < n && gears[i+1] == s.gear )
            s.to = ++i;
        const bool follows = !sections.empty() && sections.back().to + 1 == s.from;
        if( follows && s.gear == 0 && s.to - s.from + 1 < SHORT_NEUTRAL )
            s.gear = sections.back().gear;
        if( follows && s.gear == sections.back().gear )
            sections.back().to = s.to;
        else
            sections.push_back( s );
    }
    return sections;
}

// The gear at the newest of `count` samples, as the strip shows it. GEAR_UNKNOWN if there is none.
inline int newestGear( const std::vector<GearSection>& sections, int count )
{
    return !sections.empty() && sections.back().to == count - 1 ? sections.back().gear : GEAR_UNKNOWN;
}

struct GearDifference { int from, to; bool higher; };   // samples, both included; whether the background gear is the higher one

// Where both are in a forward gear, but not in the same one, by what their strips show. Both have the same length.
inline std::vector<GearDifference> gearDifferences( const std::vector<int>& front, const std::vector<int>& back )
{
    const int n = (int)std::min( front.size(), back.size() );
    const auto shown = [n]( const std::vector<int>& gears )
    {
        std::vector<int> out( n, GEAR_UNKNOWN );
        for( const GearSection& s : gearSections( gears ) )
            for( int i = s.from; i <= s.to && i < n; ++i )
                out[i] = s.gear;
        return out;
    };
    const std::vector<int> a = shown( front ), b = shown( back );
    const auto compare = [&]( int i ) { return a[i] < 1 || b[i] < 1 || a[i] == b[i] ? 0 : b[i] > a[i] ? 1 : -1; };

    std::vector<GearDifference> differences;
    for( int i = 0; i < n; ++i )
    {
        const int from = i, way = compare( i );
        while( i + 1 < n && compare( i + 1 ) == way )
            ++i;
        // One at the oldest sample may have started earlier
        if( way != 0 && ( from == 0 || i - from + 1 >= SHORT_DIFFERENCE ) )
            differences.push_back( { from, i, way > 0 } );
    }
    return differences;
}

// 0xRRGGBB. One blue, brighter for lower gears, and gray for N and R.
inline unsigned gearColor( int gear )
{
    static const unsigned COLORS[] = { 0x769ecb, 0x5586be, 0x3f6fa6, 0x325985, 0x264364, 0x192d43, 0x142334, 0x0f1b29 };
    return gear < 1 ? 0x8a93a0 : COLORS[std::min( gear, 8 ) - 1];
}

inline std::string gearText( int gear )
{
    return !validGear( gear ) ? "-" : gear < 0 ? "R" : gear == 0 ? "N" : std::to_string( gear );
}

// Whole pixels, so that strips have sharp edges
inline float gearStripHeight( float rowHeight, bool back )
{
    return back ? std::min( 8.0f, std::max( 2.0f, roundf( rowHeight * 0.05f ) ) )
                : std::min( 20.0f, std::max( 4.0f, roundf( rowHeight * 0.14f ) ) );
}
