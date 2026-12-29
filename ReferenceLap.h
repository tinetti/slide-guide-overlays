#pragma once

// Records complete laps that iRacing timed, the user's and teammates', and keeps the user's best lap and one
// saved lap per track and car on disk. The reference lap is the saved one if there is one, otherwise the best.
// Everything but the laps_* functions works without iRacing and the config, so tests/telemetry_tests.cpp can
// exercise it. Main thread only.

#include <stdint.h>
#include <string>
#include <vector>
#include "LapTrace.h"
#include "Rows.h"

enum class ConnectionStatus;

// Whether iRacing counted an incident. Unknown: the count wasn't known for the whole lap, as in imported files.
enum class LapMark { Unknown, Clean, Incident };

// Who drove a part of an optimum, with which car geometry
struct LapSource { std::string driver; SlipGeom geom; };

struct Lap
{
    std::string driver;     // UTF-8; empty = the user
    std::string track, car; // car: the user's own at the time, also for a teammate's lap
    float       time = 0;   // seconds, from iRacing; 0 = no lap
    SlipGeom    geom;
    LapTrace    trace;

    LapMark                mark = LapMark::Unknown;
    int                    session = 0;     // iRacing's SubSessionID; 0 = none
    std::vector<float>     at;              // LAP_BINS: seconds from the line to the start of each bin; empty = not known
    std::vector<LapSource> sources;         // only for an optimum (OptimumLap.h), at most 255; empty = `driver` and `geom` for the whole lap
    std::vector<uint8_t>   source;          // LAP_BINS indexes into `sources`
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
    // Returns true when a lap was completed and timed; it is then in last(), without driver and car.
    bool        add( const LapPos& pos, const RowData& d, const SlipGeom& geom, double t );
    // Not driving: drops the lap in progress. Returns true when a timed lap was still waiting for incidents; it is
    // then in last(), as Unknown.
    bool        interrupt();
    const Lap*  last() const;       // most recent complete lap, or null
    void        clear();            // other track or car

private:

    std::string m_track;
    LapTrace    m_trace;            // the lap in progress, if m_started
    bool        m_started = false;
    double      m_startedAt = 0;    // when it crossed the line, between two samples
    std::vector<float> m_at;        // its Lap::at so far, by `t`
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

// The best and the saved lap for one track and car. A lap that can't be written is kept in memory.
class LapStore
{
public:

    // An empty `folder` = there is none: laps are only kept in memory
    void        load( const std::wstring& folder, const std::string& track, const std::string& car );
    const std::string& track() const { return m_track; }
    const std::string& car() const { return m_car; }

    const Lap*  best() const;
    const Lap*  saved() const;
    const Lap*  reference() const { return saved() ? saved() : best(); }
    unsigned    version() const { return m_version; }   // changes whenever the reference does

    bool        offerBest( Lap lap );       // keeps it if it is clean, and the first or a faster one
    bool        save( Lap lap );            // false if it is from another track
    void        dropSaved();

private:

    std::wstring path( const wchar_t* extension ) const;
    void        write( const Lap& lap, const wchar_t* extension ) const;

    std::wstring m_folder;
    std::string  m_track, m_car;
    Lap          m_best, m_saved;
    unsigned     m_version = 0;
};

std::string lapTimeText( float seconds, int decimals = 1 );     // "59.9", "1:47.2"
std::string lapLabel( const Lap& lap, bool saved );     // "My best lap 1:47.2", "My lap 1:47.9", "Pauly 1:46.8"

// Runtime, for the current track and car. The pointers are good until the next laps_tick() or team_tick().
void        laps_tick( ConnectionStatus status );       // once per main loop iteration, after team_tick()
const Lap*  laps_reference();                           // or null
const Lap*  laps_best();
const Lap*  laps_last();                                // the user's last complete lap since the app started
bool        laps_isSaved();
unsigned    laps_version();                             // changes whenever the reference does
std::string laps_referenceLabel();                      // empty without one
bool        laps_useLast( const std::string& teammate );    // saves their last lap as the reference; empty = the user's own
bool        laps_saveImported( const Lap& lap );        // as the saved lap for its own track and car, whatever the current ones are
void        laps_useBest();                             // deletes the saved lap
