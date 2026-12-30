#pragma once

// Records complete laps that iRacing timed, the user's and teammates', and keeps the user's best laps, optimums
// (OptimumLap.h) and one saved lap per track and car on disk. The team's laps are only in memory. The user chooses which
// of all these is the reference lap.
// Everything but the laps_* functions works without iRacing and the config, so tests/telemetry_tests.cpp can
// exercise it. Main thread only.

#include <stdint.h>
#include <map>
#include <string>
#include <vector>
#include "LapTrace.h"
#include "Rows.h"

enum class ConnectionStatus;

// Whether iRacing counted an incident. Unknown: the count wasn't known for the whole lap, as in imported files.
enum class LapMark { Unknown, Clean, Incident };

// Who drove a part of an optimum, with which car geometry
struct LapSource { std::string driver; SlipGeom geom; };

struct PathPoint { float x = 0, y = 0; };   // meters, x = east, y = north

struct Lap
{
    std::string driver;     // UTF-8; empty = the user
    std::string track, car; // car: the user's own at the time, also for a teammate's lap
    std::string drivenCar;  // LapPos::car, so the teammate's own; empty = not known. Not in files.
    float       time = 0;   // seconds, from iRacing; 0 = no lap
    SlipGeom    geom;
    LapTrace    trace;

    LapMark                mark = LapMark::Unknown;
    int                    session = 0;     // iRacing's SubSessionID; 0 = none
    std::vector<float>     at;              // LAP_BINS: seconds from the line to the start of each bin; empty = not known
    std::vector<LapSource> sources;         // only for an optimum (OptimumLap.h), at most 255; empty = `driver` and `geom` for the whole lap
    std::vector<uint8_t>   source;          // LAP_BINS indexes into `sources`
    std::vector<PathPoint> path;            // LAP_BINS: where the car was in the middle of each bin, from where it crossed the line; empty = not known.
                                            // The end is another spot than the start, up to 3 m sideways.
};

// Whether enough of the track is known (95%)
bool        lapComplete( const LapTrace& trace );

// A lap that looks clean waits this many seconds after the line, because iRacing counts an incident some time after the
// car went off track. In 226 recorded files that was 0.3 s in most cases and over 2.5 s in 1 of 100.
static const double INCIDENT_DELAY = 2.5;

// Finds the complete laps in a stream of samples. Large (a few laps): don't copy.
class LapRecorder
{
public:

    // `t` in seconds, any clock. A sample with the same time as the one before is ignored.
    // Returns true when a lap was completed and timed; it is then in last(), without driver and `car`.
    // A lap on which the car changed isn't complete.
    bool        add( const LapPos& pos, const RowData& d, const SlipGeom& geom, double t );
    // Not driving: drops the lap in progress. Returns true when a timed lap was still waiting for incidents; it is
    // then in last(), as Unknown.
    bool        interrupt();
    const Lap*  last() const;       // most recent complete lap, or null
    // Why the last add() dropped a lap that began at the line, for the log. Empty if it didn't, and on pit road.
    const std::string& dropped() const { return m_dropped; }
    void        clear();            // other track or car

private:

    std::string m_track, m_car, m_dropped;
    LapTrace    m_trace;            // the lap in progress, if m_started
    bool        m_started = false;
    double      m_startedAt = 0;    // when it crossed the line, between two samples
    std::vector<float> m_at;        // its Lap::at so far, by `t`
    std::vector<PathPoint> m_path;  // its Lap::path so far
    Vec2        m_driven;           // where it is now, from the line. Stays NAN after a sample without a heading.
    Vec2        m_prevVelocity;
    LapMark     m_mark = LapMark::Unknown;
    int         m_incidents = -1;   // the last known count
    float       m_prevPct = 0;
    float       m_prevLastLap = 0;
    double      m_prevTime = -1;

    Lap         m_finished;         // waiting for its time and then for incidents, if m_waiting
    bool        m_waiting = false;
    double      m_finishedAt = 0;
    float       m_measured = 0;     // its time by `t`
    float       m_timeBefore = 0;   // what iRacing gave as last lap time before it was finished

    Lap         m_last;
};

// Files. The strings in a lap can be at most 128 bytes.
bool        lapWrite( const std::wstring& path, const Lap& lap );   // to a temporary file beside it, which then replaces it
bool        lapRead( const std::wstring& path, Lap& lap );          // false if missing, damaged or another version; leaves `lap` alone then
std::string lapFileStem( const std::string& track, const std::string& car );
bool        lapSaveTo( const std::wstring& folder, const Lap& lap );    // as the saved lap for its own track and car

// The laps that the user can choose as the reference. The ids are in config.json and in commands.
enum { PRESET_BEST, PRESET_SAVED, PRESET_SESSION_BEST, PRESET_SESSION_OPTIMUM, PRESET_OPTIMUM, PRESET_TEAM_BEST, PRESET_TEAM_OPTIMUM, PRESET_MATE_OPTIMUM, PRESET_COUNT };
static const char* const PRESETS[PRESET_COUNT] = { "best", "saved", "sessionBest", "sessionOptimum", "optimum", "teamBest", "teamOptimum", "mateOptimum" };
bool        validPreset( const std::string& id );
std::string presetName( const std::string& id );    // "Session optimum"

// One of them as the user sees it. UTF-8.
struct PresetEntry
{
    std::string id, label;  // the label of a saved lap and of the team's best also says whose it is
    std::string time;       // empty = there is no such lap yet
    std::string name;       // the teammate, only for "mateOptimum"
};

// The laps for one track and car. A lap that can't be written is kept in memory. An iRacing session has a number
// (Lap::session); without one (0), as in offline testing, its laps are only kept in memory. The team's laps count while
// the user is in the session, whichever one the teammates are in, and start with the user's own of this session.
class LapStore
{
public:

    // An empty `folder` = there is none: laps are only kept in memory. Doesn't change the choice.
    void        load( const std::wstring& folder, const std::string& track, const std::string& car, int session );
    const std::string& track() const { return m_track; }
    const std::string& car() const { return m_car; }

    void        setSession( int session );  // another number empties the session's laps, then reads those of that session
    int         session() const { return m_session; }
    void        endSession();               // iRacing closed: empties the session's laps if it has no number

    bool        offer( Lap lap );           // a finished lap: updates every preset it improves, if it is clean, and lastTime()
    float       lastTime() const { return m_lastTime; }     // of the user's last finished lap in this session, clean or not; 0 = none
    bool        offerTeam( const std::string& name, const Lap& lap );  // a teammate's finished lap: the same for the team's presets
    bool        save( Lap lap );            // as the saved lap. False if it is from another track.

    // `name`: the teammate, only for "mateOptimum". Anything but one of PRESETS, or a missing name, = no choice yet.
    void        choose( const std::string& preset, const std::string& name = std::string() );
    std::string chosen() const;             // without a choice: "saved" if there is a saved lap, otherwise "best"
    std::string chosenMate() const;         // the teammate, empty for the other presets
    const Lap*  preset( const std::string& id, const std::string& name = std::string() ) const;  // or null

    // The lap to show: the chosen one, or if there is none yet the session optimum, or else the best lap
    const Lap*  reference() const;          // or null
    std::string shown() const;              // the preset that reference() is, empty without one
    unsigned    version() const { return m_version; }   // changes whenever another lap is shown, but not when the shown optimum gets better

    // "mateOptimum" is there once for each of `names` and the chosen teammate
    std::vector<PresetEntry> entries( const std::vector<std::string>& names = std::vector<std::string>() ) const;

private:

    struct Mate { std::string car; Lap lap; unsigned change = 0; };     // car: the one it was driven with

    const Lap&   lapOf( int preset, const std::string& name ) const;    // time 0 = none
    int          shownIndex() const;        // in PRESETS, or -1
    void         put( int preset, Lap lap );
    void         empty( int preset );
    void         read( int preset );
    void         write( int preset ) const;
    void         improve( int preset, const Lap& lap, const std::vector<int>& borders );
    void         restartTeam();             // from the user's laps of this session
    void         updateVersion();

    std::wstring m_folder;
    std::string  m_track, m_car;
    int          m_session = 0;
    float        m_lastTime = 0;
    int          m_chosen = -1;             // in PRESETS
    std::string  m_chosenMate;
    Lap          m_laps[PRESET_COUNT];      // time 0 = none. Not used for PRESET_MATE_OPTIMUM.
    std::map<std::string,Mate> m_mates;     // their optimums, by name
    unsigned     m_changes[PRESET_COUNT] = {};  // the number of the change that made it another lap. No two are the same.
    unsigned     m_change = 0;              // the last one
    unsigned     m_lastShown = 0;           // the change of the lap shown, as of updateVersion()
    unsigned     m_version = 0;
    std::vector<int> m_borders;             // the corners logged last
};

std::string lapTimeText( float seconds, int decimals = 1 );     // "59.9", "1:47.2"
std::string lapLabel( const Lap& lap, const std::string& preset );  // "My best lap 1:47.2", and for "saved" "My lap 1:47.9" or "Pauly 1:46.8"
                                                                    // "Team best lap (Pauly) 1:46.8", "Pauly's optimum 1:46.1"

// Runtime, for the current track and car. The pointers are good until the next laps_tick() or team_tick().
void        laps_tick( ConnectionStatus status );       // once per main loop iteration, after team_tick()
const Lap*  laps_reference();                           // or null
const Lap*  laps_last();                                // the user's last complete lap since the app started
const Lap*  laps_sessionBest();                         // the user's best clean lap of this session, or null
float       laps_lastTime();                            // LapStore::lastTime()
void        laps_handleConfigChange();                  // reads the chosen preset
std::string laps_chosen();                              // id of the preset; without a choice yet, of the one that is used
std::string laps_chosenMate();                          // LapStore::chosenMate()
std::string laps_shown();                               // the one that laps_reference() is, empty without one
std::vector<PresetEntry> laps_presets();
unsigned    laps_version();                             // LapStore::version()
std::string laps_referenceLabel();                      // empty without one
bool        laps_useLast( const std::string& teammate );    // saves their last lap; empty = the user's own. Doesn't choose it.
bool        laps_saveImported( const Lap& lap );        // as the saved lap for its own track and car, whatever the current ones are
