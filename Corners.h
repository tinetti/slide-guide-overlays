#pragma once

// The corners of the reference lap, found by rules that the user can change, and how long the user took for them in this
// session, also when repeating one corner with Active Reset. Everything but the corners_* functions works without iRacing
// and the config, so tests/telemetry_tests.cpp can exercise it. Main thread only.

#include <math.h>
#include <deque>
#include <string>
#include <vector>
#include "ReferenceLap.h"

struct CornerRules
{
    int fullMs = 1000;      // a corner comes after at least this long at full throttle
    int offMs = 300;        // and is at least this long off it; shorter lifts belong to the straight
    int borderM = 30;       // it starts this far before the lift
};

// How each of them is sent and saved, and its limits
struct CornerRule { const char* id; const char* key; int least, most; int CornerRules::* value; };
static const CornerRule CORNER_RULES[] =
{
    { "full",   "corner_full_ms",  100, 5000, &CornerRules::fullMs },
    { "off",    "corner_off_ms",    50, 2000, &CornerRules::offMs },
    { "border", "corner_border_m",   0,  200, &CornerRules::borderM },
};

struct Corner
{
    int start;      // bin; the corner ends where the next one starts, the last one where the first does
    int lift;       // bin: the end of the full throttle
    int brake;      // bin where the braking begins, which can be before the lift; -1 = the lap doesn't brake in it
    int turn;       // 1 = left, -1 = right, 0 = neither
    int straight;   // bins of full throttle before the lift, further back than which `start` never is
};

// In the order of their lifts after the line. Empty if there is none.
std::vector<Corner> findCorners( const Lap& lap, const CornerRules& rules );

// What the marker (OverlayCornerMarker.h) shows for a corner
struct CornerMark
{
    int place;      // bin where its number appears: twice CornerRules::borderM before the lift, but not before its straight
    int gear;       // the lowest forward one from the lift to where the next corner starts, GEAR_UNKNOWN = none is known
};

// One for each corner. The lap can be a better one than the corners are from.
std::vector<CornerMark> cornerMarks( const Lap& lap, const std::vector<Corner>& corners, const CornerRules& rules );

struct Pass
{
    float  time;    // seconds
    bool   clean;   // no incident up to INCIDENT_DELAY after its end. Until then it isn't clean yet.
    double end;     // by the clock of add()
};

// The user's driving in this session by track position, so that it can be cut at any corners
class DriveHistory
{
public:

    // Each frame. `t` in seconds, any clock; a sample with the same time as the one before is ignored. Returns whether the
    // car drove on from the one before. It didn't after a reset, on pit road, or if the clock went back.
    bool    add( const LapPos& pos, double t );
    void    interrupt();        // not driving
    void    clear();

    // Newest first; only passes driven without a break from bin `start` to bin `end`. The same bin twice is a whole lap.
    std::vector<Pass> passes( int start, int end ) const;

    // Seconds since `start` was passed, NAN if the car hasn't driven here from there without a break
    float   since( int start ) const;

private:

    // At most one lap: from the line or a break to the line or a break
    struct Piece
    {
        double             start;
        bool               follows;             // drove on over the line from the piece before
        bool               counted = true;      // the incident count was known all the time
        int                known = 0;           // bins in `at`
        std::vector<float> at;                  // LAP_BINS: seconds from `start` to when the car passed the start of each bin, NAN = it didn't
        std::vector<double> incidents;          // when the count changed
    };

    void    begin( double t, bool follows );
    bool    isClean( size_t piece, double from, double to ) const;

    std::deque<Piece> m_pieces;                 // the newest ones, 32 KB each
    bool    m_driving = false;                  // the last one goes on
    float   m_prevPct = 0;
    double  m_prevTime = 0;
    int     m_incidents = -1;                   // the last known count
};

struct CornerTimes { float ref = NAN, best = NAN, avg = NAN, last = NAN; };    // seconds, NAN = none. best and avg: only clean passes

static const int AVERAGE_OF = 5, AVERAGE_BEST = 3;      // `avg` is of the best 3 of the last 5

// The average of the best 3 of these, or of all if there are fewer. NAN = none.
float cornerAverage( std::vector<float> times );

// The times of the user and the reference in each corner. Corners are positions in corners().
class CornerBoard
{
public:

    // Another one than before empties what was driven
    void    setSession( const std::string& track, const std::string& car, int session );
    void    clear();            // the same for a session that ended

    // Each frame, before add(); cheap if nothing changed. `version` as from laps_version(). Keeps no pointer.
    void    setReference( const Lap* lap, unsigned version, const CornerRules& rules );
    void    add( const LapPos& pos, double t );     // each frame; an invalid `pos` = not driving

    const std::vector<Corner>& corners() const { return m_corners; }
    const std::vector<CornerMark>& marks() const { return m_marks; }    // one for each of corners(), always of the reference as it is now
    CornerTimes times( int corner ) const { return m_times[corner]; }
    float   lapAverage() const { return m_lapAverage; }     // like CornerTimes::avg, of whole laps from the line
    bool    hasTimes() const { return m_hasTimes; } // the reference has times by position. Without them there are only corners.
    const std::vector<double>& refTimes() const { return m_refAt; }     // binTimes() of the reference, so estimated if it has none. Empty without a reference.
    int     current() const { return m_current; }   // the corner the car is in, -1 = not known, as on pit road
    float   running() const { return m_current < 0 ? NAN : m_history.since( m_corners[m_current].start ); }     // seconds since the car entered it. NAN = it didn't drive in, as after a reset.
    int     pass() const { return m_pass; }         // number of the pass in progress, -1 = none. Never used again.

    // How much longer than the reference that pass took: live, then final. It stays as it was after a break or with another
    // reference. NAN = none, as without its start.
    float   delta( int pass ) const { return pass >= 0 && pass < (int)m_passes.size() ? m_passes[pass].delta : NAN; }
    int     cornerOf( int pass ) const { return pass >= 0 && pass < (int)m_passes.size() ? m_passes[pass].corner : -1; }    // as it was then

private:

    int     endOf( int corner ) const { return m_corners[( corner + 1 ) % m_corners.size()].start; }
    int     cornerAt( int bin ) const;
    float   refTime( int start, double end ) const; // of the reference from a bin to a place in bins, over the line if that is before it
    void    startPass( int corner );
    void    finishPass( double after );
    void    updateDelta();
    void    calculate();

    std::string m_track, m_car;                     // of the session
    int         m_session = 0;
    DriveHistory m_history;

    std::string m_lapTrack, m_lapCar;               // of the reference
    unsigned    m_version = 0;
    CornerRules m_rules;
    float       m_lapTime = 0;                      // 0 = no reference
    bool        m_hasTimes = false;
    std::vector<double> m_refAt;                    // binTimes()
    std::vector<Corner> m_corners;
    std::vector<CornerMark> m_marks;
    std::vector<CornerTimes> m_times;               // for each corner
    float       m_lapAverage = NAN;

    float       m_pct = -1;                         // where the car is, -1 = not known
    double      m_time = NAN;
    int         m_current = -1, m_pass = -1;
    struct Driven { int corner; float delta; };
    std::vector<Driven> m_passes;                   // by the number of the pass
    double      m_settles = INFINITY;               // when the next pass can become clean
};

// Runtime, for the current session and laps_reference()
void                corners_tick( ConnectionStatus status );    // once per main loop iteration, after laps_tick()
const CornerBoard&  corners_board();
CornerRules         corners_readRules();                        // from the config, within the limits
void                corners_writeRule( int rule, int value );   // rule: position in CORNER_RULES. In memory only: callers save.
