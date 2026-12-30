#include <math.h>
#include <algorithm>
#include "OptimumLap.h"
#include "SidePosition.h"

static const double SHORTEST_LIFT = 0.3;        // seconds; shorter ones are gear changes and small corrections
static const double SHORTEST_STRAIGHT = 1;      // seconds at full throttle; shorter ones are blips within a corner
static const double BEFORE_LIFT = 0.5;          // seconds from a border to the lift, so that a lap that brakes a little earlier still brakes in its own corner
static const size_t MAX_SOURCES = 255;          // their number is one byte in the file

std::vector<double> binTimes( const Lap& lap )
{
    std::vector<double> at( lap.at.begin(), lap.at.end() );
    if( !at.empty() )
    {
        at.push_back( lap.time );
        return at;
    }
    at.push_back( 0 );
    RowData d;  // of the last known bin
    for( int i = 0; i < LAP_BINS && !lap.trace.getBin( i, d ); )
        ++i;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        lap.trace.getBin( i, d );
        at.push_back( at.back() + 1 / std::max( 1.0f, hypotf( d.slip.vx, d.slip.vy ) ) );
    }
    const double scale = lap.time / at.back();
    for( double& t : at )
        t *= scale;
    return at;
}

std::vector<Stretch> fullThrottleStretches( const std::vector<bool>& fullAt, const std::vector<double>& at, double shortestLift, double shortestStraight, bool around )
{
    // Around the line the search starts at a lift that is long enough, so it cuts neither a lift nor a straight
    int from = 0;
    if( around )
    {
        const auto isFull = [&]( int i ) { return (bool)fullAt[i % LAP_BINS]; };
        for( ; from < LAP_BINS; ++from )
        {
            if( isFull( from ) || !isFull( from + LAP_BINS - 1 ) )
                continue;
            int end = from + 1;
            while( !isFull( end ) )
                ++end;
            if( at[end % LAP_BINS] + ( end >= LAP_BINS ? at[LAP_BINS] : 0 ) - at[from] >= shortestLift )
                break;
        }
        if( from == LAP_BINS )
            return {};
    }
    std::vector<bool> full( LAP_BINS );     // by bins after `from`, like everything below
    for( int i = 0; i < LAP_BINS; ++i )
        full[i] = fullAt[( from + i ) % LAP_BINS];
    const auto time = [&]( int i ) { return from + i > LAP_BINS ? at[LAP_BINS] + at[from + i - LAP_BINS] : at[from + i]; };

    // Calls f( first, end ) for each stretch in which `full` is `value`
    const auto stretches = [&full]( bool value, auto f )
    {
        for( int first = 0, end; first < LAP_BINS; first = end )
        {
            for( end = first + 1; end < LAP_BINS && full[end] == full[first]; )
                ++end;
            if( full[first] == value )
                f( first, end );
        }
    };
    stretches( false, [&]( int first, int end )
    {
        if( time( end ) - time( first ) < shortestLift )
            std::fill( full.begin() + first, full.begin() + end, true );
    } );

    double beforeLine = 0;  // seconds at full throttle up to the line, if it goes on after it
    if( full[0] )
        for( int i = LAP_BINS - 1; i >= 0 && full[i]; --i )
            beforeLine = time( LAP_BINS ) - time( i );

    std::vector<Stretch> straights;
    stretches( true, [&]( int first, int end )
    {
        if( time( end ) - time( first ) + ( first == 0 ? beforeLine : 0 ) >= shortestStraight )
            straights.push_back( { from + first, from + end } );
    } );
    return straights;
}

std::vector<int> cornerBorders( const Lap& best )
{
    const std::vector<double> at = binTimes( best );
    std::vector<bool> full( LAP_BINS );  // false where nothing is known
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        full[i] = best.trace.getBin( i, d ) && d.extra && d.throttle >= FULL_THROTTLE;
    }

    std::vector<int> borders = { 0 };
    for( const Stretch& s : fullThrottleStretches( full, at, SHORTEST_LIFT, SHORTEST_STRAIGHT, false ) )
    {
        const double border = at[s.end] - BEFORE_LIFT;
        if( s.end < LAP_BINS && border > at[s.first] )
            borders.push_back( (int)( std::lower_bound( at.begin() + s.first, at.begin() + s.end, border ) - at.begin() ) );
    }
    return borders;
}

static bool sameSource( const LapSource& a, const LapSource& b )
{
    return a.driver == b.driver && a.geom.cgToFront == b.geom.cgToFront && a.geom.cgToRear == b.geom.cgToRear && a.geom.steeringRatio == b.geom.steeringRatio;
}

// The trace with other laps' bins put in: a LapTrace can't forget a bin
template<class LapOfBin> static LapTrace joinedTrace( LapOfBin lapOf )
{
    LapTrace trace;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        if( !lapOf( i ).trace.getBin( i, d ) )
            continue;
        d.delta = NAN;  // relative to a best lap that changed in the meantime
        trace.setBin( i, d );
    }
    return trace;
}

static void dropUnusedSources( Lap& lap )
{
    std::vector<int> to( lap.sources.size(), -1 );
    std::vector<LapSource> used;
    for( uint8_t& s : lap.source )
    {
        if( to[s] < 0 )
        {
            to[s] = (int)used.size();
            used.push_back( lap.sources[s] );
        }
        s = (uint8_t)to[s];
    }
    lap.sources = std::move( used );
}

bool improveOptimum( Lap& optimum, const Lap& lap, const std::vector<int>& borders )
{
    if( lap.mark != LapMark::Clean || lap.at.empty() || lap.time <= 0 || !lap.sources.empty() )
        return false;
    const LapSource from = { lap.driver, lap.geom };
    if( optimum.time <= 0 )
    {
        optimum = lap;
        optimum.trace = joinedTrace( [&]( int ) -> const Lap& { return lap; } );
        optimum.sources = { from };
        optimum.source.assign( LAP_BINS, 0 );
        return true;
    }
    if( lap.track != optimum.track || optimum.at.empty() || optimum.sources.empty() )
        return false;

    const size_t index = std::find_if( optimum.sources.begin(), optimum.sources.end(), [&]( const LapSource& s ) { return sameSource( s, from ); } ) - optimum.sources.begin();
    if( index == MAX_SOURCES )
        return false;

    const std::vector<double> before = binTimes( optimum ), other = binTimes( lap );
    std::vector<bool> faster( LAP_BINS );  // `lap` is, in the corner of this bin
    std::vector<float> at( LAP_BINS );
    double total = 0;
    bool changed = false;
    for( size_t c = 0; c < borders.size(); ++c )
    {
        const int first = borders[c], end = c + 1 < borders.size() ? borders[c + 1] : LAP_BINS;
        const bool better = other[end] - other[first] < before[end] - before[first];
        const std::vector<double>& times = better ? other : before;
        for( int i = first; i < end; ++i )
        {
            faster[i] = better;
            at[i] = (float)( total + ( times[i] - times[first] ) );  // rounded like the total, so it can't be over it
        }
        total += times[end] - times[first];
        changed = changed || better;
    }
    if( !changed )
        return false;

    optimum.trace = joinedTrace( [&]( int i ) -> const Lap& { return faster[i] ? lap : optimum; } );
    std::vector<PathPoint> path = lap.path;
    if( path.empty() || optimum.path.empty() )
        optimum.path.clear();
    else
    {
        alignPath( path, optimum.path );
        for( int i = 0; i < LAP_BINS; ++i )
            if( faster[i] )
                optimum.path[i] = path[i];
    }
    optimum.at = std::move( at );
    optimum.time = (float)total;
    optimum.mark = LapMark::Clean;
    if( index == optimum.sources.size() )
        optimum.sources.push_back( from );
    for( int i = 0; i < LAP_BINS; ++i )
        if( faster[i] )
            optimum.source[i] = (uint8_t)index;
    dropUnusedSources( optimum );
    return true;
}

LapSource lapSourceAt( const Lap& lap, float pct )
{
    if( lap.sources.empty() || !( pct >= 0 && pct < 1 ) )
        return { lap.driver, lap.geom };
    return lap.sources[lap.source[LapTrace::bin( pct )]];
}
