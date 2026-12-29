#pragma once

// Team telemetry over the UDP relay (wire format v1, docs/ideation/team-telemetry-relay/spec-phase-1.md):
// a 32-byte HMAC-SHA256 tag over the JSON body, then the body. The pure codec part has no
// iRacing or overlay dependencies so tests/telemetry_tests.cpp can exercise it.

#include <stdint.h>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "LapTrace.h"
#include "ReferenceLap.h"
#include "Rows.h"

enum class ConnectionStatus;
struct Offer;           // LayoutShare.h, which would bring windows.h into everything that includes this
struct PortableLayout;  // LayoutFile.h

static const size_t TEAM_MAX_DATAGRAM = 1200;
static const size_t TEAM_TAG_LEN = 32;

struct Packet
{
    bool        echo = false;
    bool        driving = false;
    std::string name;
    uint64_t    seq = 0;     // < 2^53 so JSON doubles carry it exactly
    uint64_t    ts = 0;     // sender clock, microseconds
    RowData     data;
    SlipGeom    geom;
    LapPos      lap;
    std::string app;        // the sender's version or "dev"; empty = not sent (versions before this field) or malformed
    bool        shares = false; // the sender can receive layouts (LayoutShare.h). Older versions don't send it.
    std::vector<std::pair<std::string,double>> vars;
};

struct Peer
{
    Packet  last;
    double  lastSeen = 0;   // seconds, same clock as the `now` passed in
    LapTrace    trace;      // what they did where on `traceTrack`. Large: never copy a Peer per frame
    std::string traceTrack; // not in `last`, because packets sent while not driving have no position
    LapRecorder recorder;   // their complete laps
    unsigned    finished = 0;   // how many so far
    unsigned    taken = 0;      // `finished` as of takeNewLaps()
};
typedef std::map<std::string, Peer> PeerTable;

bool        hmacSha256( const std::string& key, const uint8_t* data, size_t len, uint8_t out[32] );

// Tag + JSON body. If it would exceed TEAM_MAX_DATAGRAM, trailing vars are dropped until it fits and
// their names are returned in `dropped`. Echo packets carry only v, echo, name, seq and ts.
std::string encodePacket( const Packet& p, const std::string& key, std::vector<std::string>* dropped );

// Verifies the MAC over the body bytes as received, then requires v==1 and a 1..32 character name;
// telemetry (non-echo) packets also need numeric seq and slip/geom fields. "inputs", "lap" and "app" are optional:
// malformed ones are left out (RowData::extra and LapPos::valid false, `app` empty), and so is a malformed gear, car or
// incident count alone. Unknown keys are ignored.
bool        decodePacket( const uint8_t* buf, size_t len, const std::string& key, Packet& out );

// What teammates send: telemetry (or an echo of my own), a layout, or that they got one.
//   {"v":1,"name":"John","seq":9,"ts":0,"share":{...}}      shareToJson(). Repeated with a new seq and the same id.
//   {"v":1,"name":"Austin","seq":7,"ts":0,"got":{"from":"John","id":9}}
// Older versions drop the last two, because they have no "slip" and "geom".
enum class Datagram { Invalid, Telemetry, Layout, Answer };
struct ShareAnswer { std::string by, from; uint64_t id = 0; };     // `by` has the layout `id` that `from` shared

// Like decodePacket(), which takes only telemetry. Changes only the one that it was.
Datagram    decodeDatagram( const uint8_t* buf, size_t len, const std::string& key, Packet& packet, Offer& offer, ShareAnswer& answer );

// Signed, like encodePacket(). Empty if it doesn't fit in a packet.
std::string encodeShare( const std::string& name, uint64_t seq, const PortableLayout& layout, uint64_t id, const std::string& key );
std::string encodeAnswer( const ShareAnswer& answer, uint64_t seq, const std::string& key );

// Nearest-rank 95th percentile; -1 if there are no samples.
float       p95( std::vector<float> samples );

// Replay rule shared with the relay: accept iff the sender is new or seq is higher than its last
// accepted one (kept forever; senders seed seq from wall-clock ms so a restart still goes up).
// Accepted packets are stored, and added to the sender's trace and laps by the sender's clock.
bool        peerAccept( PeerTable& peers, const Packet& p, double now );

// The lap that each teammate finished since the last call, by name. Not `myName`'s, which are dropped.
std::vector<std::pair<std::string,const Lap*>> takeNewLaps( PeerTable& peers, const std::string& myName );

// iRacing's texts are CP-1252
std::string cp1252ToUtf8( const std::string& cp1252 );

// iRacing's CP-1252 user name as UTF-8, cut to the wire limit of 32 characters (never mid-sequence).
std::string teamWireName( const std::string& cp1252 );

// The name sent to teammates: General.team_name if set, otherwise the iRacing name (from teamWireName), otherwise the
// one remembered from an earlier session, otherwise "User <id>". Empty while there is none of these.
std::string teamMyName( const std::string& override, const std::string& iracingName, const std::string& remembered, int userId );

// Most recently seen peer that is driving and was heard from within the last second, or null.
const Peer* drivingPeer( const PeerTable& peers, double now );

// The relay echoes only seq and ts, so my own relayed telemetry is the packet I sent with that seq.
// Moves it from `sent` (ascending seq) to `self`, discarding older ones whose echo was lost; false if it isn't there.
bool        echoAccept( std::deque<Packet>& sent, const Packet& echo, Peer& self, double now );

// This teammate's telemetry (my own as echoed by the relay when `name` is `myName`), or null unless driving within the last second.
const Peer* peerByName( const PeerTable& peers, const Peer& self, const std::string& myName, const std::string& name, double now );

// Teammates, by name, whose latest packet has a lower version than `myVersion`, or none. Not `myName`, and not "dev".
// Nobody if `myVersion` is "dev".
std::vector<std::string> outdatedPeers( const PeerTable& peers, const std::string& myName, const std::string& myVersion );

// Who was heard from in the last 10 seconds, by name, without `myName`: those who can receive a layout, or those who can't
std::vector<std::string> onlinePeers( const PeerTable& peers, const std::string& myName, bool shares, double now );

// Which data a teammate's row shows, and why
enum class RowSource
{
    None,           // not driving, or not heard from within the last second
    Live,           // the user's own relayed data
    LinedUp,
    NotHereYet,     // lined up, but the teammate hasn't been at this spot
    LiveNoSpot,     // the user is on pit road, out of the car, or has no position, or iRacing gives the teammate none
    LiveOtherTrack,
    LiveOldVersion  // the teammate sends neither position nor inputs
};

// `p` from peerByName(), `mine` the user's position while on track. If several reasons for live data apply, it is
// the one that lasts longest: the old version, then no spot, then the other track. Leaves `data` and `geom` alone for None.
RowSource   rowSource( const Peer* p, const LapPos& mine, bool linedUp, RowData& data, SlipGeom& geom );

// Made-up driving for placing overlays without live data, at `t` seconds: 40 m/s with slowly varying yaw rate,
// lateral speed and steering, so front and rear slip differ and stay within 10 degrees (default geometry).
SlipInputs  sampleSlipInputs( double t );
RowData     sampleRowData( double t );                  // the same, with slowly varying inputs, G-forces, lap delta and gear

// Geometry from a slip overlay config section (cg_to_front_axle_m, cg_to_rear_axle_m, steering_ratio)
SlipGeom    readSlipGeom( const std::string& section );

// Runtime. Inactive (no socket, no log) while General.team_key is empty.
void        team_init();                                // (re)reads General.team_*; call at startup and on config change
void        team_tick( ConnectionStatus status, const std::string& version );   // once per main loop iteration, after ir_tick(); sends this app's version
void        team_shutdown();
bool        localRowData( RowData& out );               // the user's own data straight from iRacing; false unless on track
LapPos      team_myLapPos();                            // the user's own position, invalid when iRacing has none
RowSource   team_row( const std::string& name, const LapPos& mine, RowData& data, SlipGeom& geom );  // rowSource() for this driver, lined up if possible; my own name is always live, an empty one None
std::vector<std::pair<std::string,const Lap*>> team_lastLaps( const std::string& track );   // teammates with a complete lap there, by name; good until the next team_tick()
std::vector<std::pair<std::string,const Lap*>> team_newLaps();   // takeNewLaps(); good until the next team_tick()
std::vector<std::string> team_names();                  // heard from this session, plus my own name; sorted
std::vector<std::string> team_outdated( const std::string& version );   // outdatedPeers() for this app's version
std::string team_myName();                              // name sent to teammates, or empty while unknown
bool        team_isSetUp();                             // General.team_key is set
std::string team_cantShare();                           // why no layout can be shared now, for the user, or empty
bool        team_share( const PortableLayout& layout ); // sends it to everyone online, in place of the one before. False if team_cantShare().
std::string team_shareLine();                           // who has it, for the user, or empty
const std::vector<Offer>& team_offers();                // what teammates shared, one each; good until the next team_tick()
bool        team_takeOffer( const std::string& from, uint64_t id, Offer& out );     // removes it. False, without a change, if it is gone.
std::string team_teammateName();                        // teammate driving right now (never this PC's own echo), or empty
