#include <atomic>
#include <thread>
#include <windows.h>
#include "Garage61File.h"
#include "LapImport.h"

struct LapImport::Job
{
    std::wstring      path;
    SlipGeom          geom;
    decltype( &ibtReadLaps ) read = NULL;
    std::atomic<bool> stop{ false }, done{ false };
    std::atomic<int>  percent{ 0 };
    IbtLaps           result;       // the thread's until `done`
};

static std::string fileName( const std::wstring& path )
{
    const std::wstring name = path.substr( path.find_last_of( L'\\' ) + 1 );  // npos + 1 is 0
    std::string s( WideCharToMultiByte( CP_UTF8, 0, name.data(), (int)name.size(), NULL, 0, NULL, NULL ), '\0' );
    WideCharToMultiByte( CP_UTF8, 0, name.data(), (int)name.size(), &s[0], (int)s.size(), NULL, NULL );
    return s;
}

void LapImport::start( const std::wstring& path, const SlipGeom& geom )
{
    close();
    m_state.id = ++m_lastId;
    m_state.status = "reading";
    m_state.file = fileName( path );
    m_state.garage61 = path.size() >= 4 && _wcsicmp( path.c_str() + path.size() - 4, L".csv" ) == 0;

    m_job = std::make_shared<Job>();
    m_job->path = path;
    m_job->geom = geom;
    m_job->read = m_state.garage61 ? garage61ReadLap : ibtReadLaps;
    // Detached: a read can hang (network, OneDrive), which must not keep the app from exiting
    std::thread( []( std::shared_ptr<Job> job )
    {
        job->result = job->read( job->path, job->geom, [&job]( int percent ) { job->percent = percent; return !job->stop; } );
        job->done = true;
    }, m_job ).detach();
}

void LapImport::tick()
{
    if( !m_job )
        return;
    m_state.percent = m_job->percent;
    if( !m_job->done )
        return;
    IbtLaps& r = m_job->result;
    m_state.error = r.error;
    m_state.status = r.error.empty() ? "done" : "failed";
    m_state.driver = r.driver;
    m_state.track = r.track;
    m_state.car = r.car;
    m_laps = std::move( r.laps );
    for( size_t i = 0; i < m_laps.size(); ++i )
    {
        m_state.laps.push_back( lapTimeText( m_laps[i].time, 3 ) );
        if( m_state.fastest < 0 || m_laps[i].time < m_laps[m_state.fastest].time )
            m_state.fastest = (int)i;
    }
    m_job.reset();
    printf( "laps: %d lap(s) in %s%s%s\n", (int)m_laps.size(), m_state.file.c_str(), m_state.error.empty() ? "" : ": ", m_state.error.c_str() );
}

void LapImport::close()
{
    if( m_job )
        m_job->stop = true;
    m_job.reset();
    m_laps.clear();
    m_state = PanelImport();
}

bool LapImport::use( int import, int lap, const std::function<bool(const Lap&)>& save )
{
    if( import != m_state.id || lap < 0 || lap >= (int)m_laps.size() )
        return false;
    m_state.saveFailed = !save( m_laps[lap] );
    m_state.saved = m_state.saveFailed ? -1 : lap;
    return true;
}
