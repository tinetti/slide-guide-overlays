#pragma once

// Splits a lap into corners, and joins the fastest corners of several laps into one lap, the optimum. An optimum is an
// ordinary Lap, with `sources` for who drove which part. No iRacing, config or overlay dependency, so
// tests/telemetry_tests.cpp can exercise it.

#include <vector>
#include "ReferenceLap.h"

static const float FULL_THROTTLE = 0.95f;

// Bins where a corner starts, ascending; the first is always 0, the line. {0} if nothing is known. A corner includes
// the straight after it, because a good exit pays off there: the border is just before the lift at the end of the straight.
// A straight across the line is cut there. What is left of it after the line is a part of its own, because its time comes
// from the last corner of the lap before.
std::vector<int> cornerBorders( const Lap& best );

// Takes over each corner in which `lap` is faster. An empty optimum becomes the whole lap. Returns whether it changed.
// Does nothing for a lap that isn't clean, has no times, is for another track or is an optimum itself.
// `optimum` is empty or made by this function. Its path stays in the coordinates of its first lap, with jumps where the lines
// of two laps meet. It becomes empty with the first corner from a lap without one.
// `borders` as from cornerBorders(). They can be others each time: the total time never goes up.
bool improveOptimum( Lap& optimum, const Lap& lap, const std::vector<int>& borders );

// When each bin starts, and then the end of the lap: LAP_BINS + 1 seconds from the line. Without times (a file of an older
// version) they are estimated from the speed.
std::vector<double> binTimes( const Lap& lap );

// A stretch at full throttle, in bins. The throttle is off again from `end` on. One across the line ends after LAP_BINS.
struct Stretch { int first, end; };

// Those that take at least `shortestStraight` seconds. Shorter lifts than `shortestLift` belong to them.
// full, at: for each bin, `at` as from binTimes(). With `around` the end of the lap is joined to its start, and every stretch
// has a lift after it. Without, stretches end at the line, and only the time before it counts for one that goes on after it.
std::vector<Stretch> fullThrottleStretches( const std::vector<bool>& full, const std::vector<double>& at, double shortestLift, double shortestStraight, bool around );

LapSource lapSourceAt( const Lap& lap, float pct );     // `driver` and `geom` of the lap itself without sources
