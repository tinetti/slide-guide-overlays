#pragma once

// Importing laps from an .ibt or Garage 61 .csv file: reads it on a thread of its own, and holds what the Slide Guide window shows
// about it. Main thread only.

#include <functional>
#include <memory>
#include <string>
#include "IbtFile.h"
#include "PanelMessages.h"

class LapImport
{
public:
    LapImport() = default;
    ~LapImport() { close(); }
    LapImport( const LapImport& ) = delete;
    LapImport& operator=( const LapImport& ) = delete;

    void        start( const std::wstring& path, const SlipGeom& geom );    // returns at once; replaces the import before
    void        tick();             // every frame
    void        close();            // also stops the reading; doesn't wait for it

    // Passes a lap to `save`, which returns whether it worked. False if there is no such lap, or no such import any more.
    bool        use( int import, int lap, const std::function<bool(const Lap&)>& save );
    const PanelImport& state() const { return m_state; }

private:
    struct Job;
    std::shared_ptr<Job> m_job;     // while reading; shared with the thread
    std::vector<Lap>     m_laps;
    PanelImport          m_state;
    int                  m_lastId = 0;
};
