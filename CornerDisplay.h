#pragma once

// How the times in corners are shown: colors and texts of the strip at the top of a panel ("cornerDelta"), whose sections are
// driverSections() of the numbers of the passes, and of the list (OverlayCornerList.h). Uses no overlay and not the runtime
// half of Corners.h, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "Corners.h"
#include "ReferenceLap.h"

static const int NO_PASS = -1;          // in a history of passes, as from CornerBoard::pass()

static const float CORNER_EQUAL = 0.05f, CORNER_FULL = 0.3f;    // seconds: up to the first it is gray, from the second on the full color

// 0xRRGGBB for this much more time than the reference: green for less, red for more. NAN = not known, a darker gray than for equal.
inline unsigned cornerColor( float delta )
{
    if( isnan( delta ) )
        return 0x3c424b;
    const float size = fabsf( delta );
    if( size <= CORNER_EQUAL )
        return 0x7d8591;
    const unsigned weak = delta < 0 ? 0x4c9a5a : 0xb85c5c, full = delta < 0 ? 0x22e04a : 0xff3030;
    const float t = std::min( 1.0f, ( size - CORNER_EQUAL ) / ( CORNER_FULL - CORNER_EQUAL ) );
    unsigned color = 0;
    for( const int shift : { 16, 8, 0 } )
    {
        const float from = (float)( weak >> shift & 255 ), to = (float)( full >> shift & 255 );
        color |= (unsigned)lroundf( from + t * ( to - from ) ) << shift;
    }
    return color;
}

// From 1 (none) to 21, as in WCAG
inline float colorContrast( unsigned a, unsigned b )
{
    const auto luminance = []( unsigned rgb )
    {
        const auto part = [&]( int shift )
        {
            const float c = ( rgb >> shift & 255 ) / 255.0f;
            return c <= 0.04045f ? c / 12.92f : powf( ( c + 0.055f ) / 1.055f, 2.4f );
        };
        return 0.2126f * part( 16 ) + 0.7152f * part( 8 ) + 0.0722f * part( 0 );
    };
    const float x = luminance( a ), y = luminance( b );
    return ( std::max( x, y ) + 0.05f ) / ( std::min( x, y ) + 0.05f );
}

// Of the text on that color: dark or white, whichever is easier to read
inline unsigned cornerTextColor( unsigned background )
{
    return colorContrast( background, 0x14171c ) > colorContrast( background, 0xffffff ) ? 0x14171c : 0xffffff;
}

// "+0.09", "-0.15" or "0.00", "" for NAN
inline std::string cornerDeltaText( float delta )
{
    if( isnan( delta ) )
        return std::string();
    char s[32];
    snprintf( s, sizeof(s), fabsf( delta ) < 0.005f ? "0.00" : "%+.2f", delta );
    return s;
}

// Made-up passes for Move & resize: three corners of 3 s each, over and over
static const float SAMPLE_CORNER_DELTAS[3] = { -0.21f, 0.02f, 0.34f };

inline int sampleCornerPass( double seconds )
{
    return (int)( seconds / 3 );
}

// A row of the list: a corner, or the lap. "-" where there is no time.
struct CornerListRow
{
    std::string number, ref, best, last, delta;
    unsigned    color;          // of the difference
    bool        current;        // the car is in this corner
};

// Seconds, NAN = none
inline CornerListRow cornerListRow( const std::string& number, float ref, float best, float last, float delta, bool current )
{
    const auto text = []( float t ) { return isnan( t ) ? std::string( "-" ) : lapTimeText( t, 2 ); };
    return { number, text( ref ), text( best ), text( last ), isnan( delta ) ? "-" : cornerDeltaText( delta ), cornerColor( delta ), current };
}

// One for each corner, then the lap, whose times are 0 if there are none. In the corner the car is in, the last time and the
// difference run live; the others show their last whole pass.
inline std::vector<CornerListRow> cornerListRows( const CornerBoard& board, float refLap, float bestLap, float lastLap )
{
    std::vector<CornerListRow> rows;
    for( int i = 0; i < (int)board.corners().size(); ++i )
    {
        const CornerTimes t = board.times( i );
        const bool current = i == board.current(), live = current && !isnan( board.running() );
        rows.push_back( cornerListRow( std::to_string( i + 1 ), t.ref, t.best, live ? board.running() : t.last, live ? board.delta( board.pass() ) : t.last - t.ref, current ) );
    }
    const auto lap = []( float t ) { return t > 0 ? t : NAN; };
    rows.push_back( cornerListRow( "LAP", lap( refLap ), lap( bestLap ), lap( lastLap ), lap( lastLap ) - lap( refLap ), false ) );
    return rows;
}

// Why the list can't show the corners, empty if it can
inline const char* cornerListNote( bool hasReference, int corners, bool hasTimes )
{
    return !hasReference ? "No reference lap"
         : corners == 0  ? "No corners found"
         : !hasTimes     ? "Import or save the reference again"
         : "";
}

// Made up for Move & resize, with the car in the fourth corner
inline std::vector<CornerListRow> sampleCornerListRows()
{
    std::vector<CornerListRow> rows;
    for( int i = 0; i < 6; ++i )
    {
        const float ref = 5.62f + ( i * 5 % 7 ) * 1.37f, delta = SAMPLE_CORNER_DELTAS[i % 3];
        rows.push_back( cornerListRow( std::to_string( i + 1 ), ref, ref - 0.25f, ref + delta, delta, i == 3 ) );
    }
    rows.push_back( cornerListRow( "LAP", 107.2f, 106.95f, 107.35f, 0.15f, false ) );
    return rows;
}

// The first corner to show when there is only room for some: the current one stays in view, in the middle if possible
inline int firstShownCorner( int corners, int room, int current )
{
    return std::max( 0, std::min( corners - room, current - room / 2 ) );
}

// In characters: a margin, the number, three times, a gap, the difference, a margin
static const float CORNER_LIST_CHARS = 36;
static const float CORNER_LIST_CHAR = 0.55f;    // width of one in Consolas, times the size of the text

struct CornerListFit { int corners; float rowH, px; };  // how many corners show between the header and the lap, and the size of the text

// For an area of this size. leastPx: the smallest text that can be read; rather than smaller text, fewer corners show.
inline CornerListFit cornerListFit( float w, float h, int corners, float leastPx )
{
    const float line = 1.3f;    // height of a row, at least, times the size of its text
    CornerListFit fit;
    fit.corners = std::max( 0, std::min( corners, (int)( h / ( leastPx * line ) ) - 2 ) );
    fit.rowH = h / ( fit.corners + 2 );
    fit.px = std::max( 1.0f, std::min( fit.rowH / line, w / ( CORNER_LIST_CHARS * CORNER_LIST_CHAR ) ) );
    fit.rowH = std::min( fit.rowH, 1.8f * fit.px );     // a high window doesn't tear them apart
    return fit;
}
