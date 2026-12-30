#include <stdio.h>
#include <algorithm>
#include "Corners.h"
#include "Config.h"
#include "OptimumLap.h"
#include "TeamTelemetry.h"
#include "iracing.h"

static const float  BRAKING = 0.05f;
static const double SHORTEST_BRAKING = 0.1;             // seconds
static const double TURNED = 10 * 3.14159265 / 180;     // enough to say which way a corner goes, so a chicane goes the way of its first part
static const double TURNED_LEAST = 2 * 3.14159265 / 180;    // enough for a whole corner
static const size_t MAX_PIECES = 500;                   // 16 MB

static int binOf( float pct ) { return (int)( (double)pct * LAP_BINS ); }   // as DriveHistory::add() counts them

// ---------------------------------------------------------------------------------------------
// Corners
// ---------------------------------------------------------------------------------------------

// For each bin. Where nothing is known the last known values go on, or a gap in a straight would be a lift.
static std::vector<RowData> filledRows( const Lap& lap )
{
    std::vector<RowData> rows( LAP_BINS );
    RowData d;
    for( int i = 0; i < LAP_BINS; ++i )
        lap.trace.getBin( i, d );       // the last known ones are before the line
    for( int i = 0; i < LAP_BINS; ++i )
    {
        lap.trace.getBin( i, d );
        rows[i] = d;
    }
    return rows;
}

// Of a bin, also over the line. at: binTimes()
static double secondsIn( const std::vector<double>& at, int bin )
{
    return at[bin % LAP_BINS + 1] - at[bin % LAP_BINS];
}

// The bin this far before `bin`, but not before `first`. Both can be over the line, so at least LAP_BINS.
static int metersBefore( const std::vector<RowData>& rows, const std::vector<double>& at, int bin, int first, int distance )
{
    for( double meters = 0; bin > first && meters < distance; )
    {
        --bin;
        const SlipInputs& slip = rows[bin % LAP_BINS].slip;
        meters += hypotf( slip.vx, slip.vy ) * secondsIn( at, bin );
    }
    return bin;
}

// From the lift to where the next corner starts, for a single one the whole lap
static int binsAfterLift( const std::vector<Corner>& corners, size_t c )
{
    const int length = ( corners[( c + 1 ) % corners.size()].start - corners[c].lift + LAP_BINS ) % LAP_BINS;
    return length ? length : LAP_BINS;
}

std::vector<Corner> findCorners( const Lap& lap, const CornerRules& rules )
{
    const std::vector<RowData> rows = filledRows( lap );
    std::vector<bool> full( LAP_BINS );
    for( int i = 0; i < LAP_BINS; ++i )
        full[i] = rows[i].extra && rows[i].throttle >= FULL_THROTTLE;

    const std::vector<double> at = binTimes( lap );
    const auto seconds = [&]( int i ) { return secondsIn( at, i ); };
    std::vector<Stretch> straights = fullThrottleStretches( full, at, rules.offMs / 1000.0, rules.fullMs / 1000.0, true );
    std::sort( straights.begin(), straights.end(), []( const Stretch& a, const Stretch& b ) { return a.end % LAP_BINS < b.end % LAP_BINS; } );
    std::vector<Corner> corners;
    for( const Stretch& s : straights )
        corners.push_back( { metersBefore( rows, at, s.end, s.first, rules.borderM ) % LAP_BINS, s.end % LAP_BINS, -1, 0, s.end - s.first } );

    const auto brakes = [&]( int i ) { return rows[i % LAP_BINS].extra && rows[i % LAP_BINS].brake >= BRAKING; };
    for( size_t c = 0; c < corners.size(); ++c )
    {
        Corner& corner = corners[c];
        const int lift = straights[c].end, end = lift + binsAfterLift( corners, c );

        // Braking that has already begun at the lift counts from where it began
        int brake = lift;
        while( brakes( lift ) && brake > straights[c].first && brakes( brake - 1 ) )
            --brake;
        double braking = 0;     // seconds
        for( int i = brake; i < end && braking < SHORTEST_BRAKING; ++i )
            if( brakes( i ) )
                braking += seconds( i );
            else
            {
                braking = 0;
                brake = i + 1;
            }
        if( braking >= SHORTEST_BRAKING )
            corner.brake = brake % LAP_BINS;

        double turned = 0;      // radians
        for( int i = lift; i < end && corner.turn == 0; ++i )
        {
            turned += rows[i % LAP_BINS].slip.yawRate * seconds( i );
            if( fabs( turned ) >= TURNED )
                corner.turn = turned > 0 ? 1 : -1;
        }
        if( corner.turn == 0 && fabs( turned ) > TURNED_LEAST )
            corner.turn = turned > 0 ? 1 : -1;
    }
    return corners;
}

std::vector<CornerMark> cornerMarks( const Lap& lap, const std::vector<Corner>& corners, const CornerRules& rules )
{
    const std::vector<RowData> rows = filledRows( lap );
    const std::vector<double> at = binTimes( lap );
    std::vector<CornerMark> marks;
    for( size_t c = 0; c < corners.size(); ++c )
    {
        const int lift = corners[c].lift + LAP_BINS;
        CornerMark mark = { metersBefore( rows, at, lift, lift - corners[c].straight, 2 * rules.borderM ) % LAP_BINS, GEAR_UNKNOWN };
        RowData d;
        for( int i = lift; i < lift + binsAfterLift( corners, c ); ++i )
            if( lap.trace.getBin( i % LAP_BINS, d ) && d.gear > 0 && ( mark.gear == GEAR_UNKNOWN || d.gear < mark.gear ) )
                mark.gear = d.gear;
        marks.push_back( mark );
    }
    return marks;
}

// ---------------------------------------------------------------------------------------------
// What the user drove
// ---------------------------------------------------------------------------------------------

bool DriveHistory::add( const LapPos& pos, double t )
{
    if( !pos.valid )
    {
        interrupt();
        return false;
    }
    const bool counted = pos.incidents >= 0;
    const bool incident = counted && m_incidents >= 0 && pos.incidents != m_incidents;
    if( counted )
        m_incidents = pos.incidents;
    if( pos.onPit )
    {
        interrupt();
        return false;
    }
    if( m_driving && t == m_prevTime )
        return true;    // iRacing's data hasn't been updated yet

    const bool drove = m_driving && droveOn( m_prevPct, pos.pct, t - m_prevTime );
    if( !drove )
        begin( t, false );
    else
    {
        const bool line = pos.pct < m_prevPct;
        // When the car was at `place` laps, between the previous sample and this one
        const auto passedAt = [&]( double place ) { return m_prevTime + ( place - m_prevPct ) / ( pos.pct + ( line ? 1.0 : 0.0 ) - m_prevPct ) * ( t - m_prevTime ); };
        const auto pass = [&]( int bin, double when )
        {
            Piece& p = m_pieces.back();
            p.at[bin] = (float)( when - p.start );
            p.known++;
        };
        for( int i = binOf( m_prevPct ) + 1; i < LAP_BINS && ( line || i <= binOf( pos.pct ) ); ++i )
            pass( i, passedAt( (double)i / LAP_BINS ) );
        if( line )
        {
            begin( passedAt( 1 ), true );
            for( int i = 0; i <= binOf( pos.pct ); ++i )
                pass( i, passedAt( 1 + (double)i / LAP_BINS ) );
        }
        if( incident )
            m_pieces.back().incidents.push_back( t );   // after a break it is from before that
    }
    if( !counted )
        m_pieces.back().counted = false;
    m_driving = true;
    m_prevPct = pos.pct;
    m_prevTime = t;
    return drove;
}

void DriveHistory::begin( double t, bool follows )
{
    // One without a way from one bin to another has no pass. A car that rolls back makes one with every sample.
    if( !follows && !m_pieces.empty() && !m_pieces.back().follows && m_pieces.back().known < 2 )
        m_pieces.pop_back();
    if( m_pieces.size() == MAX_PIECES )
        m_pieces.pop_front();
    m_pieces.emplace_back();
    m_pieces.back().start = t;
    m_pieces.back().follows = follows;
    m_pieces.back().at.assign( LAP_BINS, NAN );
}

void DriveHistory::interrupt()
{
    m_driving = false;
}

void DriveHistory::clear()
{
    *this = DriveHistory();
}

std::vector<Pass> DriveHistory::passes( int start, int end ) const
{
    std::vector<Pass> all;
    for( size_t i = m_pieces.size(); i-- > 0; )
    {
        const size_t last = start < end ? i : i + 1;    // over the line
        if( last == m_pieces.size() || last > i && !m_pieces[last].follows || isnan( m_pieces[i].at[start] ) || isnan( m_pieces[last].at[end] ) )
            continue;
        const double from = m_pieces[i].start + m_pieces[i].at[start], to = m_pieces[last].start + m_pieces[last].at[end];
        all.push_back( { (float)( to - from ), isClean( i, from, to ), to } );
    }
    return all;
}

// Whether a pass that began in this piece is clean
bool DriveHistory::isClean( size_t piece, double from, double to ) const
{
    size_t i = piece;
    do
    {
        const Piece& p = m_pieces[i];
        if( !p.counted || std::any_of( p.incidents.begin(), p.incidents.end(), [&]( double t ) { return t > from && t <= to + INCIDENT_DELAY; } ) )
            return false;
        ++i;
    } while( i < m_pieces.size() && m_pieces[i].follows && m_pieces[i].start <= to + INCIDENT_DELAY );
    // Nothing more comes after a break
    return i < m_pieces.size() || !m_driving || m_prevTime - to >= INCIDENT_DELAY;
}

float DriveHistory::since( int start ) const
{
    if( !m_driving )
        return NAN;
    const Piece* p = &m_pieces.back();
    if( isnan( p->at[start] ) && p->follows && m_pieces.size() > 1 )
        p = &m_pieces[m_pieces.size() - 2];
    return (float)( m_prevTime - p->start - p->at[start] );
}

// ---------------------------------------------------------------------------------------------
// Times
// ---------------------------------------------------------------------------------------------

void CornerBoard::setSession( const std::string& track, const std::string& car, int session )
{
    if( track == m_track && car == m_car && session == m_session )
        return;
    m_track = track;
    m_car = car;
    m_session = session;
    clear();
}

void CornerBoard::clear()
{
    m_history.clear();
    m_pct = -1;
    m_time = NAN;
    startPass( -1 );
    calculate();
}

void CornerBoard::setReference( const Lap* lap, unsigned version, const CornerRules& rules )
{
    if( !lap && m_lapTime <= 0 )
        return;
    const bool another = !lap || m_lapTime <= 0 || version != m_version || lap->track != m_lapTrack || lap->car != m_lapCar ||
        std::any_of( std::begin( CORNER_RULES ), std::end( CORNER_RULES ), [&]( const CornerRule& r ) { return rules.*r.value != m_rules.*r.value; } );
    // The version stays the same when an optimum gets better, and then its time goes down
    if( !another && lap->time == m_lapTime )
        return;
    m_version = version;
    m_rules = rules;
    m_lapTrack = lap ? lap->track : std::string();
    m_lapCar = lap ? lap->car : std::string();
    m_lapTime = lap ? lap->time : 0;
    m_hasTimes = lap && !lap->at.empty();
    m_refAt = lap ? binTimes( *lap ) : std::vector<double>();
    if( another )
    {
        m_corners = lap ? findCorners( *lap, rules ) : std::vector<Corner>();
        startPass( m_pct < 0 ? -1 : cornerAt( binOf( m_pct ) ) );
    }
    m_marks = lap ? cornerMarks( *lap, m_corners, rules ) : std::vector<CornerMark>();
    updateDelta();
    calculate();
}

void CornerBoard::add( const LapPos& pos, double t )
{
    const bool known = pos.valid && !pos.onPit;
    if( known && t == m_time )
        return;     // iRacing's data hasn't been updated yet
    const bool drove = m_history.add( pos, t );
    const float pctBefore = m_pct;
    const double timeBefore = m_time;
    m_pct = known ? pos.pct : -1;
    m_time = known ? t : NAN;
    bool changed = t >= m_settles || !drove && m_settles < INFINITY;    // a break ends the wait for incidents
    changed |= drove && binOf( pos.pct ) < binOf( pctBefore );          // over the line: a lap can have ended

    if( !drove || m_current < 0 )
    {
        const int corner = known ? cornerAt( binOf( pos.pct ) ) : -1;
        if( corner != m_current || !isnan( delta( m_pass ) ) )
            startPass( corner );
    }
    else
    {
        // Each corner that ended since the sample before
        int from = binOf( pctBefore ), left = ( binOf( pos.pct ) - from + LAP_BINS ) % LAP_BINS;
        for( ;; )
        {
            const int ahead = ( endOf( m_current ) - from - 1 + LAP_BINS ) % LAP_BINS + 1;
            if( ahead > left )
                break;
            from += ahead;
            left -= ahead;
            finishPass( timeBefore );
            startPass( ( m_current + 1 ) % (int)m_corners.size() );
            changed = true;
        }
    }
    updateDelta();
    if( changed )
        calculate();
}

// -1 without corners
int CornerBoard::cornerAt( int bin ) const
{
    int best = -1, distance = LAP_BINS;
    for( int i = 0; i < (int)m_corners.size(); ++i )
    {
        const int d = ( bin - m_corners[i].start + LAP_BINS ) % LAP_BINS;
        if( d < distance )
        {
            distance = d;
            best = i;
        }
    }
    return best;
}

float CornerBoard::refTime( int start, double end ) const
{
    const int bin = (int)end;
    const double at = m_refAt[bin] + ( end - bin ) * ( m_refAt[bin + 1] - m_refAt[bin] );
    return (float)( at - m_refAt[start] + ( end <= start ? m_refAt[LAP_BINS] : 0 ) );
}

void CornerBoard::startPass( int corner )
{
    m_current = corner;
    m_pass = -1;
    if( corner < 0 )
        return;
    m_pass = (int)m_passes.size();
    m_passes.push_back( { corner, NAN } );
}

// The car has just left the corner, after this time
void CornerBoard::finishPass( double after )
{
    const int start = m_corners[m_current].start, end = endOf( m_current );
    const std::vector<Pass> passes = m_history.passes( start, end );
    if( m_hasTimes && !passes.empty() && passes[0].end > after - 0.001 )   // or it had no start; rounded
        m_passes[m_pass].delta = passes[0].time - refTime( start, end );
}

void CornerBoard::updateDelta()
{
    if( m_pass < 0 || !m_hasTimes )
        return;
    const int start = m_corners[m_current].start;
    const float since = m_history.since( start );
    if( isnan( since ) )
        return;
    // Right at the start this isn't a whole lap
    const double place = (double)m_pct * LAP_BINS;
    m_passes[m_pass].delta = since - ( place == start ? 0 : refTime( start, place ) );
}

float cornerAverage( std::vector<float> times )
{
    if( times.empty() )
        return NAN;
    std::sort( times.begin(), times.end() );
    times.resize( std::min( times.size(), (size_t)AVERAGE_BEST ) );
    float sum = 0;
    for( const float t : times )
        sum += t;
    return sum / times.size();
}

void CornerBoard::calculate()
{
    const auto average = [this]( const std::vector<Pass>& passes )
    {
        std::vector<float> clean;
        for( const Pass& p : passes )
            if( p.clean && clean.size() < (size_t)AVERAGE_OF )
                clean.push_back( p.time );
            else if( !p.clean && m_time - p.end < INCIDENT_DELAY )
                m_settles = std::min( m_settles, p.end + INCIDENT_DELAY );
        return cornerAverage( clean );
    };
    m_settles = INFINITY;
    m_times.assign( m_corners.size(), CornerTimes() );
    for( size_t c = 0; c < m_corners.size(); ++c )
    {
        const int start = m_corners[c].start, end = endOf( (int)c );
        CornerTimes& times = m_times[c];
        if( m_hasTimes )
            times.ref = refTime( start, end );
        const std::vector<Pass> passes = m_history.passes( start, end );
        if( !passes.empty() )
            times.last = passes[0].time;
        for( const Pass& p : passes )
            if( p.clean )
                times.best = fminf( times.best, p.time );   // of a number and NAN it is the number
        times.avg = average( passes );
    }
    m_lapAverage = average( m_history.passes( 0, 0 ) );
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

static CornerBoard g_board;

void corners_tick( ConnectionStatus status )
{
    // After iRacing closed, ir_session still has the last session, which can go on if it has a number
    static ConnectionStatus last = ConnectionStatus::UNKNOWN;
    if( status != ConnectionStatus::DISCONNECTED )
        g_board.setSession( ir_session.trackName, ir_session.carPath, ir_session.subsessionId );
    else if( status != last && !ir_session.subsessionId )
        g_board.clear();
    last = status;

    std::vector<int> before, now;
    for( const Corner& c : g_board.corners() )
        before.push_back( c.start );
    g_board.setReference( laps_reference(), laps_version(), corners_readRules() );
    for( const Corner& c : g_board.corners() )
        now.push_back( c.start );
    if( now != before )
    {
        printf( "corners: %d%s", (int)now.size(), now.empty() ? "" : ", at" );
        for( const int start : now )
            printf( " %.1f%%", 100.0 * start / LAP_BINS );
        printf( "\n" );
    }

    RowData d;
    const bool driving = status == ConnectionStatus::DRIVING && localRowData( d );
    g_board.add( driving ? team_myLapPos() : LapPos(), ir_SessionTime.getDouble() );
}

const CornerBoard& corners_board()
{
    return g_board;
}

CornerRules corners_readRules()
{
    CornerRules rules;
    for( const CornerRule& r : CORNER_RULES )
    {
        const picojson::value v = g_cfg.getValue( "General", r.key );   // can be anything
        if( v.is<double>() )
            rules.*r.value = (int)lround( std::min( (double)r.most, std::max( (double)r.least, v.get<double>() ) ) );
    }
    return rules;
}

void corners_writeRule( int rule, int value )
{
    g_cfg.setValue( "General", CORNER_RULES[rule].key, picojson::value( (double)value ) );
}
