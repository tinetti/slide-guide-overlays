#pragma once

// The rows around the user's own slip graph: four fixed places, each off or showing one graph for one
// driver. Here is everything about them that is pure: samples, graphs, places. No iRacing, overlay or
// config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <array>
#include <map>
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
    { "slip",     "Slip angle" },
    { "inputs",   "Inputs" },
    { "throttle", "Throttle" },
    { "brake",    "Brake" },
    { "steering", "Steering" },
    { "speed",    "Speed" },
    { "g",        "G-forces" },
    { "delta",    "Lap delta" },
    { "yaw",      "Yaw rate" },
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

// Whether it goes below zero, with zero in the middle
inline bool graphHasCenter( const std::string& graph )
{
    return graph != "throttle" && graph != "brake" && graph != "speed";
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

// ---- Places ----

static const char* const PLACE_IDS[4] = { "above2", "above1", "below1", "below2" };     // top to bottom; the user's own row is in the middle
static const size_t MAX_DRIVER_NAME = 128;  // bytes: 32 characters, the limit for names on the wire

struct Place
{
    std::string graph;          // graph id; empty = off
    std::string who;            // "me", "mate" or "reference" (ReferenceLap.h)
    std::string name;           // mate: UTF-8, 1 to 128 bytes. The user's own name = their data as echoed by the relay
    bool        linedUp = true; // mate: show what they did where the user is now, not what they do now
};
// The same graph of the same driver: a setting of the row doesn't make it another one
inline bool operator==( const Place& a, const Place& b ) { return a.graph == b.graph && a.who == b.who && a.name == b.name; }

inline bool validDriverName( const std::string& name )
{
    return !name.empty() && name.size() <= MAX_DRIVER_NAME;
}

// Whether the place shows someone who can be lined up with the user, and not the user's own data
inline bool canLineUp( const Place& p, const std::string& myName )
{
    return p.who == "mate" && p.name != myName;
}

// Whether a place that changes keeps its "lined_up" setting: with another graph, but not with another driver
inline bool keepsLinedUp( const Place& before, const Place& after )
{
    return before.who == after.who && before.name == after.name;
}

// From a "Place_<id>" config section. Off for anything invalid.
inline Place placeFromConfig( const std::map<std::string,std::string>& section )
{
    const auto get = [&]( const char* key )
    {
        const auto it = section.find( key );
        return it == section.end() ? std::string() : it->second;
    };
    Place p = { get( "graph" ), get( "who" ), get( "name" ) };
    if( !graphLabel( p.graph ) )
        return Place();
    if( p.who == "me" || p.who == "reference" )
        return { p.graph, p.who, "" };
    p.linedUp = get( "lined_up" ) != "off";
    return p.who == "mate" && validDriverName( p.name ) ? p : Place();
}

// Rows on each side of the user's own: the places that are on
inline void countRows( const std::array<Place,4>& places, int& above, int& below )
{
    above = !places[0].graph.empty() + !places[1].graph.empty();
    below = !places[2].graph.empty() + !places[3].graph.empty();
}

// The places for the stack of earlier versions (name -> "above" or "below", drawn in name order). A side
// has two places: the others of a longer stack go to the other side, or to `dropped` if that is full too.
inline std::array<Place,4> carryOver( const std::map<std::string,std::string>& stacked, std::vector<std::string>& dropped )
{
    std::vector<std::string> above, below;
    for( const auto& kv : stacked )
        if( validDriverName( kv.first ) && ( kv.second == "above" || kv.second == "below" ) )
            ( kv.second == "above" ? above : below ).push_back( kv.first );

    std::array<Place,4> places;
    const auto put = [&]( int i, const std::string& name ) { places[i] = { "slip", "mate", name }; };
    if( above.size() == 1 )
        put( 1, above[0] );
    for( size_t i = 0; above.size() > 1 && i < 2; ++i )
        put( (int)i, above[i] );
    for( size_t i = 0; i < below.size() && i < 2; ++i )
        put( 2 + (int)i, below[i] );

    const auto overflow = [&]( const std::vector<std::string>& names, int nearest, int farthest )
    {
        for( size_t i = 2; i < names.size(); ++i )
        {
            if( places[nearest].graph.empty() )
                put( nearest, names[i] );
            else if( places[farthest].graph.empty() )
                put( farthest, names[i] );
            else
                dropped.push_back( names[i] );
        }
    };
    overflow( above, 2, 3 );
    overflow( below, 1, 0 );
    return places;
}
