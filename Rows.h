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

struct SlipAngles { float front = 0, rear = 0; };   // degrees

// The angle between where an axle's wheels point and where it moves (SLIP_ANGLE_FRONT_REAR.md). Zero up to 1 m/s, where it is noise.
inline SlipAngles slipAngles( const SlipInputs& in, const SlipGeom& geom )
{
    if( sqrtf( in.vx * in.vx + in.vy * in.vy ) <= 1 )
        return {};

    // Turning moves the axles sideways, in opposite directions. The forward speed is about the same everywhere.
    const float front = atan2f( in.vy + in.yawRate * geom.cgToFront, in.vx ) - in.steer / geom.steeringRatio;
    const float rear = atan2f( in.vy - in.yawRate * geom.cgToRear, in.vx );
    const float r2d = 180.0f / 3.14159265f;
    return { front * r2d, rear * r2d };
}

static const int GEAR_UNKNOWN = -128;   // from before there was one, or not in the file
inline bool validGear( double g ) { return g >= -1 && g <= 15 && g == floor( g ); }     // -1 = reverse, 0 = neutral

struct RowData
{
    SlipInputs  slip;
    int         gear = GEAR_UNKNOWN;        // not covered by `extra`: some versions send the others without it
    bool        extra = false;              // the fields below are known (false: a teammate on an older version)
    float       throttle = 0, brake = 0;    // 0..1
    float       lat = 0, lon = 0;           // LatAccel, LongAccel, m/s^2
    float       delta = NAN;                // LapDeltaToBestLap in s; NAN = iRacing has no valid one
    float       heading = NAN;              // YawNorth in rad, clockwise from north; NAN = not known. Not covered by `extra`.
};

static const double PI = 3.14159265358979323846;

struct Vec2 { double x = 0, y = 0; };       // x = east, y = north
inline Vec2 operator+( const Vec2& a, const Vec2& b ) { return { a.x + b.x, a.y + b.y }; }
inline Vec2 operator-( const Vec2& a, const Vec2& b ) { return { a.x - b.x, a.y - b.y }; }
inline Vec2 operator*( const Vec2& a, double f ) { return { a.x * f, a.y * f }; }
inline double dot( const Vec2& a, const Vec2& b ) { return a.x * b.x + a.y * b.y; }

// Over the ground, in m/s. NAN without a heading.
inline Vec2 groundVelocity( const RowData& d )
{
    const double speed = hypot( (double)d.slip.vx, (double)d.slip.vy ), course = PI / 2 - d.heading + atan2( (double)d.slip.vy, (double)d.slip.vx );
    return { speed * cos( course ), speed * sin( course ) };
}

// From one heading (f = 0) to another (1), the short way around. NAN if one isn't known.
inline float mixHeading( float a, float b, float f )
{
    return a + f * (float)remainder( (double)b - a, 2 * PI );
}

// Where a car is on which track. Invalid when iRacing gives no position, or the sender's version doesn't send one.
struct LapPos
{
    bool        valid = false;
    float       pct = 0;        // 0 <= pct < 1, from the start line
    std::string track;          // WeekendInfo:TrackName, includes the layout; not empty when valid
    float       lastLap = 0;    // LapLastLapTime in seconds; 0 = none
    bool        onPit = false;
    int         incidents = -1; // the driver's incident count in this session; negative = not known
    std::string car;            // CarPath; empty = not known, as in anything that isn't a validCar()
};

// The names of iRacing's cars, short enough for a packet
inline bool validCar( const std::string& car )
{
    for( const char c : car )
        if( c < ' ' || c > '~' )
            return false;
    return !car.empty() && car.size() <= 64;
}

static const int MAX_INCIDENTS = 100000;    // what a packet can have

inline LapPos makeLapPos( double pct, const std::string& track, float lastLap, bool onPit )
{
    LapPos p;
    if( !( pct >= 0 && pct <= 1 ) || track.empty() || track.size() > 64 )
        return p;
    p.valid = true;
    p.pct = std::min( (float)pct, nextafterf( 1, 0 ) );  // just before the line can round up to 1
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
    { "gear",     "Gear" },
    { "cornerDelta", "Corner Delta" },  // only for the user
    { "referenceSide", "Reference Side" },  // the same
};

// Null for an unknown id
inline const char* graphLabel( const std::string& graph )
{
    for( const Graph& g : GRAPHS )
        if( graph == g.id )
            return g.label;
    return NULL;
}

// Shown as a strip above or below a panel, lined up with its curves, and never in it. Another one also needs a height in
// StackShape.h, its drawing in the overlay, and STRIPS and LINES in ui/panel.html.
inline bool isStrip( const std::string& graph )
{
    return graph == "gear" || graph == "cornerDelta";
}

// Whether it shows data that older versions don't send
inline bool graphNeedsExtra( const std::string& graph )
{
    return graph == "inputs" || graph == "throttle" || graph == "brake" || graph == "g" || graph == "delta";
}

// The gray lines behind the graphs of every panel. at: 0 (bottom) to 1 (top). GUIDES in ui/panel.html has the same.
struct GuideLine { float at, opacity; };
static const GuideLine GUIDE_LINES[] = { { 0.1f, 0.195f }, { 0.5f, 0.65f }, { 0.9f, 0.195f } };

// The pixel row of a guide line in a graph of height h, where a curve of this thickness has that value
inline float guideTop( float at, float h, float thickness )
{
    return floorf( 0.5f * thickness + (1 - at) * (h - thickness) );
}

// Position of v between bottom and top, 0 to 1. NAN stays NAN.
inline float graphScale( float v, float bottom, float top )
{
    return isnan( v ) ? v : std::min( 1.0f, std::max( 0.0f, (v - bottom) / (top - bottom) ) );
}

// Values 0 (bottom) to 1 (top) of a graph's lines for one sample; NAN where there is no value. Returns how many lines (1 to 3).
// Not for "slip", "gear" (Gear.h), "cornerDelta" (CornerDisplay.h) and "referenceSide" (SideDisplay.h), which have their own drawing.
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

// Whether a throttle or brake value (0 to 1) is one to show while only a changing pedal is shown: not released or fully pressed
inline bool pedalIsChanging( float v )
{
    return v >= 0.02f && v <= 0.98f;
}

// ---- The time a graph shows ----

static const float DEFAULT_DURATION = 40;   // seconds from the left edge to the right one
static const float MIN_DURATION = 1;
static const float MAX_DURATION = 120;
static const int   SAMPLES_PER_SECOND = 60;

inline int durationSamples( float seconds )
{
    return (int)lroundf( seconds * SAMPLES_PER_SECOND ) + 1;
}

// For settings from before there was a duration: how long a panel `width` pixels wide showed at `pixels` per frame
inline float durationFromScrollSpeed( float pixels, int width )
{
    pixels = std::min( 8.0f, std::max( 0.1f, pixels ) );
    return std::min( MAX_DURATION, std::max( MIN_DURATION, roundf( (width - 1) / pixels / SAMPLES_PER_SECOND ) ) );
}

// How many samples to add at each update, so that a graph gets 60 a second however often it is drawn
struct SampleClock
{
    double time = 0;    // ms, of the newest sample
    int    last = 1;

    int due( double nowMs )
    {
        const double period = 1000.0 / SAMPLES_PER_SECOND;
        if( nowMs < time - period || nowMs > time + 1000 )  // after a pause it doesn't catch up
        {
            time = nowMs;
            return last = 1;
        }
        // The same number as before while that is less than one sample off: updates that are a bit early or late
        // would make the graph jerk
        const double samples = (nowMs - time) / period;
        if( fabs( samples - last ) >= 1 )
            last = std::max( 0, (int)lround( samples ) );
        time += last * period;
        return last;
    }
};

// Adds `count` samples up to `value` at the end, in a straight line from the newest one, and drops as many at the start
inline void addSamples( std::vector<float>& samples, float value, int count )
{
    count = std::min( count, (int)samples.size() );
    if( count <= 0 )
        return;
    const float from = isnan( samples.back() ) ? value : samples.back();
    samples.erase( samples.begin(), samples.begin() + count );
    for( int i = 1; i <= count; ++i )
        samples.push_back( i == count ? value : from + (value - from) * i / count );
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
    if( m.graph == "cornerDelta" || m.graph == "referenceSide" )    // only known for the user
        return m.who == "me";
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
