#pragma once

// Reads the complete laps from a telemetry file that iRacing recorded (.ibt), by the same rules as live laps
// (LapRecorder). No config, window or iRacing session, so any thread can use it.

#include <functional>
#include <string>
#include <vector>
#include "ReferenceLap.h"

struct IbtLaps
{
    std::string      error;                 // for the user; empty = there is at least one lap
    std::string      driver, track, car;    // UTF-8, as in the laps; empty if the file doesn't get that far
    std::vector<Lap> laps;                  // in the order they were driven
};

// `geom` goes into the laps: the files don't have it. `progress` gets the percentage read, and stops the reading by
// returning false. Files can be hundreds of MB; only the laps are kept in memory.
IbtLaps ibtReadLaps( const std::wstring& path, const SlipGeom& geom, const std::function<bool(int percent)>& progress );

// The same for tests, which also need each row with what iRacing only writes to files
struct IbtRow
{
    LapPos  pos;            // invalid while the user isn't driving, and `d` is then empty
    RowData d;
    double  t = 0;          // SessionTime
    double  latitude = NAN, longitude = NAN;    // degrees
    bool    onTrack = false;                    // PlayerTrackSurface: not beside the track, nor in the pits
};
IbtLaps ibtReadRows( const std::wstring& path, const SlipGeom& geom, const std::function<void(const IbtRow&)>& row );
