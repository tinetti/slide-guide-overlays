#pragma once

// How the times in corners are shown: colors and texts of the strip at the top of a panel ("cornerDelta"), whose sections are
// driverSections() of the numbers of the passes, and of the list (OverlayCornerList.h). And when the marker
// (OverlayCornerMarker.h) flashes. Uses no overlay and not the runtime half of Corners.h, so tests/telemetry_tests.cpp can
// exercise it.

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

// How high the strip is, percent of its usual height. The least is the default: a lower one would have no room for text.
static const int MIN_CORNER_SIZE = 100, MAX_CORNER_SIZE = 300, DEFAULT_CORNER_SIZE = 100;

// A setting that may have been edited by hand -> a size
inline int limitCornerSize( double percent )
{
    return (int)lround( std::min( (double)MAX_CORNER_SIZE, std::max( (double)MIN_CORNER_SIZE, percent ) ) );
}

// Whole pixels. At 100% the same as gearStripHeight(); its least height doesn't grow, so a very low row keeps room for its curves.
inline float cornerStripHeight( float rowHeight, int percent )
{
    const float size = percent / 100.0f;
    return std::max( 4.0f, std::min( roundf( 20 * size ), roundf( rowHeight * 0.14f * size ) ) );
}

// The font size for a text that is `width` wide at the size `full`: smaller if there is less room, but not below `least`.
// 0 = it doesn't fit. Whole pixels when smaller, so that the text of the corner in progress doesn't grow all the time.
inline float cornerTextPx( float full, float least, float width, float room )
{
    if( width < room )
        return full;
    return least * width < full * room ? std::max( least, floorf( full * room / width ) ) : 0;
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

// ---- The marker (OverlayCornerMarker.h) ----

static const int MIN_FLASH_MS = 100, MAX_FLASH_MS = 2000, DEFAULT_FLASH_MS = 333;     // from one flash to the next

struct Flash { int bin; int corner; int count; };       // count: 1 to 3

// Where the gear of each corner flashes: two intervals and one before the reference's lift, and at it. The intervals are
// times of the reference, so the third flash is at the right spot at any speed. refTimes: CornerBoard::refTimes(),
// interval: seconds, atBrake: the brake point instead of the lift, if the corner has one.
inline std::vector<Flash> cornerFlashes( const std::vector<Corner>& corners, const std::vector<double>& refTimes, double interval, bool atBrake )
{
    std::vector<Flash> flashes;
    const auto target = [&]( size_t i ) { return atBrake && corners[i].brake >= 0 ? corners[i].brake : corners[i].lift; };
    for( size_t i = 0; i < corners.size(); ++i )
    {
        const int bin = target( i ), before = target( ( i + corners.size() - 1 ) % corners.size() );
        const double lap = refTimes[LAP_BINS];
        double gap = refTimes[bin] - refTimes[before];      // since the third flash of the corner before
        if( gap < 0 || gap == 0 && i == 0 )     // that was before the line
            gap += lap;
        for( int count = 1; count < 3; ++count )
        {
            const double ahead = ( 3 - count ) * interval;
            if( ahead >= gap )
                continue;
            const double at = refTimes[bin] - ahead + ( refTimes[bin] < ahead ? lap : 0 );
            const int place = (int)( std::upper_bound( refTimes.begin(), refTimes.begin() + LAP_BINS, at ) - refTimes.begin() ) - 1;
            if( place != before )       // rounded; it would hide that one
                flashes.push_back( { std::max( 0, place ), (int)i, count } );
        }
        flashes.push_back( { bin, (int)i, 3 } );
    }
    return flashes;
}

// Which corner's gear shows now
class MarkerTimer
{
public:

    // Each frame. Returns the corner whose gear shows, or -1. pct: where the car is, -1 = on pit road or not driving.
    // driven: the time of that position, by which driving on is judged. t: clock_sec(), by which a flash ends.
    int update( const std::vector<Flash>& flashes, double interval, float pct, double driven, double t )
    {
        m_started = false;
        if( pct < 0 )
        {
            *this = MarkerTimer();
            return -1;
        }
        ++m_updates;
        if( m_pct < 0 || driven != m_driven )
            move( flashes, interval, pct, driven, t );
        if( m_flash.corner >= 0 && m_updates > 2 && t >= m_until )
            m_flash.corner = -1;
        return m_flash.corner;
    }

    // The flash that began in this update, NULL = none
    const Flash* started() const { return m_started ? &m_flash : NULL; }

private:

    void move( const std::vector<Flash>& flashes, double interval, float pct, double driven, double t )
    {
        const double dt = driven - m_driven;
        m_driven = driven;
        if( m_pct >= 0 )
        {
            double step = (double)pct - m_pct;
            step -= floor( step + 0.5 );        // the short way around
            if( step < 0 && step > -0.0005 && dt > 0 )
                return;     // Rolled back a few meters. It goes on from where it was, or it would pass the same place again.
        }
        if( m_pct >= 0 && droveOn( m_pct, pct, dt ) )
        {
            const int from = LapTrace::bin( m_pct ), length = ( LapTrace::bin( pct ) - from + LAP_BINS ) % LAP_BINS;
            int last = 1;
            for( const Flash& f : flashes )
            {
                const int d = ( f.bin - from + LAP_BINS ) % LAP_BINS;
                if( d < last || d > length )
                    continue;
                last = d;
                m_flash = f;
                m_started = true;
            }
        }
        else
            m_flash.corner = -1;
        m_pct = pct;
        if( m_started )
        {
            m_until = t + ( m_flash.count == 3 ? 1.0 : std::min( 0.175, interval * 0.6 ) );     // dark for a moment before the next one
            m_updates = 1;
        }
    }

    float  m_pct = -1;                  // the last place, -1 = none
    double m_driven = 0;
    Flash  m_flash = { 0, -1, 0 };      // corner -1 = none shows
    bool   m_started = false;
    double m_until = 0;
    int    m_updates = 0;               // that it has shown in
};

// The bin where each corner's number appears: the place of its mark, or its first flash if that comes earlier, so that no gear
// flashes under the number of the corner before
inline std::vector<int> numberPlaces( const std::vector<CornerMark>& marks, const std::vector<Flash>& flashes )
{
    std::vector<int> places;
    for( const CornerMark& m : marks )
        places.push_back( m.place );
    for( const Flash& f : flashes )
    {
        int& place = places[f.corner];
        const int ahead = ( place - f.bin + LAP_BINS ) % LAP_BINS;  // more than half a lap: it comes after it
        if( ahead < LAP_BINS / 2 )
            place = f.bin;
    }
    return places;
}

// The corner whose number shows here, from its place up to its third flash, -1 = none: nothing shows between corners. While
// that flash shows, MarkerTimer has the corner. places: numberPlaces()
inline int numberAt( const std::vector<int>& places, const std::vector<Flash>& flashes, float pct )
{
    int best = -1, distance = LAP_BINS;
    for( int i = 0; i < (int)places.size(); ++i )
    {
        const int d = ( LapTrace::bin( pct ) - places[i] + LAP_BINS ) % LAP_BINS;
        if( d < distance )
        {
            distance = d;
            best = i;
        }
    }
    for( const Flash& f : flashes )
        if( f.corner == best && f.count == 3 && distance < ( f.bin - places[best] + LAP_BINS ) % LAP_BINS )
            return best;
    return -1;
}

// Only where the corner goes. turn: as in Corner; without a direction on both sides
inline bool gearFlashesOn( int turn, bool left )
{
    return turn == 0 || ( turn > 0 ) == left;
}

// 0xRRGGBB: green where the corner goes, gray on the other side, and on both without a direction
inline unsigned numberColor( int turn, bool left )
{
    return turn != 0 && gearFlashesOn( turn, left ) ? 0x22e04a : 0xaab2bd;
}

static const float NUMBER_SHARE = 0.25f;    // of the height, at the bottom. The gear has the rest.
static const float ICON_GAP = 0.3f;         // between the corner's icon and its number, in heights of the number

// The font size for a text of inkW x inkH at 100, to fill w x h with an outline around it. outline: the widest there is; in a
// low area it is less, as in Overlay::drawOutline(). At least 1, because DirectWrite refuses less, which would close the app:
// the image in VR can be flatter than the outline.
inline float markerTextPx( float w, float h, float inkW, float inkH, float outline )
{
    outline = std::min( outline, h / 8 );
    return std::max( 1.0f, 100 * std::min( ( w - 2 * outline ) / inkW, ( h - 2 * outline ) / inkH ) );
}

struct IconPoint { float x, y; };

static const float COG_HOLE = 0.72f;        // the radius of the hole in the cog, where the gear's number is

// The outside of a cog with eight teeth and a radius of 1 around 0
inline std::vector<IconPoint> cogOutline()
{
    const float body = 0.84f, step = 3.14159265f / 4;
    std::vector<IconPoint> points;
    for( int i = 0; i < 8; ++i )
        for( const IconPoint& p : { IconPoint{ -0.32f, body }, IconPoint{ -0.2f, 1 }, IconPoint{ 0.2f, 1 }, IconPoint{ 0.32f, body }, IconPoint{ 0.5f, body } } )
            points.push_back( { p.y * sinf( ( i + p.x ) * step ), -p.y * cosf( ( i + p.x ) * step ) } );
    return points;
}

// The largest cog in w x h with an outline around it, as in markerTextPx(), and the font size for a text in its hole
inline float cogRadius( float w, float h, float outline )
{
    return std::max( 1.0f, std::min( w, h ) / 2 - std::min( outline, h / 8 ) );
}
inline float cogTextPx( float radius, float inkW, float inkH )
{
    return std::max( 1.0f, 100 * 0.86f * COG_HOLE * radius / ( hypotf( inkW, inkH ) / 2 ) );
}

// The icon beside the corner's number, in a square of 1 x 1: a road that bends to the side the corner goes, with the head of
// an arrow, or without a direction one that turns back. turn: as in Corner
inline std::vector<IconPoint> cornerIcon( int turn )
{
    std::vector<IconPoint> points;
    const auto arc = [&]( float x, float y, float r, float from, float to )      // in quarters, clockwise from the left
    {
        for( int i = 0; i <= 8; ++i )
        {
            const float a = ( from + ( to - from ) * i / 8 ) * 3.14159265f / 2;
            points.push_back( { x - r * cosf( a ), y - r * sinf( a ) } );
        }
    };
    if( turn == 0 )
    {
        points.push_back( { 0, 1 } );
        arc( 0.5f, 0.5f, 0.5f, 0, 2 );
        points.push_back( { 1, 1 } );
        points.push_back( { 0.78f, 1 } );
        arc( 0.5f, 0.5f, 0.28f, 2, 0 );
        points.push_back( { 0.22f, 1 } );
        return points;
    }
    points.push_back( { 0, 1 } );
    arc( 0.46f, 0.64f, 0.46f, 0, 1 );
    for( const IconPoint& p : { IconPoint{ 0.58f, 0.18f }, IconPoint{ 0.58f, 0 }, IconPoint{ 1, 0.29f }, IconPoint{ 0.58f, 0.58f }, IconPoint{ 0.58f, 0.4f } } )
        points.push_back( p );
    arc( 0.46f, 0.64f, 0.24f, 1, 0 );
    points.push_back( { 0.22f, 1 } );
    if( turn > 0 )
        for( IconPoint& p : points )
            p.x = 1 - p.x;
    return points;
}
