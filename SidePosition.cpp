#include <math.h>
#include <algorithm>
#include "SidePosition.h"
#include "TeamTelemetry.h"
#include "iracing.h"

static const double JOIN = 0.3;                 // a step that differs from the one before by this part of its length is a join
static const double DRIFT_OVER_LAP = 0.02;      // per bin: how much alignPath() holds against a drift
static const double START_ERROR = 15;           // meters, when nothing is known
static const double DRIFT = 0.1;                // meters after a second, growing with the square root of the time
static const double LINE_DRIFT = 0.3;           // meters: the reference's own over its lap, which is all at the line
static const double LEVEL_ERROR = 0.5;          // meters, of one second of being level
static const double RESET_ERROR = 0.3;          // meters, at a spot that was driven before
static const double MOST_ERROR = 1;             // meters: the offset shows below this
static const float  SAME_PCT = 0.0002f, SAME_SPEED = 0.3f, SAME_HEADING = 0.15f * 3.14159265f / 180;    // laps, m/s, rad
static const float  LEAST_SPEED = 5;            // m/s: slower ones are too much alike to find a spot by them
static const double CATCH_UP = 0.5;             // seconds in which the turn asked for would take away a wrong heading
static const double SMOOTHING = 0.1;            // seconds, for the turn: yaw rates shake over curbs
static const size_t MAX_SAMPLES = 60 * 60 * 60; // an hour

static Vec2 pointAt( const std::vector<PathPoint>& path, int bin )
{
    return { path[bin].x, path[bin].y };
}

// The direction of a path in a bin, 1 long. Returns false where the car stood still, and where the path jumps: at a join of an
// optimum, which can also be between two laps of one source.
static bool directionAt( const std::vector<PathPoint>& path, int bin, Vec2& out )
{
    const int last = LAP_BINS - 1;
    const Vec2 here = pointAt( path, bin );
    const Vec2 after = bin < last ? pointAt( path, bin + 1 ) - here : here - pointAt( path, last - 1 );
    const Vec2 before = bin > 0 ? here - pointAt( path, bin - 1 ) : after;
    const Vec2 both = before + after, change = after - before;
    const double length = sqrt( dot( both, both ) );
    if( length < 1e-3 || sqrt( dot( change, change ) ) > JOIN * length / 2 )
        return false;
    out = both * ( 1 / length );
    return true;
}

void alignPath( std::vector<PathPoint>& path, const std::vector<PathPoint>& base )
{
    // The least squares for move + drift * s, where s is -0.5 at the start of the lap and 0.5 at the end: what is left between
    // the paths along the track has to be 0. a: the normal equations, with their right side as the last column.
    const auto partOf = []( int bin ) { return ( bin + 0.5 ) / LAP_BINS - 0.5; };
    double a[4][5] = {};
    for( int i = 0; i < LAP_BINS; ++i )
    {
        Vec2 t;
        if( !directionAt( base, i, t ) )
            continue;
        const double s = partOf( i ), row[5] = { t.x, t.y, s * t.x, s * t.y, dot( pointAt( base, i ) - pointAt( path, i ), t ) };
        for( int j = 0; j < 4; ++j )
            for( int k = 0; k < 5; ++k )
                a[j][k] += row[j] * row[k];
    }
    a[0][0] += 1e-3;    // on a straight path nothing says how far to move sideways: not at all
    a[1][1] += 1e-3;
    a[2][2] += DRIFT_OVER_LAP * LAP_BINS;
    a[3][3] += DRIFT_OVER_LAP * LAP_BINS;
    for( int i = 0; i < 4; ++i )
        for( int j = 0; j < 4; ++j )
            if( j != i )
                for( int k = 4; k >= i; --k )
                    a[j][k] -= a[j][i] / a[i][i] * a[i][k];
    const Vec2 move = { a[0][4] / a[0][0], a[1][4] / a[1][1] }, drift = { a[2][4] / a[2][2], a[3][4] / a[3][3] };
    for( int i = 0; i < LAP_BINS; ++i )
    {
        const Vec2 p = pointAt( path, i ) + move + drift * partOf( i );
        path[i] = { (float)p.x, (float)p.y };
    }
}

void SidePosition::setSession( const std::string& track, const std::string& car, int session )
{
    if( track == m_track && car == m_car && session == m_session )
        return;
    m_track = track;
    m_car = car;
    m_session = session;
    clear();
}

void SidePosition::clear()
{
    m_runs.clear();
    m_samples.clear();
    m_driving = false;
    m_side = Side();
}

void SidePosition::setReference( const Lap* lap, unsigned version )
{
    // The version stays the same when an optimum gets better, and then its time goes down
    const float time = lap ? lap->time : 0;
    if( version == m_version && time == m_lapTime )
        return;
    m_version = version;
    m_lapTime = time;
    std::vector<PathPoint> path = lap ? lap->path : std::vector<PathPoint>();
    if( path.empty() || m_path.empty() || lap->track != m_lapTrack )
        clear();
    else
        alignPath( path, m_path );
    m_path = std::move( path );
    m_lapTrack = lap ? lap->track : std::string();
    m_turning.assign( LAP_BINS, Turning() );
    RowData d;
    for( int i = 0; lap && i < LAP_BINS; ++i )
        if( lap->trace.getBin( i, d ) )
            m_turning[i] = { d.heading, d.slip.yawRate, hypotf( d.slip.vx, d.slip.vy ) };
}

Vec2 SidePosition::spreadAlong( const Vec2& v ) const
{
    return { m_xx * v.x + m_xy * v.y, m_xy * v.x + m_yy * v.y };
}

const SidePosition::Sample* SidePosition::drivenBefore( float pct, float speed, float heading ) const
{
    const Sample* best = NULL;
    double least = INFINITY;
    for( const Sample& s : m_samples )
    {
        const double p = ( s.pct - pct ) / SAME_PCT, v = ( s.speed - speed ) / SAME_SPEED;
        if( fabs( p ) > 1 || fabs( v ) > 1 || !m_runs[s.run].known )
            continue;
        const double h = remainder( (double)s.heading - heading, 2 * PI ) / SAME_HEADING, off = p * p + v * v + h * h;
        if( fabs( h ) > 1 || off >= least )
            continue;
        best = &s;
        least = off;
    }
    return best;
}

void SidePosition::add( const LapPos& pos, const RowData& d, double t )
{
    if( m_driving && pos.valid && !pos.onPit && t == m_prevTime )
        return;     // iRacing's data hasn't been updated yet
    const Vec2 velocity = groundVelocity( d );
    if( !pos.valid || pos.onPit || m_path.empty() || !isfinite( velocity.x ) )
    {
        m_driving = false;
        m_side = Side();
        return;
    }

    // Where the reference is, between the middles of two bins, or at the nearer one at a join
    const double place = (double)pos.pct * LAP_BINS - 0.5;
    const int bin = std::min( LAP_BINS - 2, (int)std::max( 0.0, place ) );
    const double part = place - bin;
    Vec2 first, second;
    const bool level = directionAt( m_path, bin, first ) && directionAt( m_path, bin + 1, second );
    const Vec2 from = pointAt( m_path, bin ), to = pointAt( m_path, bin + 1 );
    const Vec2 reference = level ? from + ( to - from ) * part : part < 0.5 ? from : to;
    if( level )
    {
        m_direction = first + ( second - first ) * part;
        m_direction = m_direction * ( 1 / sqrt( dot( m_direction, m_direction ) ) );
    }

    const float speed = hypotf( d.slip.vx, d.slip.vy );
    const double dt = t - m_prevTime;
    const bool drove = m_driving && droveOn( m_prevPct, pos.pct, dt );
    if( drove )
    {
        m_driven = m_driven + ( m_prevVelocity + velocity ) * ( 0.5 * dt );
        // At the line the reference goes back to its start, which is another spot than its end. m_start stays as it is.
        const double grown = DRIFT * DRIFT * dt + ( pos.pct < m_prevPct ? LINE_DRIFT * LINE_DRIFT : 0 );
        m_xx += grown;
        m_yy += grown;
        if( level )
        {
            // Both cars are level: what is between them along the track is an error
            const Vec2 spread = spreadAlong( m_direction );
            const double all = dot( m_direction, spread ) + LEVEL_ERROR * LEVEL_ERROR / dt;
            m_start = m_start - spread * ( dot( m_driven + m_start - reference, m_direction ) / all );
            m_xx -= spread.x * spread.x / all;
            m_xy -= spread.x * spread.y / all;
            m_yy -= spread.y * spread.y / all;
        }
    }
    else
    {
        // Only after a jump while driving (Active Reset): out of the pits, the same place, speed and heading can be another line
        const Sample* same = m_driving && speed >= LEAST_SPEED ? drivenBefore( pos.pct, speed, d.heading ) : NULL;
        const double error = same ? RESET_ERROR : START_ERROR;
        m_start = same ? m_runs[same->run].start + Vec2{ same->driven.x, same->driven.y } : reference;
        m_driven = {};
        m_xx = m_yy = error * error;
        m_xy = 0;
        m_runs.emplace_back();
        if( !level )
            m_direction = {};
    }

    const Vec2 left = { -m_direction.y, m_direction.x };
    m_side.known = dot( left, left ) > 0 && dot( left, spreadAlong( left ) ) < MOST_ERROR * MOST_ERROR;
    m_side.offset = (float)dot( m_driven + m_start - reference, left );
    const float theirs = mixHeading( m_turning[bin].heading, m_turning[bin + 1].heading, (float)part );
    const bool turnKnown = drove && m_side.headingKnown;     // the one before, for the smoothing
    m_side.headingKnown = !isnan( theirs );
    m_side.heading = m_side.headingKnown ? (float)( remainder( (double)d.heading - theirs, 2 * PI ) * 180 / PI ) : 0.0f;

    // The same arc at another speed needs another yaw rate. Those are positive to the left.
    const Turning& ref = m_turning[part < 0.5 ? bin : bin + 1];
    const double ratio = ref.speed >= LEAST_SPEED ? std::min( 2.0, (double)speed / ref.speed ) : 1;
    const double turn = m_side.headingKnown ? ( d.slip.yawRate - ref.yawRate * ratio ) * 180 / PI - m_side.heading / CATCH_UP : 0;
    m_side.turn = (float)( turnKnown ? m_side.turn + ( turn - m_side.turn ) * ( 1 - exp( -dt / SMOOTHING ) ) : turn );

    m_runs.back() = { m_start, m_side.known };
    m_samples.push_back( { (int)m_runs.size() - 1, pos.pct, speed, d.heading, { (float)m_driven.x, (float)m_driven.y } } );
    if( m_samples.size() > MAX_SAMPLES )
        m_samples.pop_front();
    m_driving = true;
    m_prevPct = pos.pct;
    m_prevTime = t;
    m_prevVelocity = velocity;
}

// ---------------------------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------------------------

static SidePosition g_side;

void side_tick( ConnectionStatus status )
{
    // After iRacing closed, ir_session still has the last session
    if( status == ConnectionStatus::DISCONNECTED )
        g_side.clear();
    else
        g_side.setSession( ir_session.trackName, ir_session.carPath, ir_session.subsessionId );
    g_side.setReference( laps_reference(), laps_version() );

    RowData d;
    const bool driving = status == ConnectionStatus::DRIVING && localRowData( d );
    g_side.add( driving ? team_myLapPos() : LapPos(), d, ir_SessionTime.getDouble() );
}

const Side& side_now()
{
    return g_side.now();
}
