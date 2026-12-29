#pragma once

// Records the user's own driving, one file per session: a log of samples that only grows. An iRacing session with a number
// continues its file after a restart of the app. The oldest files are deleted above a limit that the user sets.
// The folder can be on a slow or missing drive, so a thread of its own does everything with files.
// Everything but the sessions_* functions works without iRacing and the config, so tests/telemetry_tests.cpp can
// exercise it.

#include <stdint.h>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include "Rows.h"

enum class ConnectionStatus;

// The head of a file. UTF-8.
struct SessionInfo
{
    std::string track, car;             // as in Lap: WeekendInfo:TrackName and CarPath, at most 128 bytes
    std::string trackName, carName;     // for the user; cut to 128 bytes in the file
    int         session = 0;            // iRacing's SubSessionID; 0 = none
    int64_t     started = 0;            // UTC, seconds since 1970
    SlipGeom    geom;                   // when the file was started
};

struct SessionSample
{
    double      t = 0;                  // SessionTime. From sessionRead(): always increasing.
    LapPos      pos;                    // in a file without the last lap time; track and car are those of the info
    RowData     row;                    // in a file without delta
    int         sessionNum = 0;         // practice, qualifying, race...: 0 to 63
};

// ---- Files ----

static const size_t SESSION_RECORD = 28;    // bytes of a sample in a file, so about 6 MB per hour

// Appends a sample as it is in a file. False without a position on the track, or with values that aren't numbers.
bool         sessionRecord( const SessionSample& s, std::string& out );

// False if the file is missing or its head is damaged; leaves the others alone then. A last sample that is cut off is ignored.
// SessionTime starts again in the next part of a session: `t` then goes on 10 s later.
bool         sessionRead( const std::wstring& path, SessionInfo& info, std::vector<SessionSample>& samples );

// Only files directly in the folder, with our extension and head, count as sessions here.
// The newest one with the same session number, track and car, or empty: start a new one. Always empty for number 0.
std::wstring sessionToContinue( const std::wstring& folder, const SessionInfo& info );
// The one that was written to last, or empty
std::wstring sessionsLatest( const std::wstring& folder );
// Deletes the oldest ones, but never `current`, until the rest is at most the limit. 0 = no limit. Returns the bytes left.
int64_t      sessionsTrimBytes( const std::wstring& folder, int64_t maxBytes, const std::wstring& current );

// ---- Recording ----

struct SessionSettings
{
    bool         on = false;
    std::wstring folder;
    int          maxGb = 2;     // 0 = no limit
};

// Samples for one file
struct SessionBatch
{
    std::wstring folder;
    int          part = 0;      // another one for every connection to iRacing. Without a session number that is another file.
    SessionInfo  info;
    std::string  records;       // sessionRecord()
};

static const int64_t SESSION_TRIM_EVERY = 50 * 1024 * 1024;     // bytes that a file grows until the limit is looked at again

// Puts samples in files. One thread at a time.
class SessionWriter
{
public:
    explicit SessionWriter( int64_t trimEvery = SESSION_TRIM_EVERY ) : m_trimEvery( trimEvery ) {}
    ~SessionWriter() { release(); }
    SessionWriter( const SessionWriter& ) = delete;
    SessionWriter& operator=( const SessionWriter& ) = delete;

    // All of it or nothing. False if it couldn't; the same batch can be tried again.
    // maxBytes: the limit for all sessions in the folder, 0 = none
    bool         write( const SessionBatch& b, int64_t maxBytes );
    void         release();                             // lets go of the file, but goes on with it later
    const std::wstring& path() const { return m_path; } // empty = none yet
    int64_t      used() const { return m_used; }        // bytes of all sessions in the folder, as of the last write

private:
    bool         open();                                // m_path, at m_size
    bool         choose( const SessionBatch& b );       // the file for it: one to continue, or a new one

    SessionBatch m_for;                                 // what the file is for, without records
    std::wstring m_path;
    void*        m_file = NULL;                         // while it is open
    int64_t      m_size = 0;                            // up to the last whole sample
    const int64_t m_trimEvery;
    int64_t      m_trimAt = 0;                          // size at which to look at the limit again
    int64_t      m_maxBytes = 0;                        // the limit it last looked at
    int64_t      m_used = 0;
};

static const int SESSION_QUEUE = 5 * 60 * 60;           // samples that wait while the folder can't be written: 5 minutes

// The queue and the thread that writes it. Main thread only; nothing here waits for a file, but shutdown() does.
class SessionRecorder
{
public:
    void         configure( const SessionSettings& s );
    void         add( const SessionInfo& info, const SessionSample& s );    // ignored while it is switched off
    void         newPart();                 // iRacing closed
    void         shutdown( int waitMs );    // writes what is left, but leaves the thread after that time
    bool         on() const { return m_settings.on; }

    // As the thread last said
    int64_t      used() const;              // bytes of all sessions in the folder
    std::string  error() const;             // why nothing can be written, for the user, or empty
    int          waiting() const;           // samples in the queue

private:
    struct State;
    static void  run( std::shared_ptr<State> state );
    std::shared_ptr<State> m_state;         // shared with the thread, which can outlive this
    SessionSettings m_settings;
    int          m_part = 0;
};

// ---- Runtime. Main thread only. ----

SessionSettings sessions_settings();                    // from the config; anything invalid counts as not set
void         sessions_handleConfigChange();
void         sessions_tick( ConnectionStatus status );  // once per main loop iteration, after laps_tick()
int64_t      sessions_used();                           // SessionRecorder::used()
std::string  sessions_error();
void         sessions_shutdown();                       // takes at most 2 s
