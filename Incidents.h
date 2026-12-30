#pragma once

// Where iRacing counted incidents, as marks in the graphs. It counts them a moment after they happen, up to INCIDENT_DELAY
// (ReferenceLap.h), and the marks are where it did.
// No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <string>
#include <vector>
#include "LapTrace.h"

// How many points were added since the count before
class IncidentCounter
{
public:

    // Negative = not known: what is counted until it is known again has no place, so it is left out
    int add( int count )
    {
        const int points = m_last >= 0 && count > m_last ? count - m_last : 0;  // it only gets lower in another session
        m_last = count;
        return points;
    }

private:

    int m_last = -1;
};

// ---- Lined up by position ----

// Where a teammate had incidents, until they pass there again
class IncidentTrace
{
public:

    // `t` in seconds, as for LapTrace::add(). count: the driver's incidents in this session, negative = not known
    void add( float pct, int count, double t )
    {
        // After a spin the car can roll back and pass its own mark, which has to stay
        if( m_hasPrev && droveOn( m_prevPct, pct, t - m_prevTime ) )
        {
            m_driven += pct - m_prevPct + ( pct < m_prevPct ? 1 : 0 );
            m_marks.erase( std::remove_if( m_marks.begin(), m_marks.end(), [&]( const Mark& m ) {
                return m_driven - m.driven >= 0.5 && passed( m_prevPct, pct, m.pct ); } ), m_marks.end() );
        }
        m_prevPct = pct;
        m_prevTime = t;
        m_hasPrev = true;

        const int points = m_counter.add( count );
        if( points > 0 )
        {
            if( m_marks.size() >= MAX_MARKS )
                m_marks.erase( m_marks.begin() );
            m_marks.push_back( { pct, points, m_driven } );
        }
    }

    // Not driving, or without a position
    void interrupt()
    {
        m_hasPrev = false;
        m_counter = IncidentCounter();
    }

    void clear() { *this = IncidentTrace(); }

    // The points after `from` and up to `to`, which can be over the line
    int between( float from, float to ) const
    {
        int points = 0;
        for( const Mark& m : m_marks )
            if( passed( from, to, m.pct ) )
                points += m.points;
        return points;
    }

private:

    struct Mark { float pct; int points; double driven; };

    static constexpr size_t MAX_MARKS = 200;    // whatever a teammate's packets say

    static bool passed( float from, float to, float pct )
    {
        return from <= to ? pct > from && pct <= to : pct > from || pct <= to;
    }

    std::vector<Mark> m_marks;
    IncidentCounter   m_counter;
    float             m_prevPct = 0;
    double            m_prevTime = 0;
    double            m_driven = 0;     // laps, only forward
    bool              m_hasPrev = false;
};

// ---- In a graph ----

static const int INCIDENT_MERGE = 90;   // samples, 1.5 s: a 2x that iRacing makes a 4x is one incident

// Adds `count` samples to a history of points per sample. The points belong to the newest one, also if there is no new one.
inline void addIncident( std::vector<int>& history, int points, int count )
{
    if( history.empty() )
        return;
    count = std::min( std::max( count, 0 ), (int)history.size() );
    history.erase( history.begin(), history.begin() + count );
    history.insert( history.end(), count, 0 );
    history.back() += points;
}

struct IncidentMark { int sample; int points; };

// Oldest first
inline std::vector<IncidentMark> incidentMarks( const std::vector<int>& history )
{
    std::vector<IncidentMark> marks;
    for( int i = 0; i < (int)history.size(); ++i )
    {
        if( history[i] <= 0 )
            continue;
        if( !marks.empty() && i - marks.back().sample <= INCIDENT_MERGE )
            marks.back().points += history[i];
        else
            marks.push_back( { i, history[i] } );
    }
    return marks;
}

// "4x", or "4x Austin" for a teammate (UTF-8)
inline std::string incidentLabel( int points, const std::string& mate )
{
    const std::string first = mate.substr( 0, mate.find( ' ' ) );
    return std::to_string( points ) + "x" + ( first.empty() ? "" : " " + first );
}
