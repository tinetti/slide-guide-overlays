#pragma once

// How strongly the panels show, on screen and in VR. Settings of this PC, like the zoom. No Overlay or config
// dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>

// Percent. The panels never disappear completely: there is a button and a hotkey to hide them.
static const int MIN_OPACITY = 10, DEFAULT_OPACITY = 100;
static const int DEFAULT_GEAR_TINT = 20;    // where two gears differ; from 0, which is no tint
static const int DEFAULT_SLIP_FILL = 75;    // between the lines of a slip angle in the foreground; from 0, which leaves the lines
static const int DEFAULT_BORDER = 90;       // around every panel; from 0, which is no border

enum class OpacityOf { Panels, GearTint, SlipFill, Border };

// The setting under "General"
inline const char* opacityKey( OpacityOf of )
{
    return of == OpacityOf::GearTint ? "gear_tint" : of == OpacityOf::SlipFill ? "slip_fill" : of == OpacityOf::Border ? "border" : "opacity";
}

// A setting that may have been edited by hand -> an opacity
inline int limitOpacity( double percent, int least )
{
    return (int)lround( std::min( 100.0, std::max( (double)least, percent ) ) );
}
