#pragma once

// What a panel shows: metrics, each one graph for one driver. Here is everything about that which is pure: samples,
// graphs, drivers, names. No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string>
#include <vector>

struct SlipInputs { float vx = 0, vy = 0, yawRate = 0, steer = 0; };                    // VelocityX, VelocityY, YawRate, SteeringWheelAngle
struct SlipGeom { float cgToFront = 1.3f, cgToRear = 1.4f, steeringRatio = 14.0f; };   // JSON keys = the overlay's config keys

struct RowData
{
    SlipInputs  slip;
    bool        extra = false;              // the fields below are known (false: a teammate on an older version)
    float       throttle = 0, brake = 0;    // 0..1
    float       lat = 0, lon = 0;           // LatAccel, LongAccel, m/s^2
    float       delta = NAN;                // LapDeltaToBestLap in s; NAN = iRacing has no valid one
};

// Where a car is on which track. Invalid when iRacing gives no position, or the sender's version doesn't send one.
struct LapPos
{
    bool        valid = false;
    float       pct = 0;        // 0 <= pct < 1, from the start line
    std::string track;          // WeekendInfo:TrackName, includes the layout; not empty when valid
    float       lastLap = 0;    // LapLastLapTime in seconds; 0 = none
    bool        onPit = false;
};

inline LapPos makeLapPos( double pct, const std::string& track, float lastLap, bool onPit )
{
    LapPos p;
    if( !( pct >= 0 && pct < 1 ) || (float)pct >= 1.0f || track.empty() || track.size() > 64 )
        return p;
    p.valid = true;
    p.pct = (float)pct;
    p.track = track;
    p.lastLap = isfinite( lastLap ) && lastLap > 0 ? lastLap : 0.0f;
    p.onPit = onPit;
    return p;
}

// ---- Graphs ----

struct Graph { const char* id; const char* label; };
static const Graph GRAPHS[] =   // in menu order; ui/panel.html has the same list
{
    { "slip",     "Slip Angle" },
    { "inputs",   "Inputs" },
    { "throttle", "Throttle" },
    { "brake",    "Brake" },
    { "steering", "Steering" },
    { "speed",    "Speed" },
    { "g",        "G-Forces" },
    { "delta",    "Lap Delta" },
    { "yaw",      "Yaw Rate" },
};

// Null for an unknown id
inline const char* graphLabel( const std::string& graph )
{
    for( const Graph& g : GRAPHS )
        if( graph == g.id )
            return g.label;
    return NULL;
}

// Whether it shows data that older versions don't send
inline bool graphNeedsExtra( const std::string& graph )
{
    return graph == "inputs" || graph == "throttle" || graph == "brake" || graph == "g" || graph == "delta";
}

// Whether it goes below zero, with zero in the middle. Slip angles are drawn without their sign.
inline bool graphHasCenter( const std::string& graph )
{
    return graph != "slip" && graph != "throttle" && graph != "brake" && graph != "speed";
}

// Position of v between bottom and top, 0 to 1. NAN stays NAN.
inline float graphScale( float v, float bottom, float top )
{
    return isnan( v ) ? v : std::min( 1.0f, std::max( 0.0f, (v - bottom) / (top - bottom) ) );
}

// Values 0 (bottom) to 1 (top) of a graph's lines for one sample; NAN where there is no value. Returns how many lines (1 to 3).
// Not for "slip", which has its own drawing.
inline int graphValues( const std::string& graph, const RowData& d, float out[3] )
{
    const float r2d = 180.0f / 3.14159265f;
    const float throttle = graphScale( d.throttle, 0, 1 );
    const float brake = graphScale( d.brake, 0, 1 );
    const float steering = graphScale( d.slip.steer * r2d, -180, 180 );  // left is up
    if( graph == "inputs" )
    {
        out[0] = throttle;
        out[1] = brake;
        out[2] = steering;
        return 3;
    }
    if( graph == "g" )
    {
        out[0] = graphScale( d.lat / 9.81f, -3, 3 );
        out[1] = graphScale( d.lon / 9.81f, -3, 3 );
        return 2;
    }
    out[0] = graph == "throttle" ? throttle
           : graph == "brake"    ? brake
           : graph == "steering" ? steering
           : graph == "speed"    ? graphScale( sqrtf( d.slip.vx * d.slip.vx + d.slip.vy * d.slip.vy ), 0, 89.4f )  // 200 mph
           : graph == "delta"    ? graphScale( d.delta, 2, -2 )                                                    // faster is up
           : graph == "yaw"      ? graphScale( d.slip.yawRate * r2d, -60, 60 )
           : NAN;
    return 1;
}

// ---- The curves of the slip graph ----

// Each value averaged over 0.1 s (6 samples at 60 Hz), as much before it as after it, so nothing moves in time.
// At the ends only what is there counts: the newest values still change a little as others follow.
inline std::vector<float> smoothed( const std::vector<float>& values )
{
    static const float WEIGHTS[4] = { 1, 1, 1, 0.5f };  // by distance
    const int n = (int)values.size();
    std::vector<float> out( n );
    for( int i = 0; i < n; ++i )
    {
        float sum = 0, weights = 0;
        for( int k = std::max( 0, i - 3 ); k <= std::min( n - 1, i + 3 ); ++k )
        {
            sum += WEIGHTS[abs( k - i )] * values[k];
            weights += WEIGHTS[abs( k - i )];
        }
        out[i] = sum / weights;
    }
    return out;
}

struct GapPoint { float x, y; };    // x = sample index, can be between two samples

// The outlines of the areas between two curves of the same length where `upper` is above `lower` (0 = top)
inline std::vector<std::vector<GapPoint>> gapAreas( const std::vector<float>& upper, const std::vector<float>& lower )
{
    std::vector<std::vector<GapPoint>> areas;
    const int n = (int)upper.size();
    const auto isAbove = [&]( int i ) { return upper[i] < lower[i]; };
    const auto crossing = [&]( int i ) -> GapPoint     // between samples i and i+1
    {
        const float before = lower[i] - upper[i], after = lower[i+1] - upper[i+1];
        const float t = before / (before - after);
        return { i + t, upper[i] + t * (upper[i+1] - upper[i]) };
    };
    for( int i = 0; i < n; ++i )
    {
        if( !isAbove( i ) )
            continue;
        const int start = i;
        while( i + 1 < n && isAbove( i + 1 ) )
            ++i;

        std::vector<GapPoint> area;
        if( start > 0 )
            area.push_back( crossing( start - 1 ) );
        for( int k = start; k <= i; ++k )
            area.push_back( { (float)k, upper[k] } );
        if( i + 1 < n )
            area.push_back( crossing( i ) );
        for( int k = i; k >= start; --k )
            area.push_back( { (float)k, lower[k] } );
        areas.push_back( area );
    }
    return areas;
}

// ---- What a panel shows ----

static const size_t MAX_DRIVER_NAME = 128;  // bytes: 32 characters, the limit for names on the wire

inline bool validDriverName( const std::string& name )
{
    return !name.empty() && name.size() <= MAX_DRIVER_NAME;
}

struct Metric
{
    std::string graph;  // graph id
    std::string who;    // "me", "reference" (ReferenceLap.h), "mate1" or "mate2" (the persons in Layout::mates)
};
inline bool operator==( const Metric& a, const Metric& b ) { return a.graph == b.graph && a.who == b.who; }

// The position in Layout::mates, -1 for a driver who isn't a teammate
inline int mateSlot( const std::string& who )
{
    return who == "mate1" ? 0 : who == "mate2" ? 1 : -1;
}

inline bool validMetric( const Metric& m )
{
    return graphLabel( m.graph ) && ( m.who == "me" || m.who == "reference" || mateSlot( m.who ) >= 0 );
}

// Not together in the foreground, whoever they are for: the same graph, or "inputs" with one of its lines
inline bool metricsClash( const Metric& a, const Metric& b )
{
    const auto partOfInputs = []( const std::string& graph ) { return graph == "throttle" || graph == "brake" || graph == "steering"; };
    return a.graph == b.graph || a.graph == "inputs" && partOfInputs( b.graph ) || b.graph == "inputs" && partOfInputs( a.graph );
}

// What the user sees: "Slip Angle", "Slip Angle (Austin)", "Slip Angle (Austin, live)" or "Speed 0-200 mph".
// mates: the persons in the slots, UTF-8. note: something about the data, scale: what the graph's height means.
inline std::string metricName( const Metric& m, const std::string mates[2], const std::string& note = std::string(), const std::string& scale = std::string() )
{
    const int slot = mateSlot( m.who );
    std::string more = m.who == "reference" ? "Reference"
                     : slot < 0             ? ""
                     : !mates[slot].empty() ? mates[slot]
                     : slot == 0            ? "Teammate 1" : "Teammate 2";
    if( !more.empty() && !note.empty() )
        more += ", ";
    more += note;
    const char* label = graphLabel( m.graph );
    return ( label ? label : "" ) + ( scale.empty() ? "" : " " + scale ) + ( more.empty() ? "" : " (" + more + ")" );
}
