#pragma once

// What a car did at each position on the track, to line a teammate's row up with the user's own.
// No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <vector>
#include "Rows.h"

static const int LAP_BINS = 8000;   // 3 m on the Nordschleife with 24h layout, under 1 m on most tracks

// Whether a car can have driven from one position to the other in `dt` seconds. Judged by speed and not by distance: a
// reset moves the car to the line and on to the pits in steps that alone could be driving.
inline bool droveOn( float from, float to, double dt )
{
    double step = (double)to - from;
    if( step <= -0.5 )
        step += 1;  // over the line
    return step >= 0 && dt > 0 && dt <= 0.25 && step / dt <= 0.15;  // laps per second; real laps take over 10 s
}

// Samples by track position. Each pass overwrites the one before, so a lookup returns the most recent one.
class LapTrace
{
public:

    // `t` in seconds, any clock that only moves forward. Returns whether this continues the previous sample
    // (droveOn()); if so, the positions in between are filled in.
    bool add( float pct, const RowData& d, double t )
    {
        if( !valid( pct ) )
            return false;
        allocate();

        const bool continues = m_hasPrev && droveOn( m_prevPct, pct, t - m_prevTime );

        const int to = bin( pct );
        if( continues )
        {
            const int from = bin( m_prevPct );
            const int n = ( to - from + LAP_BINS ) % LAP_BINS;
            for( int i = 1; i < n; ++i )
                put( ( from + i ) % LAP_BINS, between( m_prev, d, (float)i / n ) );
        }
        put( to, d );

        m_prev = d;
        m_prevPct = pct;
        m_prevTime = t;
        m_hasPrev = true;
        return continues;
    }

    // False where the car hasn't been
    bool at( float pct, RowData& out ) const
    {
        return valid( pct ) && getBin( bin( pct ), out );
    }

    // Number of bins with a value
    int filled() const { return (int)std::count( m_known.begin(), m_known.end(), true ); }

    // By bin, 0 to LAP_BINS - 1, to write and read files. False where the car hasn't been.
    bool getBin( int i, RowData& out ) const
    {
        if( m_data.empty() || !m_known[i] )
            return false;
        out = m_data[i];
        return true;
    }
    void setBin( int i, const RowData& d )
    {
        allocate();
        put( i, d );
    }

    static int bin( float pct ) { return std::min( LAP_BINS - 1, (int)( pct * LAP_BINS ) ); }

    void clear() { *this = LapTrace(); }

private:

    static bool valid( float pct ) { return pct >= 0 && pct < 1; }  // not NAN either

    void allocate()
    {
        if( !m_data.empty() )
            return;
        m_data.resize( LAP_BINS );
        m_known.resize( LAP_BINS );
    }

    void put( int i, const RowData& d )
    {
        m_data[i] = d;
        m_known[i] = true;
    }

    // An unknown delta is NAN, which stays NAN. A gear isn't mixed: the car was in the first one until the next sample.
    static RowData between( const RowData& a, const RowData& b, float f )
    {
        const auto mix = [f]( float x, float y ) { return x + ( y - x ) * f; };
        RowData d;
        d.slip.vx = mix( a.slip.vx, b.slip.vx );
        d.slip.vy = mix( a.slip.vy, b.slip.vy );
        d.slip.yawRate = mix( a.slip.yawRate, b.slip.yawRate );
        d.slip.steer = mix( a.slip.steer, b.slip.steer );
        d.gear = a.gear;
        d.extra = a.extra && b.extra;
        d.throttle = mix( a.throttle, b.throttle );
        d.brake = mix( a.brake, b.brake );
        d.lat = mix( a.lat, b.lat );
        d.lon = mix( a.lon, b.lon );
        d.delta = mix( a.delta, b.delta );
        d.heading = mixHeading( a.heading, b.heading, f );
        return d;
    }

    std::vector<RowData> m_data;    // LAP_BINS, allocated by the first value: about 380 KB
    std::vector<bool>    m_known;
    RowData              m_prev;
    float                m_prevPct = 0;
    double               m_prevTime = 0;
    bool                 m_hasPrev = false;
};
