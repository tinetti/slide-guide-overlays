#include <windows.h>
#include <stdio.h>
#include <chrono>
#include "Clock.h"

namespace
{
    TestClockShared* g_test = NULL;     // NULL without a test: real time

    // As of the last clock_latch()
    double g_offset = 0;    // seconds
    long   g_step = 0;
    bool   g_skipping = false;
}

std::string testClockName( const std::string& appVersion, const std::string& testValue )
{
    return appVersion == "dev" ? testValue : "";
}

bool clock_open( const std::string& name )
{
    if( g_test )
        UnmapViewOfFile( g_test );
    g_test = NULL;
    g_offset = 0;
    g_step = 0;
    g_skipping = false;
    if( name.empty() )
        return true;

    if( const HANDLE map = OpenFileMappingA( FILE_MAP_WRITE, FALSE, name.c_str() ) )
    {
        g_test = (TestClockShared*)MapViewOfFile( map, FILE_MAP_WRITE, 0, 0, sizeof(TestClockShared) );
        CloseHandle( map );     // the view keeps it
    }
    printf( g_test ? "test clock: on\n" : "test clock: its memory isn't there, so this is real time\n" );
    return g_test != NULL;
}

void clock_latch()
{
    if( !g_test )
        return;
    // The step first: the test writes the offset before it. Interlocked functions keep that order.
    g_step = InterlockedCompareExchange( &g_test->step, 0, 0 );
    g_offset = InterlockedCompareExchange64( &g_test->offsetUs, 0, 0 ) / 1e6;
    g_skipping = InterlockedCompareExchange( &g_test->skipping, 0, 0 ) != 0;
}

void clock_done()
{
    if( !g_test )
        return;
    if( !g_skipping )
        InterlockedIncrement( &g_test->frames );
    InterlockedExchange( &g_test->seen, g_step );
}

bool clock_skipping()
{
    return g_skipping;
}

double clock_sec()
{
    return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch() ).count() + g_offset;
}
