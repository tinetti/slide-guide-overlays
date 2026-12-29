#pragma once

// How the times in corners are shown: colors and texts of the strip at the top of a panel ("cornerDelta"). Its sections are
// driverSections() of the numbers of the passes. No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can
// exercise it.

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string>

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
