#pragma once

// Where the user's car is from left to right compared with the reference lap. iRacing gives no position on the track live, so it
// is estimated. Heading and speed added up give the driven path, but not where it began. At the same LapDistPct two cars are
// level, so the way from one to the other is at a right angle to the track. Each corner turns that angle, until both numbers of
// the start are known.
// Everything but the side_* functions works without iRacing and the config, so tests/telemetry_tests.cpp can exercise it.

#include <deque>
#include <string>
#include <vector>
#include "ReferenceLap.h"
#include "Rows.h"

// Moves `path` so that it is level with `base` everywhere: by a constant and a drift that grows evenly over the lap.
// Both are as Lap::path. `base` can have jumps, where the parts of an optimum meet.
void alignPath( std::vector<PathPoint>& path, const std::vector<PathPoint>& base );

struct Side
{
    bool  known = false;        // offset can be shown
    float offset = 0;           // meters to the reference, right is positive
    bool  headingKnown = false; // needs no position, only a reference with a path
    float heading = 0;          // degrees that the user points further right than the reference
    float turn = 0;             // degrees per second that the user has to turn more to the right (negative: left) to match the
                                // reference's yaw rate and get back to its heading. Known with the heading.
};

// Large: don't copy. Main thread only.
class SidePosition
{
public:

    void        setSession( const std::string& track, const std::string& car, int session );    // another one forgets what was driven
    void        setReference( const Lap* lap, unsigned version );   // null = none. version: LapStore::version()
    // Each update, also when the user isn't driving (an invalid position). `t` = SessionTime.
    void        add( const LapPos& pos, const RowData& d, double t );
    void        clear();                // what was driven
    const Side& now() const { return m_side; }

private:

    // The user's driving without a break. An Active Reset begins another one.
    struct Run { Vec2 start; bool known = false; };     // the last m_start and Side::known
    struct Sample { int run; float pct, speed, heading; PathPoint driven; };

    const Sample* drivenBefore( float pct, float speed, float heading ) const;  // the same spot in a run with a known position, or null
    Vec2        spreadAlong( const Vec2& direction ) const;     // the covariance times this

    std::string m_track, m_car;
    int         m_session = 0;

    std::string m_lapTrack;
    unsigned    m_version = 0;
    float       m_lapTime = 0;          // 0 = no reference
    std::vector<PathPoint> m_path;      // the reference's, aligned to the ones before it, so m_start stays right
    struct Turning { float heading = NAN, yawRate = 0, speed = 0; };
    std::vector<Turning>   m_turning;   // the reference's by bin

    bool        m_driving = false;
    float       m_prevPct = 0;
    double      m_prevTime = 0;
    Vec2        m_prevVelocity;
    Vec2        m_driven;               // from the start of this run
    Vec2        m_start;                // where that was, in the coordinates of m_path, as estimated
    double      m_xx = 0, m_xy = 0, m_yy = 0;   // its covariance
    Vec2        m_direction;            // the reference's here, or where it was last known; 0, 0 = not yet

    std::vector<Run>   m_runs;
    std::deque<Sample> m_samples;       // of this session, the last hour
    Side        m_side;
};

// Runtime
void        side_tick( ConnectionStatus status );   // once per main loop iteration, after laps_tick()
const Side& side_now();
