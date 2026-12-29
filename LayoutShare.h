#pragma once

// Sharing a layout with teammates over the relay: its compact form, which fits in one packet, who has it, and what
// teammates have shared. Pure code with the clock passed in, so tests/telemetry_tests.cpp can exercise it.
// TeamTelemetry.cpp sends and receives. Main thread only.

#include <map>
#include <stdint.h>
#include <string>
#include <vector>
#include "LayoutFile.h"

static const double SHARE_SECONDS = 10;     // how long it is repeated, and how recently someone must have been heard from

// {"id":9,"n":"Race","s":[2560,1440],"k":[[x,y,w,h,top,vx,vy,vz,yaw,pitch,vw,vh,"A/J,CD"]]}
// k: the stacks. In the text: a character for each metric, "," between panels, "/" before the background.
picojson::value shareToJson( const PortableLayout& p, uint64_t id );

// False, without a change, if it can't be used. Leaves out what it doesn't know, within the limits of layoutFromJson().
bool shareFromJson( const picojson::value& share, PortableLayout& out, uint64_t& id );

// A metric's character, 0 if it has none
char metricCode( const Metric& m );

// A whole number from 1 to 2^53 - 1, which JSON numbers hold exactly. 0 when it isn't one.
uint64_t shareId( const picojson::value& v );

// My layout on its way, one at a time
struct ShareSender
{
    // to: who is online and can receive it. old: who is online and can't. Replaces the one before.
    void start( const PortableLayout& p, const std::vector<std::string>& to, const std::vector<std::string>& old, double now );
    bool due( double now );                                 // send it now? Every second, until everyone has it or time is up
    void got( const std::string& from, uint64_t id );       // an answer. One for another id is ignored.
    std::string line( double now ) const;                   // for the user, empty before the first start()

    PortableLayout layout;
    uint64_t       id = 0;      // the seq of the first attempt, set by the caller. 0 = not sent yet.

private:

    bool   m_started = false;
    double m_start = 0, m_next = 0;
    std::vector<std::string> m_received, m_waiting, m_old;
};

// A layout that a teammate shared
struct Offer
{
    std::string    from;    // UTF-8
    uint64_t       id = 0;
    PortableLayout layout;
};

// The latest offer of each teammate, until the app exits
struct ShareInbox
{
    bool receive( const Offer& o );                         // false: seen before, or older. The answer is sent either way.
    const Offer* find( const std::string& from, uint64_t id ) const;    // null if it is gone
    bool remove( const std::string& from, uint64_t id );

    std::vector<Offer> offers;

private:

    std::map<std::string, uint64_t> m_last;     // also after an offer was removed
};
