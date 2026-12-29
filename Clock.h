#pragma once

// The time for everything that depends on driving: sending and receiving, how long a teammate counts as there, and the samples
// of the graphs. It is real time, unless a smoke test skips time. The test then raises an offset in steps of 1/60 s, and in each
// step the app gets a row from the simulated iRacing, adds its samples without drawing them and confirms the step. So nothing
// ever sees a gap. Main thread only.

#include <string>

// Shared with tests/smoke.ps1 (TestClock), which creates it. 24 bytes, all zero at first.
struct TestClockShared
{
    volatile long long offsetUs;
    volatile long      step;        // raised by the test after the offset, and before the data of that step is there
    volatile long      seen;        // the last step the app has finished
    volatile long      skipping;    // 1: only samples, no drawing
    volatile long      frames;      // finished loops with drawing
};

// The name of that memory. Only a dev build takes it, from SLIDE_GUIDE_TEST_CLOCK; otherwise it is empty.
std::string testClockName( const std::string& appVersion, const std::string& testValue );

// Without a name it is real time again. False, and real time too, if there is a name but no such memory.
bool clock_open( const std::string& name );

// Once per loop, right after ir_tick(), which waits for the row of the next step. Until the next call nothing below changes.
void clock_latch();

// Once per loop, at its end
void clock_done();

bool clock_skipping();

// Seconds. Only differences mean something.
double clock_sec();
