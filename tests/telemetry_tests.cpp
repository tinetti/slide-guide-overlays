// Assert-based tests for the team telemetry codec, the management window messages, the rows and their
// layout, the stacks of panels, the saved layouts and their files, the zoom, the clock, reference laps, recorded sessions, corners, the side of the reference, the VR slots and layer setup, updates, and the config lists. Exit code 0 = all passed.

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../Clock.h"
#include "../Config.h"
#include "../Bell.h"
#include "../CornerDisplay.h"
#include "../SideDisplay.h"
#include "../Corners.h"
#include "../DriverStrip.h"
#include "../Garage61File.h"
#include "../Gear.h"
#include "../IbtFile.h"
#include "../Incidents.h"
#include "../LapImport.h"
#include "../LapTrace.h"
#include "../Layout.h"
#include "../LayoutFile.h"
#include "../Layouts.h"
#include "../OptimumLap.h"
#include "../PanelMessages.h"
#include "../ReferenceLap.h"
#include "../Rows.h"
#include "../SessionLog.h"
#include "../SidePosition.h"
#include "../StackLayout.h"
#include "../StackShape.h"
#include "../TeamTelemetry.h"
#include "../Update.h"
#include "../VrLayerSetup.h"
#include "../VrShared.h"
#include "../WindowSize.h"
#include "../Zoom.h"
#include "../TextSize.h"
#include "../Opacity.h"
#include "../irsdk/irsdk_defines.h"
#include "../picojson.h"

static int g_failures = 0;
#define CHECK(cond) do { if( !(cond) ) { printf( "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond ); g_failures++; } } while(0)

static const std::string KEY = "team-relay-test-key-v1";

static std::vector<uint8_t> unhex( const std::string& s )
{
    std::vector<uint8_t> out;
    for( size_t i = 0; i + 1 < s.size(); i += 2 )
        out.push_back( (uint8_t)strtoul( s.substr(i,2).c_str(), NULL, 16 ) );
    return out;
}

static bool decodeStr( const std::string& d, const std::string& key, Packet& out )
{
    return decodeDatagram( (const uint8_t*)d.data(), d.size(), key, out );
}

// A datagram with a valid MAC over an arbitrary body
static std::string signedBody( const std::string& body, const std::string& key = KEY )
{
    uint8_t tag[32];
    hmacSha256( key, (const uint8_t*)body.data(), body.size(), tag );
    return std::string( (const char*)tag, 32 ) + body;
}

static Packet sample()
{
    Packet p;
    p.name = "Jane Doe";
    p.driving = true;
    p.seq = 42;
    p.ts = 123456789;
    p.data.slip.vx = 41.25f; p.data.slip.vy = -0.75f; p.data.slip.yawRate = 0.5f; p.data.slip.steer = 0.25f;
    p.geom.cgToFront = 1.25f; p.geom.cgToRear = 1.5f; p.geom.steeringRatio = 12.0f;
    return p;
}

static void test_hmac_vector()
{
    std::ifstream f( TESTDATA_DIR "/hmac_vector.txt" );
    CHECK( f.good() );
    std::string line, key, body, mac;
    while( std::getline( f, line ) )
    {
        if( !line.empty() && line.back() == '\r' ) line.pop_back();
        if( line.rfind( "key=", 0 ) == 0 ) key = line.substr( 4 );
        if( line.rfind( "body=", 0 ) == 0 ) body = line.substr( 5 );
        if( line.rfind( "mac=", 0 ) == 0 ) mac = line.substr( 4 );
    }
    const std::vector<uint8_t> k = unhex( key ), b = unhex( body ), m = unhex( mac );
    CHECK( k.size() == 22 && m.size() == 32 && !b.empty() );
    const std::string keyStr( k.begin(), k.end() );
    CHECK( keyStr == KEY );

    uint8_t tag[32] = {};
    CHECK( hmacSha256( keyStr, b.data(), b.size(), tag ) );
    CHECK( m.size() == 32 && memcmp( tag, m.data(), 32 ) == 0 );

    std::vector<uint8_t> dgram( m );
    dgram.insert( dgram.end(), b.begin(), b.end() );
    Packet p;
    CHECK( decodeDatagram( dgram.data(), dgram.size(), keyStr, p ) );
    CHECK( p.name == "Jane Doe" && p.driving && !p.echo && p.seq == 42 && p.ts == 123456789 );
    CHECK( p.data.slip.vx == 41.2f && p.data.slip.vy == -0.8f && p.data.slip.yawRate == 0.12f && p.data.slip.steer == 0.31f );
    CHECK( p.geom.cgToFront == 1.3f && p.geom.cgToRear == 1.4f && p.geom.steeringRatio == 14.0f );
}

static void test_roundtrip()
{
    Packet in = sample(), out;
    const std::string d = encodePacket( in, KEY );
    CHECK( d.size() > 32 && d.size() <= TEAM_MAX_DATAGRAM );
    CHECK( decodeStr( d, KEY, out ) );
    CHECK( out.name == in.name && out.driving == in.driving && !out.echo && out.seq == in.seq && out.ts == in.ts );
    CHECK( out.data.slip.vx == in.data.slip.vx && out.data.slip.vy == in.data.slip.vy && out.data.slip.yawRate == in.data.slip.yawRate && out.data.slip.steer == in.data.slip.steer );
    CHECK( out.geom.cgToFront == in.geom.cgToFront && out.geom.cgToRear == in.geom.cgToRear && out.geom.steeringRatio == in.geom.steeringRatio );

    // Not driving
    in.driving = false;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && !out.driving );

    // Echo (as the relay sends it)
    Packet echo;
    CHECK( decodeStr( signedBody( "{\"v\":1,\"echo\":true,\"name\":\"A\",\"seq\":5,\"ts\":77}" ), KEY, echo ) );
    CHECK( echo.echo && echo.name == "A" && echo.seq == 5 && echo.ts == 77 );

    // Non-finite values must not break encoding
    in = sample();
    in.data.slip.vx = NAN;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && out.data.slip.vx == 0 );
}

static void test_reject()
{
    const std::string good = encodePacket( sample(), KEY );
    Packet out;
    CHECK( decodeStr( good, KEY, out ) );

    // Flipped byte anywhere (tag or body)
    for( size_t i = 0; i < good.size(); ++i )
    {
        std::string bad = good;
        bad[i] ^= 0x01;
        CHECK( !decodeStr( bad, KEY, out ) );
    }

    CHECK( !decodeStr( good, "wrong-key", out ) );

    // Every truncation
    for( size_t n = 0; n < good.size(); ++n )
        CHECK( !decodeDatagram( (const uint8_t*)good.data(), n, KEY, out ) );

    // Oversized
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"pad\":\"" + std::string( 1200, 'x' ) + "\"}" ), KEY, out ) );

    const std::string slipGeom = ",\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                 ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}";
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );  // control: valid

    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1" + slipGeom ), KEY, out ) );          // malformed JSON
    CHECK( !decodeStr( signedBody( "[1,2,3]" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":2,\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"name\":\"A\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"" + std::string( 33, 'a' ) + "\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"" + std::string( 32, 'a' ) + "\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( decodeStr( signedBody( "{\"v\":1,\"name\":\"\xc3\xa9\xc3\xa9\",\"seq\":1" + slipGeom + "}" ), KEY, out ) );  // 2 chars, 4 bytes
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":7,\"seq\":1" + slipGeom + "}" ), KEY, out ) );
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\"" + slipGeom + "}" ), KEY, out ) );                // missing seq
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}" ), KEY, out ) );  // missing slip
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}}" ), KEY, out ) );  // missing geom
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"slip\":{\"VelocityX\":\"1\",\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                   ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}" ), KEY, out ) );  // non-numeric slip field
}

static void test_replay()
{
    PeerTable peers;
    Packet p = sample();

    p.seq = 5;
    CHECK( peerAccept( peers, p, 100.0 ) );     // new peer
    CHECK( !peerAccept( peers, p, 100.1 ) );    // equal
    p.seq = 4;
    CHECK( !peerAccept( peers, p, 100.2 ) );    // lower
    p.seq = 6;
    CHECK( peerAccept( peers, p, 100.3 ) );     // higher
    CHECK( peers["Jane Doe"].last.seq == 6 && peers["Jane Doe"].lastSeen == 100.3 );

    p.seq = 1;                                  // replay, even after 10 s silence
    CHECK( !peerAccept( peers, p, 105.0 ) );
    CHECK( !peerAccept( peers, p, 110.3 ) );
    p.seq = 1766000000000ULL;                   // app restarted: seq seeded from wall-clock ms
    CHECK( peerAccept( peers, p, 110.3 ) );

    Packet q = sample();
    q.name = "Other";
    q.seq = 1;
    CHECK( peerAccept( peers, q, 110.4 ) );     // independent per name

    // Driving teammate: newest driving peer seen within 1 s
    CHECK( drivingPeer( peers, 110.5 ) == &peers["Other"] );
    CHECK( drivingPeer( peers, 111.35 ) == &peers["Other"] );
    CHECK( drivingPeer( peers, 111.5 ) == NULL );  // stale -> neutral
    q.seq = 2;
    q.driving = false;
    CHECK( peerAccept( peers, q, 110.6 ) );
    CHECK( drivingPeer( peers, 110.7 ) == &peers["Jane Doe"] );
}

static void test_echo_accept()
{
    std::deque<Packet> sent;
    for( uint64_t seq = 1; seq <= 4; ++seq )
    {
        Packet p = sample();
        p.seq = seq;
        p.data.slip.vx = (float)seq;
        sent.push_back( p );
    }
    Peer self;
    Packet echo;
    echo.echo = true;

    echo.seq = 2;                                           // echo 1 was lost
    CHECK( echoAccept( sent, echo, self, 10.0 ) );
    CHECK( self.last.seq == 2 && self.last.data.slip.vx == 2.0f && self.last.driving && self.lastSeen == 10.0 );
    CHECK( sent.size() == 2 );

    echo.seq = 1;                                           // late
    CHECK( !echoAccept( sent, echo, self, 10.1 ) );
    echo.seq = 2;                                           // duplicate
    CHECK( !echoAccept( sent, echo, self, 10.1 ) );
    CHECK( self.last.seq == 2 && self.lastSeen == 10.0 && sent.size() == 2 );

    echo.seq = 4;
    CHECK( echoAccept( sent, echo, self, 10.2 ) );
    CHECK( self.last.data.slip.vx == 4.0f && sent.empty() );
    CHECK( !echoAccept( sent, echo, self, 10.3 ) );         // nothing outstanding
}

static void test_precision_and_big_seq()
{
    Packet in = sample();
    in.seq = 9007199254740991ULL;  // 2^53 - 1, the largest seq a JSON double carries exactly
    in.data.slip.vx = 12.345678f; in.data.slip.yawRate = -0.0123456f; in.data.slip.steer = 1.2345678f;
    in.geom.cgToFront = 1.23456f; in.geom.steeringRatio = 13.579f;
    Packet out;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) );
    CHECK( out.seq == in.seq );
    CHECK( out.data.slip.vx == in.data.slip.vx && out.data.slip.yawRate == in.data.slip.yawRate && out.data.slip.steer == in.data.slip.steer );
    CHECK( out.geom.cgToFront == in.geom.cgToFront && out.geom.steeringRatio == in.geom.steeringRatio );
    CHECK( picojson::value( 0.123 ).serialize() == "0.12" );  // config.json formatting unchanged
}

static void test_my_name()
{
    CHECK( teamMyName( "Nick", "Jane Doe", "Old Name", 7 ) == "Nick" );
    CHECK( teamMyName( "", "Jane Doe", "Old Name", 7 ) == "Jane Doe" );
    CHECK( teamMyName( "", "", "Old Name", 7 ) == "Old Name" );        // not listed as a driver
    CHECK( teamMyName( "", "", "Old Name", 0 ) == "Old Name" );        // iRacing isn't running
    CHECK( teamMyName( "", "", "", 7 ) == "User 7" );
    CHECK( teamMyName( "", "", "", 0 ).empty() );
    CHECK( teamMyName( std::string( 40, 'a' ), "", "", 0 ) == std::string( 32, 'a' ) );
    CHECK( teamMyName( "", "", std::string( 40, 'a' ), 0 ) == std::string( 32, 'a' ) );   // edited by hand
}

static void test_wire_name()
{
    CHECK( teamWireName( "Jane Doe" ) == "Jane Doe" );
    CHECK( teamWireName( "Ren\xe9 M\xfcller" ) == "Ren\xc3\xa9 M\xc3\xbcller" );          // CP-1252 -> UTF-8
    const std::string n = teamWireName( std::string( 31, 'a' ) + "\xe9\xe9" );         // 33 chars
    CHECK( n == std::string( 31, 'a' ) + "\xc3\xa9" );                                 // cut at 32 chars, never mid-sequence
    CHECK( cp1252ToUtf8( std::string( 40, 'a' ) + "\xfc" ) == std::string( 40, 'a' ) + "\xc3\xbc" );  // not cut
    CHECK( cp1252ToUtf8( "" ).empty() );
}

static void test_p95()
{
    std::vector<float> v;
    for( int i = 100; i >= 1; --i )
        v.push_back( (float)i );
    CHECK( p95( v ) == 95.0f );
    CHECK( p95( std::vector<float>() ) < 0 );
    CHECK( p95( std::vector<float>{ 7.0f } ) == 7.0f );
    CHECK( p95( std::vector<float>( 20, 3.0f ) ) == 3.0f );
    std::vector<float> w( 19, 1.0f );
    w.push_back( 500.0f );                     // 1 outlier in 20 sits exactly at p100
    CHECK( p95( w ) == 1.0f );
}

static void test_panel_command()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":true}", c ) );
    CHECK( c.type == PanelCommand::Toggle && c.overlay == "OverlaySlipAngleFrontRear" && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":false}", c ) );
    CHECK( c.type == PanelCommand::Toggle && c.overlay == "OverlaySlipAngleFrontRear" && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"exit\"}", c ) && c.type == PanelCommand::Exit );
    CHECK( parsePanelCommand( "{\"cmd\":\"checkUpdate\"}", c ) && c.type == PanelCommand::CheckUpdate );
    CHECK( parsePanelCommand( "{\"cmd\":\"installUpdate\",\"version\":\"2026.12.28\"}", c ) && c.type == PanelCommand::InstallUpdate && c.text == "2026.12.28" );
    CHECK( !parsePanelCommand( "{\"cmd\":\"installUpdate\"}", c ) && !parsePanelCommand( "{\"cmd\":\"installUpdate\",\"version\":\"\"}", c ) && !parsePanelCommand( "{\"cmd\":\"installUpdate\",\"version\":2026}", c ) );
    CHECK( parsePanelCommand( "{\"cmd\":\"moveResize\",\"on\":true}", c ) && c.type == PanelCommand::MoveResize && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"moveResize\",\"on\":false}", c ) && c.type == PanelCommand::MoveResize && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"monitors\",\"on\":true}", c ) && c.type == PanelCommand::Monitors && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"monitors\",\"on\":false}", c ) && c.type == PanelCommand::Monitors && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vr\",\"on\":true}", c ) && c.type == PanelCommand::Vr && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vr\",\"on\":false}", c ) && c.type == PanelCommand::Vr && !c.on );

    CHECK( parsePanelCommand( "{\"cmd\":\"changingPedals\",\"on\":true}", c ) && c.type == PanelCommand::ChangingPedals && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"changingPedals\",\"on\":false}", c ) && c.type == PanelCommand::ChangingPedals && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vrLayer\",\"install\":true}", c ) && c.type == PanelCommand::VrLayer && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"vrLayer\",\"install\":false}", c ) && c.type == PanelCommand::VrLayer && !c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"duration\",\"value\":12.5}", c ) && c.type == PanelCommand::Duration && c.seconds == 12.5f );
    CHECK( parsePanelCommand( "{\"cmd\":\"duration\",\"value\":1}", c ) && c.seconds == 1.0f );
    CHECK( parsePanelCommand( "{\"cmd\":\"duration\",\"value\":120}", c ) && c.seconds == 120.0f );

    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"J\xc3\xb6rg\"}", c ) && c.type == PanelCommand::TeamName && c.text == "J\xc3\xb6rg" );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"  A \\\"B\\\" \"}", c ) && c.text == "A \"B\"" );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"\"}", c ) && c.text.empty() );
    CHECK( parsePanelCommand( "{\"cmd\":\"teamName\",\"value\":\"   \"}", c ) && c.text.empty() );

    const std::string key = "0123456789abcdefABCDEF0123456789abcdef0123456789abcdef0123456789";
    const auto teamKey = []( const std::string& value ) { return "{\"cmd\":\"teamKey\",\"value\":\"" + value + "\"}"; };
    CHECK( parsePanelCommand( teamKey( key ), c ) && c.type == PanelCommand::TeamKey && c.text == key );
    CHECK( parsePanelCommand( teamKey( " \\t" + key + "\\r\\n" ), c ) && c.text == key );
    for( const std::string& bad : { std::string(), std::string( "  " ), key.substr( 1 ), key + "0", key.substr( 1 ) + "g", key.substr( 0, 32 ) + " " + key.substr( 33 ), key.substr( 2 ) + "\xc3\xb6" } )
        CHECK( !parsePanelCommand( teamKey( bad ), c ) );
    CHECK( !parsePanelCommand( "{\"cmd\":\"teamKey\"}", c ) && !parsePanelCommand( "{\"cmd\":\"teamKey\",\"value\":7}", c ) );

    // A mistyped key is still nearly the key
    CHECK( loggedCommand( teamKey( key.substr( 1 ) ) ).find( key.substr( 1, 8 ) ) == std::string::npos );
    CHECK( loggedCommand( "{\"value\":\"" + key + "\",\"cmd\":\"teamKey\"" ).find( key.substr( 0, 8 ) ) == std::string::npos );
    CHECK( loggedCommand( "{\"cmd\":\"format\"}" ) == "{\"cmd\":\"format\"}" );
    CHECK( loggedCommand( std::string( 300, 'x' ) ) == std::string( 200, 'x' ) );

    for( const char* bad : {
        "", "{", "[]", "\"exit\"", "null", "{}", "{\"cmd\":\"exit\"", "{\"cmd\":\"exit\"} x",
        "{\"cmd\":7}",
        "{\"cmd\":\"format\"}",
        "{\"cmd\":\"toggle\"}",
        "{\"cmd\":\"monitors\"}",
        "{\"cmd\":\"changingPedals\"}",
        "{\"cmd\":\"changingPedals\",\"on\":1}",
        "{\"cmd\":\"monitors\",\"on\":1}",
        "{\"cmd\":\"toggle\",\"on\":true}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\"}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":\"yes\"}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlaySlipAngleFrontRear\",\"on\":1}",
        "{\"cmd\":\"toggle\",\"overlay\":\"General\",\"on\":true}",
        "{\"cmd\":\"toggle\",\"overlay\":\"OverlayMadeUp\",\"on\":true}",
        // Of versions with four fixed places
        "{\"cmd\":\"place\",\"place\":\"above1\",\"graph\":\"brake\",\"who\":\"mate\",\"name\":\"Pauly\"}",
        "{\"cmd\":\"place\",\"place\":\"above1\",\"graph\":\"off\"}",
        "{\"cmd\":\"lineUp\",\"place\":\"above1\",\"on\":true}",
        // Of versions with one graph in each panel
        "{\"cmd\":\"lineUp\",\"panel\":3,\"on\":true}",
        "{\"cmd\":\"setPanel\",\"panel\":3,\"graph\":\"brake\",\"who\":\"me\"}",
        "{\"cmd\":\"setPanel\",\"panel\":3,\"graph\":\"brake\",\"who\":\"mate\",\"name\":\"Pauly\"}",
        "{\"cmd\":\"useLap\"}",
        "{\"cmd\":\"useLap\",\"from\":\"\"}",
        "{\"cmd\":\"useLap\",\"from\":\"saved\"}",
        "{\"cmd\":\"useLap\",\"from\":7}",
        "{\"cmd\":\"useLap\",\"name\":\"Pauly\"}",
        "{\"cmd\":\"useLap\",\"from\":\"teammate\"}",
        "{\"cmd\":\"useLap\",\"from\":\"teammate\",\"name\":\"\"}",
        "{\"cmd\":\"useLap\",\"from\":\"teammate\",\"name\":7}",
        "{\"cmd\":\"useImported\"}",
        "{\"cmd\":\"useImported\",\"import\":1}",
        "{\"cmd\":\"useImported\",\"lap\":0}",
        "{\"cmd\":\"useImported\",\"import\":1,\"lap\":-1}",
        "{\"cmd\":\"useImported\",\"import\":1,\"lap\":0.5}",
        "{\"cmd\":\"useImported\",\"import\":1,\"lap\":1e9}",
        "{\"cmd\":\"useImported\",\"import\":\"1\",\"lap\":0}",
        "{\"cmd\":\"useImported\",\"import\":1,\"lap\":0,\"session\":7}",
        "{\"cmd\":\"useImported\",\"import\":1,\"lap\":0,\"session\":null}",
        "{\"cmd\":\"stack\",\"name\":\"Pauly\",\"pos\":\"below\"}",
        "{\"cmd\":\"toggle\",\"overlay\":[\"OverlaySlipAngleFrontRear\"],\"on\":true}",
        "{\"cmd\":\"moveResize\"}",
        "{\"cmd\":\"moveResize\",\"on\":1}",
        "{\"cmd\":\"vr\",\"on\":\"true\"}",
        "{\"cmd\":\"vrLayer\"}",
        "{\"cmd\":\"vrLayer\",\"install\":1}",
        "{\"cmd\":\"vrLayer\",\"install\":\"true\"}",
        "{\"cmd\":\"vrLayer\",\"on\":true}",
        "{\"cmd\":\"duration\"}",
        "{\"cmd\":\"duration\",\"value\":0.99}",
        "{\"cmd\":\"duration\",\"value\":120.1}",
        "{\"cmd\":\"duration\",\"value\":-1}",
        "{\"cmd\":\"duration\",\"value\":\"1\"}",
        "{\"cmd\":\"duration\",\"value\":1e999}",
        "{\"cmd\":\"teamName\"}",
        "{\"cmd\":\"teamName\",\"value\":7}" } )
    {
        PanelCommand out;
        out.overlay = "untouched";
        const bool ok = parsePanelCommand( bad, out );
        CHECK( !ok && out.overlay == "untouched" );
        if( ok )
            printf( "  accepted: %s\n", bad );
    }
}

// A layout with these panels in each stack, made as the window does it
static Layout panelLayout( const std::vector<std::vector<Metric>>& stacks )
{
    Layout l;
    for( const std::vector<Metric>& metrics : stacks )
        for( size_t i = 0; i < metrics.size(); ++i )
            CHECK( i == 0 ? addStack( l, metrics[i], 1920, 1080 ) : addPanel( l, l.stacks.back().panels.back().id, false, metrics[i] ) );
    return l;
}

// A panel's metrics as "slip me, brake mate1 / speed reference"
static std::string metricsText( const Panel& p )
{
    std::string text;
    const auto add = [&]( const std::vector<Metric>& metrics, const char* before )
    {
        for( const Metric& m : metrics )
        {
            text += before + m.graph + " " + m.who;
            before = ", ";
        }
    };
    add( p.front, "" );
    add( p.back, " / " );
    add( p.above, " above " );
    add( p.below, " below " );
    return text;
}

static void test_panel_state()
{
    PanelState s;
    s.iracing = "driving";
    s.teamSetUp = true;
    s.teammate = "J\xc3\xb6rg \"<b>\\";
    s.outdated = { "Ann", s.teammate };
    s.moveResize = true;
    s.vr = true;
    s.monitors = false;
    s.changingPedals = false;
    s.vrLayerInstalled = true;
    s.vrLayerStatus = "restart";
    s.duration = 12.5f;
    s.zoomScreen = 75;
    s.zoomVr = 130;
    s.textScreen = 150;
    s.textVr = 50;
    s.opacity = 60;
    s.gearTint = 0;
    s.slipFill = 40;
    s.border = 25;
    s.cornerSize = 250;
    s.showText = false;
    s.cornerRules.offMs = 450;
    s.corners = 17;
    s.needRestart = { "cornerList", "cornerMarkerLeft" };
    s.markerAtBrake = true;
    s.flashMs = 400;
    s.cornerBell = false;
    s.bellVolume = 40;
    s.teamName = "Zo\xc3\xab \"Z\"";
    s.overlays = { { "OverlaySlipAngleFrontRear", true }, { "OverlayMadeUp", false } };
    s.layout = panelLayout( { { { "brake", "mate2" }, { "speed", "me" } } } );
    CHECK( setMate( s.layout, 1, "Ann & \"<b>\\" ) );
    CHECK( dropMetric( s.layout, { "slip", "reference" }, 0, DropAt::Back, 2, 1920, 1080 ) == DropResult::Done );
    CHECK( dropMetric( s.layout, { "cornerDelta", "me" }, 0, DropAt::StripAbove, 1, 1920, 1080 ) == DropResult::Done );
    CHECK( dropMetric( s.layout, { "gear", "mate2" }, 0, DropAt::StripBelow, 1, 1920, 1080 ) == DropResult::Done );
    s.people = { { "Ann & \"<b>\\", "Ann & \"<b>\\" }, { "Zo\xc3\xab", "Zo\xc3\xab (relay)" } };
    s.reference = "Zo\xc3\xab \"<b>\\ 1:46.8";
    s.preset = "sessionOptimum";
    s.presets = { { "saved", "Saved lap: Zo\xc3\xab \"<b>\\", "1:46.8", "" }, { "mateOptimum", "Zo\xc3\xab \"<b>\\'s optimum", "", "Zo\xc3\xab \"<b>\\" } };
    s.presetMate = "Zo\xc3\xab \"<b>\\";
    s.heardFromMate = true;

    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() && v.is<picojson::object>() );
    CHECK( v.get( "iracing" ).get<std::string>() == "driving" );
    CHECK( v.get( "teamSetUp" ).get<bool>() );
    CHECK( v.get( "teammate" ).get<std::string>() == s.teammate );
    CHECK( v.contains( "outdated" ) && v.get( "outdated" ).is<picojson::array>() );
    if( v.contains( "outdated" ) )
    {
        const picojson::array outdated = v.get( "outdated" ).get<picojson::array>();
        CHECK( outdated.size() == 2 && outdated[0].get<std::string>() == "Ann" && outdated[1].get<std::string>() == s.teammate );
    }
    CHECK( v.get( "moveResize" ).get<bool>() );
    CHECK( v.get( "vr" ).get<bool>() );
    CHECK( v.contains( "monitors" ) && !v.get( "monitors" ).get<bool>() );
    CHECK( v.contains( "vrLayer" ) && v.get( "vrLayer" ).contains( "installed" ) && v.get( "vrLayer" ).get( "installed" ).get<bool>() );
    CHECK( v.contains( "vrLayer" ) && v.get( "vrLayer" ).contains( "status" ) && v.get( "vrLayer" ).get( "status" ).get<std::string>() == "restart" );
    CHECK( v.contains( "changingPedals" ) && !v.get( "changingPedals" ).get<bool>() );
    CHECK( v.get( "duration" ).get<double>() == 12.5 );
    CHECK( v.get( "zoomScreen" ).get<double>() == 75 && v.get( "zoomVr" ).get<double>() == 130 );
    CHECK( v.get( "textScreen" ).get<double>() == 150 && v.get( "textVr" ).get<double>() == 50 );
    CHECK( v.get( "opacity" ).get<double>() == 60 && v.get( "gearTint" ).get<double>() == 0 && v.get( "slipFill" ).get<double>() == 40 && v.get( "border" ).get<double>() == 25 );
    CHECK( v.contains( "cornerSize" ) && v.get( "cornerSize" ).get<double>() == 250 );
    CHECK( !v.contains( "sideSize" ) );
    CHECK( v.contains( "showText" ) && !v.get( "showText" ).get<bool>() );
    CHECK( v.contains( "cornerRules" ) && v.get( "cornerRules" ).serialize() == R"({"border":30,"full":1000,"off":450})" );
    CHECK( v.contains( "corners" ) && v.get( "corners" ).serialize() == "17" );
    CHECK( v.contains( "needRestart" ) && v.get( "needRestart" ).serialize() == R"(["cornerList","cornerMarkerLeft"])" );
    CHECK( v.contains( "cornerMarkerAt" ) && v.get( "cornerMarkerAt" ).get<std::string>() == "brake" );
    CHECK( v.contains( "cornerFlash" ) && v.get( "cornerFlash" ).serialize() == "400" );
    CHECK( v.contains( "cornerBell" ) && !v.get( "cornerBell" ).get<bool>() && PanelState().cornerBell );
    CHECK( v.contains( "bellVolume" ) && v.get( "bellVolume" ).serialize() == "40" && PanelState().bellVolume == 50 );
    CHECK( v.get( "teamName" ).get<std::string>() == s.teamName );
    CHECK( v.get( "reference" ).get<std::string>() == s.reference );
    CHECK( v.contains( "preset" ) && v.get( "preset" ).get<std::string>() == "sessionOptimum" );
    CHECK( v.contains( "presetMate" ) && v.get( "presetMate" ).get<std::string>() == s.presetMate );
    CHECK( v.contains( "presets" ) && v.get( "presets" ).is<picojson::array>() );
    if( v.contains( "presets" ) )
    {
        const picojson::array presets = v.get( "presets" ).get<picojson::array>();
        CHECK( presets.size() == 2 );
        for( size_t i = 0; i < presets.size() && i < 2; ++i )
            CHECK( presets[i].get( "id" ).get<std::string>() == s.presets[i].id && presets[i].get( "label" ).get<std::string>() == s.presets[i].label &&
                   presets[i].get( "time" ).get<std::string>() == s.presets[i].time && presets[i].get( "name" ).get<std::string>() == s.presets[i].name );
    }
    CHECK( v.get( "overlays" ).get( "OverlaySlipAngleFrontRear" ).get<bool>() );
    CHECK( !v.get( "overlays" ).get( "OverlayMadeUp" ).get<bool>() );
    const picojson::array stacks = v.get( "stacks" ).get<picojson::array>();
    CHECK( stacks.size() == 1 && stacks[0].get( "id" ).get<double>() == 1 && stacks[0].get( "canAdd" ).get<bool>() );
    const picojson::array panels = stacks[0].get( "panels" ).get<picojson::array>();
    CHECK( panels.size() == 2 );
    for( size_t i = 0; i < panels.size(); ++i )
    {
        const Panel& p = s.layout.stacks[0].panels[i];
        CHECK( panels[i].get( "id" ).get<double>() == p.id );
        const std::pair<const char*, const std::vector<Metric>*> lists[] = { { "front", &p.front }, { "back", &p.back }, { "above", &p.above }, { "below", &p.below } };
        for( const auto& list : lists )
        {
            const picojson::array metrics = panels[i].get( list.first ).get<picojson::array>();
            const std::vector<Metric>& want = *list.second;
            CHECK( metrics.size() == want.size() );
            for( size_t k = 0; k < metrics.size() && k < want.size(); ++k )
                CHECK( metrics[k].get( "graph" ).get<std::string>() == want[k].graph && metrics[k].get( "who" ).get<std::string>() == want[k].who );
        }
        CHECK( panels[i].get<picojson::object>().size() == 5 );
    }
    CHECK( v.get( "canAddStack" ).get<bool>() );
    const picojson::array mates = v.get( "mates" ).get<picojson::array>();
    CHECK( mates.size() == 2 && mates[0].get<std::string>().empty() && mates[1].get<std::string>() == s.layout.mates[1] );
    const picojson::array people = v.get( "people" ).get<picojson::array>();
    CHECK( people.size() == 2 && people[1].get( "name" ).get<std::string>() == "Zo\xc3\xab" && people[1].get( "label" ).get<std::string>() == "Zo\xc3\xab (relay)" );
    CHECK( v.get( "heardFromMate" ).get<bool>() );
    CHECK( !heardFromMate( {}, "Own" ) && !heardFromMate( { "Own" }, "Own" ) && heardFromMate( { "Own", "Ann" }, "Own" ) );
    CHECK( v.get( "import" ).get( "status" ).get<std::string>().empty() && v.get( "import" ).get( "laps" ).get<picojson::array>().empty() );
    CHECK( v.get<picojson::object>().size() == 46 );  // nothing else, in particular no team key
}

// Whether panels and stacks can be added, with no stacks, one, a full one and as many as there can be
static void test_panel_state_limits()
{
    const Metric me = { "slip", "me" };
    const auto state = [&]( const std::vector<std::vector<Metric>>& stacks )
    {
        PanelState s;
        s.layout = panelLayout( stacks );
        picojson::value v;
        CHECK( picojson::parse( v, panelStateJson( s ) ).empty() );
        std::string text = v.get( "canAddStack" ).get<bool>() ? "+" : "-";
        for( const picojson::value& stack : v.get( "stacks" ).get<picojson::array>() )
            text += std::to_string( stack.get( "panels" ).get<picojson::array>().size() ) + ( stack.get( "canAdd" ).get<bool>() ? "+" : "-" );
        return text;
    };
    CHECK( state( {} ) == "+" );
    CHECK( state( { { me } } ) == "+1+" );
    CHECK( state( { { me, me, me, me }, { me, me, me, me, me } } ) == "+4+5-" );
    CHECK( state( { { me }, { me, me, me, me, me }, { me }, { me } } ) == "-1+5-1+1+" );
}

static void test_people_entries()
{
    const auto entries = []( const std::vector<std::string>& names, const Layout& l, const std::string& myName )
    {
        std::string s;
        for( const PersonEntry& p : peopleEntries( names, l, myName ) )
            s += p.name + "=" + p.label + "|";
        return s;
    };
    const Layout none;
    CHECK( entries( {}, none, "" ) == "" );
    CHECK( entries( { "Pauly", "Austin" }, none, "" ) == "Austin=Austin|Pauly=Pauly|" );
    // Heard and in a slot, only in a slot, and the user, who comes last and is in the heard names too
    Layout l;
    CHECK( setMate( l, 0, "Pauly" ) && setMate( l, 1, "Gone" ) );
    CHECK( entries( { "Pauly", "Austin", "Own" }, l, "Own" ) == "Austin=Austin|Gone=Gone|Pauly=Pauly|Own=Own (relay)|" );
    CHECK( setMate( l, 0, "Own" ) );
    CHECK( entries( {}, l, "Own" ) == "Gone=Gone|Own=Own (relay)|" );
    // Names that the command would reject
    CHECK( entries( { "", std::string( 129, 'x' ), "Pauly" }, none, "" ) == "Pauly=Pauly|" );
}

static void test_graph_values()
{
    float v[3];
    const auto near1 = []( float a, float b ) { return fabsf( a - b ) < 1e-4f; };
    const auto one = [&]( const char* graph, const RowData& d ) { v[0] = -1; CHECK( graphValues( graph, d, v ) == 1 ); return v[0]; };

    struct Case { const char* graph; float RowData::*field; float lo, hi; };
    for( const Case& c : { Case{ "throttle", &RowData::throttle, 0, 1 }, Case{ "brake", &RowData::brake, 0, 1 }, Case{ "delta", &RowData::delta, 2, -2 } } )
    {
        RowData d;
        d.*c.field = c.lo;                    CHECK( near1( one( c.graph, d ), 0 ) );
        d.*c.field = (c.lo + c.hi) / 2;       CHECK( near1( one( c.graph, d ), 0.5f ) );
        d.*c.field = c.hi;                    CHECK( near1( one( c.graph, d ), 1 ) );
        d.*c.field = c.lo - (c.hi - c.lo);    CHECK( one( c.graph, d ) == 0 );
        d.*c.field = c.hi + (c.hi - c.lo);    CHECK( one( c.graph, d ) == 1 );
        d.*c.field = NAN;                     CHECK( isnan( one( c.graph, d ) ) );
    }

    const float rad = 3.14159265f / 180.0f;
    RowData d;
    CHECK( near1( one( "steering", d ), 0.5f ) && near1( one( "yaw", d ), 0.5f ) && one( "speed", d ) == 0 && isnan( one( "delta", d ) ) );
    d.slip.steer = 180 * rad;   CHECK( near1( one( "steering", d ), 1 ) );  // left is up
    d.slip.steer = -180 * rad;  CHECK( near1( one( "steering", d ), 0 ) );
    d.slip.steer = 400 * rad;   CHECK( one( "steering", d ) == 1 );
    d.slip.steer = -400 * rad;  CHECK( one( "steering", d ) == 0 );
    d.slip.yawRate = 60 * rad;  CHECK( near1( one( "yaw", d ), 1 ) );
    d.slip.yawRate = -60 * rad; CHECK( near1( one( "yaw", d ), 0 ) );
    d.slip.yawRate = 99 * rad;  CHECK( one( "yaw", d ) == 1 );
    d.slip.yawRate = -99 * rad; CHECK( one( "yaw", d ) == 0 );
    d.slip.vx = 3; d.slip.vy = -4;    CHECK( near1( one( "speed", d ), 5 / 89.4f ) );
    d.slip.vx = 0; d.slip.vy = 44.7f; CHECK( near1( one( "speed", d ), 0.5f ) );
    d.slip.vy = 89.4f;                CHECK( near1( one( "speed", d ), 1 ) );
    d.slip.vy = 500;                  CHECK( one( "speed", d ) == 1 );

    CHECK( graphValues( "g", d, v ) == 2 && near1( v[0], 0.5f ) && near1( v[1], 0.5f ) );
    d.lat = 3 * 9.81f; d.lon = -3 * 9.81f;
    CHECK( graphValues( "g", d, v ) == 2 && near1( v[0], 1 ) && near1( v[1], 0 ) );
    d.lat = -99; d.lon = 99;
    CHECK( graphValues( "g", d, v ) == 2 && v[0] == 0 && v[1] == 1 );

    d.throttle = 0.25f; d.brake = 0.75f; d.slip.steer = 90 * rad;
    CHECK( graphValues( "inputs", d, v ) == 3 && near1( v[0], 0.25f ) && near1( v[1], 0.75f ) && near1( v[2], 0.75f ) );

    CHECK( graphNeedsExtra( "brake" ) && graphNeedsExtra( "delta" ) && !graphNeedsExtra( "slip" ) && !graphNeedsExtra( "speed" ) && !graphNeedsExtra( "steering" ) && !graphNeedsExtra( "yaw" ) && !graphNeedsExtra( "cornerDelta" ) );

    for( const float shown : { 0.02f, 0.021f, 0.5f, 0.979f, 0.98f } )
        CHECK( pedalIsChanging( shown ) );
    for( const float hidden : { 0.0f, 0.019f, 0.981f, 1.0f, NAN } )
        CHECK( !pedalIsChanging( hidden ) );

    // The made-up driving moves every graph and stays on it
    for( const Graph& g : GRAPHS )
    {
        if( std::string( g.id ) == "slip" || std::string( g.id ) == "gear" || std::string( g.id ) == "cornerDelta" )
            continue;
        float a[3], b[3];
        const int n = graphValues( g.id, sampleRowData( 1.0 ), a );
        CHECK( graphValues( g.id, sampleRowData( 4.0 ), b ) == n );
        for( int i = 0; i < n; ++i )
            CHECK( a[i] > 0 && a[i] < 1 && b[i] > 0 && b[i] < 1 );
        CHECK( std::string( g.id ) == "speed" || fabsf( a[0] - b[0] ) > 0.01f );
    }
}

static Packet fullSample()
{
    Packet p = sample();
    p.data.extra = true;
    p.data.throttle = 0.8f; p.data.brake = 0.123456f; p.data.lat = 12.1f; p.data.lon = -3.4f; p.data.delta = -0.213f;
    p.lap.valid = true; p.lap.pct = 0.4312f; p.lap.track = "roadamerica 2026 full"; p.lap.lastLap = 129.241196f; p.lap.onPit = true;
    return p;
}

// Versions with the setting General.team_vars always sent "vars", mostly empty
static void test_packet_of_older_version()
{
    const Packet in = fullSample();
    const std::string now = encodePacket( in, KEY );
    CHECK( now.find( "vars" ) == std::string::npos );
    for( const char* vars : { "{}", "{\"Throttle\":0.98,\"CarIdxLap[3]\":4}", "{\"VelocityX\":\"x\"}", "[1]", "7" } )
    {
        const std::string old = signedBody( std::string( "{\"vars\":" ) + vars + "," + now.substr( 33 ) );
        Packet out;
        CHECK( decodeStr( old, KEY, out ) && out.driving && out.data.extra && out.lap.valid );
        CHECK( encodePacket( out, KEY ) == now );   // everything else was read as before
    }
}

static void test_packet_rows()
{
    Packet in = fullSample(), out;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) );
    CHECK( out.data.extra && out.data.throttle == in.data.throttle && out.data.brake == in.data.brake && out.data.lat == in.data.lat && out.data.lon == in.data.lon && out.data.delta == in.data.delta );
    CHECK( out.lap.valid && out.lap.pct == in.lap.pct && out.lap.track == in.lap.track && out.lap.lastLap == in.lap.lastLap && out.lap.onPit );

    // No valid delta: left out, not sent as 0
    in.data.delta = NAN;
    const std::string noDelta = encodePacket( in, KEY );
    CHECK( noDelta.find( "delta" ) == std::string::npos );
    CHECK( decodeStr( noDelta, KEY, out ) && out.data.extra && isnan( out.data.delta ) );

    // An older version, and someone who isn't driving
    CHECK( decodeStr( encodePacket( sample(), KEY ), KEY, out ) && !out.data.extra && !out.lap.valid && isnan( out.data.delta ) );
    in.driving = false;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && !out.data.extra && !out.lap.valid );

    // Whatever the new objects look like, the packet stays valid
    const auto with = [&]( const std::string& more )
    {
        const bool ok = decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"driving\":true,\"slip\":{\"VelocityX\":7,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                               ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}," + more + "}" ), KEY, out );
        CHECK( ok && out.data.slip.vx == 7.0f );
    };
    const std::map<std::string,std::string> inputs = { { "throttle", "0.5" }, { "brake", "0" }, { "lat", "1" }, { "lon", "2" }, { "delta", "0.5" } };
    const std::map<std::string,std::string> lap = { { "pct", "0.5" }, { "track", "\"spa\"" }, { "last", "90" }, { "pit", "true" } };
    const auto object = []( const char* name, std::map<std::string,std::string> fields, const std::string& key, const std::string& value )
    {
        if( value.empty() )
            fields.erase( key );
        else
            fields[key] = value;
        std::string s;
        for( const auto& kv : fields )
            s += ( s.empty() ? "" : "," ) + ( "\"" + kv.first + "\":" + kv.second );
        return "\"" + std::string( name ) + "\":{" + s + "}";
    };
    for( const char* junk : { "7", "[]", "{}", "null", "\"x\"" } )
    {
        with( std::string( "\"inputs\":" ) + junk + ",\"lap\":" + junk );
        CHECK( !out.data.extra && !out.lap.valid );
    }
    for( const char* key : { "throttle", "brake", "lat", "lon" } )
        for( const char* bad : { "", "\"1\"", "true", "null", "1e300" } )
        {
            with( object( "inputs", inputs, key, bad ) );
            CHECK( !out.data.extra );
        }
    for( const char* bad : { "", "\"1\"", "null", "1e300" } )
    {
        with( object( "inputs", inputs, "delta", bad ) );
        CHECK( out.data.extra && out.data.throttle == 0.5f && isnan( out.data.delta ) );
    }
    for( const char* bad : { "", "\"0.5\"", "null", "-0.01", "-1", "1.001", "1e300" } )
    {
        with( object( "lap", lap, "pct", bad ) );
        CHECK( !out.lap.valid );
    }
    for( const char* line : { "1", "0.99999999" } )  // which is 1 as a float
    {
        with( object( "lap", lap, "pct", line ) );
        CHECK( out.lap.valid && out.lap.pct < 1 && out.lap.pct > 0.9999999f );
    }
    for( const std::string& bad : { std::string(), std::string( "7" ), std::string( "\"\"" ), "\"" + std::string( 65, 'x' ) + "\"" } )
    {
        with( object( "lap", lap, "track", bad ) );
        CHECK( !out.lap.valid );
    }
    with( object( "lap", lap, "track", "\"" + std::string( 64, 'x' ) + "\"" ) );
    CHECK( out.lap.valid && out.lap.track.size() == 64 );
    with( object( "lap", lap, "pct", "0" ) );
    CHECK( out.lap.valid && out.lap.pct == 0 && out.lap.lastLap == 90 && out.lap.onPit );
    for( const char* bad : { "", "\"90\"", "-1", "1e300" } )
    {
        with( object( "lap", lap, "last", bad ) );
        CHECK( out.lap.valid && out.lap.lastLap == 0 );
    }
    for( const char* bad : { "", "1", "\"true\"" } )
    {
        with( object( "lap", lap, "pit", bad ) );
        CHECK( out.lap.valid && !out.lap.onPit );
    }

    // Slip and geometry are required, so a number that doesn't fit in a float rejects the packet
    const std::string whole = "{\"v\":1,\"name\":\"A\",\"seq\":1,\"driving\":true,\"slip\":{\"VelocityX\":71,\"VelocityY\":72,\"YawRate\":73,\"SteeringWheelAngle\":74}"
                              ",\"geom\":{\"cg_to_front_axle_m\":75,\"cg_to_rear_axle_m\":76,\"steering_ratio\":77}}";
    CHECK( decodeStr( signedBody( whole ), KEY, out ) );
    for( const char* number : { "71", "72", "73", "74", "75", "76", "77" } )
    {
        std::string bad = whole;
        bad.replace( bad.find( number ), 2, "1e300" );
        CHECK( !decodeStr( signedBody( bad ), KEY, out ) );
    }

    // picojson can't read this number at all: the packet is rejected, without an exception
    CHECK( !decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1e999}" ), KEY, out ) );
}

static void test_largest_packet()
{
    Packet in = fullSample();
    in.name.clear();
    for( int i = 0; i < 32; ++i )
        in.name += "\xf0\x9f\x98\x80";
    in.seq = 9007199254740991ULL;
    in.ts = 9007199254740991ULL;
    const float worst = -1.23456789e-30f;
    in.data.slip.vx = in.data.slip.vy = in.data.slip.yawRate = in.data.slip.steer = worst;
    in.geom.cgToFront = in.geom.cgToRear = in.geom.steeringRatio = worst;
    in.data.throttle = in.data.brake = in.data.lat = in.data.lon = in.data.delta = worst;
    in.data.heading = worst;
    in.data.gear = -1;
    in.lap.pct = 1.23456789e-30f; in.lap.lastLap = 1.23456789e+30f; in.lap.onPit = false;
    in.lap.track = in.lap.car = std::string( 64, '"' );  // each takes two bytes
    in.lap.incidents = MAX_INCIDENTS;
    in.app = "2026.12.27.999";

    Packet out;
    const std::string d = encodePacket( in, KEY );
    CHECK( d.size() <= TEAM_MAX_DATAGRAM );
    CHECK( decodeStr( d, KEY, out ) && out.data.extra && out.data.gear == -1 && out.data.heading == worst && out.lap.valid && out.lap.car == in.lap.car && out.lap.incidents == MAX_INCIDENTS && out.name == in.name && out.lap.track == in.lap.track && out.app == in.app );
}

// Expected values are worked out by hand, not with the app's formula. Left is positive, like in iRacing.
static void test_slip_angles()
{
    const auto isClose = []( const SlipAngles& a, float front, float rear ) { return fabsf( a.front - front ) < 0.001f && fabsf( a.rear - rear ) < 0.001f; };
    const SlipGeom g;   // 1.3 m, 1.4 m, 14
    const float deg = 3.14159265f / 180;

    CHECK( isClose( slipAngles( { 40, 0, 0, 0 }, g ), 0, 0 ) );
    CHECK( isClose( slipAngles( { 20, 2, 0, 0 }, g ), 5.7106f, 5.7106f ) );        // sliding: both axles, atan(2/20)
    CHECK( isClose( slipAngles( { 40, 0, 1, 0 }, g ), 1.8615f, -2.0045f ) );       // turning: atan(1.3/40), atan(-1.4/40)
    CHECK( isClose( slipAngles( { 40, 0, 0, 70 * deg }, g ), -5, 0 ) );            // steering: only the front, by the ratio
    CHECK( isClose( slipAngles( { 30, -1.5f, 0.5f, 0.6f }, { 1.1f, 1.6f, 12 } ), -4.6785f, -4.3841f ) );   // all of it, another car

    // Nothing up to 1 m/s in any direction, whatever the rest says
    CHECK( isClose( slipAngles( { 0, 0, 1, 1 }, g ), 0, 0 ) );
    CHECK( isClose( slipAngles( { 1, 0, 1, 1 }, g ), 0, 0 ) );
    CHECK( isClose( slipAngles( { 0, 1.01f, 0, 0 }, g ), 90, 90 ) );
    CHECK( isClose( slipAngles( { -2, 0, 0, 0 }, g ), 180, 180 ) );                // backwards
}

static void test_sample_slip()
{
    std::vector<float> fronts;
    for( double t : { 0.0, 1.0, 2.0, 5.0, 1e7 } )
    {
        const SlipInputs in = sampleSlipInputs( t );
        const SlipAngles slip = slipAngles( in, SlipGeom() );
        const float front = slip.front, rear = slip.rear;
        CHECK( in.vx == 40.0f );
        CHECK( isfinite( front ) && isfinite( rear ) );
        CHECK( fabsf( front ) <= 10.0f && fabsf( rear ) <= 10.0f );
        CHECK( fabsf( front - rear ) > 0.1f );
        for( float f : fronts )
            CHECK( fabsf( f - front ) > 0.01f );
        fronts.push_back( front );
    }
}

static bool sameRect( const RowRect& a, const RowRect& b )
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// Without strips. Panels above and below the anchor row, one of them can be negative
static StackSpan rowsSpan( int above, int below, int rowH ) { return { above * rowH, ( above + 1 + below ) * rowH }; }
static RowRect rowsWindow( RowRect row, int above, int below ) { return stackWindow( row, rowsSpan( above, below, row.h ) ); }
static RowRect rowOf( RowRect window, int above, int below, int least = MIN_ROW_HEIGHT )
{
    const int h = rowHeightFor( window.h, [&]( int rowH ) { return rowsSpan( above, below, rowH ).height; }, least );
    return stackRow( window, h, rowsSpan( above, below, h ) );
}

static void test_stack_window()
{
    const RowRect row = { 100, 300, 200, 120 };
    CHECK( sameRect( rowsWindow( row, 0, 0 ), row ) );
    CHECK( sameRect( rowsWindow( row, 1, 0 ), { 100, 180, 200, 240 } ) );
    CHECK( sameRect( rowsWindow( row, 0, 1 ), { 100, 300, 200, 240 } ) );
    CHECK( sameRect( rowsWindow( row, 2, 1 ), { 100, 60, 200, 480 } ) );
    for( int above = 0; above <= 3; ++above )
        for( int below = 0; below <= 3; ++below )
            CHECK( sameRect( rowOf( rowsWindow( row, above, below ), above, below ), row ) );

    CHECK( sameRect( rowOf( { 0, 0, 200, 302 }, 1, 1 ), { 0, 100, 200, 100 } ) );   // leftover pixels stay at the bottom
    CHECK( sameRect( rowOf( { 0, 0, 200, 60 }, 1, 1 ), { 0, 30, 200, 30 } ) );      // rows are at least 30 high
    CHECK( rowHeightFor( 0, []( int h ) { return h; }, 1 ) == 1 && rowHeightFor( -5, []( int h ) { return h; }, 30 ) == 30 );
}

static void test_panel_look()
{
    const float at[] = { 0.1f, 0.5f, 0.9f }, opacity[] = { 0.195f, 0.65f, 0.195f };
    const int n = (int)( sizeof(GUIDE_LINES) / sizeof(GUIDE_LINES[0]) );
    CHECK( n == 3 );
    for( int i = 0; i < n; ++i )
    {
        CHECK( GUIDE_LINES[i].at == at[i] && GUIDE_LINES[i].opacity == opacity[i] );
        CHECK( fabsf( GUIDE_LINES[i].at + GUIDE_LINES[n-1-i].at - 1 ) < 1e-6f && GUIDE_LINES[i].opacity == GUIDE_LINES[n-1-i].opacity );
        CHECK( i == 0 || i > n / 2 || GUIDE_LINES[i].opacity > GUIDE_LINES[i-1].opacity );
    }

    // In a panel of 120, without its border, and above two gear strips
    const int whole[] = { 103, 58, 12 }, aboveGears[] = { 83, 47, 10 };
    for( int i = 0; i < n; ++i )
        CHECK( guideTop( GUIDE_LINES[i].at, 116, 2 ) == whole[i] && guideTop( GUIDE_LINES[i].at, 94, 2 ) == aboveGears[i] );

    CHECK( sameRect( insidePanel( 800, 120 ), { 2, 2, 796, 116 } ) );
    CHECK( sameRect( insidePanel( 60, 7 ), { 2, 2, 56, 3 } ) );     // the lowest row at 25% zoom
    CHECK( sameRect( insidePanel( 1, 1 ), { 0, 0, 1, 1 } ) );
    for( int size = 1; size <= 12; ++size )
    {
        const RowRect r = insidePanel( size, size );
        CHECK( r.x >= 0 && r.w >= 1 && r.x + r.w <= size && r.y == r.x && r.h == r.w );
    }
}

static void test_zoom_setting()
{
    CHECK( limitZoom( 100 ) == 100 && limitZoom( 62.4 ) == 62 && limitZoom( 10 ) == 25 && limitZoom( 1e300 ) == 200 && limitZoom( -1e300 ) == 25 );
    CHECK( stepZoom( 100, true ) == 105 && stepZoom( 100, false ) == 95 );
    CHECK( stepZoom( 62, true ) == 65 && stepZoom( 62, false ) == 60 && stepZoom( 64, true ) == 65 && stepZoom( 61, false ) == 60 );
    CHECK( stepZoom( 200, true ) == 200 && stepZoom( 198, true ) == 200 && stepZoom( 25, false ) == 25 && stepZoom( 27, false ) == 25 );
}

static void test_zoom_row()
{
    const int W = 2560, H = 1440;
    CHECK( sameRect( zoomRow( { 1280, 720, 200, 100 }, 50, W, H ), { 1280, 720, 100, 50 } ) );  // the middle stays
    CHECK( sameRect( zoomRow( { 0, 0, 200, 100 }, 50, W, H ), { 640, 360, 100, 50 } ) );
    CHECK( sameRect( zoomRow( { 1000, 700, 200, 100 }, 200, W, H ), { 720, 680, 400, 200 } ) );
    CHECK( sameRect( zoomRow( { -1920, 100, 200, 100 }, 50, W, H ), { -320, 410, 100, 50 } ) ); // a second monitor on the left
    CHECK( sameRect( zoomRow( { 100, 100, 200, 100 }, 25, W, H ), { 985, 565, 50, 25 } ) );     // lower than MIN_ROW_HEIGHT
    CHECK( minShownRow( 100 ) == MIN_ROW_HEIGHT && minShownRow( 25 ) == 8 );
    CHECK( zoomRow( { 0, 0, 30, 30 }, 25, W, H ).h == 8 && zoomRow( { 0, 0, 30, 30 }, 25, W, H ).w == 8 );

    // The size doesn't depend on the place
    for( int x = 0; x < 9; ++x )
        CHECK( zoomRow( { x, x, 203, 121 }, 75, W, H ).w == 152 && zoomRow( { x, x, 203, 121 }, 75, W, H ).h == 91 );

    for( const int percent : { 25, 50, 62, 75, 100, 135, 200 } )
    for( const int w : { W, 1367 } )
    for( const int x : { -1919, -3, 0, 101, 683, 1366, 3001 } )
    for( const int h : { 30, 100, 121 } )
    {
        const RowRect saved = { x, x / 2, 243, h };
        const RowRect shown = zoomRow( saved, percent, w, H );
        if( percent == 100 )
            CHECK( sameRect( shown, saved ) );
        CHECK( sameRect( unzoomRow( shown, true, saved, percent, w, H ), saved ) );     // dropped where it was

        // Moved: the size stays exactly, and the stack shows where it was dropped
        const RowRect to = { shown.x + 7, shown.y - 5, shown.w, shown.h };
        const RowRect moved = unzoomRow( to, false, saved, percent, w, H );
        CHECK( moved.w == saved.w && moved.h == saved.h );
        const RowRect again = zoomRow( moved, percent, w, H );
        const int off = percent > 100 ? 1 : 0;
        CHECK( abs( again.x - to.x ) <= off && abs( again.y - to.y ) <= off && again.w == to.w && again.h == to.h );
        const RowRect sideways = unzoomRow( { shown.x + 7, shown.y, shown.w, shown.h }, false, saved, percent, w, H );
        CHECK( sideways.y == saved.y );

        // Resized
        const RowRect bigger = unzoomRow( { shown.x, shown.y, shown.w + 20, shown.h }, true, saved, percent, w, H );
        CHECK( bigger.x == saved.x && bigger.y == saved.y && bigger.h == saved.h && abs( zoomRow( bigger, percent, w, H ).w - shown.w - 20 ) <= off );
    }

    // A move ignores another size: that of the window can be the smallest one
    CHECK( sameRect( unzoomRow( { 985, 565, 60, 60 }, false, { 100, 100, 200, 100 }, 25, W, H ), { 100, 100, 200, 100 } ) );
    CHECK( sameRect( unzoomRow( { 640, 360, 10, 10 }, true, { 0, 0, 200, 100 }, 50, W, H ), { 0, 0, MIN_ROW_HEIGHT, MIN_ROW_HEIGHT } ) );
    CHECK( sameRect( unzoomRow( { 90000, -90000, 9000, 9000 }, true, { 0, 0, 200, 100 }, 25, W, H ), { 100000, -100000, 16384, 16384 } ) );
}

// Whole stacks: the anchor row is zoomed, the others follow in whole rows
static void test_zoom_stack()
{
    const int W = 2560, H = 1440;
    for( const int percent : { 25, 50, 75, 100, 200 } )
    for( const int h : { 30, 100, 121 } )
    for( int above = -2; above <= 2; ++above )
    for( int below = std::max( -2, -above ); below <= 2; ++below )
    {
        const RowRect saved = { 301, 203, 243, h };
        const RowRect row = zoomRow( saved, percent, W, H );
        const RowRect window = rowsWindow( row, above, below );
        CHECK( window.h == row.h * (above + 1 + below) );
        CHECK( sameRect( rowOf( window, above, below, minShownRow( percent ) ), row ) );

        // The stack below it touches it still, but for half a pixel for each row and place
        const RowRect next = zoomRow( { saved.x, saved.y + h * (below + 1), saved.w, h }, percent, W, H );
        CHECK( abs( next.y - window.y - window.h ) <= 1 + (abs( below + 1 ) + 1) / 2 );
        const RowRect beside = zoomRow( { saved.x + saved.w, saved.y, saved.w, h }, percent, W, H );
        CHECK( abs( beside.x - window.x - window.w ) <= 1 );
    }
}

static void test_zoom_vr()
{
    VrPlacement p;
    p.posX = 0.4f; p.posY = 0.15f; p.posZ = -0.7f; p.yawDeg = -30; p.pitchDeg = 10; p.widthM = 0.3f; p.heightM = 0.1f;
    const VrPlacement same = zoomVr( p, 100 );
    CHECK( same.posX == p.posX && same.posY == p.posY && same.widthM == p.widthM && same.heightM == p.heightM );
    const VrPlacement half = zoomVr( p, 50 );
    CHECK( fabsf( half.posX - 0.2f ) < 1e-6f && fabsf( half.posY + 0.05f ) < 1e-6f );       // around 0, -0.25
    CHECK( fabsf( half.widthM - 0.15f ) < 1e-6f && fabsf( half.heightM - 0.05f ) < 1e-6f );
    CHECK( half.posZ == p.posZ && half.yawDeg == p.yawDeg && half.pitchDeg == p.pitchDeg );
    p.heightM = 0;
    CHECK( zoomVr( p, 50 ).heightM == 0 );
    p.widthM = 0.02f;   // the narrowest one that the keys make
    CHECK( zoomVr( p, 25 ).widthM > 0.01f );
    p.widthM = 0.3f;
    p.heightM = 0.02f;  // the lowest one
    CHECK( zoomVr( p, 25 ).heightM > 0.01f );
    p.heightM = 0;
    CHECK( zoomVr( p, 25 ).heightM == 0 );
    const VrPlacement start = zoomVr( VrPlacement(), 200 );
    CHECK( start.posX == VrPlacement().posX && start.posY == VrPlacement().posY );

    // A stack of rows shrinks as a whole: the gap to one above it does too
    const VrPlacement whole = stackVr( zoomVr( p, 50 ), 200, 100, rowsSpan( 1, 0, 100 ) );
    CHECK( fabsf( whole.heightM - 0.15f ) < 1e-6f && whole.widthM == 0.15f );
}

static void test_zoom_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"zoom\",\"where\":\"screen\",\"value\":75}", c ) && c.type == PanelCommand::Zoom && !c.zoomVr && c.zoom == 75 );
    CHECK( parsePanelCommand( "{\"cmd\":\"zoom\",\"where\":\"vr\",\"value\":25}", c ) && c.type == PanelCommand::Zoom && c.zoomVr && c.zoom == 25 );
    CHECK( parsePanelCommand( "{\"cmd\":\"zoom\",\"where\":\"vr\",\"value\":200}", c ) && c.zoom == 200 );
    for( const char* bad : { "\"where\":\"screen\"", "\"value\":75", "\"where\":\"both\",\"value\":75", "\"where\":true,\"value\":75",
                             "\"where\":\"vr\",\"value\":24", "\"where\":\"vr\",\"value\":201", "\"where\":\"vr\",\"value\":62.5",
                             "\"where\":\"vr\",\"value\":\"75\"", "\"where\":\"vr\",\"value\":-75", "\"where\":\"vr\",\"value\":1e999" } )
        CHECK( !parsePanelCommand( std::string( "{\"cmd\":\"zoom\"," ) + bad + "}", c ) );
}

static void test_text_size()
{
    CHECK( limitTextSize( 100 ) == 100 && limitTextSize( 62.4 ) == 62 && limitTextSize( 10 ) == 50 && limitTextSize( 1e300 ) == 300 && limitTextSize( -1e300 ) == 50 );

    // A title with its margins is 28 pixels high at 16
    CHECK( fitTextPx( 16, 120 ) == 16 && fitTextPx( 16, 28 ) == 16 && fitTextPx( 48, 120 ) == 48 );
    CHECK( fitTextPx( 16, 14 ) == 8 && fitTextPx( 48, 56 ) == 32 && fitTextPx( 16, 0 ) == 1 );

    const auto same = []( VrImageSize a, int w, int h ) { return a.w == w && a.h == h; };
    CHECK( same( vrImageSize( 0.4f, 0.048f ), 1000, 120 ) && same( vrImageSize( 0.4f, 0.144f ), 1000, 360 ) );
    CHECK( same( vrImageSize( 0.2f, 0.024f ), 500, 60 ) );
    CHECK( same( vrImageSize( 3.2768f, 0.4f ), 4096, 500 ) );    // half the resolution
    for( const float w : { 0.011f, 0.4f, 7.0f, 1000.0f } )
        for( const float h : { 0.011f, 0.4f, 7.0f, 1000.0f } )
        {
            const VrImageSize s = vrImageSize( w, h );
            CHECK( s.w >= 1 && s.w <= 4096 && s.h >= 1 && s.h <= 4096 );
        }

    // The same size in the headset, however large the panel and its image are
    CHECK( fabsf( vrTextPx( 1000, 0.4f, 100 ) - 16 ) < 1e-4f && fabsf( vrTextPx( 500, 0.2f, 100 ) - 16 ) < 1e-4f );
    CHECK( fabsf( vrTextPx( 1000, 0.4f, 250 ) - 40 ) < 1e-4f );
    CHECK( fabsf( vrTextPx( 4096, 3.2768f, 100 ) - 8 ) < 1e-3f && fabsf( vrTextPx( 1000, 0.8f, 100 ) - 8 ) < 1e-4f );

    // While a key is held the image keeps its size
    VrImageSettle settle;
    CHECK( same( settle.due( 1000, { 1000, 120 }, 1 ), 1000, 120 ) );      // the first one at once
    for( int i = 1; i <= 20; ++i )
        CHECK( same( settle.due( 1000 + 100 * i, { 1000 + 25 * i, 120 }, 1 ), 1000, 120 ) );
    CHECK( same( settle.due( 3400, { 1500, 120 }, 1 ), 1000, 120 ) );
    CHECK( same( settle.due( 3500, { 1500, 120 }, 1 ), 1500, 120 ) );
    CHECK( same( settle.due( 3600, { 1600, 120 }, 1 ), 1500, 120 ) && same( settle.due( 9000, { 1500, 120 }, 1 ), 1500, 120 ) );
    CHECK( same( settle.due( 9100, { 1600, 120 }, 1 ), 1500, 120 ) );      // back in between: it counts anew
    CHECK( same( settle.due( 9200, { 1600, 240 }, 2 ), 1600, 240 ) );   // another number of rows or strips: at once

    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"textSize\",\"where\":\"screen\",\"value\":50}", c ) && c.type == PanelCommand::TextSize && !c.textVr && c.textSize == 50 );
    CHECK( parsePanelCommand( "{\"cmd\":\"textSize\",\"where\":\"vr\",\"value\":300}", c ) && c.type == PanelCommand::TextSize && c.textVr && c.textSize == 300 );
    for( const char* bad : { "\"where\":\"screen\"", "\"value\":75", "\"where\":\"both\",\"value\":75", "\"where\":\"vr\",\"value\":49",
                             "\"where\":\"vr\",\"value\":301", "\"where\":\"vr\",\"value\":62.5", "\"where\":\"vr\",\"value\":\"75\"" } )
        CHECK( !parsePanelCommand( std::string( "{\"cmd\":\"textSize\"," ) + bad + "}", c ) );
}

static void test_opacity()
{
    CHECK( limitOpacity( 100, MIN_OPACITY ) == 100 && limitOpacity( 62.4, MIN_OPACITY ) == 62 && limitOpacity( 0, MIN_OPACITY ) == 10 );
    CHECK( limitOpacity( 0, 0 ) == 0 && limitOpacity( 1e300, 0 ) == 100 && limitOpacity( -1e300, 0 ) == 0 );
    CHECK( PanelState().opacity == DEFAULT_OPACITY && PanelState().gearTint == DEFAULT_GEAR_TINT && PanelState().slipFill == DEFAULT_SLIP_FILL && PanelState().border == DEFAULT_BORDER && PanelState().showText );

    PanelCommand c;
    CHECK( parsePanelCommand( R"({"cmd":"opacity","where":"panels","value":10})", c ) && c.type == PanelCommand::Opacity && c.opacityOf == OpacityOf::Panels && c.opacity == 10 );
    CHECK( parsePanelCommand( R"({"cmd":"opacity","where":"panels","value":100})", c ) && c.type == PanelCommand::Opacity && c.opacityOf == OpacityOf::Panels && c.opacity == 100 );
    CHECK( parsePanelCommand( R"({"cmd":"opacity","where":"gearTint","value":0})", c ) && c.type == PanelCommand::Opacity && c.opacityOf == OpacityOf::GearTint && c.opacity == 0 );
    CHECK( parsePanelCommand( R"({"cmd":"opacity","where":"slipFill","value":0})", c ) && c.type == PanelCommand::Opacity && c.opacityOf == OpacityOf::SlipFill && c.opacity == 0 );
    CHECK( parsePanelCommand( R"({"cmd":"opacity","where":"border","value":0})", c ) && c.type == PanelCommand::Opacity && c.opacityOf == OpacityOf::Border && c.opacity == 0 );
    CHECK( opacityKey( OpacityOf::Panels ) == std::string( "opacity" ) && opacityKey( OpacityOf::GearTint ) == std::string( "gear_tint" ) );
    CHECK( opacityKey( OpacityOf::SlipFill ) == std::string( "slip_fill" ) && opacityKey( OpacityOf::Border ) == std::string( "border" ) );
    for( const char* bad : { R"("where":"panels")", R"("value":75)", R"("where":"vr","value":75)", R"("where":"panels","value":9)", R"("where":"panels","value":101)",
                             R"("where":"gearTint","value":-1)", R"("where":"gearTint","value":101)", R"("where":"gearTint","value":2.5)", R"("where":"slipFill","value":101)", R"("where":"border","value":-1)", R"("where":"panels","value":"75")" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"opacity",)" ) + bad + "}", c ) );

    CHECK( parsePanelCommand( R"({"cmd":"showText","on":true})", c ) && c.type == PanelCommand::ShowText && c.on );
    CHECK( parsePanelCommand( R"({"cmd":"showText","on":false})", c ) && c.type == PanelCommand::ShowText && !c.on );
    CHECK( !parsePanelCommand( R"({"cmd":"showText"})", c ) && !parsePanelCommand( R"({"cmd":"showText","on":1})", c ) );
}

// The strip for corners at the top of a panel: its height and text at 100 to 300%
static void test_corner_size()
{
    CHECK( limitCornerSize( 100 ) == 100 && limitCornerSize( 149.6 ) == 150 && limitCornerSize( 300 ) == 300 );
    CHECK( limitCornerSize( 99.4 ) == 100 && limitCornerSize( -1e300 ) == 100 && limitCornerSize( 1e300 ) == 300 );
    CHECK( PanelState().cornerSize == DEFAULT_CORNER_SIZE && DEFAULT_CORNER_SIZE == 100 );

    // At 100% as high as the strips for gears, as always
    for( int h = 1; h <= 600; ++h )
        CHECK( cornerStripHeight( (float)h, 100 ) == gearStripHeight( (float)h, false ) );
    CHECK( cornerStripHeight( 8, 300 ) == 4 && cornerStripHeight( 26, 200 ) == 7 && cornerStripHeight( 26, 300 ) == 11 );
    CHECK( cornerStripHeight( 116, 100 ) == 16 && cornerStripHeight( 116, 200 ) == 32 && cornerStripHeight( 116, 300 ) == 49 );
    CHECK( cornerStripHeight( 400, 200 ) == 40 && cornerStripHeight( 400, 300 ) == 60 );
    for( int h = 26; h <= 600; ++h )     // inside the border of the lowest row that can be saved
        CHECK( cornerStripHeight( (float)h, 300 ) <= h / 2.0f );

    // It fits, it has to shrink to whole pixels, and it doesn't fit at the least size either
    CHECK( cornerTextPx( 40, 13.6f, 150, 151 ) == 40 );
    CHECK( cornerTextPx( 40, 13.6f, 150, 149 ) == 39 && cornerTextPx( 40, 13.6f, 160, 80 ) == 20 );
    CHECK( cornerTextPx( 40, 13.6f, 160, 55 ) == 13.6f );   // 13.75 px, which isn't rounded down below the least
    CHECK( cornerTextPx( 40, 13.6f, 160, 54 ) == 0 && cornerTextPx( 40, 13.6f, 160, 0 ) == 0 && cornerTextPx( 40, 13.6f, 160, -3 ) == 0 );
    // With one size it is shown or not
    CHECK( cornerTextPx( 13.6f, 13.6f, 52, 53 ) == 13.6f && cornerTextPx( 13.6f, 13.6f, 52, 52 ) == 0 );

    PanelCommand c;
    CHECK( parsePanelCommand( R"({"cmd":"cornerSize","value":100})", c ) && c.type == PanelCommand::CornerSize && c.cornerSize == 100 );
    CHECK( parsePanelCommand( R"({"cmd":"cornerSize","value":300})", c ) && c.type == PanelCommand::CornerSize && c.cornerSize == 300 );
    for( const char* bad : { R"("value":99)", R"("value":301)", R"("value":150.5)", R"("value":"150")", R"("where":"screen")" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"cornerSize",)" ) + bad + "}", c ) );
}

// Updates let through in 10 s when asked every `step` ms
static void test_frame_pace()
{
    const auto count = []( double step )
    {
        FramePace pace;
        int n = 0;
        for( double t = 50000; t < 60000; t += step )
            n += pace.due( t );
        return n;
    };
    for( const double step : { 1.0, 8.0, 10.3, 15.6, 1000.0 / 60 - 0.01 } )
        CHECK( abs( count( step ) - 600 ) <= 2 );
    CHECK( count( 25 ) == 400 );    // slower than that: all of them

    // Asked at each tick of the simulator and once in between, as when the wait for data times out
    FramePace pace;
    int n = 0;
    for( int tick = 0; tick < 600; ++tick )
        n += pace.due( 50000 + tick * 1000.0 / 60 ) + pace.due( 50016 + tick * 1000.0 / 60 );
    CHECK( abs( n - 600 ) <= 2 );

    // Irregular ticks, and three calls every 31.2 ms: what a rounded up Windows timer gives
    FramePace irregular, bursts;
    n = 0;
    for( int tick = 0; tick < 600; ++tick )
        n += irregular.due( 50000 + tick * 1000.0 / 60 + ( tick * 7 % 5 - 2 ) );
    CHECK( abs( n - 600 ) <= 2 );
    n = 0;
    for( int i = 0; i < 960; ++i )
        n += bursts.due( 50000 + i / 3 * 31.2 + i % 3 * 0.5 );
    CHECK( abs( n - 599 ) <= 3 );

    // No burst after a pause
    CHECK( pace.due( 90000 ) && !pace.due( 90001 ) && !pace.due( 90015 ) && pace.due( 90017 ) );
}

// However often a graph is drawn, it gets 60 samples a second
static void test_sample_clock()
{
    for( const double step : { 1000.0 / 144, 8.0, 15.6, 1000.0 / 60, 16.9, 25.0, 1000.0 / 30, 47.0, 200.0 } )
    {
        SampleClock clock;
        int n = 0;
        clock.due( 50000 );
        double t = 50000;
        while( t < 60000 )
            n += clock.due( t += step );
        CHECK( fabs( n - ( t - 50000 ) * 60 / 1000 ) <= 1.01 );
    }

    // At a steady rate it moves evenly, also when the updates are a bit early or late
    for( const int each : { 1, 2 } )
    {
        SampleClock clock;
        clock.due( 50000 );
        for( int i = 1; i < 600; ++i )
        {
            const int due = clock.due( 50000 + i * each * 1000.0 / 60 + ( i * 7 % 5 - 2 ) );
            CHECK( due == each || ( each == 2 && i < 3 ) );
        }
    }

    // After a pause it goes on where it was, and a clock that goes back adds nothing impossible
    SampleClock clock;
    CHECK( clock.due( 50000 ) == 1 );
    CHECK( clock.due( 90000 ) == 1 );
    CHECK( clock.due( 90000 + 1000.0 / 60 ) == 1 );
    CHECK( clock.due( 90000 + 501.0 ) >= 28 );
    CHECK( clock.due( 80000 ) == 1 );
}

static void test_add_samples()
{
    const auto same = []( const std::vector<float>& a, const std::vector<float>& b )
    {
        bool ok = a.size() == b.size();
        for( size_t i = 0; ok && i < a.size(); ++i )
            ok = std::isnan( b[i] ) ? std::isnan( a[i] ) : fabs( a[i] - b[i] ) < 1e-6f;
        return ok;
    };
    std::vector<float> v = { 0, 1, 2, 3 };
    addSamples( v, 5, 0 );
    CHECK( same( v, { 0, 1, 2, 3 } ) );
    addSamples( v, 5, 1 );
    CHECK( same( v, { 1, 2, 3, 5 } ) );
    addSamples( v, 8, 3 );      // the ones in between are filled in
    CHECK( same( v, { 5, 6, 7, 8 } ) );
    addSamples( v, NAN, 2 );
    CHECK( same( v, { 7, 8, NAN, NAN } ) );
    addSamples( v, 1, 2 );      // nothing to fill in from
    CHECK( same( v, { NAN, NAN, 1, 1 } ) );
    addSamples( v, 4, 99 );     // more than fit
    CHECK( v.size() == 4 && v.back() == 4 );
}

static void test_duration()
{
    CHECK( durationSamples( 10 ) == 601 );      // the first and the last are 10 s apart
    CHECK( durationSamples( MIN_DURATION ) == 61 );

    // A panel as wide as the first stack's keeps the time it showed, in whole seconds
    CHECK( durationFromScrollSpeed( 0.35f, 800 ) == 38 );
    CHECK( durationFromScrollSpeed( 0.5f, 731 ) == 24 );
    CHECK( durationFromScrollSpeed( 8, 200 ) == MIN_DURATION );
    CHECK( durationFromScrollSpeed( 0.1f, 1600 ) == MAX_DURATION );
    CHECK( durationFromScrollSpeed( 0, 800 ) == MAX_DURATION );     // the old limits: 0.1 to 8
    CHECK( durationFromScrollSpeed( 99, 4800 ) == 10 );
}

static void test_stack_vr()
{
    for( float pitch : { 0.0f, 20.0f, 90.0f } )
    for( float yaw : { 0.0f, -30.0f } )
    for( float height : { 0.0f, 0.2f } )
    for( int above = -3; above <= 3; ++above )
    for( int below = std::max( -3, -above ); below <= 3; ++below )     // at least one row; the user's own may be outside
    {
        VrPlacement row;
        row.posX = 0.1f; row.posY = -0.2f; row.posZ = -0.7f;
        row.pitchDeg = pitch; row.yawDeg = yaw; row.widthM = 0.4f; row.heightM = height;
        const VrPlacement p = stackVr( row, 200, 120, rowsSpan( above, below, 120 ) );
        CHECK( p.widthM == row.widthM && p.pitchDeg == row.pitchDeg && p.yawDeg == row.yawDeg );
        if( above == 0 && below == 0 )
        {
            CHECK( p.posX == row.posX && p.posY == row.posY && p.posZ == row.posZ && p.heightM == row.heightM );
            continue;
        }

        const float rowH = height > 0 ? height : 0.24f;
        CHECK( fabsf( p.heightM - rowH * (above + 1 + below) ) < 1e-5f );

        // Center of the user's row on the panel, turned like the VR layer does: by -pitch about x, then by yaw about y
        const float up = p.heightM / 2 - (above + 0.5f) * rowH;
        const float a = -pitch * 3.14159265f / 180, b = yaw * 3.14159265f / 180;
        const float y = up * cosf( a ), z = up * sinf( a );
        CHECK( fabsf( p.posX + z * sinf( b ) - row.posX ) < 1e-5f );
        CHECK( fabsf( p.posY + y - row.posY ) < 1e-5f );
        CHECK( fabsf( p.posZ + z * cosf( b ) - row.posZ ) < 1e-5f );
    }
}

// "3x40 Nx29" -> 40 samples of 3, then 29 of neutral. ? = unknown
static std::vector<int> gearList( const std::string& text )
{
    std::vector<int> gears;
    std::istringstream in( text );
    for( std::string part; in >> part; )
    {
        const size_t x = part.find( 'x' );
        const std::string gear = part.substr( 0, x );
        gears.insert( gears.end(), atoi( part.c_str() + x + 1 ), gear == "?" ? GEAR_UNKNOWN : gear == "N" ? 0 : gear == "R" ? -1 : atoi( gear.c_str() ) );
    }
    return gears;
}

// "3:0-68 4:69-79"
static std::string sectionText( const std::string& gears )
{
    std::string text;
    for( const GearSection& s : gearSections( gearList( gears ) ) )
        text += ( text.empty() ? "" : " " ) + gearText( s.gear ) + ":" + std::to_string( s.from ) + "-" + std::to_string( s.to );
    return text;
}

static void test_gear_sections()
{
    const struct { const char* gears; const char* sections; } CASES[] =
    {
        { "", "" },
        { "3x10", "3:0-9" },
        { "3x40 Nx29 4x10", "3:0-68 4:69-78" },             // a shift
        { "3x40 Nx30 4x10", "3:0-39 N:40-69 4:70-79" },
        { "3x40 Nx29 3x10", "3:0-78" },
        { "Nx5 3x10", "N:0-4 3:5-14" },                     // nothing before it
        { "?x5 Nx5 3x10", "N:5-9 3:10-19" },
        { "3x10 Nx29", "3:0-38" },                          // at the end: N only after half a second, then all of it
        { "3x10 Nx30", "3:0-9 N:10-39" },
        { "3x5 ?x5 3x5", "3:0-4 3:10-14" },
        { "3x5 ?x5 Nx5", "3:0-4 N:10-14" },
        { "?x9", "" },
        { "4x5 Rx5 Nx5 1x5", "4:0-4 R:5-14 1:15-19" },
        { "9x3 15x3", "9:0-2 15:3-5" },
        { "2x1 3x1 4x1", "2:0-0 3:1-1 4:2-2" },
    };
    for( const auto& c : CASES )
    {
        CHECK( sectionText( c.gears ) == c.sections );
        if( sectionText( c.gears ) != c.sections )
            printf( "  %s: %s\n", c.gears, sectionText( c.gears ).c_str() );
    }

    const auto newest = []( const std::string& gears ) { return newestGear( gearSections( gearList( gears ) ), (int)gearList( gears ).size() ); };
    CHECK( newest( "3x10 Nx29" ) == 3 && newest( "3x10 Nx30" ) == 0 && newest( "3x10 4x1" ) == 4 );
    CHECK( newest( "3x10 ?x1" ) == GEAR_UNKNOWN && newest( "" ) == GEAR_UNKNOWN );

    std::vector<int> gears = gearList( "2x4" );
    addGears( gears, 3, 0 );
    CHECK( gears == gearList( "2x4" ) );
    addGears( gears, 4, 2 );                // never a 3 in between
    CHECK( gears == gearList( "2x2 4x2" ) );
    addGears( gears, GEAR_UNKNOWN, 1 );
    CHECK( gears == gearList( "2x1 4x2 ?x1" ) );
    addGears( gears, 5, 99 );
    CHECK( gears == gearList( "5x4" ) );
    std::vector<int> none;
    addGears( none, 5, 1 );
    CHECK( none.empty() );
}

static void test_gear_differences()
{
    const struct { const char* front; const char* back; const char* differences; } CASES[] =    // + = the one behind is higher
    {
        { "", "", "" },
        { "3x50", "3x50", "" },
        { "3x20 4x17 3x20", "3x57", "" },
        { "3x20 4x18 3x20", "3x58", "-20-37" },
        { "3x20 2x18 3x20", "3x58", "+20-37" },
        { "4x5 3x50", "3x55", "-0-4" },                     // may have started earlier
        { "3x50 4x17", "3x67", "" },                        // the newest one: not yet
        { "3x50 4x18", "3x68", "-50-67" },
        { "4x20 2x20", "3x40", "-0-19 +20-39" },            // lower, then right away higher
        { "3x20 4x10 2x10 3x20", "3x60", "" },              // each too short
        { "4x20 5x20", "3x40", "-0-39" },
        { "Nx40", "3x40", "" },
        { "Rx40", "3x40", "" },
        { "?x40", "3x40", "" },
        { "3x40", "Nx40", "" },
        { "3x40", "?x40", "" },
        { "4x20 ?x5 4x20", "3x45", "-0-19 -25-44" },
        { "4x20 Nx29 3x20", "3x69", "-0-48" },              // as the strip shows it: 4 until the 3
        { "4x20 Nx30 3x20", "3x70", "-0-19" },
    };
    for( const auto& c : CASES )
    {
        std::string text;
        for( const GearDifference& d : gearDifferences( gearList( c.front ), gearList( c.back ) ) )
            text += std::string( text.empty() ? "" : " " ) + ( d.higher ? "+" : "-" ) + std::to_string( d.from ) + "-" + std::to_string( d.to );
        CHECK( text == c.differences );
        if( text != c.differences )
            printf( "  %s, %s: %s\n", c.front, c.back, text.c_str() );
    }
}

static void test_gear_looks()
{
    CHECK( gearColor( 1 ) == 0x769ecb && gearColor( 5 ) == 0x264364 && gearColor( 8 ) == 0x0f1b29 && gearColor( 9 ) == 0x0f1b29 && gearColor( 15 ) == 0x0f1b29 );
    CHECK( gearColor( 0 ) == 0x8a93a0 && gearColor( -1 ) == 0x8a93a0 );
    CHECK( gearText( -1 ) == "R" && gearText( 0 ) == "N" && gearText( 1 ) == "1" && gearText( 15 ) == "15" && gearText( GEAR_UNKNOWN ) == "-" );
    CHECK( gearStripHeight( 120, false ) == 17 && gearStripHeight( 120, true ) == 6 );
    CHECK( gearStripHeight( 8, false ) == 4 && gearStripHeight( 8, true ) == 2 );
    CHECK( gearStripHeight( 400, false ) == 20 && gearStripHeight( 400, true ) == 8 );

    CHECK( std::string( graphLabel( "gear" ) ) == "Gear" && !graphNeedsExtra( "gear" ) );
    CHECK( metricsClash( { "gear", "me" }, { "gear", "reference" } ) && !metricsClash( { "gear", "me" }, { "inputs", "me" } ) );
}

static void test_side_box()
{
    const RowRect window = { 100, 200, 300, 120 };
    CHECK( sameRect( addBox( window, SideBox() ), window ) && sameRect( removeBox( window, SideBox() ), window ) );
    SideBox box;
    box.width = 48;
    CHECK( sameRect( addBox( window, box ), { 100, 200, 348, 120 } ) );
    box.left = true;
    CHECK( sameRect( addBox( window, box ), { 52, 200, 348, 120 } ) );

    CHECK( !boxOnLeft( { 100, 0, 300, 120 }, 48, 0, 1920 ) );
    CHECK( !boxOnLeft( { 1572, 0, 300, 120 }, 48, 0, 1920 ) );      // just fits
    CHECK( boxOnLeft( { 1573, 0, 300, 120 }, 48, 0, 1920 ) );
    CHECK( boxOnLeft( { 1700, 0, 300, 120 }, 48, 0, 1920 ) );       // partly off the screen already
    CHECK( !boxOnLeft( { 40, 0, 1880, 120 }, 48, 0, 1920 ) );       // fits on neither side
    CHECK( boxOnLeft( { 48, 0, 1872, 120 }, 48, 0, 1920 ) );
    CHECK( boxOnLeft( { -300, 0, 300, 120 }, 48, -1920, 0 ) );      // a second monitor on the left
    CHECK( !boxOnLeft( { -1910, 0, 300, 120 }, 48, -1920, 0 ) );
}

// The box is never part of what is saved, at any zoom
static void test_side_box_saved()
{
    const int W = 2560, H = 1440;
    for( int percent = MIN_ZOOM; percent <= MAX_ZOOM; ++percent )
    for( const bool left : { false, true } )
    for( const int above : { 0, 2 } )
    for( const int below : { 0, 2 } )
    for( const int h : { 30, 121 } )
    {
        SideBox box;
        box.width = zoomLength( GEAR_BOX_WIDTH, percent );
        box.left = left;
        const RowRect saved = { 301, 203, 243, h };
        const int least = minShownRow( percent );
        const RowRect window = addBox( rowsWindow( zoomRow( saved, percent, W, H ), above, below ), box );
        CHECK( sameRect( unzoomRow( rowOf( removeBox( window, box ), above, below, least ), true, saved, percent, W, H ), saved ) );

        // Made 10 pixels wider or moved, it saves the same as without a box
        const RowRect plain = rowsWindow( zoomRow( saved, percent, W, H ), above, below );
        for( const bool resized : { true, false } )
        {
            const int dx = resized ? 0 : 7, dw = resized ? 10 : 0;
            const RowRect with = rowOf( removeBox( { window.x + dx, window.y, window.w + dw, window.h }, box ), above, below, least );
            const RowRect without = rowOf( { plain.x + dx, plain.y, plain.w + dw, plain.h }, above, below, least );
            CHECK( sameRect( unzoomRow( with, resized, saved, percent, W, H ), unzoomRow( without, resized, saved, percent, W, H ) ) );
        }
    }
}

// In VR the rows stay where they are, at the same size: their four corners, turned as the VR layer turns them
static void test_side_box_vr()
{
    const auto corner = []( const VrPlacement& p, float x, float y )    // from the center, in meters
    {
        const float a = -p.pitchDeg * 3.14159265f / 180, b = p.yawDeg * 3.14159265f / 180;
        const float z = y * sinf( a );
        return std::array<float, 3>{ p.posX + x * cosf( b ) + z * sinf( b ), p.posY + y * cosf( a ), p.posZ - x * sinf( b ) + z * cosf( b ) };
    };
    for( const float pitch : { 0.0f, 30.0f, -90.0f } )
    for( const float yaw : { 0.0f, 30.0f, -90.0f } )
    for( const bool left : { false, true } )
    for( const int below : { 0, 4 } )
    {
        VrPlacement row;
        row.posX = 0.1f; row.posY = -0.2f; row.posZ = -0.7f;
        row.pitchDeg = pitch; row.yawDeg = yaw; row.widthM = 0.4f; row.heightM = 0.1f;
        const VrPlacement was = stackVr( row, 400, 100, rowsSpan( 0, below, 100 ) );
        CHECK( addBoxVr( was, 400, SideBox() ).widthM == was.widthM && addBoxVr( was, 400, SideBox() ).posX == was.posX );
        SideBox box;
        box.width = 48;
        box.left = left;
        const VrPlacement now = addBoxVr( was, 400, box );
        CHECK( fabsf( now.widthM - 0.448f ) < 1e-6f && now.heightM == was.heightM && now.yawDeg == yaw && now.pitchDeg == pitch );

        const float rowsLeft = -now.widthM / 2 + ( left ? 0.048f : 0.0f );
        for( const float side : { 0.0f, 0.4f } )
        for( const float up : { -0.5f, 0.5f } )
        {
            const auto before = corner( was, side - 0.2f, up * was.heightM );
            const auto after = corner( now, rowsLeft + side, up * now.heightM );
            for( int i = 0; i < 3; ++i )
                CHECK( fabsf( before[i] - after[i] ) < 1e-5f );
        }
    }
}

static void test_peer_by_name()
{
    PeerTable peers;
    Packet p = sample();
    p.name = "A"; p.data.slip.vy = 1.0f;
    CHECK( peerAccept( peers, p, 10.0 ) );
    p.name = "B"; p.data.slip.vy = 2.0f; p.geom.steeringRatio = 9.0f;
    CHECK( peerAccept( peers, p, 10.5 ) );
    p.name = "Idle"; p.driving = false;
    CHECK( peerAccept( peers, p, 10.5 ) );
    p.name = "Me"; p.driving = true; p.data.slip.vy = 3.0f;
    CHECK( peerAccept( peers, p, 10.5 ) );   // another PC that uses my name

    Peer self;
    self.last = sample();
    self.last.data.slip.vy = 4.0f;
    self.lastSeen = 10.5;

    const Peer* a = peerByName( peers, self, "Me", "A", 10.6 );
    const Peer* b = peerByName( peers, self, "Me", "B", 10.6 );
    CHECK( a && a->last.data.slip.vy == 1.0f );
    CHECK( b && b->last.data.slip.vy == 2.0f && b->last.geom.steeringRatio == 9.0f );
    CHECK( !peerByName( peers, self, "Me", "Idle", 10.6 ) );
    CHECK( !peerByName( peers, self, "Me", "Nobody", 10.6 ) );
    CHECK( peerByName( peers, self, "Me", "Me", 10.6 ) == &self );
    CHECK( !peerByName( peers, self, "Me", "A", 11.0 ) );    // A stopped 1 s ago
    CHECK( peerByName( peers, self, "Me", "B", 11.0 ) == b );
    CHECK( !peerByName( peers, self, "Me", "Me", 11.5 ) );
    self.last.driving = false;
    CHECK( !peerByName( peers, self, "Me", "Me", 10.6 ) );
}

// In memory only: nothing here may save or load, the tests run in the user's home folder
static void test_config_remove()
{
    g_cfg.remove( "Stack", "Pauly" );                       // without the section
    g_cfg.setString( "Stack", "Pauly", "below" );
    g_cfg.setString( "Stack", "Austin", "above" );
    g_cfg.remove( "Stack", "Austin" );
    g_cfg.remove( "Stack", "Austin" );
    CHECK( g_cfg.getValue( "Stack", "Austin" ).is<picojson::null>() && g_cfg.getValue( "Stack", "Pauly" ).to_str() == "below" );
}

// ---- Lined up ----

// A lap with every value depending on the position
static RowData lapSample( double pct, float offset = 0 )
{
    RowData d;
    d.slip.vy = (float)( 10 * pct ) + offset;
    d.extra = true;
    d.brake = (float)pct;
    d.delta = (float)( pct - 0.5 ) + offset;
    return d;
}

// Bins with a value between two positions, both included
static int known( const LapTrace& trace, int first = 0, int last = LAP_BINS - 1 )
{
    RowData d;
    int n = 0;
    for( int i = first; i <= last; ++i )
        n += trace.at( ( i + 0.5f ) / LAP_BINS, d );
    return n;
}

static void test_lap_trace()
{
    RowData d;
    for( const int hz : { 20, 60 } )
    {
        LapTrace trace;
        CHECK( !trace.at( 0.5f, d ) );
        const double step = 1.0 / ( 90 * hz );  // a 90 s lap
        int broken = 0;
        for( int i = 0; i < 90 * hz; ++i )
            broken += !trace.add( (float)( i * step ), lapSample( i * step ), 1000 + i / (double)hz );
        CHECK( broken == 1 );  // the first sample continues nothing
        CHECK( known( trace ) >= LAP_BINS - LAP_BINS / ( 90 * hz ) - 1 );  // all but the last step to the line
        const double tolerance = step + 1.0 / LAP_BINS;
        for( double pct = 0; pct < 0.999; pct += 0.00037 )
        {
            CHECK( trace.at( (float)pct, d ) && d.extra );
            CHECK( fabs( d.slip.vy - 10 * pct ) <= 10 * tolerance && fabs( d.brake - pct ) <= tolerance && fabs( d.delta - ( pct - 0.5 ) ) <= tolerance );
        }

        // The next lap, up to the middle: behind the car the new values, ahead the old ones
        for( int i = 0; i <= 45 * hz; ++i )
            CHECK( trace.add( (float)( i * step ), lapSample( i * step, 5 ), 1090 + i / (double)hz ) );
        CHECK( known( trace ) == LAP_BINS );
        CHECK( trace.at( 0.25f, d ) && fabs( d.slip.vy - 7.5 ) <= 10 * tolerance );
        CHECK( trace.at( 0.499f, d ) && d.slip.vy > 9 );
        CHECK( trace.at( 0.501f, d ) && fabs( d.slip.vy - 5.01 ) <= 10 * tolerance );
        trace.clear();
        CHECK( known( trace ) == 0 );
        CHECK( !trace.add( 0.5f, lapSample( 0.5 ), 1200 ) );
    }

    // Two samples: whether the second continues the first, and how many bins have a value then
    const auto two = []( float a, float b, double dt, bool continues, int bins )
    {
        LapTrace trace;
        CHECK( !trace.add( a, lapSample( a ), 50 ) );
        CHECK( trace.add( b, lapSample( b ), 50 + dt ) == continues );
        const int n = known( trace );
        CHECK( n == bins );
        if( n != bins )
            printf( "  %g -> %g in %g s: %d bins\n", a, b, dt, n );
        return trace;
    };
    const LapTrace wrap = two( 0.99806f, 0.00206f, 0.05, true, 33 );    // over the line: bins 7984 to 7999 and 0 to 16
    CHECK( known( wrap, 7984, 7999 ) == 16 && known( wrap, 0, 16 ) == 17 );
    two( 0.50006f, 0.52006f, 0.2, true, 161 );      // three lost packets
    two( 0.50006f, 0.52006f, 0.3, false, 2 );       // too many
    two( 0.50006f, 0.52006f, 0.1, false, 2 );       // 0.2 laps per second
    two( 0.50006f, 0.50106f, 0, false, 2 );
    two( 0.50006f, 0.50106f, -5, false, 2 );        // the sender restarted
    two( 0.50006f, 0.49906f, 0.05, false, 2 );      // backwards
    two( 0.00006f, 0.99906f, 0.05, false, 2 );      // backwards over the line
    two( 0.50006f, 0.50006f, 0.05, true, 1 );       // standing still
    two( 0.2f, 0.7f, 0.05, false, 2 );

    // A reset as measured: to the line, then to the pits, in consecutive samples
    for( const double dt : { 1 / 60.0, 1 / 20.0 } )
    {
        LapTrace trace;
        CHECK( !trace.add( 0.41204f, lapSample( 0.41204 ), 50 ) );
        CHECK( !trace.add( 0.0f, lapSample( 0 ), 50 + dt ) );
        CHECK( !trace.add( 0.04987f, lapSample( 0.04987 ), 50 + 2 * dt ) );
        CHECK( known( trace ) == 3 );
        CHECK( trace.add( 0.05f, lapSample( 0.05 ), 50 + 3 * dt ) );  // and on from there
    }

    // Between a known and an unknown value it is unknown
    LapTrace trace;
    RowData unknown;
    trace.add( 0.5f, unknown, 50 );
    CHECK( trace.add( 0.505f, lapSample( 0.505 ), 50.05 ) );
    CHECK( trace.at( 0.5025f, d ) && !d.extra && isnan( d.delta ) && d.slip.vy > 2 && d.slip.vy < 3 );
    CHECK( trace.at( 0.505f, d ) && d.extra && d.delta == lapSample( 0.505 ).delta );

    // Outside the lap. Such a sample isn't remembered either.
    const float last = std::nextafter( 1.0f, 0.0f );
    for( const float bad : { -1.0f, -0.0001f, 1.0f, 2.0f, NAN, INFINITY } )
    {
        LapTrace t;
        CHECK( !t.add( bad, d, 50 ) && known( t ) == 0 && !t.at( bad, d ) );
        t.add( 0.5f, d, 50 );
        CHECK( !t.add( bad, d, 50.05 ) && known( t ) == 1 && !t.at( bad, d ) );
        CHECK( t.add( 0.5005f, d, 50.1 ) );
    }
    CHECK( !trace.add( last, d, 60 ) && trace.at( last, d ) );
}

static Packet lapPacket( uint64_t seq, float pct, const char* track )
{
    Packet p = sample();
    p.seq = seq;
    p.ts = 5000000 + seq * 50000;
    p.data = lapSample( pct );
    p.lap = makeLapPos( pct, track, 0, false );
    return p;
}

static void test_peer_trace()
{
    PeerTable peers;
    RowData d;
    // The arrival times don't matter
    CHECK( peerAccept( peers, lapPacket( 1, 0.500f, "spa" ), 10.0 ) );
    CHECK( peerAccept( peers, lapPacket( 2, 0.502f, "spa" ), 13.0 ) );
    const Peer& peer = peers["Jane Doe"];
    CHECK( peer.trace.at( 0.501f, d ) && fabsf( d.brake - 0.501f ) < 0.001f );

    CHECK( !peerAccept( peers, lapPacket( 2, 0.7f, "spa" ), 13.1 ) );
    CHECK( !peer.trace.at( 0.7f, d ) );  // a replay adds nothing

    Packet idle = sample();
    idle.driving = false;
    idle.seq = 3;
    CHECK( peerAccept( peers, idle, 13.2 ) );
    CHECK( peer.trace.at( 0.501f, d ) );
    CHECK( peerAccept( peers, lapPacket( 4, 0.1f, "spa" ), 13.3 ) );
    CHECK( peer.trace.at( 0.501f, d ) && peer.trace.at( 0.1f, d ) );

    idle.seq = 5;
    CHECK( peerAccept( peers, idle, 13.4 ) );
    CHECK( peerAccept( peers, lapPacket( 6, 0.2f, "spa endurance" ), 13.5 ) );  // another track, also after a break
    CHECK( !peer.trace.at( 0.501f, d ) && !peer.trace.at( 0.1f, d ) && peer.trace.at( 0.2f, d ) );
}

// ---- Incident marks ----

static void test_incident_counter()
{
    IncidentCounter c;
    CHECK( c.add( 3 ) == 0 );       // from before
    CHECK( c.add( 3 ) == 0 && c.add( 7 ) == 4 && c.add( 7 ) == 0 );
    CHECK( c.add( 2 ) == 0 && c.add( 3 ) == 1 );    // another session
    CHECK( c.add( -1 ) == 0 && c.add( 9 ) == 0 && c.add( 10 ) == 1 );   // what happened while it wasn't known has no place
}

static void test_incident_history()
{
    std::vector<int> h( 5, 0 );
    addIncident( h, 2, 1 );
    CHECK( h == std::vector<int>( { 0, 0, 0, 0, 2 } ) );
    addIncident( h, 0, 2 );
    CHECK( h == std::vector<int>( { 0, 0, 2, 0, 0 } ) );
    addIncident( h, 1, 0 );         // an update without a new sample loses none
    CHECK( h == std::vector<int>( { 0, 0, 2, 0, 1 } ) );
    addIncident( h, 4, 3 );         // one mark, not three
    CHECK( h == std::vector<int>( { 0, 1, 0, 0, 4 } ) );
    addIncident( h, 1, 99 );
    CHECK( h == std::vector<int>( { 0, 0, 0, 0, 1 } ) );
    std::vector<int> none;
    addIncident( none, 1, 1 );
    CHECK( none.empty() );

    // 2x that becomes 4x is one incident
    std::vector<int> longer( 400, 0 );
    CHECK( incidentMarks( longer ).empty() );
    longer[10] = 2;
    longer[10 + INCIDENT_MERGE] = 2;
    longer[11 + INCIDENT_MERGE] = 1;
    longer[399] = 4;
    const std::vector<IncidentMark> marks = incidentMarks( longer );
    CHECK( marks.size() == 3 );
    CHECK( marks.size() == 3 && marks[0].sample == 10 && marks[0].points == 4 && marks[1].sample == 11 + INCIDENT_MERGE && marks[1].points == 1 && marks[2].sample == 399 && marks[2].points == 4 );

    CHECK( incidentLabel( 4, "" ) == "4x" );
    CHECK( incidentLabel( 2, "Austin Smith" ) == "2x Austin" && incidentLabel( 1, "Bert" ) == "1x Bert" );
}

static void test_incident_trace()
{
    // A car at 0.01 laps/s with 20 samples per second
    IncidentTrace trace;
    double t = 100, pct = 0.5;
    int count = 5;
    const auto drive = [&]( double seconds, double speed = 0.01 )
    {
        for( int i = 0; i < (int)lround( seconds * 20 ); ++i )
        {
            t += 0.05;
            pct += speed * 0.05;
            pct -= floor( pct );
            trace.add( (float)pct, count, t );
        }
    };
    drive( 5 );
    CHECK( trace.between( 0, 0.99f ) == 0 );    // the 5 are from before
    count = 7;
    drive( 0.05 );
    const float at = (float)pct;
    drive( 5 );
    CHECK( trace.between( at - 0.001f, at + 0.001f ) == 2 );
    CHECK( trace.between( at - 0.001f, at ) == 2 && trace.between( at, at + 0.001f ) == 0 );     // never in two steps
    CHECK( trace.between( at, at ) == 0 );
    CHECK( trace.between( 0.99f, 0.01f ) == 0 && trace.between( 0.99f, at ) == 2 );              // over the line

    // Rolling back after a spin and driving on doesn't remove it
    drive( 6, -0.01 );
    drive( 6 );
    CHECK( trace.between( at - 0.001f, at + 0.001f ) == 2 );

    // The next pass does, and only what was passed
    drive( 98 );
    CHECK( trace.between( at - 0.001f, at + 0.001f ) == 0 );

    // A jump passes nothing
    count = 8;
    drive( 0.05 );
    const float second = (float)pct;
    drive( 60 );
    pct = second - 0.005;
    trace.add( (float)pct, count, t += 0.05 );
    pct = second + 0.005;
    trace.add( (float)pct, count, t += 0.05 );
    CHECK( trace.between( second - 0.001f, second + 0.001f ) == 1 );

    trace.interrupt();
    count = 20;
    drive( 1 );
    CHECK( trace.between( 0, 0.9999f ) == 1 );  // counted while nobody knew where
    trace.clear();
    CHECK( trace.between( 0, 0.9999f ) == 0 );

    // The same with laps of 8 s
    drive( 1, 0.125 );
    count++;
    drive( 0.05, 0.125 );
    CHECK( trace.between( 0, 0.9999f ) == 1 );
    drive( 7, 0.125 );
    CHECK( trace.between( 0, 0.9999f ) == 1 );
    drive( 2, 0.125 );
    CHECK( trace.between( 0, 0.9999f ) == 0 );
}

static void test_peer_incidents()
{
    PeerTable peers;
    const auto accept = [&]( uint64_t seq, float pct, int incidents, const char* track = "spa" )
    {
        Packet p = lapPacket( seq, pct, track );
        p.lap.incidents = incidents;
        CHECK( peerAccept( peers, p, 10 ) );
    };
    accept( 1, 0.5f, 3 );
    accept( 2, 0.501f, 7 );
    accept( 3, 0.502f, 7 );
    const Peer& peer = peers["Jane Doe"];
    CHECK( peer.incidents.between( 0.5005f, 0.5015f ) == 4 && peer.incidents.between( 0.5015f, 0.51f ) == 0 );

    Packet idle = sample();
    idle.driving = false;
    idle.seq = 4;
    CHECK( peerAccept( peers, idle, 10 ) && peer.incidents.between( 0.5f, 0.51f ) == 4 );
    accept( 5, 0.503f, 9 );
    CHECK( peer.incidents.between( 0.5f, 0.51f ) == 4 );
    accept( 6, 0.504f, -1 );        // an older version
    accept( 7, 0.505f, 9 );
    CHECK( peer.incidents.between( 0.5f, 0.51f ) == 4 );
    accept( 8, 0.6f, 9, "spa endurance" );
    CHECK( peer.incidents.between( 0.5f, 0.51f ) == 0 );
}

static void test_row_source()
{
    PeerTable peers;
    CHECK( peerAccept( peers, lapPacket( 1, 0.500f, "spa" ), 10.0 ) );
    Packet now = lapPacket( 2, 0.502f, "spa" );
    now.data.slip.vy = 99;
    now.geom.steeringRatio = 9;
    CHECK( peerAccept( peers, now, 10.05 ) );
    const Peer* peer = &peers["Jane Doe"];

    RowData d;
    SlipGeom g;
    const auto source = [&]( const Peer* p, const LapPos& mine, bool linedUp = true )
    {
        d = RowData();
        d.slip.vy = -1;
        g = SlipGeom();
        return rowSource( p, mine, linedUp, d, g );
    };
    const auto live = [&]() { return d.slip.vy == 99 && g.steeringRatio == 9; };
    const LapPos there = makeLapPos( 0.5, "spa", 0, false );
    const LapPos pits = makeLapPos( 0.5, "spa", 0, true );

    CHECK( source( NULL, there ) == RowSource::None && d.slip.vy == -1 );
    CHECK( source( peer, there, false ) == RowSource::Live && live() );
    CHECK( source( peer, there ) == RowSource::LinedUp && d.slip.vy == 5 && g.steeringRatio == 9 );
    CHECK( source( peer, makeLapPos( 0.6, "spa", 0, false ) ) == RowSource::NotHereYet && d.slip.vy == 0 && !d.extra && g.steeringRatio == 9 );
    CHECK( source( peer, LapPos() ) == RowSource::LiveNoSpot && live() );
    CHECK( source( peer, pits ) == RowSource::LiveNoSpot && live() );
    CHECK( source( peer, makeLapPos( 0.5, "spa endurance", 0, false ) ) == RowSource::LiveOtherTrack && live() );
    CHECK( source( peer, makeLapPos( 0.5, "spa endurance", 0, true ) ) == RowSource::LiveNoSpot && live() );

    // Their pit road is like any other spot
    Packet p = lapPacket( 3, 0.503f, "spa" );
    p.lap.onPit = true;
    CHECK( peerAccept( peers, p, 10.1 ) );
    CHECK( source( peer, makeLapPos( 0.503, "spa", 0, false ) ) == RowSource::LinedUp );

    // No position although their version sends one: iRacing had none
    p = now;
    p.seq = 4;
    p.lap = LapPos();
    CHECK( peerAccept( peers, p, 10.15 ) );
    CHECK( source( peer, there ) == RowSource::LiveNoSpot && live() );
    p.seq = 5;
    p.data.extra = false;
    CHECK( peerAccept( peers, p, 10.2 ) );
    for( const LapPos& mine : { there, pits, LapPos() } )
        CHECK( source( peer, mine ) == RowSource::LiveOldVersion && live() );
    CHECK( source( peer, there, false ) == RowSource::Live && live() );
}

// ---- Laps ----

// A car on a track, with iRacing publishing a lap's time some time after the line
struct TestDrive
{
    LapRecorder rec;
    int         hz;
    double      pct, t = 1000;
    std::string track = "spa";
    bool        pit = false;
    int         repeat = 1;         // how often each sample is seen
    float       lastLap = 25;       // of an earlier lap
    double      publishAt = -1;
    float       publish = 0;
    int         incidents = -1;

    TestDrive( int hz_, double pct_ ) : hz( hz_ ), pct( pct_ + 0.0003 ) {}  // no sample exactly on the line, which rounds to 1: no position

    // Returns the number of laps completed on the way. `official`: the time of a lap that ends here; negative = not timed.
    int drive( double laps, double lapTime, float official, double late = 0.25 )
    {
        int completed = 0;
        const int n = (int)lround( laps * lapTime * hz );
        for( int i = 0; i < n; ++i )
        {
            t += 1.0 / hz;
            pct += 1 / ( lapTime * hz );
            if( pct >= 1 )
            {
                pct -= 1;
                publishAt = official < 0 ? -1 : t + late;
                publish = official;
            }
            if( publishAt >= 0 && t >= publishAt - 1e-6 )
            {
                lastLap = publish;
                publishAt = -1;
            }
            LapPos pos = makeLapPos( pct, track, lastLap, pit );
            pos.incidents = incidents;
            for( int k = 0; k < repeat; ++k )
                completed += rec.add( pos, lapSample( pct ), { 1, 2, 3 }, t );
        }
        return completed;
    }
    float last() const { return rec.last() ? rec.last()->time : 0; }
};

static void test_lap_recorder()
{
    for( const int hz : { 20, 60 } )
    {
        for( const double late : { 0.0, 0.2, 0.33, 2.0 } )
        {
            TestDrive d( hz, 0.5 );
            CHECK( d.drive( 0.7, 20, 25, late ) == 0 && !d.rec.last() );  // from the middle: not a lap
            CHECK( d.drive( 0.79, 20, 20.03f, late ) == 0 );
            CHECK( d.drive( 0.21, 20, 20.03f, late ) == 1 && d.last() == 20.03f );
            const Lap* lap = d.rec.last();
            CHECK( lap->track == "spa" && lap->driver.empty() && lap->geom.steeringRatio == 3 && lap->trace.filled() == LAP_BINS );
            RowData r;
            for( double pct = 0.003; pct < 1; pct += 0.0137 )
                CHECK( lap->trace.at( (float)pct, r ) && fabs( r.brake - pct ) < 0.004 );
            CHECK( d.drive( 1, 21, 21.02f, late ) == 1 && d.last() == 21.02f );  // slower ones count here too
        }

        // The time before is close: never taken for this lap's
        TestDrive d( hz, 0.8 );
        d.drive( 0.4, 20, 25 );
        for( const float official : { 20.0f, 20.1f, 20.0f, 20.05f } )
        {
            CHECK( d.drive( 1, 20, official, 0.33 ) == 1 && d.last() == official );
        }
        // Two equal laps: the time doesn't change
        CHECK( d.drive( 0.8 + 1.4 / 20, 20, 20.05f ) == 0 );
        CHECK( d.drive( 0.2 - 1.4 / 20, 20, 20.05f ) == 1 && d.last() == 20.05f );
        // Too late
        TestDrive slow( hz, 0.8 );
        slow.drive( 0.4, 20, 25 );
        CHECK( slow.drive( 1, 20, 20.1f, 3.2 ) == 0 && !slow.rec.last() );

        // Not timed: iRacing's value stays, or becomes 0 (-1 in iRacing). The next lap counts again.
        TestDrive u( hz, 0.8 );
        u.drive( 0.4, 20, 25 );
        CHECK( u.drive( 1, 20, -1 ) == 0 && !u.rec.last() );
        CHECK( u.drive( 1, 20, 0 ) == 0 && !u.rec.last() );
        CHECK( u.drive( 1, 20, 30 ) == 0 && !u.rec.last() );  // a time that can't be this lap's
        CHECK( u.drive( 1, 20, 20 ) == 1 && u.last() == 20 );

        // The main loop can see the same data twice
        TestDrive twice( hz, 0.8 );
        twice.repeat = 2;
        twice.drive( 0.4, 20, 25 );
        CHECK( twice.drive( 1, 20, 20 ) == 1 );

        // Out of the pits, which are after the line, then in again before and across it
        TestDrive p( hz, 0.02 );
        p.pit = true;
        p.drive( 0.05, 20, -1 );
        p.pit = false;
        CHECK( p.drive( 1, 20, 21 ) == 0 );             // the out lap
        CHECK( p.drive( 0.85, 20, -1 ) == 0 );
        p.pit = true;
        CHECK( p.drive( 0.2, 20, 20 ) == 0 );           // the line is crossed on pit road
        p.pit = false;
        CHECK( p.drive( 1, 20, 22 ) == 0 );             // so this lap didn't start there either
        CHECK( p.drive( 1, 20, 20.2f ) == 1 && p.last() == 20.2f );

        // A reset as measured: to the line, then to the pits
        TestDrive reset( hz, 0.8 );
        reset.drive( 0.6, 20, 25 );
        reset.pct = 0;
        CHECK( reset.drive( 0.001, 20, 20 ) == 0 );
        reset.pct = 0.04987;
        reset.pit = true;
        CHECK( reset.drive( 0.05, 20, 20 ) == 0 );
        reset.pit = false;
        CHECK( reset.drive( 1, 20, 20 ) == 0 && !reset.rec.last() );
        CHECK( reset.drive( 1, 20, 20.1f ) == 1 );

        // Anything else that breaks a lap: out of the car, no position, a gap, the clock
        for( int what = 0; what < 4; ++what )
        {
            TestDrive b( hz, 0.8 );
            b.drive( 0.7, 20, 25 );
            if( what == 0 )
                b.rec.interrupt();
            else if( what == 1 )
                CHECK( !b.rec.add( LapPos(), RowData(), SlipGeom(), b.t + 0.001 ) );
            else
                b.t += what == 2 ? 0.3 : -500;
            CHECK( b.drive( 0.7, 20, 20 ) == 0 && !b.rec.last() );
            CHECK( b.drive( 1, 20, 20.1f ) == 1 );
        }

        // The clock goes back while a lap waits for its time
        TestDrive c( hz, 0.8 );
        c.drive( 0.4, 20, 25 );
        CHECK( c.drive( 0.805, 20, 20, 0.33 ) == 0 );
        c.t -= 500;
        c.publishAt -= 500;
        CHECK( c.drive( 0.2, 20, 20 ) == 0 );

        // Another track in the middle of a lap
        CHECK( d.rec.last() );
        d.track = "spa endurance";
        CHECK( d.drive( 0.1, 20, 20 ) == 0 && !d.rec.last() );
        CHECK( d.drive( 0.9, 20, 20.2f ) == 0 && !d.rec.last() );
        CHECK( d.drive( 1, 20, 20.3f ) == 1 && d.rec.last()->track == "spa endurance" );
        d.rec.clear();
        CHECK( !d.rec.last() );
    }

    for( const int percent : { 0, 90, 94, 95, 97 } )
    {
        LapTrace trace;
        for( int i = 0; i < LAP_BINS * percent / 100; ++i )
            trace.setBin( i, RowData() );
        CHECK( lapComplete( trace ) == ( percent >= 95 ) );
    }

    // A teammate's laps, by the sender's clock
    PeerTable peers;
    float last = 0;
    for( int i = 0; i < 20 * 25; ++i )
    {
        const double laps = 0.5003 + i / 200.0;  // 10 s each
        Packet p = lapPacket( i + 1, 0, "spa" );
        if( i > 304 )
            last = 10.02f;
        p.lap = makeLapPos( laps - floor( laps ), "spa", last, false );
        CHECK( peerAccept( peers, p, 5 ) );
    }
    const Lap* lap = peers["Jane Doe"].recorder.last();
    CHECK( lap && lap->time == 10.02f && lap->track == "spa" && lap->geom.steeringRatio == sample().geom.steeringRatio );
    Packet idle = sample();
    idle.driving = false;
    idle.seq = 1000;
    CHECK( peerAccept( peers, idle, 6 ) && peers["Jane Doe"].recorder.last() == lap );
}

static Lap testLap( float time, const char* driver = "", const char* track = "spa", const char* car = "gt3" )
{
    Lap lap;
    lap.driver = driver;
    lap.track = track;
    lap.car = car;
    lap.time = time;
    lap.geom = { 1.1f, 1.2f, 13 };
    lap.mark = LapMark::Clean;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        lap.at.push_back( time * i / LAP_BINS );
        RowData d = sampleRowData( i / 100.0 );
        if( i % 3 == 0 )
            d.delta = NAN;
        d.extra = i % 5 != 0;
        d.gear = i % 11 == 10 ? GEAR_UNKNOWN : i % 11 - 1;  // R, N, 1 to 8, unknown
        d.heading = i % 63 / 10.0f - 3.1f;
        lap.path.push_back( { i / 10.0f, i / -20.0f } );
        if( i % 50 )
            lap.trace.setBin( i, d );
    }
    return lap;
}

static bool sameRow( const RowData& a, const RowData& b )
{
    return a.slip.vx == b.slip.vx && a.slip.vy == b.slip.vy && a.slip.yawRate == b.slip.yawRate && a.slip.steer == b.slip.steer && a.gear == b.gear && a.extra == b.extra &&
           a.throttle == b.throttle && a.brake == b.brake && a.lat == b.lat && a.lon == b.lon && ( a.delta == b.delta || ( isnan( a.delta ) && isnan( b.delta ) ) ) &&
           ( a.heading == b.heading || ( isnan( a.heading ) && isnan( b.heading ) ) );
}

static std::string readBytes( const std::wstring& path )
{
    std::ifstream f( path.c_str(), std::ios::binary );
    return std::string( std::istreambuf_iterator<char>( f ), std::istreambuf_iterator<char>() );
}

static void writeBytes( const std::wstring& path, const std::string& bytes )
{
    std::ofstream f( path.c_str(), std::ios::binary );
    f.write( bytes.data(), bytes.size() );
}

static bool exists( const std::wstring& path )
{
    return GetFileAttributesW( path.c_str() ) != INVALID_FILE_ATTRIBUTES;
}

// A new folder that doesn't exist yet. The files are removed by the tests that make them.
static std::wstring testFolder()
{
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW( MAX_PATH, temp );
    return std::wstring( temp ) + L"slide-guide-laps-\x00eb-" + std::to_wstring( GetCurrentProcessId() );
}

static void test_lap_files()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    Lap in = testLap( 107.2f, "J\xc3\xb6rg \"<b>\\" ), out;
    CHECK( !lapWrite( path, in ) );  // no folder
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    CHECK( !lapRead( path, out ) );
    CHECK( lapWrite( path, in ) && !exists( path + L".tmp" ) );
    CHECK( lapRead( path, out ) );
    CHECK( out.driver == in.driver && out.track == "spa" && out.car == "gt3" && out.time == 107.2f );
    CHECK( out.geom.cgToFront == 1.1f && out.geom.cgToRear == 1.2f && out.geom.steeringRatio == 13 );
    int same = 0;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData a, b;
        const bool hadIt = in.trace.getBin( i, a ), hasIt = out.trace.getBin( i, b );
        same += hadIt == hasIt && sameRow( a, b );
    }
    CHECK( same == LAP_BINS );
    CHECK( lapWrite( path, testLap( 99 ) ) && lapRead( path, out ) && out.time == 99 );  // replaces

    // The longest names
    in.driver = in.track = in.car = std::string( 128, 'x' );
    CHECK( lapWrite( path, in ) && lapRead( path, out ) && out.car == in.car );
    in.car += 'x';
    CHECK( !lapWrite( path, in ) && lapRead( path, out ) );

    CHECK( lapWrite( path, testLap( 99, "Jo" ) ) );
    const std::string good = readBytes( path );
    const auto bad = [&]( const std::string& bytes )
    {
        writeBytes( path, bytes );
        Lap lap;
        lap.time = 7;
        const bool rejected = !lapRead( path, lap ) && lap.time == 7 && lap.track.empty();
        return rejected && readBytes( path ) == bytes;  // the file is left as it was
    };
    // magic 4, bins 4, time 4, geometry 12, "Jo" 3, "spa" 4, "gt3" 4, session 4, mark, times, sources, flags, source per bin, values, gears, whether the path is known, headings and path
    const size_t flags = 42, values = flags + 2 * LAP_BINS, gears = values + LAP_BINS * 40, path4 = gears + LAP_BINS;
    CHECK( good.size() == path4 + 1 + LAP_BINS * 12 );
    for( const size_t size : { (size_t)0, (size_t)2, (size_t)4, (size_t)6, (size_t)8, (size_t)10, (size_t)12, (size_t)20, (size_t)24, (size_t)25, (size_t)26,
                               (size_t)27, (size_t)30, (size_t)31, (size_t)33, (size_t)35, (size_t)38, (size_t)40, (size_t)41, flags, flags + 9, flags + LAP_BINS + 9, values, values + 5, gears, path4, path4 + 1, good.size() - 1 } )
        CHECK( bad( good.substr( 0, size ) ) );
    CHECK( bad( good + "x" ) );
    CHECK( bad( good + std::string( 100000, '\0' ) ) );
    const auto with = [&]( size_t at, const void* data, size_t len ) { std::string s = good; s.replace( at, len, (const char*)data, len ); return s; };
    CHECK( bad( with( 3, "5", 1 ) ) && bad( with( 3, "0", 1 ) ) );
    const int bins = LAP_BINS - 1;
    CHECK( bad( with( 4, &bins, 4 ) ) );
    for( const float f : { 0.0f, -1.0f, (float)NAN, (float)INFINITY } )
        CHECK( bad( with( 8, &f, 4 ) ) );
    const float nan = NAN, inf = INFINITY;
    CHECK( bad( with( 12, &inf, 4 ) ) );
    CHECK( bad( with( values + 40 * 100, &nan, 4 ) ) );
    CHECK( bad( with( gears - 4, &inf, 4 ) ) );
    CHECK( bad( with( 24, "\xff", 1 ) ) );
    CHECK( bad( with( 31, "\x7f", 1 ) ) );
    writeBytes( path, good );
    CHECK( lapRead( path, out ) && out.driver == "Jo" );

    CHECK( lapFileStem( "roadamerica 2026 full", "porsche992rgt3" ) == "roadamerica_2026_full__porsche992rgt3" );
    CHECK( lapFileStem( "..\\a/b:*?", "\"\xeb|" ) == ".._a_b________" );

    DeleteFileW( path.c_str() );
    CHECK( RemoveDirectoryW( folder.c_str() ) );  // nothing else is left in it
}

static float shownTime( const LapStore& s )
{
    return s.reference() ? s.reference()->time : 0;
}

static float presetTime( const LapStore& s, const char* preset )
{
    return s.preset( preset ) ? s.preset( preset )->time : 0;
}

// Fails if there is anything else in it
static bool removeLaps( const std::wstring& folder )
{
    WIN32_FIND_DATAW found;
    const HANDLE h = FindFirstFileW( ( folder + L"\\*.lap" ).c_str(), &found );
    if( h != INVALID_HANDLE_VALUE )
    {
        do
            DeleteFileW( ( folder + L"\\" + found.cFileName ).c_str() );
        while( FindNextFileW( h, &found ) );
        FindClose( h );
    }
    return RemoveDirectoryW( folder.c_str() ) != 0;
}

static void test_lap_store()
{
    const std::wstring folder = testFolder();
    const std::wstring best = folder + L"\\spa__gt3.best.lap", saved = folder + L"\\spa__gt3.saved.lap";
    LapStore s;
    CHECK( !s.offer( testLap( 90 ) ) && !s.reference() && s.shown().empty() );  // before the track and car are known
    s.load( folder, "spa", "gt3", 0 );
    CHECK( !s.preset( "best" ) && !s.preset( "saved" ) && !s.reference() && !exists( folder ) );

    unsigned v = s.version();
    const auto changed = [&]() { const bool c = s.version() != v; v = s.version(); return c; };
    CHECK( s.offer( testLap( 90 ) ) && shownTime( s ) == 90 && s.shown() == "best" && exists( best ) && changed() );
    CHECK( s.offer( testLap( 90 ) ) && s.offer( testLap( 91 ) ) && presetTime( s, "best" ) == 90 && !changed() );
    CHECK( s.offer( testLap( 89 ) ) && shownTime( s ) == 89 && changed() );

    // A teammate's lap in another car, slower than the best. Without a choice yet the saved lap comes first.
    CHECK( s.save( testLap( 95, "Pauly", "spa", "lmp2" ) ) && changed() );
    CHECK( s.reference() == s.preset( "saved" ) && s.preset( "saved" )->driver == "Pauly" && s.preset( "saved" )->car == "gt3" && exists( saved ) );
    CHECK( s.offer( testLap( 88 ) ) && presetTime( s, "best" ) == 88 && shownTime( s ) == 95 && !changed() );
    CHECK( !s.save( testLap( 80, "Pauly", "spa endurance" ) ) && !s.offer( testLap( 80, "", "spa endurance" ) ) && shownTime( s ) == 95 && !changed() );

    // After a restart
    LapStore again;
    again.load( folder, "spa", "gt3", 0 );
    CHECK( again.reference() && again.reference()->driver == "Pauly" && presetTime( again, "best" ) == 88 );
    again.choose( "best" );
    CHECK( shownTime( again ) == 88 && again.preset( "saved" ) && exists( saved ) );  // the saved lap stays

    // Never for another track, layout or car, also when the file names are the same
    for( const auto& other : std::vector<std::pair<std::string,std::string>>{ { "spa endurance", "gt3" }, { "spa", "gt4" }, { "", "gt3" }, { "spa", "" } } )
    {
        again.load( folder, other.first, other.second, 0 );
        CHECK( !again.reference() );
    }
    again.load( folder, "s a", "gt3", 0 );
    CHECK( again.offer( testLap( 70, "", "s a" ) ) );
    again.load( folder, "s_a", "gt3", 0 );
    CHECK( !again.reference() );
    again.load( folder, "s a", "gt3", 0 );
    CHECK( shownTime( again ) == 70 );

    // A damaged file is ignored, and a new best replaces it
    writeBytes( best, "SGL1" );
    again.load( folder, "spa", "gt3", 0 );
    CHECK( !again.reference() && readBytes( best ) == "SGL1" );
    CHECK( again.offer( testLap( 100 ) ) );
    again.load( folder, "spa", "gt3", 0 );
    CHECK( shownTime( again ) == 100 );
    CHECK( removeLaps( folder ) );

    // A folder that can't be made: the laps still work
    again.load( L"relative", "spa", "gt3", 5 );
    CHECK( again.offer( testLap( 100 ) ) && again.save( testLap( 101 ) ) );
    CHECK( presetTime( again, "saved" ) == 101 );
    for( const char* preset : { "best", "sessionBest", "sessionOptimum", "optimum" } )
        CHECK( presetTime( again, preset ) == 100 );

    // No folder at all: nothing is read or written in the root of the drive
    const std::wstring car = L"test" + std::to_wstring( GetCurrentProcessId() );
    again.load( L"", "spa", std::string( car.begin(), car.end() ), 5 );
    CHECK( again.offer( testLap( 100 ) ) && again.save( testLap( 101 ) ) && presetTime( again, "best" ) == 100 );
    for( const wchar_t* extension : { L".best.lap", L".saved.lap", L".session-best.lap", L".session-optimum.lap", L".optimum.lap" } )
    {
        const std::wstring inRoot = L"\\spa__" + car + extension;
        CHECK( !exists( inRoot ) );
        DeleteFileW( inRoot.c_str() );
    }
}

static void test_lap_text()
{
    CHECK( lapTimeText( 59.9f ) == "59.9" );
    CHECK( lapTimeText( 59.96f ) == "1:00.0" );
    CHECK( lapTimeText( 60.0f ) == "1:00.0" );
    CHECK( lapTimeText( 8.0f ) == "8.0" );
    CHECK( lapTimeText( 107.25f ) == "1:47.3" );
    CHECK( lapTimeText( 119.96f ) == "2:00.0" );
    CHECK( lapTimeText( 600.0f ) == "10:00.0" );
    CHECK( lapTimeText( 129.2412f, 3 ) == "2:09.241" && lapTimeText( 59.9996f, 3 ) == "1:00.000" && lapTimeText( 8.05f, 3 ) == "8.050" );
    CHECK( lapLabel( testLap( 107.2f ), "best" ) == "My best lap 1:47.2" );
    CHECK( lapLabel( testLap( 107.9f ), "saved" ) == "My lap 1:47.9" );
    CHECK( lapLabel( testLap( 106.8f, "Pauly" ), "saved" ) == "Pauly 1:46.8" );
    CHECK( lapLabel( testLap( 106.8f ), "sessionBest" ) == "Session best lap 1:46.8" );
    CHECK( lapLabel( testLap( 106.8f ), "sessionOptimum" ) == "Session optimum 1:46.8" );
    CHECK( lapLabel( testLap( 106.8f ), "optimum" ) == "All-time optimum 1:46.8" );
}

static void test_use_lap_command()
{
    PanelCommand c;
    CHECK( parsePanelCommand( useLapCommandJson( "mine" ), c ) && c.type == PanelCommand::UseLap && c.from == "mine" && c.text.empty() );
    CHECK( !parsePanelCommand( useLapCommandJson( "best" ), c ) );  // now a preset
    for( const std::string& name : { std::string( "Pauly" ), std::string( "J\xc3\xb6rg \"&\\\" <b>" ), std::string( 128, 'x' ) } )
        CHECK( parsePanelCommand( useLapCommandJson( "teammate", name ), c ) && c.type == PanelCommand::UseLap && c.from == "teammate" && c.text == name );
    CHECK( !parsePanelCommand( useLapCommandJson( "teammate", std::string( 129, 'x' ) ), c ) );
    CHECK( parsePanelCommand( "{\"cmd\":\"useLap\",\"from\":\"mine\",\"name\":\"Pauly\"}", c ) && c.text.empty() );
}

// ---- .ibt files ----

struct TestIbt
{
    std::string track = "spa 2024", car = "gt3", name = "J\xf6rg M\xfcller";    // CP-1252
    std::vector<double> laps = { 20, 19, 21 };  // after half a lap. The last one counts too, a second is driven after it.
    std::string leaveOut;       // this variable
    double nanAt = -1;          // seconds
    double noHeadingAt = -1;    // too
    bool onTrack = true;
    int badOffset = 0;          // added to the offset of VelocityX
    int gear = 3;               // one more in the second half of the lap

    std::string yaml() const
    {
        return "---\nWeekendInfo:\n TrackName: " + track + "\n TrackID: 5\nDriverInfo:\n DriverCarIdx: 3\n DriverUserID: 7\n Drivers:\n"
               " - CarIdx: 0\n   UserName: Pace Car\n   UserID: -1\n   CarPath: safety\n - CarIdx: 3\n   UserName: " + name + "\n   UserID: 7\n   CarPath: " + car + "\n...\n";
    }

    std::string bytes() const
    {
        struct Var { const char* name; int type, size; };
        const std::vector<Var> all = { { "SessionTime", irsdk_double, 8 }, { "LapDistPct", irsdk_float, 4 }, { "LapLastLapTime", irsdk_float, 4 },
            { "VelocityX", irsdk_float, 4 }, { "VelocityY", irsdk_float, 4 }, { "YawRate", irsdk_float, 4 }, { "SteeringWheelAngle", irsdk_float, 4 },
            { "Throttle", irsdk_float, 4 }, { "Brake", irsdk_float, 4 }, { "LatAccel", irsdk_float, 4 }, { "LongAccel", irsdk_float, 4 },
            { "LapDeltaToBestLap", irsdk_float, 4 }, { "Gear", irsdk_int, 4 }, { "YawNorth", irsdk_float, 4 }, { "LapDeltaToBestLap_OK", irsdk_bool, 1 }, { "OnPitRoad", irsdk_bool, 1 }, { "IsOnTrack", irsdk_bool, 1 }, { "IsOnTrackCar", irsdk_bool, 1 } };
        std::string heads;
        int rowSize = 0, count = 0;
        for( const Var& v : all )
        {
            irsdk_varHeader h;
            h.clear();
            h.type = v.type;
            h.offset = rowSize + ( strcmp( v.name, "VelocityX" ) == 0 ? badOffset : 0 );
            h.count = 1;
            strcpy( h.name, v.name );
            rowSize += v.size;
            if( leaveOut == v.name )
                continue;
            heads.append( (const char*)&h, sizeof(h) );
            count++;
        }
        const std::string info = yaml() + '\0';
        irsdk_header head = {};
        head.ver = 2;
        head.status = 1;
        head.tickRate = 60;
        head.sessionInfoLen = (int)info.size();
        head.numVars = count;
        head.varHeaderOffset = sizeof(irsdk_header) + sizeof(irsdk_diskSubHeader);
        head.sessionInfoOffset = head.varHeaderOffset + (int)heads.size();
        head.numBuf = 1;
        head.bufLen = rowSize;
        head.varBuf[0].bufOffset = head.sessionInfoOffset + (int)info.size();
        const irsdk_diskSubHeader sub = {};  // iRacing fills in the number of rows when it closes the file
        std::string out( (const char*)&head, sizeof(head) );
        out.append( (const char*)&sub, sizeof(sub) );
        out += heads + info;

        double t = 100, pct = 0.5, last = -1, pending = 0, pendingAt = 0;
        std::vector<double> todo = { 20 };
        todo.insert( todo.end(), laps.begin(), laps.end() );
        const auto put = [&]( const auto& v ) { out.append( (const char*)&v, sizeof(v) ); };
        double lineAt = t - 10;
        for( size_t lap = 0; lap <= todo.size(); )
        {
            if( lap == todo.size() && t > lineAt + 1 )
                break;
            if( pending && t >= pendingAt )
            {
                last = pending;
                pending = 0;
            }
            const bool bad = nanAt >= 0 && fabs( t - 100 - nanAt ) < 0.01;
            put( t ); put( (float)pct ); put( (float)last );
            put( bad ? (float)NAN : 40.0f ); put( (float)lap ); put( 0.1f ); put( 0.2f );
            put( (float)pct ); put( 1 - (float)pct ); put( 5.0f ); put( -5.0f );
            put( 0.25f ); put( pct > 0.5 ? gear + 1 : gear ); put( noHeadingAt >= 0 && fabs( t - 100 - noHeadingAt ) < 0.01 ? (float)NAN : (float)( -2 * PI * pct ) ); put( pct > 0.5 ); put( false ); put( onTrack ); put( onTrack );
            t += 1 / 60.0;
            const double time = lap < todo.size() ? todo[lap] : 20;
            pct += 1 / 60.0 / time;
            if( pct >= 1 )
            {
                pct -= 1;
                const double at = t - pct * time;
                if( lap > 0 )
                {
                    pending = at - lineAt;
                    pendingAt = t + 0.25;
                }
                lineAt = at;
                lap++;
            }
        }
        return out;
    }
};

static bool always( int ) { return true; }

static void test_ibt_file()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.ibt";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const SlipGeom geom = { 1.1f, 1.2f, 13 };
    const auto read = [&]( const std::string& bytes ) { writeBytes( path, bytes ); return ibtReadLaps( path, geom, always ); };
    const auto fails = [&]( const std::string& bytes ) { const IbtLaps r = read( bytes ); return !r.error.empty() && r.laps.empty(); };

    const std::string good = TestIbt().bytes();
    IbtLaps r = read( good );
    CHECK( r.error.empty() && r.driver == "J\xc3\xb6rg M\xc3\xbcller" && r.track == "spa 2024" && r.car == "gt3" );
    CHECK( r.laps.size() == 3 );
    const float times[] = { 20, 19, 21 };
    for( size_t i = 0; i < r.laps.size() && i < 3; ++i )
    {
        const Lap& lap = r.laps[i];
        CHECK( fabs( lap.time - times[i] ) < 0.001 && lap.track == r.track && lap.car == r.car && lap.driver == r.driver );
        CHECK( lap.geom.cgToFront == 1.1f && lap.geom.cgToRear == 1.2f && lap.geom.steeringRatio == 13 );
        RowData d;
        CHECK( lap.trace.at( 0.25f, d ) && d.slip.vx == 40 && d.slip.vy == (float)( i + 1 ) && d.slip.yawRate == 0.1f && d.slip.steer == 0.2f );
        CHECK( d.extra && fabs( d.throttle - 0.25 ) < 0.002 && fabs( d.brake - 0.75 ) < 0.002 && d.lat == 5 && d.lon == -5 && isnan( d.delta ) );
        CHECK( lap.trace.at( 0.75f, d ) && d.delta == 0.25f );
    }

    // Progress goes up to 100, and stops the reading
    int before = -1, calls = 0;
    bool rising = true;
    r = ibtReadLaps( path, geom, [&]( int percent ) { rising &= percent >= before && percent <= 100; before = percent; calls++; return true; } );
    CHECK( rising && calls > 0 && before == 100 && r.laps.size() == 3 );
    r = ibtReadLaps( path, geom, []( int ) { return false; } );
    CHECK( r.laps.empty() && !r.error.empty() );

    // Cut off anywhere. The laps that are whole still count.
    for( const size_t size : { (size_t)0, (size_t)4, (size_t)100, sizeof(irsdk_header), (size_t)143, (size_t)200, (size_t)1500, (size_t)2600, good.size() / 8 } )
        CHECK( fails( good.substr( 0, size ) ) );
    CHECK( read( good.substr( 0, good.size() / 2 + 7 ) ).laps.size() == 1 );
    CHECK( fails( "not telemetry" ) && fails( std::string( 100000, '\0' ) ) && fails( std::string( 100000, '\xff' ) ) );

    // Numbers in the header that can't be
    for( const size_t field : { offsetof( irsdk_header, sessionInfoLen ), offsetof( irsdk_header, sessionInfoOffset ), offsetof( irsdk_header, numVars ),
                                offsetof( irsdk_header, varHeaderOffset ), offsetof( irsdk_header, bufLen ), offsetof( irsdk_header, varBuf ) + offsetof( irsdk_varBuf, bufOffset ) } )
        for( const int value : { -1, 0, 0x7fffffff, (int)0x80000000 } )
        {
            std::string s = good;
            memcpy( &s[field], &value, 4 );
            CHECK( fails( s ) );
        }

    TestIbt t;
    for( const int offset : { -1000, 1000, 0x7ffffff0 } )
    {
        t.badOffset = offset;
        CHECK( fails( t.bytes() ) );
    }
    for( const char* name : { "SessionTime", "LapDistPct", "LapLastLapTime", "VelocityX", "SteeringWheelAngle", "OnPitRoad", "IsOnTrackCar" } )
    {
        t = TestIbt();
        t.leaveOut = name;
        CHECK( fails( t.bytes() ) );
    }
    t = TestIbt();
    t.leaveOut = "LapDeltaToBestLap";
    r = read( t.bytes() );
    RowData d;
    CHECK( r.laps.size() == 3 && r.laps[0].trace.at( 0.75f, d ) && isnan( d.delta ) );

    t = TestIbt();
    t.nanAt = 15;  // in the first whole lap
    CHECK( read( t.bytes() ).laps.size() == 2 );
    t = TestIbt();
    t.onTrack = false;
    CHECK( fails( t.bytes() ) );
    t = TestIbt();
    t.laps = {};
    CHECK( fails( t.bytes() ) );
    for( const std::string& bad : { std::string(), std::string( 129, 'x' ) } )
    {
        t = TestIbt();
        t.car = bad;
        CHECK( fails( t.bytes() ) );
        t = TestIbt();
        t.track = bad;
        CHECK( fails( t.bytes() ) );
    }
    t = TestIbt();
    t.track = "sp\xe4";  // like ir_tick()
    CHECK( read( t.bytes() ).track == "sp_" );

    CHECK( DeleteFileW( path.c_str() ) );  // so it was closed
    CHECK( !ibtReadLaps( path, geom, always ).error.empty() );
    CHECK( RemoveDirectoryW( folder.c_str() ) );
}

static void test_lap_import()
{
    const std::wstring folder = testFolder(), path = folder + L"\\\x00eb.ibt", saved = folder + L"\\spa_2024__gt3.saved.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    writeBytes( path, TestIbt().bytes() );

    // For the file's own track and car
    CHECK( lapSaveTo( folder, testLap( 95, "Pauly", "spa 2024" ) ) && exists( saved ) );
    LapStore store;
    store.load( folder, "spa 2024", "gt3", 0 );
    CHECK( presetTime( store, "saved" ) == 95 && !store.preset( "best" ) );
    CHECK( !lapSaveTo( L"", testLap( 95 ) ) && !lapSaveTo( folder, testLap( 95, "", "" ) ) && !lapSaveTo( folder, testLap( 95, "", "spa", "" ) ) );

    LapImport import;
    const auto finish = [&]() { for( int i = 0; i < 1000 && import.state().status == "reading"; ++i ) { Sleep( 10 ); import.tick(); } };
    int saves = 0;
    const auto save = [&]( const Lap& lap ) { saves++; return lapSaveTo( folder, lap ); };
    CHECK( import.state().status.empty() && !import.use( 0, 0, save ) );
    import.start( path, SlipGeom() );
    CHECK( import.state().status == "reading" && import.state().file == "\xc3\xab.ibt" );
    const int first = import.state().id;
    CHECK( !import.use( first, 0, save ) );
    finish();
    const PanelImport& s = import.state();
    CHECK( s.status == "done" && s.error.empty() && s.track == "spa 2024" && s.car == "gt3" && s.driver == "J\xc3\xb6rg M\xc3\xbcller" );
    CHECK( s.laps == std::vector<std::string>( { "20.000", "19.000", "21.000" } ) && s.fastest == 1 && s.saved == -1 );
    CHECK( !import.use( first, 3, save ) && !import.use( first, -1, save ) && !import.use( first + 1, 0, save ) && saves == 0 );
    CHECK( import.use( first, 1, save ) && s.saved == 1 && !s.saveFailed );
    store.load( folder, "spa 2024", "gt3", 0 );
    CHECK( store.preset( "saved" ) && fabs( store.preset( "saved" )->time - 19 ) < 0.001 && store.preset( "saved" )->driver == s.driver );
    CHECK( import.use( first, 0, []( const Lap& ) { return false; } ) && s.saved == -1 && s.saveFailed );

    // As the page gets it
    PanelState state;
    state.import = s;
    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( state ) ).empty() );
    const picojson::value& i = v.get( "import" );
    CHECK( i.get( "id" ).get<double>() == first && i.get( "status" ).get<std::string>() == "done" && i.get( "fastest" ).get<double>() == 1 );
    CHECK( i.get( "laps" ).get<picojson::array>().size() == 3 && i.get( "driver" ).get<std::string>() == s.driver && i.get( "saveFailed" ).get<bool>() );
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"importLap\"}", c ) && c.type == PanelCommand::ImportLap );
    CHECK( parsePanelCommand( "{\"cmd\":\"closeImport\"}", c ) && c.type == PanelCommand::CloseImport );
    CHECK( parsePanelCommand( "{\"cmd\":\"loadSettings\"}", c ) && c.type == PanelCommand::LoadSettings );
    CHECK( parsePanelCommand( "{\"cmd\":\"useImported\",\"import\":12,\"lap\":3}", c ) && c.type == PanelCommand::UseImported && c.import == 12 && c.lap == 3 && c.session.empty() );
    CHECK( parsePanelCommand( "{\"cmd\":\"useImported\",\"import\":1,\"lap\":0,\"session\":\"spa__gt3\"}", c ) && c.session == "spa__gt3" );
    CHECK( parsePanelCommand( "{\"cmd\":\"importGarage61\"}", c ) && c.type == PanelCommand::ImportGarage61 );

    // Another file: the old list's buttons do nothing
    import.start( folder + L"\\missing.ibt", SlipGeom() );
    CHECK( import.state().id != first && import.state().laps.empty() );
    finish();
    CHECK( import.state().status == "failed" && !import.state().error.empty() && !import.use( first, 0, save ) && !import.use( import.state().id, 0, save ) );
    import.close();
    CHECK( import.state().status.empty() );

    // Closed or gone while reading
    import.start( path, SlipGeom() );
    import.close();
    import.tick();
    CHECK( import.state().status.empty() );
    {
        LapImport gone;
        gone.start( path, SlipGeom() );
    }
    bool deleted = false;
    for( int n = 0; n < 500 && !deleted; ++n )  // once the workers have noticed
    {
        deleted = DeleteFileW( path.c_str() ) != 0;
        if( !deleted )
            Sleep( 10 );
    }
    CHECK( deleted );
    DeleteFileW( saved.c_str() );
    CHECK( RemoveDirectoryW( folder.c_str() ) );
}

// ---- Garage 61 files ----

static const std::wstring CSV_ID = L"01ABCDEFGHJKMNPQRSTVWXYZ00";
static const std::wstring CSV_NAME = L"Garage 61 - J\x00f6rg M\x00fcller - Test Car GT3 - Spa (Grand Prix) - 00.20.000 - " + CSV_ID;

struct TestCsv
{
    // Two that aren't used, one of them empty in every row
    std::vector<std::string> columns = { "Speed", "LapDistPct", "VelocityX", "VelocityY", "YawRate", "SteeringWheelAngle", "Throttle", "Brake",
                                         "LatAccel", "LongAccel", "PositionType", "Gear", "Clutch" };
    int rows = 1201;            // 60 a second, a lap is 1200: the last one is past the line
    double start = 0.0002;      // position
    std::string eol = "\n", before;
    int badRow = -1;            // this row has `badText` in `badColumn`
    std::string badColumn, badText;

    std::string bytes() const
    {
        std::string out = before;
        for( size_t c = 0; c < columns.size(); ++c )
            out += ( c ? "," : "" ) + columns[c];
        out += eol;
        for( int row = 0; row < rows; ++row )
        {
            const double pct = fmod( start + row / 1200.0, 1 );
            const std::map<std::string, double> values = { { "Speed", 40 }, { "LapDistPct", pct }, { "VelocityX", 40.05 }, { "VelocityY", -1.25 },
                { "YawRate", 0.1 }, { "SteeringWheelAngle", -0.2 }, { "Throttle", pct < 0.5 ? 1.0000001 : 0.25 }, { "Brake", pct < 0.5 ? -9e-9 : 0.75 },
                { "LatAccel", 5.5 }, { "LongAccel", -5.5 }, { "PositionType", pct > 0.6 && pct < 0.61 ? 4 : 3 },
                { "Gear", pct < 0.5 ? 3 : 4 } };
            for( size_t c = 0; c < columns.size(); ++c )
            {
                char text[40] = "";
                const auto it = values.find( columns[c] );
                if( it != values.end() )
                    snprintf( text, sizeof(text), "%.10g", it->second );
                out += c ? "," : "";
                out += row == badRow && columns[c] == badColumn ? badText : std::string( text );
            }
            out += eol;
        }
        return out;
    }
};

static void test_garage61_file()
{
    const std::string DAMAGED = "This isn't a Garage 61 lap, or it is damaged", PIT = "This lap goes through the pit lane",
        PART = "This file doesn't hold one complete lap", CLOSED = "This file can't be opened";
    const std::wstring folder = testFolder();
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const SlipGeom geom = { 1.1f, 1.2f, 13 };
    const auto read = [&]( const std::string& bytes, const std::wstring& name = CSV_NAME )
    {
        const std::wstring path = folder + L"\\" + name + L".csv";
        writeBytes( path, bytes );
        const IbtLaps r = garage61ReadLap( path, geom, always );
        CHECK( DeleteFileW( path.c_str() ) );  // so it was closed
        CHECK( r.error.empty() == ( r.laps.size() == 1 ) );
        return r;
    };
    const std::string good = TestCsv().bytes();

    IbtLaps r = read( good );
    CHECK( r.error.empty() && r.driver == "J\xc3\xb6rg M\xc3\xbcller" && r.car == "Test Car GT3" && r.track == "Spa (Grand Prix)" );
    if( r.laps.size() == 1 )
    {
        const Lap& lap = r.laps[0];
        CHECK( lap.time == 20 && lap.driver == r.driver && lap.track.empty() && lap.car.empty() && lapComplete( lap.trace ) );
        CHECK( lap.geom.cgToFront == 1.1f && lap.geom.cgToRear == 1.2f && lap.geom.steeringRatio == 13 );
        for( const float pct : { 0.1f, 0.25f, 0.7f, 0.99f } )
        {
            RowData d;
            CHECK( lap.trace.at( pct, d ) && d.slip.vx == 40.05f && d.slip.vy == -1.25f && d.slip.yawRate == 0.1f && d.slip.steer == -0.2f );
            CHECK( d.extra && d.lat == 5.5f && d.lon == -5.5f && isnan( d.delta ) );
            CHECK( pct < 0.5f ? d.throttle == 1 && d.brake == 0 : d.throttle == 0.25f && d.brake == 0.75f );
        }
    }

    // File names
    const auto named = [&]( const std::wstring& name, const char* driver, const char* car, const char* track, float time )
    {
        const IbtLaps l = read( good, name );
        return l.laps.size() == 1 && l.driver == driver && l.laps[0].driver == driver && l.car == car && l.track == track && fabs( l.laps[0].time - time ) < 0.0001;
    };
    const char* const joerg = "J\xc3\xb6rg M\xc3\xbcller";
    CHECK( named( CSV_NAME + L" (1)", joerg, "Test Car GT3", "Spa (Grand Prix)", 20 ) );
    CHECK( named( CSV_NAME + L"(12)", joerg, "Test Car GT3", "Spa (Grand Prix)", 20 ) );
    CHECK( named( L"Garage 61 - A - B - C - D (E) - 00.20.017 - " + CSV_ID, "A", "B", "C - D (E)", 20.017f ) );
    const float byRows = 1201 / 60.0f;
    for( const std::wstring& name : { std::wstring( L"lap" ), L"Garage 61 - A - B - 00.20.000 - " + CSV_ID, L"A - B - C - 00.20.000 - " + CSV_ID,
                                      L"Garage 61 - A - B - C - 00.20.000 - " + CSV_ID.substr( 1 ), L"Garage 61 - A - B - C - 0020000 - " + CSV_ID,
                                      L"Garage 61 -  - B - C - 00.20.000 - " + CSV_ID, std::wstring( L"Garage 61 - A - B - C - 00.20.000 - 01abcdefghjkmnpqrstvwxyz00" ) } )
        CHECK( named( name, "Garage 61", "", "", byRows ) );
    r = read( good, L"Garage 61 - " + std::wstring( 100, L'\x00fc' ) + L" - B - C - 00.20.000 - " + CSV_ID );
    CHECK( r.driver.size() == MAX_DRIVER_NAME && r.driver.substr( 126 ) == "\xc3\xbc" );
    r = read( good, L"Garage 61 - a" + std::wstring( 100, L'\x00fc' ) + L" - B - C - 00.20.000 - " + CSV_ID );
    CHECK( r.driver.size() == MAX_DRIVER_NAME - 1 && r.driver.substr( 125 ) == "\xc3\xbc" );  // not half a character
    CHECK( read( good, L"Garage 61 - A - B - C - 00.21.000 - " + CSV_ID ).error == PART );
    CHECK( read( good, L"Garage 61 - A - B - C - 01.20.000 - " + CSV_ID ).error == PART );

    // Other ways to write the same
    TestCsv t;
    std::reverse( t.columns.begin(), t.columns.end() );
    t.eol = "\r\n";
    t.before = "\xef\xbb\xbf";
    CHECK( read( t.bytes() ).error.empty() );
    CHECK( read( good.substr( 0, good.size() - 1 ) ).error.empty() );  // no line break at the end
    t = TestCsv();
    t.rows = 1200;  // up to the line
    CHECK( read( t.bytes() ).error.empty() );
    t = TestCsv();
    t.badRow = 1199;
    t.badColumn = "LapDistPct";
    t.badText = "1";
    CHECK( read( t.bytes() ).error.empty() );
    t.badText = "0.99999999";  // 1 as a float
    CHECK( read( t.bytes() ).error.empty() );
    t.badText = "1.1";
    CHECK( read( t.bytes() ).error == PART );

    // Not one lap. Without a time in the name, so that isn't what gives it away.
    for( const int rows : { 0, 1, 600, 1140, 1300, 2400, 2401, 2402 } )
    {
        t = TestCsv();
        t.rows = rows;
        CHECK( read( t.bytes(), L"lap" ).error == PART );
    }
    t = TestCsv();
    t.start = 0.5;  // the halves of two laps
    CHECK( read( t.bytes(), L"lap" ).error == PART );
    t = TestCsv();
    t.badRow = 600;
    t.badColumn = "LapDistPct";
    t.badText = "0.4";
    CHECK( read( t.bytes() ).error == PART );

    // Pit lane, pit stop
    for( const char* type : { "1", "2" } )
    {
        t = TestCsv();
        t.badRow = 600;
        t.badColumn = "PositionType";
        t.badText = type;
        CHECK( read( t.bytes() ).error == PIT );
    }

    // Damaged
    for( const char* column : { "LapDistPct", "VelocityX", "Brake", "PositionType" } )
        for( const char* text : { "", "nan", "inf", "1e300", "1e999", "x", "0.5x", "\"1\"", "1,1" } )
        {
            t = TestCsv();
            t.badRow = 600;
            t.badColumn = column;
            t.badText = text;
            if( strcmp( text, "1e300" ) != 0 || strcmp( column, "PositionType" ) != 0 && strcmp( column, "LapDistPct" ) != 0 )
                CHECK( read( t.bytes() ).error == DAMAGED );
        }
    for( const std::string& column : TestCsv().columns )
    {
        t = TestCsv();
        for( std::string& c : t.columns )
            if( c == column )
                c = "Other";
        CHECK( read( t.bytes() ).error == ( column == "Speed" || column == "Gear" || column == "Clutch" ? "" : DAMAGED ) );
    }
    CHECK( read( good.substr( 0, good.size() - 12 ) ).error == DAMAGED );  // the last line is cut off
    CHECK( read( "" ).error == DAMAGED && read( "\n\n" ).error == DAMAGED && read( std::string( 100000, '\0' ) ).error == DAMAGED && read( std::string( 100000, '\xff' ) ).error == DAMAGED );

    const std::wstring path = folder + L"\\lap.csv";
    CHECK( garage61ReadLap( path, geom, always ).error == CLOSED );
    const HANDLE big = CreateFileW( path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL );
    CHECK( SetFilePointer( big, ( 64 << 20 ) + 1, NULL, FILE_BEGIN ) != INVALID_SET_FILE_POINTER && SetEndOfFile( big ) );
    CloseHandle( big );
    CHECK( garage61ReadLap( path, geom, always ).error == DAMAGED );

    // Progress goes up to 100, and stops the reading
    writeBytes( path, good );
    int last = -1;
    bool rising = true;
    r = garage61ReadLap( path, geom, [&]( int percent ) { rising &= percent >= last && percent <= 100; last = percent; return true; } );
    CHECK( rising && last == 100 && r.laps.size() == 1 );
    for( const int at : { 0, 1, 100 } )
    {
        r = garage61ReadLap( path, geom, [at]( int percent ) { return percent < at; } );
        CHECK( r.error == "Stopped" && r.laps.empty() );
    }
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

static void test_garage61_names()
{
    CHECK( garage61SameName( "Road America (Full Course)", "Road America (Full Course)" ) );
    CHECK( garage61SameName( "Mercedes-AMG GT3 2020", "mercedes amg gt3 2020" ) );
    CHECK( garage61SameName( "N\xc3\xbcrburgring", "N\xc3\x9cRBURGRING" ) );
    CHECK( garage61SameName( "N\xc3\xbcrburgring", "Nu\xcc\x88rburgring" ) );  // u with a separate diaeresis
    CHECK( !garage61SameName( "N\xc3\xbcrburgring", "Nurburgring" ) );
    CHECK( !garage61SameName( "Road America (Full Course)", "Road America (Bend)" ) );
    CHECK( !garage61SameName( "Road America (Full Course)", "Road America" ) );
    CHECK( !garage61SameName( "", "" ) && !garage61SameName( "Spa", "" ) && !garage61SameName( "", "Spa" ) && !garage61SameName( "-", "()" ) );
}

static void test_garage61_import()
{
    const std::wstring folder = testFolder(), path = folder + L"\\" + CSV_NAME + L".CSV", saved = folder + L"\\spa_2024__gt3.saved.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    writeBytes( path, TestCsv().bytes() );
    LapImport import;
    const auto finish = [&]() { for( int i = 0; i < 1000 && import.state().status == "reading"; ++i ) { Sleep( 10 ); import.tick(); } };
    import.start( path, SlipGeom() );
    CHECK( import.state().garage61 && import.state().status == "reading" );
    finish();
    const PanelImport& s = import.state();
    CHECK( s.status == "done" && s.garage61 && s.car == "Test Car GT3" && s.track == "Spa (Grand Prix)" );
    CHECK( s.laps == std::vector<std::string>( { "20.000" } ) && s.fastest == 0 );

    // Saved with the session's names, and found again for them
    CHECK( import.use( s.id, 0, [&]( const Lap& lap )
    {
        CHECK( lap.track.empty() && lap.car.empty() );
        CHECK( !lapSaveTo( folder, lap ) );
        Lap copy = lap;
        copy.track = "spa 2024";
        copy.car = "gt3";
        return lapSaveTo( folder, copy );
    } ) && s.saved == 0 );
    LapStore store;
    store.load( folder, "spa 2024", "gt3", 0 );
    RowData d;
    CHECK( store.preset( "saved" ) && store.preset( "saved" )->time == 20 && store.preset( "saved" )->driver == s.driver && store.preset( "saved" )->trace.at( 0.7f, d ) && d.throttle == 0.25f && isnan( d.delta ) );

    PanelState state;
    state.import = s;
    state.import.session = "spa_2024__gt3";
    state.import.sessionTrack = "Spa (Endurance)";
    state.import.sessionCar = "Test Car GT3";
    state.import.sameCar = true;
    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( state ) ).empty() );
    const picojson::value& i = v.get( "import" );
    CHECK( i.get( "garage61" ).evaluate_as_boolean() && i.get( "session" ).to_str() == "spa_2024__gt3" && i.get( "sessionTrack" ).to_str() == "Spa (Endurance)" );
    CHECK( i.get( "sessionCar" ).to_str() == "Test Car GT3" && i.get( "sameCar" ).is<bool>() && i.get( "sameCar" ).get<bool>() && i.get( "sameTrack" ).is<bool>() && !i.get( "sameTrack" ).get<bool>() );

    import.start( folder + L"\\missing.ibt", SlipGeom() );
    CHECK( !import.state().garage61 );
    finish();
    import.start( path, SlipGeom() );  // closed while reading
    import.close();
    import.tick();
    CHECK( import.state().status.empty() && !import.state().garage61 );
    bool deleted = false;
    for( int n = 0; n < 500 && !deleted; ++n )
    {
        deleted = DeleteFileW( path.c_str() ) != 0;
        if( !deleted )
            Sleep( 10 );
    }
    CHECK( deleted );
    DeleteFileW( saved.c_str() );
    CHECK( RemoveDirectoryW( folder.c_str() ) );
}

// ---- Gear in laps, packets and imports ----

static void test_gear_values()
{
    for( int gear = -1; gear <= 15; ++gear )
        CHECK( validGear( gear ) );
    for( const double bad : { -2.0, 16.0, 2.5, -0.5, 99.0, 1e300, (double)GEAR_UNKNOWN, (double)NAN, (double)INFINITY } )
        CHECK( !validGear( bad ) );
    CHECK( RowData().gear == GEAR_UNKNOWN );

    // The made-up driving: 2 to 5, one every 1.5 s
    for( int i = 0; i < 9; ++i )
        CHECK( sampleRowData( i * 1.5 + 0.1 ).gear == 2 + i % 4 && sampleRowData( i * 1.5 + 1.4 ).gear == 2 + i % 4 );
    CHECK( validGear( sampleRowData( 1e7 ).gear ) );
}

static void test_gear_trace()
{
    const auto between = []( int first, int second )
    {
        LapTrace trace;
        RowData a = lapSample( 0.5 ), b = lapSample( 0.505 ), d;
        a.gear = first;
        b.gear = second;
        trace.add( 0.5f, a, 50 );
        CHECK( trace.add( 0.505f, b, 50.05 ) );
        CHECK( trace.at( 0.5f, d ) && d.gear == first && trace.at( 0.505f, d ) && d.gear == second );
        for( const float pct : { 0.501f, 0.5025f, 0.5045f } )
            CHECK( trace.at( pct, d ) && d.gear == first );
    };
    between( 2, 4 );    // never 3
    between( 4, 2 );
    between( 3, 0 );
    between( GEAR_UNKNOWN, 3 );
    between( 3, GEAR_UNKNOWN );
}

// A lap file as older versions write it: SGL1, or SGL2 with gears
static std::string oldLapBytes( const Lap& lap, bool withGears = false )
{
    std::string out = withGears ? "SGL2" : "SGL1", values, gears;
    const auto put = []( std::string& to, const auto& v ) { to.append( (const char*)&v, sizeof(v) ); };
    put( out, (int)LAP_BINS );
    put( out, lap.time );
    put( out, lap.geom );
    for( const std::string& text : { lap.driver, lap.track, lap.car } )
        out += (char)text.size() + text;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        const bool filled = lap.trace.getBin( i, d ), delta = !isnan( d.delta );
        out += (char)( ( filled ? 1 : 0 ) + ( d.extra ? 2 : 0 ) + ( delta ? 4 : 0 ) );
        for( const float v : { d.slip.vx, d.slip.vy, d.slip.yawRate, d.slip.steer, d.throttle, d.brake, d.lat, d.lon, delta ? d.delta : 0.0f } )
            put( values, v );
        if( withGears )
            gears += (char)d.gear;
    }
    return out + values + gears;
}

static void test_gear_files()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const Lap in = testLap( 99, "Jo" );
    Lap out;
    const auto same = [&]( bool gears, bool headings = false )
    {
        for( int i = 0; i < LAP_BINS; ++i )
        {
            RowData a, b;
            const bool hadIt = in.trace.getBin( i, a );
            if( !gears )
                a.gear = GEAR_UNKNOWN;
            if( !headings )
                a.heading = NAN;
            if( out.trace.getBin( i, b ) != hadIt || !sameRow( a, b ) )
                return false;
        }
        return true;
    };
    CHECK( lapWrite( path, in ) && lapRead( path, out ) && same( true, true ) );
    CHECK( readBytes( path ).substr( 0, 4 ) == "SGL4" );
    const std::string good = oldLapBytes( in, true ), old = oldLapBytes( in );

    const auto reads = [&]( const std::string& bytes ) { writeBytes( path, bytes ); out = Lap(); return lapRead( path, out ); };
    CHECK( reads( old ) && out.time == 99 && out.driver == "Jo" && out.track == "spa" && out.car == "gt3" && same( false ) );
    CHECK( lapWrite( path, out ) && lapRead( path, out ) && same( false ) );
    CHECK( reads( good ) && out.time == 99 && out.driver == "Jo" && same( true ) );

    // The size belongs to the format
    CHECK( !reads( old.substr( 0, old.size() - 1 ) ) && !reads( good.substr( 0, good.size() - 1 ) ) );
    CHECK( !reads( "SGL1" + good.substr( 4 ) ) && !reads( "SGL2" + old.substr( 4 ) ) );

    // Bin 50 has no values, but a bad byte there is damage too
    for( const int bin : { 0, 50, 51, LAP_BINS - 1 } )
    {
        std::string s = good;
        for( const int gear : { -2, 16, 99, 127, -127 } )
        {
            s[old.size() + bin] = (char)gear;
            CHECK( !reads( s ) );
        }
        for( const int gear : { -1, 0, 15, GEAR_UNKNOWN } )
        {
            s[old.size() + bin] = (char)gear;
            RowData d;
            CHECK( reads( s ) && ( bin % 50 == 0 || out.trace.getBin( bin, d ) && d.gear == gear ) );
        }
    }
    DeleteFileW( path.c_str() );
    CHECK( RemoveDirectoryW( folder.c_str() ) );
}

static void test_gear_packets()
{
    Packet in = fullSample(), out;
    for( const int gear : { -1, 0, 1, 8, 15 } )
    {
        in.data.gear = gear;
        CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && out.data.gear == gear && out.data.extra && out.data.delta == in.data.delta );
    }
    in.driving = false;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && out.data.gear == GEAR_UNKNOWN );
    in.driving = true;
    in.data.gear = GEAR_UNKNOWN;
    const std::string without = encodePacket( in, KEY );
    CHECK( without.find( "gear" ) == std::string::npos );
    CHECK( decodeStr( without, KEY, out ) && out.data.extra && out.data.gear == GEAR_UNKNOWN );

    const auto with = [&]( const std::string& gear )
    {
        return decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"driving\":true,\"slip\":{\"VelocityX\":7,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                      ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}"
                                      ",\"inputs\":{\"throttle\":0.5,\"brake\":0,\"lat\":1,\"lon\":2,\"delta\":0.5" + gear + "}}" ), KEY, out ) &&
               out.data.extra && out.data.throttle == 0.5f && out.data.delta == 0.5f;
    };
    CHECK( with( ",\"gear\":3" ) && out.data.gear == 3 );
    CHECK( with( "" ) && out.data.gear == GEAR_UNKNOWN );
    for( const char* bad : { "2.5", "99", "-2", "16", "-128", "\"3\"", "null", "true", "[3]", "1e300" } )
        CHECK( with( std::string( ",\"gear\":" ) + bad ) && out.data.gear == GEAR_UNKNOWN );
}

static void test_heading_packets()
{
    Packet in = fullSample(), out;
    in.data.gear = 3;
    for( const float heading : { 0.0f, (float)-PI, 6.2f, -7.0f, 7.0f } )
    {
        in.data.heading = heading;
        CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && out.data.heading == heading && out.data.extra && out.data.gear == 3 );
    }
    in.driving = false;
    CHECK( decodeStr( encodePacket( in, KEY ), KEY, out ) && isnan( out.data.heading ) );
    in.driving = true;
    for( const float unknown : { (float)NAN, (float)INFINITY, 7.01f, -1e30f } )
    {
        in.data.heading = unknown;
        const std::string without = encodePacket( in, KEY );
        CHECK( without.find( "heading" ) == std::string::npos );   // not 0, which is north
        CHECK( decodeStr( without, KEY, out ) && isnan( out.data.heading ) && out.data.extra && out.data.gear == 3 );
    }

    const auto with = [&]( const std::string& heading )
    {
        return decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"driving\":true,\"slip\":{\"VelocityX\":7,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                      ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14},\"lap\":{\"pct\":0.5,\"track\":\"spa\"}"
                                      ",\"inputs\":{\"throttle\":0.5,\"brake\":0,\"lat\":1,\"lon\":2,\"delta\":0.5,\"gear\":3" + heading + "}}" ), KEY, out ) &&
               out.data.extra && out.data.throttle == 0.5f && out.data.delta == 0.5f && out.data.gear == 3 && out.lap.valid;
    };
    CHECK( with( ",\"heading\":0" ) && out.data.heading == 0 );
    CHECK( with( ",\"heading\":-1.5" ) && out.data.heading == -1.5f );
    CHECK( with( "" ) && isnan( out.data.heading ) );
    for( const char* bad : { "7.0001", "-7.0001", "1e300", "\"1\"", "null", "true", "[1]", "{}" } )
        CHECK( with( std::string( ",\"heading\":" ) + bad ) && isnan( out.data.heading ) );
    CHECK( !with( ",\"heading\":1e999" ) );   // picojson can't read it at all
}

static void test_gear_imports()
{
    const std::wstring folder = testFolder(), ibt = folder + L"\\a.ibt", csv = folder + L"\\" + CSV_NAME + L".csv";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const auto gears = []( const IbtLaps& r, size_t laps, int first, int second )
    {
        bool ok = r.error.empty() && r.laps.size() == laps;
        for( const Lap& lap : r.laps )
        {
            RowData d;
            ok = ok && lap.trace.at( 0.25f, d ) && d.gear == first && lap.trace.at( 0.75f, d ) && d.gear == second;
        }
        return ok;
    };

    const auto readIbt = [&]( const TestIbt& t ) { writeBytes( ibt, t.bytes() ); return ibtReadLaps( ibt, SlipGeom(), always ); };
    TestIbt t;
    CHECK( gears( readIbt( t ), 3, 3, 4 ) );
    t.gear = -1;
    CHECK( gears( readIbt( t ), 3, -1, 0 ) );
    t.gear = 99;
    CHECK( gears( readIbt( t ), 3, GEAR_UNKNOWN, GEAR_UNKNOWN ) );
    t = TestIbt();
    t.leaveOut = "Gear";
    CHECK( gears( readIbt( t ), 3, GEAR_UNKNOWN, GEAR_UNKNOWN ) );  // not neutral

    const auto readCsv = [&]( const TestCsv& c ) { writeBytes( csv, c.bytes() ); return garage61ReadLap( csv, SlipGeom(), always ); };
    TestCsv c;
    CHECK( gears( readCsv( c ), 1, 3, 4 ) );
    c.badRow = 300;     // at a quarter of the lap
    c.badColumn = "Gear";
    for( const char* odd : { "99", "2.5", "-2", "-128" } )
    {
        c.badText = odd;
        const IbtLaps r = readCsv( c );
        RowData d;
        CHECK( r.laps.size() == 1 && r.laps[0].trace.at( 0.2505f, d ) && d.gear == GEAR_UNKNOWN );
    }
    for( const char* bad : { "", "x", "N", "nan" } )
    {
        c.badText = bad;
        CHECK( !readCsv( c ).error.empty() );
    }
    c = TestCsv();
    std::replace( c.columns.begin(), c.columns.end(), std::string( "Gear" ), std::string( "Other" ) );
    CHECK( gears( readCsv( c ), 1, GEAR_UNKNOWN, GEAR_UNKNOWN ) );

    CHECK( DeleteFileW( ibt.c_str() ) && DeleteFileW( csv.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

// ---- Corners and optimum laps ----

// Part of a lap at one speed. The lengths of a lap add up to 1.
struct Piece { double length, seconds; float throttle; };

// `marker` is in every bin, to see which lap a bin of an optimum is from
static Lap pieceLap( const std::vector<Piece>& pieces, int marker = 0, const char* driver = "", SlipGeom geom = { 1.1f, 1.2f, 13 } )
{
    Lap lap;
    lap.driver = driver;
    lap.track = "spa";
    lap.car = "gt3";
    lap.geom = geom;
    lap.mark = LapMark::Clean;
    size_t p = 0;
    double from = 0, seconds = 0;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        const double pos = (double)i / LAP_BINS;
        while( p + 1 < pieces.size() && pos >= from + pieces[p].length - 1e-9 )
        {
            from += pieces[p].length;
            seconds += pieces[p].seconds;
            ++p;
        }
        lap.at.push_back( (float)( seconds + std::max( 0.0, pos - from ) / pieces[p].length * pieces[p].seconds ) );
        RowData d;
        d.extra = true;
        d.throttle = pieces[p].throttle;
        d.slip.vx = (float)( pieces[p].length / pieces[p].seconds * 1000 );
        d.slip.steer = (float)marker;
        d.gear = marker % 8;
        d.delta = 0.5f;
        // Around a circle
        const double angle = 2 * PI * ( i + 0.5 ) / LAP_BINS;
        d.heading = (float)-angle;
        lap.path.push_back( { (float)( 100 * cos( angle ) - 100 ), (float)( 100 * sin( angle ) ) } );
        lap.trace.setBin( i, d );
    }
    for( size_t i = p; i < pieces.size(); ++i )
        seconds += pieces[i].seconds;
    lap.time = (float)seconds;
    return lap;
}

static Lap withoutTimes( Lap lap )
{
    lap.at.clear();
    return lap;
}

static double cornerTime( const Lap& lap, int first, int end )
{
    return (double)( end == LAP_BINS ? lap.time : lap.at[end] ) - lap.at[first];
}

static int markerAt( const Lap& lap, float pct )
{
    RowData d;
    return lap.trace.at( pct, d ) ? (int)d.slip.steer : -1;
}

// Three corners with two straights between them, which are 4 s each
static std::vector<Piece> threeCorners( double a, double b, double c )
{
    return { { 0.1, a, 0.3f }, { 0.2, 4, 1 }, { 0.1, b, 0.5f }, { 0.2, 4, 0.96f }, { 0.4, c, 0.9f } };
}

static void test_corner_borders()
{
    const auto are = []( const Lap& lap, const std::vector<int>& want )
    {
        const std::vector<int> got = cornerBorders( lap );
        bool ok = got.size() == want.size() && got[0] == 0;
        for( size_t i = 0; ok && i < got.size(); ++i )
            ok = abs( got[i] - want[i] ) <= 2;
        if( !ok )
            for( const int b : got )
                printf( "  border at %d\n", b );
        return ok;
    };
    // With times, and with the ones estimated from the speed
    const auto both = [&]( const std::vector<Piece>& pieces, const std::vector<int>& want )
    {
        const Lap lap = pieceLap( pieces );
        return are( lap, want ) && are( withoutTimes( lap ), want );
    };
    CHECK( both( threeCorners( 4, 3, 9 ), { 0, 2200, 4600 } ) );
    // Half a second before the lift, however fast the car is there
    CHECK( both( { { 0.2, 5, 0 }, { 0.15, 3, 1 }, { 0.15, 1, 1 }, { 0.5, 11, 0 } }, { 0, 4000 - 600 } ) );
    // A short lift is no corner, a longer one is
    CHECK( both( { { 0.2, 5, 0 }, { 0.1, 2, 1 }, { 0.01, 0.2, 0 }, { 0.09, 1.8, 1 }, { 0.6, 11, 0 } }, { 0, 3000 } ) );
    CHECK( both( { { 0.2, 5, 0 }, { 0.1, 2, 1 }, { 0.02, 0.4, 0 }, { 0.08, 1.6, 1 }, { 0.6, 11, 0 } }, { 0, 2200, 3000 } ) );
    // A blip is no straight, but two with a short lift between them can be one
    CHECK( both( { { 0.2, 5, 0 }, { 0.025, 0.5, 1 }, { 0.775, 14.5, 0 } }, { 0 } ) );
    CHECK( both( { { 0.2, 5, 0 }, { 0.03, 0.6, 1 }, { 0.01, 0.2, 0.5f }, { 0.03, 0.6, 1 }, { 0.73, 13.6, 0 } }, { 0, 1960 } ) );
    // Across the line: a border at the line and one before the lift, also with a short lift at the line
    CHECK( both( { { 0.1, 2, 1 }, { 0.8, 16, 0 }, { 0.1, 2, 1 } }, { 0, 600 } ) );
    CHECK( both( { { 0.01, 0.2, 0 }, { 0.09, 2, 1 }, { 0.8, 16, 0 }, { 0.09, 2, 1 }, { 0.01, 0.2, 0 } }, { 0, 620 } ) );
    CHECK( both( { { 0.1, 2, 1 }, { 0.3, 6, 0 }, { 0.2, 4, 1 }, { 0.3, 6, 0 }, { 0.1, 2, 1 } }, { 0, 600, 4600 } ) );
    // Both sides of the line count for how long that straight is, and it can end too soon after the line
    CHECK( both( { { 0.04, 0.8, 1 }, { 0.94, 18.8, 0 }, { 0.02, 0.4, 1 } }, { 0, 120 } ) );
    CHECK( both( { { 0.04, 0.8, 1 }, { 0.96, 19.2, 0 } }, { 0 } ) );
    CHECK( both( { { 0.02, 0.4, 1 }, { 0.88, 17.6, 0 }, { 0.1, 2, 1 } }, { 0 } ) );
    // Full throttle up to the line, and a lift right there
    CHECK( both( { { 0.9, 18, 0 }, { 0.1, 2, 1 } }, { 0 } ) );
    // One corner: no full throttle, nothing else, no lap at all, or no throttle known
    CHECK( both( { { 0.5, 10, 0.94f }, { 0.5, 12, 0.3f } }, { 0 } ) && both( { { 1, 20, 1 } }, { 0 } ) && are( Lap(), { 0 } ) );
    Lap lap = pieceLap( threeCorners( 4, 3, 9 ) );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        lap.trace.getBin( i, d );
        d.extra = false;
        lap.trace.setBin( i, d );
    }
    CHECK( are( lap, { 0 } ) );

    // Positions that aren't known: a few in a straight are like a short lift, also at the start of an old lap
    const Lap all = pieceLap( threeCorners( 4, 3, 9 ) );
    lap.trace.clear();
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        all.trace.getBin( i, d );
        if( i >= 60 && ( i < 1200 || i >= 1250 ) )
            lap.trace.setBin( i, d );
    }
    CHECK( are( lap, { 0, 2200, 4600 } ) && are( withoutTimes( lap ), { 0, 2200, 4600 } ) );
}

static void test_optimum()
{
    const Lap best = pieceLap( threeCorners( 4, 4, 8 ), 1 );    // 24 s
    const std::vector<int> borders = cornerBorders( best );
    CHECK( borders.size() == 3 );
    Lap optimum;
    CHECK( improveOptimum( optimum, best, borders ) );
    CHECK( optimum.time == best.time && optimum.at == best.at && optimum.track == "spa" && optimum.mark == LapMark::Clean );
    CHECK( markerAt( optimum, 0.05f ) == 1 && markerAt( optimum, 0.99f ) == 1 );
    // Equal is not faster
    CHECK( !improveOptimum( optimum, best, borders ) && !improveOptimum( optimum, pieceLap( threeCorners( 4, 4, 8 ), 2 ), borders ) );

    // Slower overall, faster in the second corner: only that one changes
    const Lap second = pieceLap( threeCorners( 6, 3, 9 ), 2 );
    CHECK( second.time > best.time && improveOptimum( optimum, second, borders ) );
    CHECK( fabs( optimum.time - 23 ) < 1e-4 );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        const bool theirs = i >= borders[1] && i < borders[2];
        const Lap& from = theirs ? second : best;
        RowData d, want;
        optimum.trace.getBin( i, d );
        from.trace.getBin( i, want );
        want.delta = NAN;
        const double start = theirs ? best.at[borders[1]] - second.at[borders[1]] : i >= borders[2] ? -1 : 0;
        if( !sameRow( d, want ) || fabs( optimum.at[i] - ( from.at[i] + start ) ) > 1e-4 )
        {
            CHECK( !"a bin of the optimum" );
            break;
        }
    }

    // Slower everywhere, or nothing that can be compared
    CHECK( !improveOptimum( optimum, pieceLap( threeCorners( 5, 5, 9 ), 3 ), borders ) );
    const Lap fast = pieceLap( threeCorners( 3, 2, 6 ), 4 );
    const float before = optimum.time;
    for( int what = 0; what < 5; ++what )
    {
        Lap lap = fast;
        if( what < 2 )
            lap.mark = what ? LapMark::Incident : LapMark::Unknown;
        else if( what == 2 )
            lap.at.clear();
        else if( what == 3 )
            lap.track = "spa endurance";
        else
        {
            Lap other;
            CHECK( improveOptimum( other, fast, borders ) );
            lap = other;  // an optimum itself
        }
        Lap none;
        CHECK( !improveOptimum( optimum, lap, borders ) && optimum.time == before );
        CHECK( improveOptimum( none, lap, borders ) == ( what == 3 ) );
    }

    // Other borders: the first two corners as one. 3 s faster there, 1 s slower in the last one.
    CHECK( improveOptimum( optimum, pieceLap( threeCorners( 2, 2, 9 ), 5 ), { 0, borders[2] } ) );
    CHECK( fabs( optimum.time - 20 ) < 1e-4 && markerAt( optimum, 0.05f ) == 5 && markerAt( optimum, 0.35f ) == 5 && markerAt( optimum, 0.8f ) == 1 );
    // Without full throttle the lap is one corner
    const Lap wet = pieceLap( { { 1, 19, 0.5f } }, 6 );
    CHECK( improveOptimum( optimum, wet, cornerBorders( wet ) ) && optimum.time == 19 && markerAt( optimum, 0.5f ) == 6 );

    // Unknown positions are taken over too
    Lap holes = pieceLap( threeCorners( 1, 1, 1 ), 7 );
    holes.trace.clear();
    for( int i = 0; i < LAP_BINS; i += 2 )
        holes.trace.setBin( i, RowData() );
    CHECK( improveOptimum( optimum, holes, borders ) && optimum.trace.filled() == LAP_BINS / 2 );
}

static void test_optimum_random()
{
    unsigned seed = 12345;
    const auto random = [&seed]( double from, double to ) { seed = seed * 1103515245 + 12345; return from + ( to - from ) * ( seed >> 16 & 0x7fff ) / 32767.0; };
    Lap best, optimum;
    std::vector<int> borders = { 0 };
    int moved = 0, improved = 0;
    for( int n = 1; n <= 200; ++n )
    {
        // Straights and corners of random length, in other places each time. Every other lap differs very little from the best one.
        std::vector<Piece> pieces;
        double left = 1;
        for( bool straight = false; left > 0; straight = !straight )
        {
            const double length = left < 0.1 ? left : random( 0.03, 0.09 );
            pieces.push_back( { length, length * random( 85, 100 ), straight ? 1.0f : 0.4f } );
            left = left < 0.1 ? 0 : left - length;
        }
        Lap lap = pieceLap( pieces, n );
        if( n % 2 == 0 )
        {
            lap = best;
            for( float& at : lap.at )
                at *= 1 + (float)random( 0, 1e-6 );
            for( int i = 1; i < LAP_BINS; ++i )
                lap.at[i] = std::min( lap.time, std::max( lap.at[i - 1], lap.at[i] ) );
        }
        if( best.time <= 0 || lap.time < best.time )
        {
            best = lap;
            const std::vector<int> now = cornerBorders( best );
            moved += now != borders;
            borders = now;
            CHECK( std::is_sorted( borders.begin(), borders.end() ) && std::adjacent_find( borders.begin(), borders.end() ) == borders.end() );
        }
        const Lap before = optimum;
        improved += improveOptimum( optimum, lap, borders );

        double sum = 0;
        for( size_t c = 0; c < borders.size(); ++c )
        {
            const int first = borders[c], end = c + 1 < borders.size() ? borders[c + 1] : LAP_BINS;
            const double was = before.time > 0 ? cornerTime( before, first, end ) : INFINITY;
            const double quickest = std::min( was, cornerTime( lap, first, end ) );
            CHECK( fabs( cornerTime( optimum, first, end ) - quickest ) < 1e-4 );
            sum += quickest;
        }
        CHECK( fabs( optimum.time - sum ) < 1e-4 );
        CHECK( ( n == 1 || optimum.time <= before.time ) && optimum.time <= best.time );
        CHECK( optimum.at[0] == 0 && std::is_sorted( optimum.at.begin(), optimum.at.end() ) && optimum.at.back() <= optimum.time );
    }
    CHECK( moved > 3 && improved > 10 && optimum.time < best.time - 1 );
}

static void test_optimum_sources()
{
    const SlipGeom one = { 1, 1, 10 }, two = { 2, 2, 20 };
    const Lap a = pieceLap( threeCorners( 4, 4, 8 ), 1, "Ann", one );
    const std::vector<int> borders = cornerBorders( a );
    const auto from = []( const Lap& lap, float pct, const char* driver, float ratio )
    {
        const LapSource s = lapSourceAt( lap, pct );
        return s.driver == driver && s.geom.steeringRatio == ratio;
    };
    CHECK( from( a, 0.5f, "Ann", 10 ) );    // a lap without sources
    Lap o;
    CHECK( improveOptimum( o, a, borders ) && from( o, 0, "Ann", 10 ) );
    CHECK( improveOptimum( o, pieceLap( threeCorners( 5, 3, 9 ), 2, "Bob", one ), borders ) );
    CHECK( improveOptimum( o, pieceLap( threeCorners( 5, 5, 7 ), 3, "Ann", two ), borders ) );
    CHECK( o.sources.size() == 3 && from( o, 0.05f, "Ann", 10 ) && from( o, 0.35f, "Bob", 10 ) && from( o, 0.9f, "Ann", 20 ) && from( o, 0.9999f, "Ann", 20 ) );
    CHECK( from( o, ( borders[1] - 0.5f ) / LAP_BINS, "Ann", 10 ) && from( o, ( borders[1] + 0.5f ) / LAP_BINS, "Bob", 10 ) );
    // Known already: used again. No longer used: gone.
    CHECK( improveOptimum( o, pieceLap( threeCorners( 3, 5, 9 ), 4, "Bob", one ), borders ) );
    CHECK( o.sources.size() == 2 && from( o, 0.05f, "Bob", 10 ) && from( o, 0.35f, "Bob", 10 ) && from( o, 0.9f, "Ann", 20 ) );
    for( const float pct : { -1.0f, 1.0f, (float)NAN } )
        CHECK( lapSourceAt( o, pct ).driver == o.driver );

    // As many drivers as fit in a file, each fastest in one of 300 corners
    std::vector<int> many;
    for( int i = 0; i < 300; ++i )
        many.push_back( i * 25 );
    Lap full;
    const Lap slow = pieceLap( { { 1, 30, 0 } }, 0, "0", one );
    CHECK( improveOptimum( full, slow, many ) );
    const auto fasterIn = [&]( int corner, int driver )
    {
        Lap lap = slow;
        lap.driver = std::to_string( driver );
        for( int i = many[corner] + 1; i < LAP_BINS; ++i )
            lap.at[i] = std::max( lap.at[many[corner]], lap.at[i] - 0.05f );
        lap.time -= 0.05f;
        return lap;
    };
    for( int n = 1; n < 255; ++n )
        CHECK( improveOptimum( full, fasterIn( n, n ), many ) );
    CHECK( full.sources.size() == 255 );
    const float before = full.time;
    CHECK( !improveOptimum( full, fasterIn( 270, 999 ), many ) && full.time == before && full.sources.size() == 255 );
    CHECK( improveOptimum( full, fasterIn( 270, 7 ), many ) && full.time < before && full.sources.size() == 255 );
    for( const int n : { 0, 1, 100, 254 } )
        CHECK( lapSourceAt( full, ( many[n] + 5.5f ) / LAP_BINS ).driver == std::to_string( n ) );
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    Lap read;
    CHECK( lapWrite( path, full ) && lapRead( path, read ) && read.sources.size() == 255 && read.source == full.source && read.sources[254].driver == full.sources[254].driver );
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

static void test_optimum_files()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const Lap best = pieceLap( threeCorners( 4, 4, 8 ), 1, "Ann" );
    const std::vector<int> borders = cornerBorders( best );
    Lap o, in;
    CHECK( improveOptimum( o, best, borders ) );
    CHECK( improveOptimum( o, pieceLap( threeCorners( 5, 3, 9 ), 2, "Bob", { 2, 3, 20 } ), borders ) );
    CHECK( improveOptimum( o, pieceLap( threeCorners( 5, 5, 7 ), 3, std::string( 128, 'c' ).c_str() ), borders ) );
    o.session = 12345678;
    CHECK( lapWrite( path, o ) && lapRead( path, in ) );
    CHECK( in.time == o.time && in.at == o.at && in.source == o.source && in.sources.size() == 3 && in.session == 12345678 && in.mark == LapMark::Clean );
    for( const float pct : { 0.0f, 0.05f, 0.35f, 0.9f, 0.9999f } )
    {
        const int marker = pct < 0.2f ? 1 : pct < 0.5f ? 2 : 3;
        const LapSource a = lapSourceAt( o, pct ), b = lapSourceAt( in, pct );
        RowData d;
        CHECK( a.driver == ( marker == 1 ? "Ann" : marker == 2 ? "Bob" : std::string( 128, 'c' ) ) && a.geom.cgToFront == ( marker == 2 ? 2 : 1.1f ) );
        CHECK( b.driver == a.driver && b.geom.cgToFront == a.geom.cgToFront && b.geom.cgToRear == a.geom.cgToRear && b.geom.steeringRatio == a.geom.steeringRatio );
        for( const Lap* lap : { &o, &in } )
            CHECK( lap->trace.at( pct, d ) && d.gear == marker && (int)d.slip.steer == marker && isnan( d.delta ) );
    }
    // It can be improved after a restart
    CHECK( improveOptimum( in, pieceLap( threeCorners( 3, 9, 9 ), 4, "Bob", { 2, 3, 20 } ), borders ) && in.sources.size() == 2 && fabs( in.time - ( o.time - 1 ) ) < 1e-4 );

    // A name that is too long isn't cut
    o.sources[1].driver += std::string( 129, 'x' );
    CHECK( !lapWrite( path, o ) );

    // Files of older versions have no times, but give borders
    for( const bool gears : { false, true } )
    {
        writeBytes( path, oldLapBytes( best, gears ) );
        Lap old;
        RowData d;
        CHECK( lapRead( path, old ) && old.at.empty() && old.sources.empty() && old.mark == LapMark::Unknown && old.session == 0 && old.time == best.time );
        CHECK( old.trace.at( 0.5f, d ) && d.gear == ( gears ? 1 : GEAR_UNKNOWN ) );
        const std::vector<int> theirs = cornerBorders( old );
        CHECK( theirs.size() == 3 && abs( theirs[1] - borders[1] ) <= 2 && abs( theirs[2] - borders[2] ) <= 2 );
        Lap none, was = in;
        CHECK( !improveOptimum( none, old, borders ) && !improveOptimum( was, old, borders ) );
        old.mark = LapMark::Clean;
        CHECK( !improveOptimum( none, old, borders ) && !improveOptimum( was, old, borders ) );
    }
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

// ---- Times and marks of recorded laps ----

static void test_lap_times()
{
    for( const int hz : { 20, 60 } )
    {
        TestDrive d( hz, 0.8 );
        d.drive( 0.2, 20, 25 );
        // 0.25 laps in 3 s, 0.25 in 8 s and half a lap in 9 s. iRacing says it was 0.3 s more.
        d.drive( 0.25, 12, -1 );
        d.drive( 0.25, 32, -1 );
        CHECK( d.drive( 0.5, 18, 20.3f ) == 0 && d.drive( 0.05, 20, -1 ) == 1 );
        const Lap* lap = d.rec.last();
        CHECK( lap->time == 20.3f && lap->at.size() == LAP_BINS && lap->sources.empty() && lap->mark == LapMark::Unknown );
        const double k = 20.3 / 20;
        for( const auto& known : std::vector<std::pair<double,double>>{ { 0, 0 }, { 0.1, 1.2 }, { 0.25, 3 }, { 0.4, 7.8 }, { 0.5, 11 }, { 0.75, 15.5 }, { 0.9, 18.2 } } )
            CHECK( fabs( lap->at[(int)( known.first * LAP_BINS )] - known.second * k ) < 0.05 );
        CHECK( lap->at[0] == 0 && std::is_sorted( lap->at.begin(), lap->at.end() ) );
        CHECK( lap->at.back() <= lap->time && lap->time - lap->at.back() < 0.05 );
        // The next lap starts where this one ended
        CHECK( d.drive( 0.95, 20, 20 ) == 0 && d.drive( 0.05, 20, -1 ) == 1 );
        for( const int i : { 1, 2, 800, 4000, 7999 } )
            CHECK( fabs( d.rec.last()->at[i] - 20.0 * i / LAP_BINS ) < 0.01 );
    }
}

// A lap has no gap at the line, also when the next one's first sample is closer to it than this one's
static void test_lap_across_line()
{
    LapRecorder rec;
    double t = 1000;
    float lastLap = 25;
    const auto feed = [&]( double pct )
    {
        t += 0.05;
        return rec.add( makeLapPos( pct, "spa", lastLap, false ), lapSample( pct ), { 1, 2, 3 }, t );
    };
    const double step = 0.0025;  // 20 bins
    for( int i = 0; i <= 40; ++i )
        CHECK( !feed( 0.899 + step * i ) );
    for( int i = 0; i < 400; ++i )
        CHECK( !feed( 0.0015 + step * i ) );
    CHECK( !feed( 0.0005 ) );
    lastLap = 20;
    int completed = 0;
    for( int i = 1; i <= 80; ++i )
        completed += feed( 0.0005 + step * i );
    CHECK( completed == 1 && rec.last() && rec.last()->time == 20 );
    CHECK( rec.last() && rec.last()->trace.filled() == LAP_BINS );
}

// A sample exactly on the line, which is 1 and not 0, neither ends the lap before it nor keeps the next one from starting
static void test_lap_on_line()
{
    LapRecorder rec;
    int completed = 0;
    for( int i = 0; i <= 520; ++i )
    {
        const double pct = i == 40 || i == 440 ? 1 : fmod( 0.9 + 0.0025 * i, 1 );
        completed += rec.add( makeLapPos( pct, "spa", i < 445 ? 25.0f : 20.0f, false ), lapSample( pct ), { 1, 2, 3 }, 1000 + 0.05 * i );
        CHECK( rec.dropped().empty() );
    }
    CHECK( completed == 1 && rec.last() && rec.last()->time == 20 && rec.last()->trace.filled() == LAP_BINS );
}

// A lap that is dropped says why, once
static void test_lap_dropped()
{
    // Starts a lap and drives to 0.5035. Then the clock runs on by `pause` while the car moves by `step`.
    const auto after = []( double pause, double step )
    {
        LapRecorder rec;
        double t = 1000, pct = 0.901;
        const auto feed = [&]( double dt, double by )
        {
            t += dt;
            pct = fmod( pct + by, 1 );
            rec.add( makeLapPos( pct, "spa", 25, false ), lapSample( pct ), { 1, 2, 3 }, t );
            return rec.dropped();
        };
        for( int i = 0; i < 241; ++i )
            CHECK( feed( 0.05, 0.0025 ).empty() );
        const std::string why = feed( pause, step );
        CHECK( feed( 0.05, 0.0025 ).empty() );
        printf( "dropped: '%s'\n", why.c_str() );
        return why;
    };
    CHECK( after( 0.05, 0.0025 ).empty() );
    CHECK( after( 0.3, 0.015 ) == "the car went from 50.35% to 51.85% in 0.300 s" );
    CHECK( after( 0.05, 0.2 ) == "the car went from 50.35% to 70.35% in 0.050 s" );

    // iRacing never gives its time
    LapRecorder rec;
    std::string why;
    int times = 0;
    for( int i = 0; i < 520; ++i )
    {
        const double pct = fmod( 0.9 + 0.0025 * i, 1 );
        CHECK( !rec.add( makeLapPos( pct, "spa", 25, false ), lapSample( pct ), { 1, 2, 3 }, 1000 + 0.05 * i ) );
        if( !rec.dropped().empty() )
        {
            why = rec.dropped();
            ++times;
        }
    }
    CHECK( times == 1 && why == "it took 20.000 s, but iRacing's last lap time is 25.000" );
}

static void test_lap_marks()
{
    for( const int hz : { 20, 60 } )
    {
        // Into a lap of 20 s that ends as `drive` says
        const auto start = [hz]()
        {
            TestDrive d( hz, 0.8 );
            d.incidents = 5;
            d.drive( 0.4, 20, 25 );
            return d;
        };
        const auto seconds = []( TestDrive& d, double s, float official = -1 ) { return d.drive( s / 20, 20, official ); };
        const auto is = []( const TestDrive& d, LapMark mark ) { return d.rec.last() && d.rec.last()->mark == mark; };
        const double step = 1.0 / hz;

        // A clean lap waits for its time and for incidents
        TestDrive d = start();
        CHECK( seconds( d, 16, 20 ) == 0 && seconds( d, INCIDENT_DELAY - 0.1 ) == 0 && !d.rec.last() );
        CHECK( seconds( d, 0.2 ) == 1 && is( d, LapMark::Clean ) && d.last() == 20 );
        CHECK( seconds( d, 2 ) == 0 );

        // In mid-lap. That lap doesn't wait, and the next one is clean again.
        d = start();
        seconds( d, 8 );
        d.incidents = 6;
        CHECK( seconds( d, 8, 20 ) == 0 && seconds( d, 0.5 ) == 1 && is( d, LapMark::Incident ) );
        CHECK( seconds( d, 19.5, 20 ) == 0 && seconds( d, 3 ) == 1 && is( d, LapMark::Clean ) );

        // Counted after the line, before and after iRacing gave the time: it can be from either lap
        for( const double after : { 0.0, 0.1, 0.5, INCIDENT_DELAY - 0.2 } )
        {
            d = start();
            seconds( d, 16 - 2 * step, 20 );
            int completed = 0;
            while( d.pct > 0.5 )
            {
                if( after == 0 && d.pct + step / 20 >= 1 )
                    d.incidents = 7;    // in the first sample after the line
                completed += seconds( d, step, 20 );
            }
            if( after > 0 )
                completed += seconds( d, after );
            CHECK( completed == 0 );
            d.incidents = 7;
            CHECK( seconds( d, 1 ) == 1 && is( d, LapMark::Incident ) );
            CHECK( seconds( d, 18, 20 ) + seconds( d, 3, 20 ) == 1 && is( d, LapMark::Incident ) );
            CHECK( seconds( d, 17, 20 ) + seconds( d, 4, 20 ) == 1 && is( d, LapMark::Clean ) );
        }

        // Later than that it is only the new lap's
        d = start();
        CHECK( seconds( d, 16, 20 ) == 0 && seconds( d, INCIDENT_DELAY + 0.1 ) == 1 );
        d.incidents = 6;
        CHECK( seconds( d, 1 ) == 0 && is( d, LapMark::Clean ) );
        CHECK( seconds( d, 17, 20 ) + seconds( d, 3 ) == 1 && is( d, LapMark::Incident ) );

        // Not known from the start, or from halfway. The lap doesn't wait either.
        d = start();
        d.incidents = -1;
        CHECK( seconds( d, 16, 20 ) == 0 && seconds( d, 0.4 ) == 1 && is( d, LapMark::Unknown ) );
        seconds( d, 10 );
        d.incidents = 5;
        CHECK( seconds( d, 9.6, 20.1f ) == 0 && seconds( d, 0.4 ) == 1 && is( d, LapMark::Unknown ) );
        CHECK( seconds( d, 19.6, 20 ) + seconds( d, 3 ) == 1 && is( d, LapMark::Clean ) );
        // An incident is one, also if the count wasn't known for a while
        d.incidents = -1;
        seconds( d, 2 );
        d.incidents = 9;
        CHECK( seconds( d, 16, 20 ) + seconds( d, 2 ) == 1 && is( d, LapMark::Incident ) );
        // A count that goes down is another count
        seconds( d, 2 );
        d.incidents = 0;
        CHECK( seconds( d, 16, 20 ) + seconds( d, 2 ) == 1 && is( d, LapMark::Incident ) );

        // Out of the car, no position or another session while it waits: the lap still counts for "Use my last lap"
        for( int what = 0; what < 4; ++what )
        {
            d = start();
            CHECK( seconds( d, 16, 20 ) == 0 && seconds( d, 0.5 ) == 0 );
            if( what == 0 )
                CHECK( d.rec.interrupt() && !d.rec.interrupt() );
            else if( what == 1 )
                CHECK( d.rec.add( LapPos(), RowData(), SlipGeom(), d.t + step ) );
            else
            {
                d.t -= 500;
                if( what == 3 )
                    d.incidents = 0;
                CHECK( seconds( d, step ) == 1 );
            }
            CHECK( d.last() == 20 && is( d, what == 3 ? LapMark::Incident : LapMark::Unknown ) );
            CHECK( seconds( d, 5 ) == 0 );
        }
        // Before it has its time it is dropped only if that doesn't come, as always
        d = start();
        CHECK( seconds( d, 16, 20 ) == 0 && !d.rec.interrupt() && seconds( d, 3 ) == 1 && is( d, LapMark::Clean ) );

        // The time comes after the wait
        d = start();
        CHECK( d.drive( 16.0 / 20, 20, 20, INCIDENT_DELAY + 0.3 ) == 0 && seconds( d, INCIDENT_DELAY + 0.1 ) == 0 );
        CHECK( seconds( d, 0.3 ) == 1 && is( d, LapMark::Clean ) );
    }
}

// ---- Presets ----

static void test_presets()
{
    const char* const all[] = { "best", "saved", "sessionBest", "sessionOptimum", "optimum" };
    LapStore s;
    s.load( L"", "spa", "gt3", 5 );
    unsigned v = s.version();
    const auto changed = [&]() { const bool c = s.version() != v; v = s.version(); return c; };
    // The chosen one, the one shown and its time
    const auto is = [&]( const char* chosen, const char* shown, double time ) { return s.chosen() == chosen && s.shown() == shown && fabs( shownTime( s ) - time ) < 1e-3; };

    // Every one can be chosen while there is none
    for( const char* preset : all )
    {
        s.choose( preset );
        CHECK( is( preset, "", 0 ) && !s.preset( preset ) && !changed() );
    }
    // No choice, also for anything unknown
    for( const char* preset : { "", "worst", "Best", "0" } )
    {
        s.choose( preset );
        CHECK( is( "best", "", 0 ) );
    }

    // Three laps of 25 s, less 1, 2 or 3 s in another corner each
    const auto lap = []( int marker, double a, double b, double c ) { return pieceLap( threeCorners( a, b, c ), marker ); };
    s.choose( "sessionOptimum" );
    CHECK( s.offer( lap( 1, 3, 5, 9 ) ) && is( "sessionOptimum", "sessionOptimum", 25 ) && changed() );
    CHECK( s.offer( lap( 2, 4, 3, 9 ) ) && is( "sessionOptimum", "sessionOptimum", 23 ) && !changed() );   // it gets better, but is no other lap
    CHECK( s.offer( lap( 3, 4, 5, 6 ) ) && is( "sessionOptimum", "sessionOptimum", 20 ) && !changed() );
    CHECK( presetTime( s, "best" ) == 23 && presetTime( s, "sessionBest" ) == 23 && fabs( presetTime( s, "optimum" ) - 20 ) < 1e-3 );
    RowData d;
    for( const auto& at : std::vector<std::pair<float,int>>{ { 0.05f, 1 }, { 0.35f, 2 }, { 0.8f, 3 } } )
        CHECK( s.reference()->trace.at( at.first, d ) && d.gear == at.second );

    // Laps that change nothing: with an incident, not known, or another track
    Lap bad = lap( 4, 1, 1, 1 );
    for( const LapMark mark : { LapMark::Incident, LapMark::Unknown } )
    {
        bad.mark = mark;
        CHECK( !s.offer( bad ) );
    }
    bad.mark = LapMark::Clean;
    bad.track = "monza";
    CHECK( !s.offer( bad ) && is( "sessionOptimum", "sessionOptimum", 20 ) && presetTime( s, "best" ) == 23 && presetTime( s, "sessionBest" ) == 23 && !changed() );

    // Each one by itself. Other presets that change behind it don't count.
    s.choose( "best" );
    CHECK( is( "best", "best", 23 ) && changed() );
    s.choose( "best" );
    CHECK( !changed() );
    s.choose( "sessionBest" );
    CHECK( is( "sessionBest", "sessionBest", 23 ) && changed() );
    s.choose( "optimum" );
    CHECK( is( "optimum", "optimum", 20 ) && changed() );
    CHECK( s.offer( lap( 5, 4, 3.5, 7 ) ) && presetTime( s, "best" ) == 22.5f && !changed() );
    s.choose( "sessionBest" );
    CHECK( changed() && s.offer( lap( 5, 4, 3.5, 6.5 ) ) && is( "sessionBest", "sessionBest", 22 ) && changed() );

    // The saved lap, first with the substitute
    s.choose( "saved" );
    CHECK( is( "saved", "sessionOptimum", 20 ) && changed() );
    CHECK( s.save( testLap( 95, "Pauly" ) ) && is( "saved", "saved", 95 ) && changed() );
    CHECK( s.save( testLap( 94 ) ) && is( "saved", "saved", 94 ) && changed() );
    CHECK( s.offer( lap( 6, 3, 3, 6 ) ) && is( "saved", "saved", 94 ) && !changed() );
    s.choose( "best" );
    CHECK( s.preset( "saved" ) && s.save( testLap( 96 ) ) && s.shown() == "best" );

    // What the user sees
    std::vector<PresetEntry> e = s.entries();
    CHECK( e.size() == 7 );
    const char* const labels[] = { "My best lap", "Saved lap: mine", "Session best lap", "Session optimum", "All-time optimum" };
    for( size_t i = 0; i < e.size() && i < 5; ++i )
        CHECK( e[i].id == all[i] && e[i].label == labels[i] && e[i].time == ( i == 1 ? "1:36.0" : "20.0" ) && validPreset( all[i] ) );
    CHECK( s.save( testLap( 95, "Pauly" ) ) && s.entries()[1].label == "Saved lap: Pauly" );
    s.load( L"", "monza", "gt3", 5 );
    CHECK( is( "best", "", 0 ) && changed() );  // the choice stays
    e = s.entries();
    CHECK( e.size() == 7 && e[1].label == "Saved lap" && e[1].time.empty() && e[3].time.empty() );
    CHECK( !validPreset( "" ) && !validPreset( "Best" ) && presetName( "sessionOptimum" ) == "Session optimum" && presetName( "" ).empty() );
}

// The team's presets. The user's car is "gt3".
static void test_team_presets()
{
    LapStore s;
    s.load( L"", "spa", "gt3", 5 );
    unsigned v = s.version();
    const auto changed = [&]() { const bool c = s.version() != v; v = s.version(); return c; };
    const auto lap = []( double a, double b, double c, const char* car = "gt3" ) { Lap l = pieceLap( threeCorners( a, b, c ) ); l.drivenCar = car; return l; };
    const auto times = [&]( double best, double optimum, double pauly, double austin )
    {
        const Lap* const laps[] = { s.preset( "teamBest" ), s.preset( "teamOptimum" ), s.preset( "mateOptimum", "Pauly" ), s.preset( "mateOptimum", "Austin" ) };
        const double want[] = { best, optimum, pauly, austin };
        bool ok = true;
        for( int i = 0; i < 4; ++i )
            ok = ok && fabs( ( laps[i] ? laps[i]->time : 0 ) - want[i] ) < 1e-3;
        if( !ok )
            printf( "  team best %.3f, team optimum %.3f, Pauly %.3f, Austin %.3f\n", laps[0] ? laps[0]->time : 0, laps[1] ? laps[1]->time : 0, laps[2] ? laps[2]->time : 0, laps[3] ? laps[3]->time : 0 );
        return ok;
    };
    const auto driverAt = [&]( float pct ) { const Lap* l = s.preset( "teamOptimum" ); return l ? lapSourceAt( *l, pct ).driver : std::string( "?" ); };

    // The user's laps count, and are the start for others'
    CHECK( times( 0, 0, 0, 0 ) );
    CHECK( s.offer( lap( 3, 5, 9, "" ) ) && times( 25, 25, 0, 0 ) && s.preset( "teamBest" )->driver.empty() );
    // The same car counts everywhere, corner by corner
    CHECK( s.offerTeam( "Pauly", lap( 5, 3, 10 ) ) && times( 25, 23, 26, 0 ) );
    CHECK( driverAt( 0.05f ).empty() && driverAt( 0.35f ) == "Pauly" && driverAt( 0.8f ).empty() );
    // Another car not in the team optimum
    CHECK( s.offerTeam( "Austin", lap( 2, 2, 2, "gtp" ) ) && times( 14, 23, 26, 14 ) && s.preset( "teamBest" )->driver == "Austin" );
    // And nothing of it is the user's own
    CHECK( presetTime( s, "best" ) == 25 && presetTime( s, "sessionBest" ) == 25 && presetTime( s, "sessionOptimum" ) == 25 && presetTime( s, "optimum" ) == 25 );
    CHECK( s.offer( lap( 6, 6, 5 ) ) && times( 14, 19, 26, 14 ) && fabs( presetTime( s, "sessionOptimum" ) - 21 ) < 1e-3 );

    // These count nowhere
    for( const LapMark mark : { LapMark::Incident, LapMark::Unknown } )
    {
        Lap bad = lap( 1, 1, 1 );
        bad.mark = mark;
        CHECK( !s.offerTeam( "Pauly", bad ) );
    }
    CHECK( !s.offerTeam( "Pauly", lap( 1, 1, 1, "" ) ) );   // an older version
    CHECK( !s.offerTeam( "", lap( 1, 1, 1 ) ) && !s.offerTeam( std::string( 129, 'x' ), lap( 1, 1, 1 ) ) );
    Lap elsewhere = lap( 1, 1, 1 );
    elsewhere.track = "monza";
    CHECK( !s.offerTeam( "Pauly", elsewhere ) && times( 14, 19, 26, 14 ) );

    // One teammate's optimum
    changed();
    s.choose( "mateOptimum", "Pauly" );
    CHECK( changed() && s.chosen() == "mateOptimum" && s.chosenMate() == "Pauly" && s.shown() == "mateOptimum" && s.reference() == s.preset( "mateOptimum", "Pauly" ) );
    CHECK( lapLabel( *s.reference(), s.shown() ) == "Pauly's optimum 26.0" );
    CHECK( s.offerTeam( "Pauly", lap( 3, 6, 10 ) ) && times( 14, 19, 24, 14 ) && !changed() );          // better, but no other lap
    CHECK( s.offerTeam( "Austin", lap( 1, 3, 3, "gtp" ) ) && !changed() );                              // somebody else's
    s.choose( "mateOptimum", "Austin" );
    CHECK( changed() && fabs( shownTime( s ) - 13 ) < 1e-3 );                                           // the same preset, another lap
    CHECK( s.offerTeam( "Austin", lap( 7, 7, 7 ) ) && changed() && times( 14, 19, 24, 29 ) );           // another car: starts again
    CHECK( s.offerTeam( "Austin", lap( 7, 7, 6 ) ) && !changed() && times( 14, 19, 24, 28 ) );
    s.choose( "mateOptimum", "Zo\xc3\xab" );                                                            // not there yet: the substitute
    CHECK( changed() && s.chosenMate() == "Zo\xc3\xab" && s.shown() == "sessionOptimum" );
    CHECK( s.offerTeam( "Zo\xc3\xab", lap( 8, 8, 8 ) ) && changed() && s.shown() == "mateOptimum" );

    // Without a name it is no choice
    for( const std::string& name : { std::string(), std::string( 129, 'x' ) } )
    {
        s.choose( "mateOptimum", name );
        CHECK( s.chosen() == "best" && s.chosenMate().empty() );
    }
    s.choose( "teamBest", "Pauly" );
    changed();
    CHECK( s.chosen() == "teamBest" && s.chosenMate().empty() && lapLabel( *s.reference(), s.shown() ) == "Team best lap (Austin) 14.0" );
    CHECK( s.offerTeam( "Pauly", lap( 1, 1, 1 ) ) && changed() && s.reference()->driver == "Pauly" );

    // What the user sees: the chosen teammate is always there, once
    const auto mates = [&]( const std::vector<std::string>& names )
    {
        std::string all;
        const std::vector<PresetEntry> e = s.entries( names );
        for( size_t i = 7; i < e.size(); ++i )
            all += e[i].label + "=" + e[i].name + "=" + e[i].time + ( e[i].id == "mateOptimum" ? ";" : "?" );
        return all;
    };
    std::vector<PresetEntry> e = s.entries();
    CHECK( e.size() == 7 && e[5].id == "teamBest" && e[5].label == "Team best lap: Pauly" && e[5].time == "11.0" && e[6].id == "teamOptimum" && e[6].label == "Team session optimum" && e[6].name.empty() );
    CHECK( mates( { "Pauly", "Bert" } ) == "Bert's optimum=Bert=;Pauly's optimum=Pauly=11.0;" );
    s.choose( "mateOptimum", "Gone" );
    CHECK( mates( {} ) == "Gone's optimum=Gone=;" && mates( { "Gone", "Bert" } ) == "Bert's optimum=Bert=;Gone's optimum=Gone=;" );
    changed();

    // Everything goes with the session, the track or the car
    s.endSession();
    CHECK( times( 11, 11, 11, 28 ) && !changed() );         // it has a number: iRacing can come back to it
    s.setSession( 6 );
    CHECK( times( 0, 0, 0, 0 ) && presetTime( s, "best" ) == 25 );
    CHECK( s.offerTeam( "Pauly", lap( 5, 3, 10 ) ) && times( 26, 26, 26, 0 ) );
    CHECK( s.offer( lap( 3, 5, 9 ) ) && times( 25, 23, 26, 0 ) );   // here the user comes later
    s.load( L"", "spa", "gtp", 6 );
    CHECK( times( 0, 0, 0, 0 ) && s.chosenMate() == "Gone" );
    // Before the user's own first lap there are no corners: whole laps are compared
    CHECK( s.offerTeam( "Austin", lap( 3, 5, 9, "gtp" ) ) && s.offerTeam( "Austin", lap( 5, 3, 10, "gtp" ) ) && times( 25, 25, 0, 25 ) );
    s.load( L"", "monza", "gtp", 6 );
    CHECK( times( 0, 0, 0, 0 ) );
    s.load( L"", "spa", "", 6 );
    CHECK( !s.offerTeam( "Pauly", lap( 1, 1, 1 ) ) );       // the user's car isn't known yet
    s.load( L"", "spa", "gt3", 0 );
    CHECK( s.offerTeam( "Pauly", lap( 1, 1, 1 ) ) && times( 11, 11, 11, 0 ) );
    s.endSession();
    CHECK( times( 0, 0, 0, 0 ) );

    // After a restart they start with the user's laps from disk, and nothing of the teammates' is there
    const std::wstring folder = testFolder();
    s.load( folder, "spa", "gt3", 7 );
    CHECK( s.offer( lap( 3, 5, 9 ) ) && s.offer( lap( 5, 3, 9 ) ) && s.offerTeam( "Pauly", lap( 1, 1, 1 ) ) && times( 11, 11, 11, 0 ) );
    int files = 0;
    WIN32_FIND_DATAW found;
    const HANDLE h = FindFirstFileW( ( folder + L"\\*.lap" ).c_str(), &found );
    if( h != INVALID_HANDLE_VALUE )
    {
        do
            ++files;
        while( FindNextFileW( h, &found ) );
        FindClose( h );
    }
    CHECK( files == 4 );
    s.load( folder, "spa", "gt3", 7 );
    CHECK( times( 25, 23, 0, 0 ) && s.preset( "teamBest" )->driver.empty() );
    // The corners are known before the user's next lap
    CHECK( s.offerTeam( "Pauly", lap( 9, 9, 5 ) ) && times( 25, 19, 31, 0 ) );
    CHECK( removeLaps( folder ) );
}

// Who is quickest in each corner: names and colors
static void test_driver_colors()
{
    // The short names of the user and then these teammates, in the order in which they are seen
    const auto names = []( const std::string& user, const std::vector<std::string>& others )
    {
        DriverColors d;
        d.setUser( user );
        std::string text;
        for( const std::string& name : others )
            d.id( name );
        for( int i = 0; i <= (int)others.size(); ++i )
            text += ( i ? "|" : "" ) + d.shortName( i );
        return text;
    };
    const struct { const char* user; std::vector<std::string> others; const char* want; } CASES[] =
    {
        { "Austin", {}, "AUS" },
        { "John Tinetti", { "Pauly", "Austin" }, "JOH|PAU|AUS" },
        { "Paul Smith", { "Paula Jones", "Paul Young" }, "PAU|PJO|PYO" },
        { "Paul", { "Pauly Shore Jones" }, "PAU|PJO" },                             // the last of three names
        { "Paul Jones", { "Paul Johnson", "Paul Jost", "Pam" }, "PAU|PJO|PAU|PAM" },  // that is taken too
        { "Paul", { "Pauly" }, "PAU|PAU" },                                         // no last name
        { "B", { "Bo", "B", "Bo X" }, "B|BO|B|BX" },                                // the first three characters of the last are "BO "
        { "Bo", { "Bo X" }, "BO|BX" },
        { "  jo  smith ", { "A" }, "JO|A" },
        { "\xc3\xa9lodie", { "Zo\xc3\xab", "J\xc3\xbcrgen" }, "\xc3\x89LO|ZO\xc3\x8b|J\xc3\x9cR" },
        { "\xf0\x9f\x8f\x81\xf0\x9f\x8f\x81" "abc", { "\xf0\x9f\x8f\x81" }, "\xf0\x9f\x8f\x81\xf0\x9f\x8f\x81" "A|\xf0\x9f\x8f\x81" },
        { "", { "Pauly" }, "ME|PAU" },                                              // not known yet
        { "a\xff", {}, "A\xef\xbf\xbd" },                                           // damaged
    };
    for( const auto& c : CASES )
    {
        const std::string got = names( c.user, c.others );
        CHECK( got == c.want );
        if( got != c.want )
            printf( "  %s, not %s\n", got.c_str(), c.want );
    }

    DriverColors d;
    CHECK( d.id( "" ) == 0 && d.id( "Pauly" ) == 1 && d.id( "Austin" ) == 2 && d.id( "Pauly" ) == 1 && d.id( "" ) == 0 );
    CHECK( d.shortName( NO_DRIVER ) == "-" && d.shortName( 3 ) == "-" );
    d.setUser( "Austin Powers" );       // now the same as a teammate's, who has no last name
    CHECK( d.shortName( 0 ) == "AUS" && d.shortName( 2 ) == "AUS" && d.id( "" ) == 0 && d.id( "Austin" ) == 2 );

    const unsigned want[] = { 0x4aa3ff, 0xffb02e, 0xff5fc4, 0xffffff, 0xa866ff, 0xfff04a, 0xffb02e, 0xff5fc4 };
    for( int i = 0; i < 8; ++i )
        CHECK( d.color( i ) == want[i] );
}

// The strip: its sections, and what a history keeps when the optimum changes
static void test_driver_sections()
{
    const auto text = []( const std::vector<int>& ids )
    {
        std::string s;
        for( const DriverSection& d : driverSections( ids ) )
            s += ( s.empty() ? "" : " " ) + std::to_string( d.id ) + ":" + std::to_string( d.from ) + "-" + std::to_string( d.to );
        return s;
    };
    CHECK( text( {} ) == "" && text( { -1, -1 } ) == "" );
    CHECK( text( { 0, 0, 1, 0, 2, 2 } ) == "0:0-1 1:2-2 0:3-3 2:4-5" );     // the user's shortest one too
    CHECK( text( { -1, 1, 1, -1, 1 } ) == "1:1-2 1:4-4" );

    LapStore s;
    s.load( L"", "spa", "gt3", 5 );
    const auto lap = []( double a, double b, double c ) { Lap l = pieceLap( threeCorners( a, b, c ) ); l.drivenCar = "gt3"; return l; };
    CHECK( s.offer( lap( 3, 5, 9 ) ) && s.offerTeam( "Pauly", lap( 5, 3, 10 ) ) && s.offerTeam( "Austin", lap( 6, 6, 5 ) ) );
    DriverColors d;
    std::vector<int> ids( 80, NO_DRIVER );
    const auto drive = [&]()       // one lap in 80 steps
    {
        const Lap* optimum = s.preset( "teamOptimum" );
        for( int i = 0; optimum && i < 80; ++i )
            addGears( ids, d.id( lapSourceAt( *optimum, ( i + 0.5f ) / 80 ).driver ), 1 );
    };
    drive();
    CHECK( text( ids ) == "0:0-21 1:22-45 2:46-79" );                       // borders at 27.5% and 57.5%

    const std::vector<int> before = ids;
    CHECK( s.offerTeam( "Austin", lap( 6, 1, 6 ) ) && ids == before );      // Pauly's corner is gone from the optimum
    ids.insert( ids.begin(), 80, NO_DRIVER );                               // room for another lap
    drive();
    CHECK( text( ids ) == "0:0-21 1:22-45 2:46-79 0:80-101 2:102-159" );    // in what is on screen Pauly still has it
}

static void test_preset_files()
{
    const std::wstring folder = testFolder(), stem = folder + L"\\spa__gt3";
    const auto lap = []( double a, double b, double c, const char* track = "spa" ) { Lap l = pieceLap( threeCorners( a, b, c ) ); l.track = track; return l; };
    const auto times = []( const LapStore& s, double best, double sessionBest, double sessionOptimum, double optimum )
    {
        const bool ok = fabs( presetTime( s, "best" ) - best ) < 1e-3 && fabs( presetTime( s, "sessionBest" ) - sessionBest ) < 1e-3 &&
                        fabs( presetTime( s, "sessionOptimum" ) - sessionOptimum ) < 1e-3 && fabs( presetTime( s, "optimum" ) - optimum ) < 1e-3;
        if( !ok )
            printf( "  best %.3f, session %.3f, optimum %.3f, all-time %.3f\n", presetTime( s, "best" ), presetTime( s, "sessionBest" ), presetTime( s, "sessionOptimum" ), presetTime( s, "optimum" ) );
        return ok;
    };

    // Without a number nothing is written for the session, and it ends with iRacing
    LapStore s;
    s.choose( "sessionOptimum" );
    s.load( folder, "spa", "gt3", 0 );
    CHECK( s.offer( lap( 5, 3, 9 ) ) && s.offer( lap( 3, 5, 9 ) ) && times( s, 25, 25, 23, 23 ) );
    CHECK( exists( stem + L".best.lap" ) && exists( stem + L".optimum.lap" ) && !exists( stem + L".session-best.lap" ) && !exists( stem + L".session-optimum.lap" ) );
    unsigned v = s.version();
    s.endSession();
    CHECK( times( s, 25, 0, 0, 23 ) && s.shown() == "best" && s.version() != v );
    LapStore none;
    none.load( folder, "spa", "gt3", 0 );
    CHECK( times( none, 25, 0, 0, 23 ) && none.chosen() == "best" );

    // With one it goes on after iRacing or the app was closed
    s.setSession( 7 );
    CHECK( s.session() == 7 && s.offer( lap( 4, 6, 9 ) ) && s.offer( lap( 6, 4, 9 ) ) && times( s, 25, 27, 25, 23 ) );
    v = s.version();
    s.endSession();
    s.setSession( 7 );
    CHECK( times( s, 25, 27, 25, 23 ) && s.shown() == "sessionOptimum" && s.version() == v );
    LapStore again;
    again.load( folder, "spa", "gt3", 7 );
    CHECK( times( again, 25, 27, 25, 23 ) );
    // and it can still be improved
    CHECK( again.offer( lap( 6, 6, 7 ) ) && times( again, 25, 27, 23, 21 ) );

    // Another number, or none
    LapStore other;
    other.load( folder, "spa", "gt3", 8 );
    CHECK( times( other, 25, 0, 0, 21 ) );
    other.setSession( 7 );
    CHECK( times( other, 25, 27, 23, 21 ) );
    v = other.version();
    other.setSession( 0 );
    CHECK( times( other, 25, 0, 0, 21 ) && other.version() == v );  // still the best lap

    // A session's file without a number is never read
    Lap zero = lap( 1, 1, 1 );
    zero.car = "gt3";
    CHECK( lapWrite( stem + L".session-best.lap", zero ) );
    other.load( folder, "spa", "gt3", 0 );
    CHECK( times( other, 25, 0, 0, 21 ) );
    other.setSession( 9 );
    CHECK( times( other, 25, 0, 0, 21 ) );
    // An ordinary lap isn't an optimum: it could never be improved
    CHECK( lapWrite( stem + L".optimum.lap", zero ) );
    other.load( folder, "spa", "gt3", 9 );
    CHECK( times( other, 25, 0, 0, 0 ) );

    // Another track or car has none of them, and takes the session along
    other.load( folder, "spa", "gt4", 9 );
    CHECK( times( other, 0, 0, 0, 0 ) );
    other.load( folder, "monza", "gt3", 9 );
    CHECK( times( other, 0, 0, 0, 0 ) && other.offer( lap( 4, 4, 9, "monza" ) ) && times( other, 25, 25, 25, 25 ) );
    CHECK( exists( folder + L"\\monza__gt3.session-best.lap" ) && exists( folder + L"\\monza__gt3.session-optimum.lap" ) );
    CHECK( removeLaps( folder ) );

    // A best lap without times gives the borders, but isn't in the optimum
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    Lap old = withoutTimes( lap( 2, 2, 2 ) );
    old.car = "gt3";
    CHECK( lapWrite( stem + L".best.lap", old ) );
    LapStore from;
    from.load( folder, "spa", "gt3", 7 );
    CHECK( from.offer( lap( 5, 3, 9 ) ) && from.offer( lap( 3, 5, 9 ) ) && times( from, 14, 25, 23, 23 ) );
    CHECK( removeLaps( folder ) );
}

// Laps are written in the main loop, so this says how long one frame takes at most
static void test_preset_speed()
{
    const std::wstring folder = testFolder();
    LapStore s;
    s.load( folder, "spa", "gt3", 7 );
    LARGE_INTEGER frequency, start, end;
    QueryPerformanceFrequency( &frequency );
    double worst = 0, total = 0;
    for( int i = 0; i < 20; ++i )
    {
        Lap lap = pieceLap( threeCorners( 5 - i * 0.1, 5 - i * 0.1, 9 ) );  // each time better in all four
        QueryPerformanceCounter( &start );
        s.offer( std::move( lap ) );
        QueryPerformanceCounter( &end );
        const double ms = 1000.0 * ( end.QuadPart - start.QuadPart ) / frequency.QuadPart;
        worst = std::max( worst, ms );
        total += ms;
    }
    printf( "a lap that is better in every preset takes %.1f ms, at most %.1f\n", total / 20, worst );
    CHECK( removeLaps( folder ) );
}

static void test_reference_command()
{
    PanelCommand c;
    for( const char* preset : { "best", "saved", "sessionBest", "sessionOptimum", "optimum", "teamBest", "teamOptimum" } )
        CHECK( parsePanelCommand( referenceCommandJson( preset ), c ) && c.type == PanelCommand::Reference && c.preset == preset && c.text.empty() );
    for( const std::string& name : { std::string( "Pauly" ), std::string( "Zo\xc3\xab \"<b>\\" ), std::string( 128, 'x' ) } )
        CHECK( parsePanelCommand( referenceCommandJson( "mateOptimum", name ), c ) && c.type == PanelCommand::Reference && c.preset == "mateOptimum" && c.text == name );
    CHECK( !parsePanelCommand( referenceCommandJson( "mateOptimum", std::string( 129, 'x' ) ), c ) );
    for( const char* json : { "{\"cmd\":\"reference\",\"preset\":\"mateOptimum\"}", "{\"cmd\":\"reference\",\"preset\":\"mateOptimum\",\"name\":\"\"}",
                              "{\"cmd\":\"reference\",\"preset\":\"mateOptimum\",\"name\":7}", "{\"cmd\":\"reference\",\"preset\":\"mateOptimum\",\"other\":\"Pauly\"}",
                              "{\"cmd\":\"reference\",\"preset\":\"mateOptimum\",\"name\":\"Pauly\",\"x\":1}", "{\"cmd\":\"reference\",\"preset\":\"teamBest\",\"name\":\"Pauly\"}" } )
        CHECK( !parsePanelCommand( json, c ) );
    for( const char* json : { "{\"cmd\":\"reference\"}", "{\"cmd\":\"reference\",\"preset\":\"\"}", "{\"cmd\":\"reference\",\"preset\":\"worst\"}", "{\"cmd\":\"reference\",\"preset\":\"Best\"}",
                              "{\"cmd\":\"reference\",\"preset\":1}", "{\"cmd\":\"reference\",\"preset\":null}", "{\"cmd\":\"reference\",\"preset\":[\"best\"]}",
                              "{\"cmd\":\"reference\",\"preset\":\"best\",\"name\":\"Pauly\"}" } )
        CHECK( !parsePanelCommand( json, c ) );
}

// ---- Teammates' laps ----

static void test_team_lap_packets()
{
    Packet in = fullSample(), out;
    const auto arrives = [&]()
    {
        return decodeStr( encodePacket( in, KEY ), KEY, out ) && out.lap.valid && out.lap.pct == in.lap.pct && out.lap.track == in.lap.track && out.lap.onPit;
    };
    CHECK( arrives() && out.lap.car.empty() && out.lap.incidents == -1 );   // neither: like an older version
    CHECK( encodePacket( in, KEY ).find( "\"car\"" ) == std::string::npos && encodePacket( in, KEY ).find( "\"inc\"" ) == std::string::npos );
    in.lap.incidents = 0;
    CHECK( arrives() && out.lap.car.empty() && out.lap.incidents == 0 );
    in.lap.car = "porsche992rgt3";
    in.lap.incidents = -1;
    CHECK( arrives() && out.lap.car == "porsche992rgt3" && out.lap.incidents == -1 );
    for( const int incidents : { 0, 1, 17, MAX_INCIDENTS } )
    {
        in.lap.incidents = incidents;
        CHECK( arrives() && out.lap.car == "porsche992rgt3" && out.lap.incidents == incidents );
    }
    in.lap.incidents = MAX_INCIDENTS + 1;
    CHECK( arrives() && out.lap.incidents == -1 );
    for( const std::string& car : { std::string( 1, 'x' ), std::string( 64, 'x' ), std::string( " ~\"\\" ) } )
    {
        in.lap.car = car;
        CHECK( validCar( car ) && arrives() && out.lap.car == car );
    }
    for( const std::string& car : { std::string(), std::string( 65, 'x' ), std::string( "a\tb" ), std::string( "a\x7f" ), std::string( "Zo\xc3\xab" ), std::string( "a\0b", 3 ) } )
    {
        in.lap.car = car;
        CHECK( !validCar( car ) && arrives() && out.lap.car.empty() );
    }

    // Whatever arrives, the rest stays
    const auto with = [&]( const std::string& more )
    {
        out = Packet();
        return decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1,\"driving\":true,\"slip\":{\"VelocityX\":7,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                      ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14},\"lap\":{\"pct\":0.5,\"track\":\"spa\",\"last\":90,\"pit\":true" + more + "}}" ), KEY, out ) &&
               out.lap.valid && out.lap.pct == 0.5f && out.lap.lastLap == 90 && out.lap.onPit;
    };
    CHECK( with( ",\"car\":\"gt3\",\"inc\":3" ) && out.lap.car == "gt3" && out.lap.incidents == 3 );
    for( const std::string& bad : { std::string( "\"\"" ), std::string( "7" ), std::string( "null" ), std::string( "true" ), std::string( "[\"gt3\"]" ), std::string( "{}" ), std::string( "\"a\\nb\"" ),
                                    std::string( "\"a\\u0000b\"" ), std::string( "\"Zo\xc3\xab\"" ), "\"" + std::string( 65, 'x' ) + "\"" } )
        CHECK( with( ",\"inc\":3,\"car\":" + bad ) && out.lap.car.empty() && out.lap.incidents == 3 );
    for( const char* bad : { "-1", "1.5", "0.1", "100001", "1e300", "\"3\"", "null", "true", "[3]", "{}" } )
        CHECK( with( std::string( ",\"car\":\"gt3\",\"inc\":" ) + bad ) && out.lap.car == "gt3" && out.lap.incidents == -1 );
}

// A teammate who sends 20 packets a second, through the wire format
struct TestMate
{
    std::string name, car = "gt3", track = "spa";
    double      pct, t = 1000;
    uint64_t    seq = 0;
    int         incidents = 0;
    float       lastLap = 25;       // of an earlier lap
    double      publishAt = -1;
    float       publish = 0;

    TestMate( const char* name_, double pct_ ) : name( name_ ), pct( pct_ + 0.0003 ) {}

    // `each` is called after every packet
    template<class Each> void drive( PeerTable& peers, double laps, float lapTime, Each each )
    {
        for( int n = (int)lround( laps * lapTime * 20 ); n > 0; --n )
        {
            t += 0.05;
            pct += 1 / ( lapTime * 20 );
            if( pct >= 1 )
            {
                pct -= 1;
                publishAt = t + 0.25;
                publish = lapTime;
            }
            if( publishAt >= 0 && t >= publishAt - 1e-6 )
            {
                lastLap = publish;
                publishAt = -1;
            }
            Packet p = sample(), out;
            p.name = name;
            p.seq = ++seq;
            p.ts = (uint64_t)llround( t * 1e6 );
            p.data = lapSample( pct );
            p.lap = makeLapPos( pct, track, lastLap, false );
            p.lap.car = car;
            p.lap.incidents = incidents;
            CHECK( decodeStr( encodePacket( p, KEY ), KEY, out ) && peerAccept( peers, out, t ) );
            each();
        }
    }
};

static void test_team_laps()
{
    PeerTable peers;
    LapStore s;
    s.load( L"", "spa", "gt3", 5 );
    int offered = 0, counted = 0;
    std::string from;
    // As laps_tick() does it, and like the main loop more often than there are packets
    const auto tick = [&]()
    {
        for( int i = 0; i < 3; ++i )
            for( const auto& kv : takeNewLaps( peers, "John" ) )
            {
                ++offered;
                from = kv.first;
                counted += s.offerTeam( kv.first, *kv.second );
            }
    };
    // How many laps were offered and counted since the last call, as offered * 10 + counted
    const auto laps = [&]() { const int n = offered * 10 + counted; offered = counted = 0; return n; };
    const auto car = [&]( const char* name ) { return peers[name].recorder.last() ? peers[name].recorder.last()->drivenCar : std::string( "none" ); };

    TestMate m( "Pauly", 0.8 );
    m.drive( peers, 0.4, 20, tick );
    CHECK( laps() == 0 );
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 11 && from == "Pauly" && car( "Pauly" ) == "gt3" );
    CHECK( s.preset( "teamBest" ) && s.preset( "teamBest" )->time == 20 && s.preset( "teamBest" )->driver == "Pauly" && s.preset( "teamOptimum" ) );
    m.drive( peers, 2, 20, tick );
    CHECK( laps() == 22 );

    // A dropout: that lap is lost, and the last one isn't offered again
    m.t += 0.5;
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 0 );
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 11 );
    // Out of the car
    Packet idle = sample();
    idle.name = m.name;
    idle.driving = false;
    idle.seq = ++m.seq;
    CHECK( peerAccept( peers, idle, m.t ) );
    tick();
    CHECK( laps() == 0 );
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 0 );
    // Out of the car while the lap waits for incidents: it counts nowhere
    m.drive( peers, 0.9, 20, tick );    // 0.1 laps, 2 s, after the line
    m.drive( peers, 0.0, 20, tick );
    CHECK( laps() == 0 && m.pct > 0.05 && m.pct < 0.12 );
    idle.seq = ++m.seq;
    CHECK( peerAccept( peers, idle, m.t ) );
    tick();
    CHECK( laps() == 10 );

    // With an incident, without a count, and without a car
    m.drive( peers, 1.2, 20, tick );
    laps();
    m.incidents = 1;
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 10 );
    m.incidents = -1;
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 10 );
    m.incidents = 1;
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 10 );
    m.car = "";                         // like a car that no packet can have. That lap is dropped too.
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 0 );
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 10 && car( "Pauly" ).empty() );

    // Another car in the middle of a lap drops that lap, but not one that is already over
    m.car = "gtp";
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 0 );
    m.drive( peers, 1, 20, tick );
    CHECK( laps() == 11 && car( "Pauly" ) == "gtp" );
    while( m.pct > 0.05 )
        m.drive( peers, 0.01, 20, tick );
    CHECK( laps() == 0 );               // still waiting for incidents
    m.car = "gt3";
    m.drive( peers, 0.3, 20, tick );
    CHECK( laps() == 11 && car( "Pauly" ) == "gtp" );

    // Laps that weren't wanted don't come later, my own name's never do, and a new table starts from nothing
    TestMate john( "John", 0.8 );
    john.drive( peers, 1.4, 20, []() {} );
    CHECK( peers["John"].finished == 1 );
    tick();
    CHECK( laps() == 0 );
    peers.clear();
    TestMate again( "Pauly", 0.8 );
    again.drive( peers, 1.4, 20, []() {} );
    takeNewLaps( peers, "John" );
    tick();
    CHECK( laps() == 0 );
    peers.clear();
    again.drive( peers, 2, 20, tick );
    tick();
    CHECK( laps() == 11 );

    // A lap that is over, and then another track before anybody asked
    PeerTable other;
    TestMate moving( "Pauly", 0.8 );
    moving.drive( other, 1.4, 20, []() {} );
    moving.track = "monza";
    moving.drive( other, 0.1, 20, []() {} );
    CHECK( other["Pauly"].finished == 1 && takeNewLaps( other, "John" ).empty() );
}

static void test_clean_best()
{
    LapStore s;
    s.load( L"", "spa", "gt3", 0 );
    TestDrive d( 60, 0.8 );
    d.incidents = 0;
    d.drive( 0.2, 20, 25 );
    const auto lap = [&]( float time, int incidents, bool clean )
    {
        d.drive( 0.5, time, -1 );
        d.incidents = incidents;
        d.drive( 0.4, time, -1 );
        CHECK( d.drive( 0.1, time, time ) + d.drive( 0.2, time, -1 ) == 1 && d.last() == time );
        CHECK( s.offer( *d.rec.last() ) == clean );
        d.drive( 0.8, time, 30 );   // the rest of a lap that isn't timed
        d.drive( 0.001, time, 30 );
    };
    lap( 20, 0, true );
    lap( 19, 1, false );
    lap( 18, -1, false );
    CHECK( presetTime( s, "best" ) == 20 );
    CHECK( s.save( *d.rec.last() ) && s.reference()->time == 18 );  // "Use my last lap"
    lap( 17, 1, false );            // not known at the start
    lap( 19.5f, 1, true );
    CHECK( presetTime( s, "best" ) == 19.5f );
}

static void test_clean_files()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    Lap out;
    const auto reads = [&]( const std::string& bytes ) { writeBytes( path, bytes ); out = Lap(); return lapRead( path, out ); };
    for( const LapMark mark : { LapMark::Unknown, LapMark::Clean, LapMark::Incident } )
    {
        Lap in = testLap( 99 );
        in.mark = mark;
        in.session = -7;
        CHECK( lapWrite( path, in ) && lapRead( path, out ) && out.mark == mark && out.session == -7 && out.at == in.at && out.sources.empty() && out.source.empty() );
        in.at.clear();
        CHECK( lapWrite( path, in ) && lapRead( path, out ) && out.mark == mark && out.at.empty() );
    }

    // magic 4, bins 4, time 4, geometry 12, driver 1, "spa" 4, "gt3" 4, session 4, mark, times, sources, one of "Jo" and geometry 15
    Lap in = testLap( 99 );
    in.sources = { { "Jo", { 1, 2, 3 } } };
    in.source.assign( LAP_BINS, 0 );
    CHECK( lapWrite( path, in ) );
    const std::string good = readBytes( path );
    const size_t mark = 37, sources = 39, flags = 55, source = flags + LAP_BINS, values = source + LAP_BINS;
    CHECK( good.size() == values + LAP_BINS * 41 + 1 + LAP_BINS * 12 && reads( good ) && out.sources.size() == 1 && out.sources[0].driver == "Jo" && out.source == in.source );
    const auto with = [&]( size_t at, const void* data, size_t len ) { std::string s = good; s.replace( at, len, (const char*)data, len ); return s; };
    for( const size_t size : { mark, mark + 1, sources, sources + 1, sources + 3, flags - 1, flags, source + 1, values, good.size() - 1 } )
        CHECK( !reads( good.substr( 0, size ) ) );
    CHECK( !reads( with( mark, "\x03", 1 ) ) && !reads( with( mark + 1, "\x02", 1 ) ) && !reads( with( sources, "\x02", 1 ) ) && !reads( with( sources, "\0", 1 ) ) );
    CHECK( !reads( with( sources + 1, "\xff", 1 ) ) );
    const float nan = NAN;
    CHECK( !reads( with( sources + 4, &nan, 4 ) ) );
    for( const int bin : { 0, 50, LAP_BINS - 1 } )
        CHECK( !reads( with( source + bin, "\x01", 1 ) ) && !reads( with( source + bin, "\xff", 1 ) ) );

    const auto withTime = [&]( int bin, float t ) { return with( values + 40 * bin + 36, &t, 4 ); };
    CHECK( reads( withTime( 100, in.at[99] ) ) && reads( withTime( LAP_BINS - 1, 99 ) ) );
    CHECK( !reads( withTime( 100, in.at[98] ) ) && !reads( withTime( 100, in.at[102] ) ) && !reads( withTime( LAP_BINS - 1, 99.1f ) ) );
    CHECK( !reads( withTime( 0, 0.001f ) ) && !reads( withTime( 0, -1 ) ) && !reads( withTime( 100, NAN ) ) && !reads( withTime( LAP_BINS - 1, INFINITY ) ) );

    // Without sources there is nothing to point at
    CHECK( lapWrite( path, testLap( 99 ) ) );
    std::string plain = readBytes( path );
    plain[40 + LAP_BINS + 5] = 1;
    CHECK( !reads( plain ) );
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

// For --ibt: how long after the car went off track iRacing counts an incident
static void printIncidents( const wchar_t* path )
{
    std::ifstream f( path, std::ios::binary );
    irsdk_header head;
    if( !f.read( (char*)&head, sizeof(head) ) || head.numVars <= 0 || head.numVars > 10000 || head.bufLen <= 0 || head.bufLen > 1 << 20 || head.sessionInfoLen <= 0 || head.sessionInfoLen > 16 << 20 )
        return;
    std::vector<irsdk_varHeader> vars( head.numVars );
    std::string yaml( head.sessionInfoLen, '\0' );
    f.seekg( head.varHeaderOffset );
    f.read( (char*)vars.data(), vars.size() * sizeof(vars[0]) );
    f.seekg( head.sessionInfoOffset );
    f.read( &yaml[0], yaml.size() );
    const auto offset = [&]( const char* name, int type )
    {
        for( const irsdk_varHeader& v : vars )
            if( strncmp( v.name, name, sizeof(v.name) ) == 0 && v.type == type && v.offset >= 0 && v.offset <= head.bufLen - irsdk_VarTypeBytes[type] )
                return v.offset;
        return -1;
    };
    const int time = offset( "SessionTime", irsdk_double ), surface = offset( "PlayerTrackSurface", irsdk_int ), incidents = offset( "PlayerCarMyIncidentCount", irsdk_int );
    const size_t type = yaml.find( "EventType:" );
    printf( "  %s", type == std::string::npos ? "" : yaml.substr( type, yaml.find( '\n', type ) - type ).c_str() );
    if( !f || time < 0 || surface < 0 || incidents < 0 )
    {
        printf( ", no incident count\n" );
        return;
    }
    std::vector<char> row( head.bufLen );
    int before = -1, where = irsdk_OnTrack, excursions = 0;
    double t = 0, offAt = -1, backAt = -1;
    f.seekg( head.varBuf[0].bufOffset );
    std::string rises;
    while( f.read( row.data(), row.size() ) )
    {
        int count, now;
        memcpy( &t, &row[time], sizeof(t) );
        memcpy( &now, &row[surface], sizeof(now) );
        memcpy( &count, &row[incidents], sizeof(count) );
        if( now == irsdk_OffTrack && where != irsdk_OffTrack )
        {
            offAt = t;
            excursions++;
        }
        if( now != irsdk_OffTrack && where == irsdk_OffTrack )
            backAt = t;
        where = now;
        if( before >= 0 && count > before )
        {
            char s[160];
            sprintf( s, "    +%d at %.2f s, %.2f s after going off track, %s\n", count - before, t, offAt < 0 ? -1 : t - offAt, now == irsdk_OffTrack ? "still off" : backAt < 0 ? "not off yet" : ( "back for " + std::to_string( t - backAt ) + " s" ).c_str() );
            rises += s;
        }
        before = count;
    }
    printf( ", %d times off track, last incident count %d\n%s", excursions, before, rises.c_str() );
}

// For --ibt and --csv: the share of the lap in each gear
static void printGears( const Lap& lap )
{
    std::map<int, int> count;
    RowData d;
    for( int bin = 0; bin < LAP_BINS; ++bin )
        if( lap.trace.getBin( bin, d ) )
            count[d.gear]++;
    printf( "  gears   " );
    for( const auto& kv : count )
    {
        const std::string name = kv.first == GEAR_UNKNOWN ? "unknown" : kv.first == -1 ? "R" : kv.first == 0 ? "N" : std::to_string( kv.first );
        printf( " %s: %.1f%%", name.c_str(), 100.0 * kv.second / lap.trace.filled() );
    }
    printf( "\n" );
}

// telemetry-tests.exe --csv <file>...: the laps in real Garage 61 files
static int listCsv( int argc, wchar_t** argv )
{
    int failed = 0;
    for( int i = 2; i < argc; ++i )
    {
        const IbtLaps r = garage61ReadLap( argv[i], SlipGeom(), always );
        printf( "%s | %s | %s | %d laps | %s\n", r.driver.c_str(), r.track.c_str(), r.car.c_str(), (int)r.laps.size(), r.error.c_str() );
        for( const Lap& lap : r.laps )
        {
            printf( "  %s (%d of %d positions)\n", lapTimeText( lap.time, 3 ).c_str(), lap.trace.filled(), LAP_BINS );
            const auto range = [&lap]( const char* name, auto value )
            {
                float low = INFINITY, high = -INFINITY;
                RowData d;
                for( int bin = 0; bin < LAP_BINS; ++bin )
                    if( lap.trace.getBin( bin, d ) )
                    {
                        low = std::min( low, (float)value( d ) );
                        high = std::max( high, (float)value( d ) );
                    }
                printf( "  %-8s %g to %g\n", name, low, high );
            };
            range( "vx", []( const RowData& d ) { return d.slip.vx; } );
            range( "vy", []( const RowData& d ) { return d.slip.vy; } );
            range( "yawRate", []( const RowData& d ) { return d.slip.yawRate; } );
            range( "steer", []( const RowData& d ) { return d.slip.steer; } );
            range( "throttle", []( const RowData& d ) { return d.throttle; } );
            range( "brake", []( const RowData& d ) { return d.brake; } );
            range( "lat", []( const RowData& d ) { return d.lat; } );
            range( "lon", []( const RowData& d ) { return d.lon; } );
            printGears( lap );
        }
        failed += !r.error.empty();
    }
    return failed;
}

// telemetry-tests.exe --ibt <file>...: the laps in real files
static int listIbt( int argc, wchar_t** argv )
{
    int failed = 0;
    for( int i = 2; i < argc; ++i )
    {
        const ULONGLONG start = GetTickCount64();
        const IbtLaps r = ibtReadLaps( argv[i], SlipGeom(), always );
        printf( "%s | %s | %d laps | %llu ms | %s\n", r.track.c_str(), r.car.c_str(), (int)r.laps.size(), GetTickCount64() - start, r.error.c_str() );
        for( const Lap& lap : r.laps )
        {
            printf( "  %s (%d of %d positions)\n", lapTimeText( lap.time, 3 ).c_str(), lap.trace.filled(), LAP_BINS );
            printGears( lap );
        }
        printIncidents( argv[i] );
        failed += !r.error.empty();
    }
    return failed;
}

// ---- The side of the reference ----

struct Arc { double length, curvature; };   // meters, 1 / m; left is positive

static const std::vector<Arc> CIRCLE = { { 200 * PI, 0.01 } };
static const std::vector<Arc> EIGHT = { { 200 * PI, 0.01 }, { 200 * PI, -0.01 } };
static const std::vector<Arc> OVAL = { { 400, 0 }, { 100 * PI, 0.01 }, { 400, 0 }, { 100 * PI, 0.01 } };

// A car on a made-up track, where all that iRacing gives is exact
struct SideCar
{
    std::vector<Arc> track;
    double seconds = 20;    // for a lap
    int    hz = 60;
    double pct = 0.5, t = 1000;
    double left = 0;        // meters from the middle line
    double slide = 0;       // rad that it points further right than it goes
    int    withoutHeading = 0;  // this many samples
    LapPos pos;             // the last sample
    RowData d;

    SideCar( const std::vector<Arc>& track_, double pct_ = 0.5003 ) : track( track_ ), pct( pct_ ) {}

    double length() const
    {
        double all = 0;
        for( const Arc& a : track )
            all += a.length;
        return all;
    }

    // Of the middle line
    void at( double where, Vec2& point, double& course, double& curvature ) const
    {
        double todo = where * length();
        point = {};
        course = 0.5;   // the first straight goes neither north nor east
        for( const Arc& a : track )
        {
            const double part = std::min( todo, a.length ), turned = course + part * a.curvature;
            curvature = a.curvature;
            point = point + ( a.curvature ? Vec2{ sin( turned ) - sin( course ), cos( course ) - cos( turned ) } * ( 1 / a.curvature ) : Vec2{ cos( course ), sin( course ) } * part );
            course = turned;
            todo -= part;
            if( todo <= 0 )
                break;
        }
    }

    Vec2 where( double place, double left_ ) const
    {
        Vec2 point;
        double course, curvature;
        at( place, point, course, curvature );
        return point + Vec2{ -sin( course ), cos( course ) } * left_;
    }

    // Calls f() after each sample, while the car moves evenly to `to` meters left
    template<class F> void drive( double laps, double to, F f )
    {
        const int n = (int)lround( laps * seconds * hz );
        const double from = left;
        for( int i = 1; i <= n; ++i )
        {
            t += 1.0 / hz;
            pct += 1 / ( seconds * hz );
            if( pct >= 1 )
                pct -= 1;
            left = from + ( to - from ) * i / n;
            sample( ( to - from ) / ( n / (double)hz ) );
            f();
        }
    }

    void sample( double sideways = 0 )
    {
        Vec2 point;
        double course, curvature;
        at( pct, point, course, curvature );
        const double forward = length() / seconds * ( 1 - curvature * left ), speed = hypot( forward, sideways );
        course += atan2( sideways, forward );
        d = RowData();
        d.extra = true;
        d.slip.vx = (float)( speed * cos( slide ) );
        d.slip.vy = (float)( speed * sin( slide ) );
        d.slip.yawRate = (float)( length() / seconds * curvature );
        d.heading = withoutHeading > 0 ? NAN : (float)remainder( PI / 2 - course + slide, 2 * PI );
        withoutHeading--;
        pos = makeLapPos( pct, "spa", (float)seconds, false );
        pos.incidents = 0;
    }
};

// A lap that stays this far left of the middle line, exact
static Lap sideLap( const std::vector<Arc>& track, double left, double seconds = 20 )
{
    SideCar car( track );
    car.left = left;
    Lap lap;
    lap.track = "spa";
    lap.car = "gt3";
    lap.time = (float)seconds;
    lap.mark = LapMark::Clean;
    const Vec2 start = car.where( 0, left );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        car.pct = ( i + 0.5 ) / LAP_BINS;
        car.sample();
        lap.trace.setBin( i, car.d );
        lap.at.push_back( (float)( seconds * i / LAP_BINS ) );
        const Vec2 p = car.where( car.pct, left ) - start;
        lap.path.push_back( { (float)p.x, (float)p.y } );
    }
    return lap;
}

static void test_side_offset()
{
    for( const auto& track : { CIRCLE, EIGHT, OVAL } )
        for( const int hz : { 20, 60 } )
            for( const double left : { 2.0, -2.0, 0.0 } )
            {
                const Lap lap = sideLap( track, 0 );
                SidePosition side;
                side.setReference( &lap, 1 );
                SideCar car( track, 0.0003 );
                car.hz = hz;
                car.left = left;
                car.slide = 0.05;
                bool shown = false, stays = true, headings = true;
                double worst = 0;
                int n = 0, atFirst = 0;
                const auto check = [&]()
                {
                    side.add( car.pos, car.d, car.t );
                    const Side s = side.now();
                    side.add( car.pos, RowData(), car.t );   // the same data again changes nothing
                    stays = stays && side.now().known == s.known && side.now().offset == s.offset && side.now().heading == s.heading;
                    headings = headings && s.headingKnown && fabs( s.heading - 0.05 * 180 / PI ) < 1.5;
                    stays = stays && ( s.known || !shown );
                    shown = shown || s.known;
                    atFirst += !shown;
                    if( n++ > hz * 20 )
                        worst = std::max( worst, fabs( s.offset - car.left ) );
                };
                car.drive( 4, left, check );
                CHECK( shown && stays && headings && worst < 0.15 && atFirst > hz && atFirst < hz * 12 );
                if( worst >= 0.15 )
                    printf( "  %.0f m left at %d Hz: off by %.2f m\n", left, hz, worst );
                // To the other side, also over the line
                car.drive( 0.3, -left, check );
                car.drive( 0.7, left, check );
                CHECK( stays && worst < 0.25 );
            }
}

static void test_side_turn()
{
    // The reference turns to the left, 18 degrees per second
    const Lap lap = sideLap( CIRCLE, 0 );
    const auto turnOf = [&]( double seconds, double slide, float moreLeft )
    {
        SidePosition side;
        side.setReference( &lap, 1 );
        SideCar car( CIRCLE, 0.0003 );
        car.seconds = seconds;
        car.slide = slide;
        car.drive( 0.2, 0, [&]() { car.d.slip.yawRate += moreLeft; side.add( car.pos, car.d, car.t ); } );
        return side.now().turn;
    };
    const float rad = (float)( PI / 180 );
    CHECK( fabsf( turnOf( 20, 0, 0 ) ) < 0.1f );
    CHECK( fabsf( turnOf( 20, 0, 6 * rad ) - 6 ) < 0.1f );          // turns too much to the left: more to the right
    CHECK( fabsf( turnOf( 20, 0, -6 * rad ) + 6 ) < 0.1f );
    CHECK( fabsf( turnOf( 20, 5 * rad, 0 ) + 10 ) < 0.1f );         // points 5 degrees too far right: more to the left
    CHECK( fabsf( turnOf( 20, -5 * rad, 0 ) - 10 ) < 0.1f );
    CHECK( fabsf( turnOf( 20, 5 * rad, 10 * rad ) ) < 0.1f );       // but not while the car already turns back
    CHECK( fabsf( turnOf( 30, 0, 0 ) ) < 0.1f );                    // the same arc, slower
    CHECK( fabsf( turnOf( 15, 0, 0 ) ) < 0.1f );

    // It is smoothed, but known at once at the start and after a break
    SidePosition side;
    side.setReference( &lap, 1 );
    SideCar car( CIRCLE, 0.0003 );
    float more = 10 * rad;
    const auto feed = [&]() { car.d.slip.yawRate += more; side.add( car.pos, car.d, car.t ); };
    car.drive( 0.0009, 0, feed );   // one sample
    CHECK( fabsf( side.now().turn - 10 ) < 0.1f );
    more = 0;
    car.drive( 0.0009, 0, feed );
    CHECK( side.now().turn > 8 && side.now().turn < 9 );
    car.drive( 0.05, 0, feed );
    CHECK( fabsf( side.now().turn ) < 0.1f );
    more = 10 * rad;
    side.add( LapPos(), car.d, car.t + 0.01 );
    CHECK( side.now().turn == 0 );
    car.drive( 0.0009, 0, feed );
    CHECK( fabsf( side.now().turn - 10 ) < 0.1f );
}

static void test_side_unknown()
{
    const Lap lap = sideLap( OVAL, 0 );
    SidePosition side;
    SideCar car( OVAL, 0.0103 );
    car.left = 3;
    int known = 0, headings = 0, n = 0;
    const auto drive = [&]( double laps )
    {
        known = headings = n = 0;
        car.drive( laps, car.left, [&]() { side.add( car.pos, car.d, car.t ); known += side.now().known; headings += side.now().headingKnown; ++n; } );
    };

    // Nothing to compare with
    drive( 0.2 );
    CHECK( !known && !headings );
    Lap old = lap;
    old.path.clear();
    side.setReference( &old, 1 );
    drive( 1 );
    CHECK( !known && !headings );

    // Before any corner only the heading is known. The first straight ends at 28%.
    side.setReference( &lap, 2 );
    car.pct = 0.0103;
    drive( 0.25 );
    CHECK( !known && headings == n );
    drive( 0.35 );
    CHECK( known > 0 && side.now().known && fabs( side.now().offset - 3 ) < 0.2 );

    // No heading: nothing, and then it starts again
    car.withoutHeading = 1;
    car.pct = 0.0103;
    drive( 0.25 );
    CHECK( !known && headings == n - 1 );
    drive( 0.5 );
    CHECK( side.now().known );

    // Pit road, and out of the car. The way back on was driven before at the same speed, maybe on another line.
    for( const bool pit : { true, false } )
    {
        car.pct = 0.7;
        drive( 0.9 );
        CHECK( side.now().known );
        LapPos pos = car.pos;
        pos.onPit = true;
        side.add( pit ? pos : LapPos(), car.d, car.t + 0.01 );
        CHECK( !side.now().known && !side.now().headingKnown );
        car.pct = 0.0103;
        drive( 0.2 );
        CHECK( !known && headings == n );
    }

    // A reference that is gone
    drive( 1 );
    CHECK( side.now().known );
    side.setReference( NULL, 3 );
    drive( 0.1 );
    CHECK( !known && !headings );

    // Standing still
    side.setReference( &lap, 4 );
    car.pct = 0.2;
    car.sample();
    car.d.slip = SlipInputs();
    for( int i = 0; i < 600; ++i )
        side.add( car.pos, car.d, car.t += 1.0 / 60 );
    CHECK( !side.now().known && side.now().headingKnown && isfinite( side.now().offset ) );
    drive( 1 );
    CHECK( side.now().known && fabs( side.now().offset - 3 ) < 0.2 );
}

static void test_side_reset()
{
    const Lap lap = sideLap( EIGHT, 0 );
    SidePosition side;
    side.setSession( "spa", "gt3", 5 );
    side.setReference( &lap, 1 );
    SideCar car( EIGHT, 0.0003 );
    const auto feed = [&]() { side.add( car.pos, car.d, car.t ); };
    // Active Reset: the car is somewhere else at once, with its speed
    const auto reset = [&]( SideCar to )
    {
        to.t = car.t + 1.0 / 60;
        car = to;
        feed();
        return side.now().known;
    };
    car.left = 1.5;
    car.drive( 0.4, 1.5, feed );
    const SideCar before = car;
    car.drive( 0.4, -1, feed );
    CHECK( side.now().known && fabs( side.now().offset + 1 ) < 0.2 );

    CHECK( reset( before ) && fabs( side.now().offset - 1.5 ) < 0.2 );
    car.drive( 0.3, 1.5, feed );    // it goes on from there
    CHECK( side.now().known && fabs( side.now().offset - 1.5 ) < 0.2 );
    CHECK( reset( before ) );       // also from there
    // Never driven: another place, speed or heading
    SideCar other = before;
    other.pct = 0.95;
    other.sample();
    CHECK( !reset( other ) && side.now().headingKnown );
    for( const int what : { 0, 1 } )
    {
        other = before;
        if( what )
            other.d.slip.vx += 0.5f;
        else
            other.d.heading += 0.01f;
        CHECK( !reset( other ) );
    }
    // What follows such a jump was driven without a known position
    other = before;
    other.pct = 0.9;
    other.left = 1;
    other.sample();
    CHECK( !reset( other ) );
    car.drive( 0.01, 1, feed );
    const SideCar unknown = car;
    car.drive( 0.01, 1, feed );
    CHECK( !reset( unknown ) );
    CHECK( reset( before ) );

    // Slower than 5 m/s
    SideCar slow( EIGHT, 0.0003 );
    slow.seconds = 300;
    slow.t = car.t + 1;
    car = slow;
    car.drive( 1.1, 0, feed );
    CHECK( side.now().known );
    const SideCar crawling = car;
    car.drive( 0.01, 0, feed );
    CHECK( !reset( crawling ) );

    // Older than an hour
    CHECK( reset( before ) );
    car.seconds = 30;
    car.drive( 3700.0 / 30, 0, feed );
    CHECK( side.now().known && !reset( before ) );
    car.drive( 1, 1.5, feed );

    // The spots are for this session, track and car
    CHECK( reset( before ) );
    side.setSession( "spa", "gt3", 5 );
    CHECK( reset( before ) );
    side.setSession( "spa", "gt3", 6 );
    CHECK( !reset( before ) );
}

static void test_side_references()
{
    // Another lap, and an optimum that gets better: the bar goes on. Each has its own start.
    Lap lap = sideLap( EIGHT, 0 ), other = sideLap( EIGHT, -2 );
    SidePosition side;
    side.setReference( &lap, 1 );
    SideCar car( EIGHT, 0.0003 );
    car.left = 1;
    const auto feed = [&]() { side.add( car.pos, car.d, car.t ); };
    car.drive( 1.3, 1, feed );
    CHECK( side.now().known && fabs( side.now().offset - 1 ) < 0.2 );
    side.setReference( &other, 2 );
    car.drive( 0.001, 1, feed );
    CHECK( side.now().known && fabs( side.now().offset - 3 ) < 0.3 );
    lap.time -= 1;
    side.setReference( &lap, 2 );
    car.drive( 0.001, 1, feed );
    CHECK( side.now().known && fabs( side.now().offset - 1 ) < 0.3 );
    // The same one again changes nothing
    side.setReference( &lap, 2 );
    car.drive( 0.001, 1, feed );
    CHECK( side.now().known );
    // One of another track, or after one without a path, starts again
    lap.track = "monza";
    side.setReference( &lap, 3 );
    car.drive( 0.001, 1, feed );
    CHECK( !side.now().known );
    car.drive( 1, 1, feed );
    CHECK( side.now().known );
    Lap old = lap;
    old.path.clear();
    side.setReference( &old, 4 );
    side.setReference( &lap, 5 );
    car.drive( 0.001, 1, feed );
    CHECK( !side.now().known );
}

// Two laps, 3 m apart, that each win every other corner
static Lap joinedLap( const std::vector<Arc>& track, const std::vector<int>& borders, const char* secondDriver )
{
    const Lap a = sideLap( track, 1.5 );
    Lap b = sideLap( track, -1.5 ), joined;
    b.driver = secondDriver;
    float at = 0;
    for( size_t c = 0; c < borders.size(); ++c )
        for( int i = borders[c]; i < ( c + 1 < borders.size() ? borders[c + 1] : LAP_BINS ); ++i )
        {
            b.at[i] = at;
            at += 20.0f / LAP_BINS * ( c % 2 ? 0.9f : 1.1f );
        }
    b.time = at;
    CHECK( improveOptimum( joined, a, borders ) && improveOptimum( joined, b, borders ) );
    return joined;
}

static void test_side_optimum()
{
    const std::vector<int> borders = { 0, 1000, 2500, 4100, 5200, 7000 };
    for( const char* driver : { "", "Pauly" } )     // two laps of the user have one source
    {
        const Lap lap = joinedLap( EIGHT, borders, driver );
        CHECK( lap.path.size() == LAP_BINS && lap.sources.size() == ( *driver ? 2u : 1u ) );
        SidePosition side;
        side.setReference( &lap, 1 );
        SideCar car( EIGHT, 0.0003 );
        double worst = 0;
        int n = 0;
        car.drive( 3, 0, [&]()
        {
            side.add( car.pos, car.d, car.t );
            const size_t part = std::upper_bound( borders.begin(), borders.end(), LapTrace::bin( car.pos.pct ) ) - borders.begin() - 1;
            if( n++ > 1200 )
                worst = std::max( worst, fabs( side.now().offset - ( part % 2 ? 1.5 : -1.5 ) ) );
        } );
        CHECK( worst < 0.3 );
        if( worst >= 0.3 )
            printf( "  off by %.2f m\n", worst );
    }
}

static void test_align_path()
{
    const auto worst = []( const std::vector<PathPoint>& a, const std::vector<PathPoint>& b )
    {
        double most = 0;
        for( int i = 0; i < LAP_BINS; ++i )
            most = std::max( most, hypot( (double)a[i].x - b[i].x, (double)a[i].y - b[i].y ) );
        return most;
    };
    const std::vector<PathPoint> base = sideLap( EIGHT, 0 ).path;
    std::vector<PathPoint> path = base;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        path[i].x += 3 - 0.5f * i / LAP_BINS;
        path[i].y += -2 + 0.8f * i / LAP_BINS;
    }
    alignPath( path, base );
    CHECK( worst( path, base ) < 0.2 );     // of 1.5 m at most: it holds a little against a drift
    // A line beside it stays there
    path = sideLap( EIGHT, 2 ).path;
    alignPath( path, base );
    const SideCar car( EIGHT );
    for( const int i : { 5, 2000, 3990, 4010, 7990 } )
    {
        const Vec2 want = car.where( ( i + 0.5 ) / LAP_BINS, 2 ) - car.where( 0, 0 );
        CHECK( hypot( path[i].x - want.x, path[i].y - want.y ) < 0.2 );
    }

    // Always straight ahead: nothing says how far they are apart sideways, so that stays
    std::vector<PathPoint> straight( LAP_BINS ), beside( LAP_BINS ), still( LAP_BINS );
    for( int i = 0; i < LAP_BINS; ++i )
    {
        straight[i] = { 0, (float)i };
        beside[i] = { 2, i + 5.0f };
    }
    alignPath( beside, straight );
    CHECK( fabs( beside[0].x - 2 ) < 0.01 && fabs( beside[LAP_BINS - 1].x - 2 ) < 0.01 && fabs( beside[0].y ) < 0.1 && fabs( beside[LAP_BINS - 1].y - ( LAP_BINS - 1 ) ) < 0.1 );
    alignPath( beside, still );     // no direction at all
    CHECK( fabs( beside[0].x - 2 ) < 0.01 && isfinite( beside[LAP_BINS - 1].y ) );
}

static void test_side_recorder()
{
    for( const int hz : { 20, 60 } )
    {
        LapRecorder rec;
        SideCar car( EIGHT );
        car.hz = hz;
        car.left = 2;
        std::vector<Lap> laps;
        const auto feed = [&]() { if( rec.add( car.pos, car.d, SlipGeom(), car.t ) ) laps.push_back( *rec.last() ); };
        car.drive( 0.6, 2, feed );      // over the line 2 m left
        car.drive( 0.4, 2, feed );
        car.drive( 0.3, -1, feed );
        car.drive( 0.4, -1, feed );     // and then 1 m right
        car.drive( 1, -1, feed );
        CHECK( laps.size() == 2 );
        if( laps.size() != 2 )
            continue;
        const auto off = [&]( const Lap& lap, int bin, double left, double leftAtLine )
        {
            const Vec2 want = car.where( ( bin + 0.5 ) / LAP_BINS, left ) - car.where( 0, leftAtLine );
            return lap.path.size() == LAP_BINS ? hypot( lap.path[bin].x - want.x, lap.path[bin].y - want.y ) : 99;
        };
        for( const int i : { 0, 1, 2, 500, 3000 } )
            CHECK( off( laps[0], i, 2, 2 ) < 0.05 );
        for( const int i : { 6500, 7997, 7998, 7999 } )
            CHECK( off( laps[0], i, -1, 2 ) < ( hz == 20 ? 0.12 : 0.05 ) );     // the track and the car turn at once
        for( const int i : { 0, 1, 2, 4000, 7998, 7999 } )
            CHECK( off( laps[1], i, -1, -1 ) < 0.05 );

        // One sample without a heading: the laps that it is a part of have no path
        for( const int what : { 0, 1, 2, 3 } )
        {
            LapRecorder r;
            SideCar c( EIGHT, 0.9003 );
            c.hz = hz;
            std::vector<bool> paths;
            const auto next = [&]() { if( r.add( c.pos, c.d, SlipGeom(), c.t ) ) paths.push_back( !r.last()->path.empty() ); };
            // Near the middle of the second lap, the last before the line, the first after it, and the second
            const int samples = 20 * hz, line = samples / 10;     // sample `line` - 1 is the first after the first line
            const int gap = what == 0 ? line + samples + samples / 2 : line + samples - 3 + what;
            const int all = line + 3 * samples + 4 * hz;
            for( int i = 0; i < all; ++i )
            {
                c.withoutHeading = i == gap;
                c.drive( 1.0 / samples, 0, next );
            }
            CHECK( paths.size() == 3 );
            CHECK( paths == ( what == 0 || what == 3 ? std::vector<bool>{ true, false, true } : std::vector<bool>{ false, false, true } ) );
        }
    }
}

static void test_side_heading_mixed()
{
    const auto isNear = []( float a, double b ) { return fabs( remainder( a - b, 2 * PI ) ) < 1e-5; };
    CHECK( isNear( mixHeading( 1, 2, 0.25f ), 1.25 ) && isNear( mixHeading( 3.1f, -3.1f, 0.5f ), PI ) && isNear( mixHeading( -3.1f, 3.1f, 0.5f ), PI ) );
    CHECK( isNear( mixHeading( 6.2f, 0.1f, 1 ), 0.1 ) && isnan( mixHeading( NAN, 1, 0.5f ) ) && isnan( mixHeading( 1, NAN, 0.5f ) ) );
    LapTrace trace;
    RowData a, b, d;
    a.heading = 3.1f;
    b.heading = -3.1f;
    trace.add( 0.5f, a, 50 );
    CHECK( trace.add( 0.505f, b, 50.05 ) && trace.at( 0.5025f, d ) && isNear( d.heading, PI ) );
    CHECK( trace.at( 0.501f, d ) && isNear( d.heading, 3.1 + 0.2 * ( 2 * PI - 6.2 ) ) );
    CHECK( trace.add( 0.51f, RowData(), 50.1 ) && trace.at( 0.507f, d ) && isnan( d.heading ) );
}

static const size_t SGL4_MORE = 1 + LAP_BINS * 12;     // at the end of a file: whether the path is known, then heading, x and y per bin

static std::string sgl3Bytes( const std::string& sgl4 )
{
    return "SGL3" + sgl4.substr( 4, sgl4.size() - 4 - SGL4_MORE );
}

static void test_side_files()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.lap";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const Lap in = sideLap( EIGHT, 1 );
    Lap out;
    const auto same = [&]( bool known )
    {
        for( int i = 0; i < LAP_BINS; ++i )
        {
            RowData a, b;
            if( !in.trace.getBin( i, a ) || !out.trace.getBin( i, b ) || ( known ? a.heading != b.heading : !isnan( b.heading ) ) || a.slip.vx != b.slip.vx )
                return false;
            if( known && ( out.path.size() != LAP_BINS || in.path[i].x != out.path[i].x || in.path[i].y != out.path[i].y ) )
                return false;
        }
        return known || out.path.empty();
    };
    CHECK( lapWrite( path, in ) && lapRead( path, out ) && same( true ) );
    const std::string good = readBytes( path );
    CHECK( good.substr( 0, 4 ) == "SGL4" );
    const auto reads = [&]( const std::string& bytes ) { writeBytes( path, bytes ); out = Lap(); return lapRead( path, out ); };

    // Older versions
    CHECK( reads( sgl3Bytes( good ) ) && same( false ) && out.at == in.at && out.mark == LapMark::Clean );
    for( const bool gears : { false, true } )
        CHECK( reads( oldLapBytes( in, gears ) ) && same( false ) );
    CHECK( !reads( "SGL4" + sgl3Bytes( good ).substr( 4 ) ) && !reads( "SGL3" + good.substr( 4 ) ) );

    // Without a path the headings aren't kept either, and one that isn't known does no harm
    Lap none = in;
    none.path.clear();
    none.trace.setBin( 7, RowData() );
    CHECK( lapWrite( path, none ) && readBytes( path ).size() == good.size() && lapRead( path, out ) && out.path.empty() && out.trace.filled() == LAP_BINS );

    // Damaged
    const size_t more = good.size() - SGL4_MORE;
    const auto with = [&]( size_t at, const void* data, size_t len ) { std::string s = good; s.replace( at, len, (const char*)data, len ); return s; };
    const float nan = NAN, inf = INFINITY;
    for( const size_t at : { more + 1, more + 5, more + 9, good.size() - 12, good.size() - 4 } )
        CHECK( !reads( with( at, &nan, 4 ) ) && !reads( with( at, &inf, 4 ) ) );
    CHECK( !reads( with( more, "\x02", 1 ) ) && !reads( good.substr( 0, more ) ) && !reads( good.substr( 0, more + 1 ) ) && !reads( good.substr( 0, good.size() - 1 ) ) );
    CHECK( reads( good ) );
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

static void test_side_presets()
{
    const std::wstring folder = testFolder(), stem = folder + L"\\spa__gt3";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    // What the version before left
    Lap old = sideLap( EIGHT, 0, 19 ), optimum;
    CHECK( improveOptimum( optimum, old, { 0 } ) );
    optimum.session = old.session = 7;
    const auto writeOld = [&]( const wchar_t* extension, const Lap& lap )
    {
        CHECK( lapWrite( stem + extension, lap ) );
        writeBytes( stem + extension, sgl3Bytes( readBytes( stem + extension ) ) );
    };
    for( const wchar_t* extension : { L".best.lap", L".saved.lap", L".session-best.lap" } )
        writeOld( extension, old );
    for( const wchar_t* extension : { L".optimum.lap", L".session-optimum.lap" } )
        writeOld( extension, optimum );

    LapStore s;
    s.load( folder, "spa", "gt3", 7 );
    CHECK( presetTime( s, "best" ) == 19 && presetTime( s, "saved" ) == 19 && presetTime( s, "sessionBest" ) == 19 );
    CHECK( !s.preset( "optimum" ) && !s.preset( "sessionOptimum" ) );
    // A slower lap with a path starts the optimums, and changes nothing else
    CHECK( s.offer( sideLap( EIGHT, 1, 20 ) ) );
    CHECK( presetTime( s, "best" ) == 19 && s.preset( "best" )->path.empty() && presetTime( s, "sessionBest" ) == 19 );
    for( const char* id : { "optimum", "sessionOptimum" } )
        CHECK( presetTime( s, id ) == 20 && s.preset( id )->path.size() == LAP_BINS );
    // It is read again
    LapStore again;
    again.load( folder, "spa", "gt3", 7 );
    CHECK( presetTime( again, "optimum" ) == 20 && presetTime( again, "sessionOptimum" ) == 20 && again.preset( "optimum" )->path.size() == LAP_BINS );
    // Also not when the session's files are read later
    writeOld( L".session-optimum.lap", optimum );
    again.setSession( 0 );
    again.setSession( 7 );
    CHECK( !again.preset( "sessionOptimum" ) && again.preset( "sessionBest" ) );
    CHECK( removeLaps( folder ) );
}

static void test_side_joined()
{
    const std::vector<int> borders = { 0, 1000, 2500, 4100, 5200, 7000 };
    const Lap joined = joinedLap( EIGHT, borders, "" );
    // Everything is in the coordinates of the first lap, which began 1.5 m left
    const SideCar car( EIGHT );
    double worst = 0;
    for( size_t c = 0; c < borders.size(); ++c )
        for( int i = borders[c]; i < ( c + 1 < borders.size() ? borders[c + 1] : LAP_BINS ); ++i )
        {
            const Vec2 want = car.where( ( i + 0.5 ) / LAP_BINS, c % 2 ? -1.5 : 1.5 ) - car.where( 0, 1.5 );
            worst = std::max( worst, hypot( joined.path[i].x - want.x, joined.path[i].y - want.y ) );
        }
    CHECK( worst < 0.15 );

    // A lap that wins nothing changes nothing. One without a path makes it quicker, but takes the path away.
    Lap optimum = joined, slow = sideLap( EIGHT, 0, 30 ), quick = sideLap( EIGHT, 0, 17 );
    slow.path.clear();
    quick.path.clear();
    CHECK( !improveOptimum( optimum, slow, borders ) && optimum.path.size() == LAP_BINS );
    CHECK( improveOptimum( optimum, quick, borders ) && optimum.time < joined.time && optimum.path.empty() );
    CHECK( improveOptimum( optimum, sideLap( EIGHT, 0, 15 ), borders ) && optimum.path.empty() );
}

static void test_side_ibt()
{
    const std::wstring folder = testFolder(), path = folder + L"\\a.ibt";
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const auto paths = [&]( const TestIbt& t )
    {
        writeBytes( path, t.bytes() );
        std::string s;
        for( const Lap& lap : ibtReadLaps( path, SlipGeom(), always ).laps )
            s += lap.path.empty() ? '-' : 'x';
        return s;
    };
    TestIbt t;
    CHECK( paths( t ) == "xxx" );
    const IbtLaps r = ibtReadLaps( path, SlipGeom(), always );
    double driven = 0;
    for( int i = 1; r.laps.size() == 3 && i < LAP_BINS; ++i )
        driven += hypot( r.laps[0].path[i].x - r.laps[0].path[i - 1].x, r.laps[0].path[i].y - r.laps[0].path[i - 1].y );
    CHECK( fabs( driven - 20 * hypot( 40, 1 ) ) < 2 );
    RowData d;
    CHECK( r.laps.size() == 3 && r.laps[0].trace.at( 0.25f, d ) && fabs( remainder( d.heading + PI / 2, 2 * PI ) ) < 0.01 );

    // The rows for --side
    int rows = 0, known = 0;
    const IbtLaps all = ibtReadRows( path, SlipGeom(), [&]( const IbtRow& row ) { rows++; known += row.pos.valid && !isnan( row.d.heading ) && isnan( row.latitude ) && !row.onTrack; } );
    CHECK( all.laps.size() == 3 && all.laps[2].time == r.laps[2].time && rows > 60 * 70 && known == rows );

    t.noHeadingAt = 15;     // in the first whole lap, which still counts
    CHECK( paths( t ) == "-xx" );
    t = TestIbt();
    t.leaveOut = "YawNorth";
    CHECK( paths( t ) == "---" );
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

// A teammate's laps at 20 Hz, of which a sixth is lost
static void test_side_packets()
{
    PeerTable peers;
    SideCar car( { { 200 * PI, 0.01 } }, 0.9003 );   // a circle: no turn starts while packets are lost
    car.hz = 20;
    car.left = 2;
    std::vector<Lap> laps;
    const int lap = 20 * 20;
    for( int i = 0; i < 40 + 3 * lap + 60; ++i )
    {
        car.withoutHeading = i == 40 + lap + lap / 2 + 1;   // one in the second lap
        car.drive( 1.0 / lap, 2, [&]()
        {
            if( i % 7 == 0 || i % 100 < 2 )
                return;
            Packet p = sample(), out;
            p.seq = i + 1;
            p.ts = (uint64_t)llround( car.t * 1e6 );
            p.data = car.d;
            p.lap = car.pos;
            p.lap.car = "gt3";
            CHECK( decodeStr( encodePacket( p, KEY ), KEY, out ) && peerAccept( peers, out, car.t ) );
            for( const auto& l : takeNewLaps( peers, "" ) )
                laps.push_back( *l.second );
        } );
    }
    CHECK( laps.size() == 3 );
    if( laps.size() != 3 )
        return;
    CHECK( laps[1].path.empty() && laps[1].mark == LapMark::Clean );
    for( const int n : { 0, 2 } )
    {
        CHECK( laps[n].path.size() == LAP_BINS && laps[n].mark == LapMark::Clean );
        for( int i = 0; i < (int)laps[n].path.size(); i += 100 )
        {
            const Vec2 want = car.where( ( i + 0.5 ) / LAP_BINS, 2 ) - car.where( 0, 2 );
            CHECK( hypot( laps[n].path[i].x - want.x, laps[n].path[i].y - want.y ) < 0.05 );
        }
    }
}

// ---- --side: the estimate on real recordings, which have the true position ----

// WGS84. iRacing gives 0 in the first rows.
static Vec2 metersFrom( const IbtRow& origin, const IbtRow& row )
{
    const double rad = PI / 180, squash = 6.69437999014e-3, s = sin( origin.latitude * rad ), w = 1 - squash * s * s, across = 6378137 / sqrt( w );
    return { ( row.longitude - origin.longitude ) * rad * across * cos( origin.latitude * rad ), ( row.latitude - origin.latitude ) * rad * across * ( 1 - squash ) / w };
}

struct TrueSpot { Vec2 at, direction; };

struct DrivenLap
{
    Lap    lap;
    size_t first, last;             // rows: the last one before it and the first one after it
    std::vector<TrueSpot> truth;    // in the middle of each bin
};

struct SideRecording
{
    std::string error, track;
    IbtRow      origin;     // the same for all recordings of a track
    std::vector<IbtRow>    rows;
    std::vector<DrivenLap> laps, sent;  // sent: as teammates get them, in packets, each third row and 5% of those lost
};

// `sent` only on the main thread: encodePacket() changes how picojson writes numbers, for all threads
static std::vector<DrivenLap> drivenLaps( const std::vector<IbtRow>& rows, bool sent )
{
    PeerTable peers;
    std::vector<DrivenLap> laps;
    std::mt19937 random( 1 );
    const std::unique_ptr<LapRecorder> rec( new LapRecorder );
    std::pair<size_t, size_t> line, lineBefore;     // the rows before and after it
    size_t prev = 0;
    for( size_t i = 0; i < rows.size(); ++i )
    {
        const IbtRow& row = rows[i];
        if( sent && ( i % 3 || random() % 100 < 5 ) )
            continue;
        if( row.pos.valid && rows[prev].pos.valid && row.pos.pct < rows[prev].pos.pct && droveOn( rows[prev].pos.pct, row.pos.pct, row.t - rows[prev].t ) )
        {
            lineBefore = line;
            line = { prev, i };
        }
        prev = i;
        if( sent )
        {
            Packet p, out;
            p.name = "B";
            p.seq = i + 1;
            p.ts = (uint64_t)llround( row.t * 1e6 );
            p.driving = row.pos.valid;
            p.data = row.d;
            p.lap = row.pos;
            CHECK( decodeStr( encodePacket( p, KEY ), KEY, out ) && peerAccept( peers, out, row.t ) );
            for( const auto& lap : takeNewLaps( peers, "" ) )
                laps.push_back( { *lap.second, lineBefore.first, line.second } );
        }
        else if( row.pos.valid ? rec->add( row.pos, row.d, SlipGeom(), row.t ) : rec->interrupt() )
            laps.push_back( { *rec->last(), lineBefore.first, line.second } );
    }
    return laps;
}

static void findTruth( DrivenLap& lap, const std::vector<IbtRow>& rows, const IbtRow& origin )
{
    std::vector<Vec2> at( LAP_BINS );
    int turns = -1;
    for( size_t i = lap.first; i < lap.last; ++i )
    {
        const Vec2 a = metersFrom( origin, rows[i] ), b = metersFrom( origin, rows[i + 1] );
        const double from = turns + (double)rows[i].pos.pct;
        turns += rows[i + 1].pos.pct < rows[i].pos.pct;
        const double to = turns + (double)rows[i + 1].pos.pct;
        for( int bin = std::max( 0, (int)floor( from * LAP_BINS + 0.5 ) ); bin < LAP_BINS && bin + 0.5 <= to * LAP_BINS; ++bin )
            at[bin] = a + ( b - a ) * ( ( ( bin + 0.5 ) / LAP_BINS - from ) / ( to - from ) );
    }
    for( int bin = 0; bin < LAP_BINS; ++bin )
    {
        const Vec2 way = at[std::min( LAP_BINS - 1, bin + 3 )] - at[std::max( 0, bin - 3 )];
        lap.truth.push_back( { at[bin], way * ( 1 / sqrt( dot( way, way ) ) ) } );
    }
}

struct SideCase
{
    std::string kind, name, error;
    const SideRecording* driven = NULL;
    Lap         reference;
    std::vector<TrueSpot> truth;
    std::vector<const DrivenLap*> leftOut;  // of `driven`: they are in the reference
    double      seconds = 0, shown = 0, apart = 0, right = 0;   // apart: over 1 m, while the side is shown
    std::vector<float> errors, turns;       // turns: size of Side::turn
};

// As side_tick() does it
static void measureSide( SideCase& c )
{
    const std::unique_ptr<SidePosition> side( new SidePosition );
    side->setReference( &c.reference, 1 );
    const std::vector<IbtRow>& rows = c.driven->rows;
    for( size_t i = 0; i < rows.size(); ++i )
    {
        const IbtRow& row = rows[i];
        side->add( row.pos, row.d, row.t );
        const double dt = i ? row.t - rows[i - 1].t : 0;
        if( !row.pos.valid || row.pos.onPit || !row.onTrack || hypot( row.d.slip.vx, row.d.slip.vy ) <= 10 || dt <= 0 || dt > 0.25 ||
            std::any_of( c.leftOut.begin(), c.leftOut.end(), [&]( const DrivenLap* lap ) { return i > lap->first && i < lap->last; } ) )
            continue;
        const TrueSpot& theirs = c.truth[LapTrace::bin( row.pos.pct )];
        const double offset = dot( metersFrom( c.driven->origin, row ) - theirs.at, Vec2{ -theirs.direction.y, theirs.direction.x } );
        c.seconds += dt;
        if( side->now().headingKnown )
            c.turns.push_back( fabsf( side->now().turn ) );
        if( !side->now().known )
            continue;
        c.shown += dt;
        c.errors.push_back( (float)fabs( side->now().offset - offset ) );
        if( fabs( offset ) <= 1 )
            continue;
        c.apart += dt;
        if( ( side->now().offset > 0 ) == ( offset > 0 ) )
            c.right += dt;
    }
}

// All laps joined into one, each with other corners
static void joinLaps( SideCase& c, const std::vector<const DrivenLap*>& laps )
{
    const std::vector<int> borders = cornerBorders( laps[0]->lap );
    const std::vector<double> base = binTimes( laps[0]->lap );
    for( size_t n = 0; n < laps.size(); ++n )
    {
        // As recorded they are Unknown, and one lap could be the fastest everywhere
        Lap lap = laps[n]->lap;
        lap.mark = LapMark::Clean;
        lap.driver = std::to_string( n );
        const std::vector<double> at = binTimes( lap );
        double start = 0;
        for( size_t corner = 0; corner < borders.size(); ++corner )
        {
            const int first = borders[corner], end = corner + 1 < borders.size() ? borders[corner + 1] : LAP_BINS;
            const double time = ( base[end] - base[first] ) * ( corner % laps.size() == n ? 0.9 : 1.1 );
            for( int i = first; i < end; ++i )
                lap.at[i] = (float)( start + ( at[i] - at[first] ) / ( at[end] - at[first] ) * time );
            start += time;
        }
        lap.time = (float)start;
        improveOptimum( c.reference, lap, borders );
    }
    if( c.reference.sources.size() < 2 )
        c.error = "the optimum has only one lap";
    for( int i = 0; i < LAP_BINS; ++i )
        c.truth.push_back( laps[atoi( c.reference.sources[c.reference.source[i]].driver.c_str() )]->truth[i] );
}

static const DrivenLap* fastest( const std::vector<DrivenLap>& laps )
{
    const auto lap = std::min_element( laps.begin(), laps.end(), []( const DrivenLap& a, const DrivenLap& b ) { return a.lap.time < b.lap.time; } );
    return lap == laps.end() ? NULL : &*lap;
}

template<class Items, class F> static void inThreads( Items& items, F f )
{
    std::vector<std::thread> threads;
    for( auto& item : items )
        threads.emplace_back( [&f, &item]() { f( item ); } );
    for( std::thread& thread : threads )
        thread.join();
}

// telemetry-tests.exe --side <list> <folder>: how often the side of the reference is right. Each line of the list is
// "pair|driven|reference" or "optimum|driven|reference|...", file names without .ibt. With the driven one among the
// references of an optimum, the driving during its complete laps doesn't count.
static int measureSides( const wchar_t* list, const std::wstring& folder )
{
    std::vector<std::vector<std::string>> lines;
    std::map<std::string, SideRecording> recordings;
    std::ifstream f( list );
    for( std::string line; std::getline( f, line ); )
    {
        while( !line.empty() && isspace( (unsigned char)line.back() ) )
            line.pop_back();
        if( line.empty() || line[0] == '#' )
            continue;
        std::vector<std::string> parts;
        std::istringstream text( line );
        for( std::string part; std::getline( text, part, '|' ); )
            parts.push_back( part );
        if( parts.size() < 3 || ( parts[0] != "optimum" && ( parts[0] != "pair" || parts.size() > 3 ) ) )
        {
            printf( "FAIL: side, not a case: %s\n", line.c_str() );
            return 1;
        }
        for( size_t i = 1; i < parts.size(); ++i )
            recordings[parts[i]];
        lines.push_back( parts );
    }

    inThreads( recordings, [&]( std::pair<const std::string, SideRecording>& r )
    {
        SideRecording& to = r.second;
        const IbtLaps read = ibtReadRows( folder + L"\\" + std::wstring( r.first.begin(), r.first.end() ) + L".ibt", SlipGeom(), [&]( const IbtRow& row ) { to.rows.push_back( row ); } );
        if( to.rows.empty() )   // without a complete lap it can still be driven
        {
            to.error = read.error;
            return;
        }
        to.track = read.track;
        to.laps = drivenLaps( to.rows, false );
    } );
    for( auto& r : recordings )
        r.second.sent = drivenLaps( r.second.rows, true );
    std::map<std::string, IbtRow> origins;
    for( auto& r : recordings )
        for( const IbtRow& row : r.second.rows )
            if( row.pos.valid && row.latitude != 0 )
            {
                r.second.origin = origins.emplace( r.second.track, row ).first->second;
                break;
            }
    inThreads( recordings, []( std::pair<const std::string, SideRecording>& r )
    {
        for( std::vector<DrivenLap>* laps : { &r.second.laps, &r.second.sent } )
            for( DrivenLap& lap : *laps )
                findTruth( lap, r.second.rows, r.second.origin );
    } );

    std::vector<SideCase> cases;
    for( const auto& line : lines )
        for( const char* kind : { "pair", "optimum", "teammate" } )
        {
            const bool optimum = line[0] == "optimum";
            if( optimum != ( strcmp( kind, "optimum" ) == 0 ) )
                continue;
            cases.emplace_back();
            SideCase& c = cases.back();
            c.kind = kind;
            c.driven = &recordings[line[1]];
            std::vector<const DrivenLap*> laps;
            for( size_t i = 1; i < line.size(); ++i )
            {
                const SideRecording& r = recordings[line[i]];
                if( !r.error.empty() )
                    c.error = line[i] + ": " + r.error;
                else if( isnan( r.origin.latitude ) )
                    c.error = line[i] + " has no positions";
                c.name += ( i == 1 ? "" : i == 2 ? " < " : " + " ) + line[i];
                if( i == 1 )
                    continue;
                for( const DrivenLap& lap : r.laps )
                    laps.push_back( &lap );
                if( line[i] == line[1] )
                    for( const DrivenLap& lap : r.laps )
                        c.leftOut.push_back( &lap );
            }
            if( laps.empty() && c.error.empty() )
                c.error = "no complete lap for the reference";
            if( !c.error.empty() )
                continue;
            if( optimum )
            {
                joinLaps( c, laps );
                continue;
            }
            const SideRecording& r = recordings[line[2]];
            const DrivenLap* lap = fastest( strcmp( kind, "teammate" ) == 0 ? r.sent : r.laps );
            if( !lap )
            {
                c.error = "no complete lap as teammates get it";
                continue;
            }
            c.reference = lap->lap;
            c.truth = lap->truth;
        }
    inThreads( cases, [&]( SideCase& c )
    {
        if( !c.error.empty() )
            return;
        measureSide( c );
        std::sort( c.errors.begin(), c.errors.end() );
        std::sort( c.turns.begin(), c.turns.end() );
    } );

    int pairs = 0, optimums = 0, failed = 0;
    for( const SideCase& c : cases )
    {
        printf( "%s: %s\n", c.kind.c_str(), c.name.c_str() );
        pairs += c.kind == "pair";
        optimums += c.kind == "optimum";
        if( !c.error.empty() || c.errors.empty() )
        {
            printf( "  FAILED: %s\n", c.error.empty() ? "never shown" : c.error.c_str() );
            failed++;
            continue;
        }
        const double right = c.apart > 0 ? 100 * c.right / c.apart : 0, shown = 100 * c.shown / c.seconds;
        const bool ok = right >= 95 && shown >= 75 && c.apart >= 30;
        failed += !ok;
        printf( "  %s: right side %.1f%% of %.0f s over 1 m, shown %.1f%% of %.0f s, error typically %.2f m, 95%% under %.2f m\n",
            ok ? "ok" : "FAILED", right, c.apart, shown, c.seconds, c.errors[c.errors.size() / 2], c.errors[c.errors.size() * 95 / 100] );
        const auto under = [&]( float turn ) { return 100.0 * ( std::lower_bound( c.turns.begin(), c.turns.end(), turn ) - c.turns.begin() ) / c.turns.size(); };
        printf( "  chevrons: none %.0f%% of the time, the most %.0f%%, typically for %.1f degrees/s\n", under( TURN_LEAST ), 100 - under( TURN_FULL ), c.turns[c.turns.size() / 2] );
    }
    if( failed || g_failures || pairs < 5 || optimums < 3 )
    {
        printf( "FAIL: side, %d of %d cases, with %d pairs and %d optimums (at least 5 and 3)\n", failed, (int)cases.size(), pairs, optimums );
        return 1;
    }
    printf( "PASS: side, %d pairs, %d optimums, %d teammates\n", pairs, optimums, pairs );
    return 0;
}

static void test_vr_layer_entry()
{
    const std::wstring path = L"C:\\Program Files\\Slide Guide Overlays\\XR_APILAYER_slideguide_overlay.json";
    const auto exists = [&]( const std::wstring& p ) { return _wcsicmp( p.c_str(), path.c_str() ) == 0; };
    const auto any = []( const std::wstring& ) { return true; };
    CHECK( vrLayerEntryCounts( { path, REG_DWORD, 0 }, exists ) );
    CHECK( vrLayerEntryCounts( { L"c:\\program files\\slide guide overlays\\xr_apilayer_SLIDEGUIDE_overlay.JSON", REG_DWORD, 0 }, exists ) );
    CHECK( !vrLayerEntryCounts( { path, REG_DWORD, 1 }, exists ) );  // disabled
    CHECK( !vrLayerEntryCounts( { path, REG_SZ, 0 }, exists ) );
    CHECK( !vrLayerEntryCounts( { L"D:\\gone\\XR_APILAYER_slideguide_overlay.json", REG_DWORD, 0 }, exists ) );
    CHECK( !vrLayerEntryCounts( { L"C:\\Program Files\\Racelab VR\\XR_APILAYER_app_racelab_Overlay64.json", REG_DWORD, 0 }, any ) );
    CHECK( !vrLayerEntryCounts( { path + L".bak", REG_DWORD, 0 }, any ) );
    CHECK( !vrLayerEntryCounts( { L"", REG_DWORD, 0 }, any ) );
}

// Stands in for the process that asks for administrator rights: an event that is set when it ends
static void test_vr_layer_setup()
{
    const bool here = vrLayerRegistered();
    CHECK( vrLayerReader( "dev", "1" )() && !vrLayerReader( "dev", "0" )() );
    for( const char* other : { "", "real", "2" } )
        CHECK( vrLayerReader( "dev", other )() == here );
    for( const char* value : { "1", "0" } )     // a release never takes it
        CHECK( vrLayerReader( "2026.12.27", value )() == here );

    HANDLE process = NULL;
    int installs = 0, removes = 0;
    bool registered = false, canStart = true;
    const auto launch = [&]( bool install ) -> HANDLE
    {
        if( !canStart )
            return NULL;
        ++(install ? installs : removes);
        process = CreateEventW( NULL, TRUE, FALSE, NULL );
        return process;
    };
    {
        VrLayerSetup s( launch, [&]() { return registered; } );
        const auto is = [&]( const char* status ) { return strcmp( s.status(), status ) == 0; };
        const auto finish = [&]( bool simRunning ) { SetEvent( process ); s.tick( simRunning ); };
        s.tick( false );
        CHECK( !s.installed() && is( "idle" ) );

        // Declined: nothing changes
        CHECK( s.run( true ) );
        s.tick( false );
        CHECK( is( "running" ) );
        CHECK( !s.run( true ) && !s.run( false ) );
        finish( false );
        CHECK( installs == 1 && removes == 0 );
        CHECK( !s.installed() && is( "unchanged" ) );

        // Only read when the process has ended
        CHECK( s.run( true ) );
        registered = true;
        s.tick( false );
        CHECK( !s.installed() && is( "running" ) );
        finish( false );
        CHECK( installs == 2 && s.installed() && is( "idle" ) );

        // While iRacing runs
        s.tick( true );
        CHECK( is( "idle" ) );
        CHECK( s.run( false ) );
        registered = false;
        finish( true );
        CHECK( installs == 2 && removes == 1 );
        CHECK( !s.installed() && is( "restart" ) );
        s.tick( true );
        CHECK( is( "restart" ) );
        CHECK( s.run( true ) );
        registered = true;
        finish( true );
        CHECK( s.installed() && is( "idle" ) );  // as iRacing was started
        CHECK( s.run( false ) );
        registered = false;
        finish( true );
        CHECK( is( "restart" ) );
        s.tick( false );
        CHECK( !s.installed() && is( "idle" ) );
        s.tick( true );
        CHECK( is( "idle" ) );

        canStart = false;
        CHECK( s.run( true ) );
        s.tick( false );
        CHECK( is( "unchanged" ) );
    }

    // iRacing was already running when the app started
    registered = true;
    VrLayerSetup late( launch, [&]() { return registered; } );
    late.tick( true );
    CHECK( late.installed() && strcmp( late.status(), "idle" ) == 0 );
}

// On a key of its own instead of HKLM and HKCU
static void test_vr_layer_write()
{
    const std::wstring base = L"Software\\SlideGuideOverlaysTest" + std::to_wstring( GetCurrentProcessId() );
    const wchar_t* layers = L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\Implicit";
    const std::wstring ours = L"C:\\Program Files\\Slide Guide Overlays\\XR_APILAYER_slideguide_overlay.json";
    const std::wstring old = L"D:\\old\\xr_apilayer_SLIDEGUIDE_overlay.json", other = L"C:\\Other\\XR_APILAYER_other.json";
    HKEY machine = NULL, user = NULL;
    CHECK( RegCreateKeyW( HKEY_CURRENT_USER, (base + L"\\machine").c_str(), &machine ) == ERROR_SUCCESS );
    CHECK( RegCreateKeyW( HKEY_CURRENT_USER, (base + L"\\user").c_str(), &user ) == ERROR_SUCCESS );
    const auto put = [&]( HKEY root, const std::wstring& name, DWORD v )
    {
        return RegSetKeyValueW( root, layers, name.c_str(), REG_DWORD, &v, sizeof(v) ) == ERROR_SUCCESS;
    };
    const auto get = [&]( HKEY root, const std::wstring& name ) -> int  // -1: not there
    {
        DWORD v = 0, size = sizeof(v);
        return RegGetValueW( root, layers, name.c_str(), RRF_RT_REG_DWORD, NULL, &v, &size ) == ERROR_SUCCESS ? (int)v : -1;
    };

    // Removing without the keys is fine, and doesn't create them
    HKEY k;
    CHECK( vrLayerWrite( machine, user, ours, false ) );
    CHECK( RegOpenKeyW( machine, layers, &k ) == ERROR_FILE_NOT_FOUND );

    CHECK( vrLayerWrite( machine, user, ours, true ) );
    CHECK( get( machine, ours ) == 0 && get( user, ours ) == -1 );

    // Replaces copies in other folders and enables ours again, but leaves other layers alone
    CHECK( put( machine, ours, 1 ) && put( machine, old, 0 ) && put( machine, other, 0 ) );
    CHECK( vrLayerWrite( machine, user, ours, true ) );
    CHECK( get( machine, ours ) == 0 && get( machine, old ) == -1 && get( machine, other ) == 0 );

    // Removes every copy, for the machine and the user
    CHECK( put( machine, old, 0 ) && put( user, ours, 0 ) && put( user, old, 1 ) && put( user, other, 1 ) );
    CHECK( vrLayerWrite( machine, user, ours, false ) );
    CHECK( get( machine, ours ) == -1 && get( machine, old ) == -1 && get( machine, other ) == 0 );
    CHECK( get( user, ours ) == -1 && get( user, old ) == -1 && get( user, other ) == 1 );

    RegCloseKey( machine );
    RegCloseKey( user );
    CHECK( RegDeleteTreeW( HKEY_CURRENT_USER, base.c_str() ) == ERROR_SUCCESS );
}

// ---- Layout ----

static std::string layoutText( const Layout& l )
{
    return layoutToJson( l ).serialize();
}

// As it is after saving and loading: numbers have 2 decimals
static Layout reread( const Layout& l )
{
    picojson::value v;
    CHECK( picojson::parse( v, layoutText( l ) ).empty() );
    return layoutFromJson( v, matesToJson( l ) );
}

static Layout layoutFromText( const std::string& json )
{
    picojson::value v;
    CHECK( picojson::parse( v, json ).empty() );
    return layoutFromJson( v, picojson::value() );
}

static Layout oneStack( int panels, int top = 0, float vrHeight = 0 )
{
    Stack s;
    s.id = 1;
    s.row = { 100, 900, 800, 150 };
    s.vr.posX = 0.1f; s.vr.posY = -0.2f; s.vr.posZ = -0.7f;
    s.vr.yawDeg = 30; s.vr.pitchDeg = 20; s.vr.widthM = 0.4f; s.vr.heightM = vrHeight;
    s.top = top;
    for( int i = 0; i < panels; ++i )
    {
        Panel p;
        p.id = i + 1;
        p.front = { { GRAPHS[i].id, "mate1" } };
        s.panels.push_back( p );
    }
    Layout l;
    l.stacks.push_back( s );
    return l;
}

static void test_layout_json()
{
    Layout l = oneStack( 5, -2, 0.12f );
    l.stacks[0].panels[2].front = { { "slip", "me" }, { "inputs", "mate2" }, { "yaw", "reference" } };
    l.stacks[0].panels[3].front = { { "g", "reference" } };
    l.stacks[0].panels[3].back = { { "g", "me" }, { "g", "mate2" } };
    l.stacks[0].panels[0].above = { { "gear", "reference" }, { "cornerDelta", "me" } };
    l.stacks[0].panels[3].below = { { "gear", "me" } };
    CHECK( setMate( l, 0, "Pauly" ) && setMate( l, 1, "J\xc3\xb6rg \"&\\ <b>" ) );
    Stack other = oneStack( 1, 3 ).stacks[0];
    other.id = 7;
    other.row = { -1900, -20, 640, 30 };
    other.panels[0].id = 12;
    l.stacks.push_back( other );

    g_cfg.setValue( "Layout", "stacks", layoutToJson( l ) );
    g_cfg.setValue( "Layout", "mates", matesToJson( l ) );
    for( const Layout& read : { reread( l ), layoutFromJson( g_cfg.getValue( "Layout", "stacks" ), g_cfg.getValue( "Layout", "mates" ) ) } )
    {
        CHECK( read.mates[0] == l.mates[0] && read.mates[1] == l.mates[1] );
        CHECK( read.stacks.size() == 2 );
        for( size_t i = 0; i < read.stacks.size(); ++i )
        {
            const Stack& a = l.stacks[i];
            const Stack& b = read.stacks[i];
            CHECK( a.id == b.id && a.top == b.top && sameRect( a.row, b.row ) );
            CHECK( a.vr.posX == b.vr.posX && a.vr.posY == b.vr.posY && a.vr.posZ == b.vr.posZ );
            CHECK( a.vr.yawDeg == b.vr.yawDeg && a.vr.pitchDeg == b.vr.pitchDeg && a.vr.widthM == b.vr.widthM && a.vr.heightM == b.vr.heightM );
            CHECK( a.panels.size() == b.panels.size() );
            for( size_t j = 0; j < a.panels.size() && j < b.panels.size(); ++j )
                CHECK( a.panels[j].id == b.panels[j].id && a.panels[j].front == b.panels[j].front && a.panels[j].back == b.panels[j].back
                    && a.panels[j].above == b.panels[j].above && a.panels[j].below == b.panels[j].below );
        }
    }
    CHECK( layoutText( Layout() ) == "[]" && reread( Layout() ).stacks.empty() );

    CHECK( layoutText( l ).find( "{\"back\":[],\"front\":[{\"graph\":\"slip\",\"who\":\"mate1\"}],\"id\":12}" ) != std::string::npos );
    CHECK( matesToJson( Layout() ).serialize() == "[\"\",\"\"]" );

    // A number that JSON can't hold reads back as the default
    l = oneStack( 1 );
    l.stacks[0].vr.posX = NAN;
    l.stacks[0].vr.widthM = INFINITY;
    l = reread( l );
    CHECK( l.stacks.size() == 1 && l.stacks[0].vr.posX == VrPlacement().posX && l.stacks[0].vr.widthM == VrPlacement().widthM );
}

static void test_layout_damaged()
{
    CHECK( layoutFromJson( picojson::value(), picojson::value() ).stacks.empty() );
    for( const char* bad : { "7", "\"x\"", "true", "{}", "[]", "[null,7,\"x\",[],{}]",
                             "[{\"id\":1}]", "[{\"id\":1,\"panels\":{}}]", "[{\"id\":1,\"panels\":[]}]", "[{\"id\":1,\"panels\":[null,7,\"x\",[],{}]}]" } )
        CHECK( layoutFromText( bad ).stacks.empty() );

    const auto stack = []( const std::string& id, const std::string& panels, const std::string& more = "" )
    {
        return "{\"id\":" + id + ",\"panels\":[" + panels + "]" + more + "}";
    };
    const auto panel = []( const std::string& id ) { return "{\"id\":" + id + ",\"front\":[{\"graph\":\"slip\",\"who\":\"me\"}]}"; };

    for( const char* id : { "0", "-1", "1.5", "100001", "1e300", "\"1\"", "null", "true" } )
    {
        CHECK( layoutFromText( "[" + stack( id, panel( "1" ) ) + "]" ).stacks.empty() );
        const Layout l = layoutFromText( "[" + stack( "1", panel( id ) + "," + panel( "100000" ) ) + "]" );
        CHECK( l.stacks.size() == 1 && l.stacks[0].panels.size() == 1 && l.stacks[0].panels[0].id == 100000 );
    }
    // The last one is of versions with one graph in each panel, which convertOldLayout() reads
    for( const char* bad : { "{\"id\":2}", "{\"id\":2,\"front\":[]}", "{\"id\":2,\"front\":\"slip me\"}", "{\"id\":2,\"front\":[null,7,\"slip\",[],{}]}", "{\"id\":2,\"front\":{\"graph\":\"slip\",\"who\":\"me\"}}",
                             "{\"id\":2,\"front\":[{\"graph\":\"fuel\",\"who\":\"me\"}]}", "{\"id\":2,\"front\":[{\"graph\":7,\"who\":\"me\"}]}", "{\"id\":2,\"front\":[{\"graph\":\"slip\"}]}",
                             "{\"id\":2,\"front\":[{\"graph\":\"slip\",\"who\":\"mate\"}]}", "{\"id\":2,\"front\":[{\"graph\":\"slip\",\"who\":\"mate3\"}],\"back\":[]}", "{\"id\":2,\"graph\":\"slip\",\"who\":\"me\"}" } )
    {
        const Layout l = layoutFromText( "[" + stack( "1", std::string( bad ) + "," + panel( "1" ) ) + "]" );
        CHECK( l.stacks.size() == 1 && l.stacks[0].panels.size() == 1 && l.stacks[0].panels[0].id == 1 );
    }

    // Duplicates: the first one counts, also in another stack
    Layout l = layoutFromText( "[" + stack( "1", panel( "1" ) + "," + panel( "1" ) ) + "," + stack( "1", panel( "2" ) ) + "," + stack( "2", panel( "1" ) ) + "," + stack( "3", panel( "1" ) + "," + panel( "2" ) ) + "]" );
    CHECK( l.stacks.size() == 2 && l.stacks[0].id == 1 && l.stacks[0].panels.size() == 1 );
    CHECK( l.stacks.size() == 2 && l.stacks[1].id == 3 && l.stacks[1].panels.size() == 1 && l.stacks[1].panels[0].id == 2 );

    // Over the limits
    std::string stacks, panels;
    for( int i = 1; i <= 6; ++i )
    {
        stacks += ( i > 1 ? "," : "" ) + stack( std::to_string( i ), panel( std::to_string( i ) ) );
        panels += ( i > 1 ? "," : "" ) + panel( std::to_string( i ) );
    }
    l = layoutFromText( "[" + stacks + "]" );
    CHECK( l.stacks.size() == MAX_STACKS && l.stacks.back().id == 4 );
    l = layoutFromText( "[" + stack( "1", panels ) + "]" );
    CHECK( l.stacks.size() == 1 && l.stacks[0].panels.size() == MAX_PANELS && l.stacks[0].panels.back().id == 5 );

    // Numbers: missing or of another type, then too small, then too large
    const char* const keys[] = { "x", "y", "w", "h", "top", "vr_pos_x", "vr_pos_y", "vr_pos_z", "vr_yaw", "vr_pitch", "vr_width", "vr_height" };
    const auto with = [&]( const std::string& number )
    {
        std::string more;
        for( const char* key : keys )
            more += ",\"" + std::string( key ) + "\":" + number;
        const Layout read = layoutFromText( "[" + stack( "1", panel( "1" ), more ) + "]" );
        CHECK( read.stacks.size() == 1 );
        return read.stacks.empty() ? Stack() : read.stacks[0];
    };
    const VrPlacement vr;
    const auto isDefault = [&]( const Stack& s )
    {
        return sameRect( s.row, { 0, 0, 1000, 120 } ) && s.top == 0 && s.vr.posX == vr.posX && s.vr.posY == vr.posY && s.vr.posZ == vr.posZ
            && s.vr.yawDeg == vr.yawDeg && s.vr.pitchDeg == vr.pitchDeg && s.vr.widthM == vr.widthM && s.vr.heightM == vr.heightM;
    };
    CHECK( isDefault( layoutFromText( "[" + stack( "1", panel( "1" ) ) + "]" ).stacks.at( 0 ) ) );
    for( const char* bad : { "\"7\"", "null", "true", "[]", "{}" } )
        CHECK( isDefault( with( bad ) ) );
    Stack s = with( "-1e300" );
    CHECK( s.row.w == MIN_ROW_HEIGHT && s.row.h == MIN_ROW_HEIGHT && s.top == -1000 && s.vr.widthM == 0.02f && s.vr.heightM == 0 && s.vr.yawDeg == -90 && s.vr.pitchDeg == -90 );
    s = with( "1e300" );
    CHECK( s.top == 1000 && s.vr.yawDeg == 90 && s.vr.pitchDeg == 90 && isfinite( s.vr.posX ) && isfinite( s.vr.widthM ) );
    for( const Stack& extreme : { with( "-1e300" ), with( "1e300" ) } )
    {
        const RowRect w = stackWindow( extreme );
        CHECK( w.h == extreme.row.h && w.y == extreme.row.y + extreme.top * extreme.row.h );    // no overflow
    }

    // Not a number: can't come from a file, but from a value in memory
    picojson::value v;
    CHECK( picojson::parse( v, "[" + stack( "1", panel( "1" ) ) + "]" ).empty() );
    for( const double number : { (double)NAN, (double)INFINITY, -(double)INFINITY } )
    {
        picojson::value bad;
        bad.set<double>( number );
        for( const char* key : keys )
            v.get<picojson::array>()[0].get<picojson::object>()[key] = bad;
        const Layout read = layoutFromJson( v, picojson::value() );
        CHECK( read.stacks.size() == 1 && isDefault( read.stacks[0] ) );
    }
}

// Where a panel is: its row of the window, and its center and height in VR
struct PanelSpot
{
    RowRect rect;
    float   x, y, z, h;
};

// The VR layer turns the whole panel around its center: by -pitch about x, then by yaw about y
static void moveUp( PanelSpot& s, const VrPlacement& vr, float up )
{
    const float a = -vr.pitchDeg * 3.14159265f / 180, b = vr.yawDeg * 3.14159265f / 180;
    s.x += up * sinf( a ) * sinf( b );
    s.y += up * cosf( a );
    s.z += up * sinf( a ) * cosf( b );
}

static std::map<int,PanelSpot> panelSpots( const Layout& l )
{
    std::map<int,PanelSpot> spots;
    for( const Stack& s : l.stacks )
    {
        const int n = (int)s.panels.size();
        const RowRect window = stackWindow( s );
        const VrPlacement vr = stackVr( s.vr, (float)s.row.w, (float)s.row.h, rowsSpan( -s.top, n - 1 + s.top, s.row.h ) );
        CHECK( sameRect( rowOf( window, -s.top, n - 1 + s.top ), s.row ) );
        const float h = ( vr.heightM > 0 ? vr.heightM : vr.widthM * window.h / window.w ) / n;
        for( int i = 0; i < n; ++i )
        {
            PanelSpot spot = { { window.x, window.y + i * window.h / n, window.w, window.h / n }, vr.posX, vr.posY, vr.posZ, h };
            moveUp( spot, vr, ( n / 2.0f - i - 0.5f ) * h );
            spots[s.panels[i].id] = spot;
        }
    }
    return spots;
}

// Whether `after` is `before` moved down by a number of rows
static bool sameSpot( PanelSpot before, const PanelSpot& after, const VrPlacement& vr, int rows )
{
    before.rect.y += rows * before.rect.h;
    moveUp( before, vr, -rows * before.h );
    return sameRect( before.rect, after.rect ) && fabsf( before.x - after.x ) < 1e-5f && fabsf( before.y - after.y ) < 1e-5f
        && fabsf( before.z - after.z ) < 1e-5f && fabsf( before.h - after.h ) < 1e-5f;
}

// Rows are contiguous, so a change in the middle moves one side by a row. Everything else stays where it is.
static void test_layout_geometry()
{
    const Metric added = { "yaw", "me" };
    for( const float height : { 0.0f, 0.12f } )
    for( int n = 1; n <= (int)MAX_PANELS; ++n )
    for( int top = -6; top <= 2; ++top )
    {
        const Layout l = oneStack( n, top, height );
        const std::map<int,PanelSpot> before = panelSpots( l );
        const VrPlacement& vr = l.stacks[0].vr;

        // The anchor row is where the stack says, whether it has a panel or not
        PanelSpot anchor = { l.stacks[0].row, vr.posX, vr.posY, vr.posZ, height > 0 ? height : 0.075f };
        for( int i = 0; i < n; ++i )
            CHECK( sameSpot( anchor, before.at( i + 1 ), vr, top + i ) );

        const auto check = [&]( const Layout& changed, int removed, const auto& rows )
        {
            for( const Layout& now : { changed, reread( changed ) } )
            {
                const std::map<int,PanelSpot> after = panelSpots( now );
                for( int i = 0; i < n; ++i )
                {
                    if( i == removed )
                        CHECK( after.count( i + 1 ) == 0 );
                    else
                        CHECK( after.count( i + 1 ) == 1 && sameSpot( before.at( i + 1 ), after.at( i + 1 ), vr, rows( i ) ) );
                }
            }
        };
        for( int i = 0; i < n; ++i )
        {
            for( const bool above : { true, false } )
            {
                Layout more = l;
                if( n == (int)MAX_PANELS )
                {
                    CHECK( !addPanel( more, i + 1, above, added ) && layoutText( more ) == layoutText( l ) );
                    continue;
                }
                CHECK( addPanel( more, i + 1, above, added ) );
                check( more, -1, [&]( int j ) { return above ? ( j < i ? -1 : 0 ) : ( j > i ? 1 : 0 ); } );
                const Panel* p = findPanel( more, n + 1 );
                CHECK( p && p->front == std::vector<Metric>{ added } && p->back.empty() );
                CHECK( p && sameSpot( before.at( i + 1 ), panelSpots( more ).at( n + 1 ), vr, above ? -1 : 1 ) );
            }

            Layout less = l;
            CHECK( removePanel( less, i + 1 ) == ( n > 1 ) );
            if( n == 1 )
                CHECK( layoutText( less ) == layoutText( l ) );     // there is always a panel
            else
                check( less, i, [&]( int j ) { return i > 0 && j > i ? -1 : 0; } );

            for( const bool up : { true, false } )
            {
                Layout moved = l;
                const int to = up ? i - 1 : i + 1;
                const bool possible = to >= 0 && to < n;
                CHECK( movePanel( moved, i + 1, up ) == possible );
                if( !possible )
                    CHECK( layoutText( moved ) == layoutText( l ) );
                else
                    check( moved, -1, [&]( int j ) { return j == i ? to - i : j == to ? i - to : 0; } );
            }
        }
    }

    // Adding above until it's full, then removing until only the topmost is left: the anchor row has no panel then
    Layout l = oneStack( 1 );
    const VrPlacement vr = l.stacks[0].vr;
    const PanelSpot first = panelSpots( l ).at( 1 );
    for( int i = 1; i < (int)MAX_PANELS; ++i )
    {
        CHECK( addPanel( l, i, true, added ) );
        l = reread( l );
        CHECK( sameSpot( first, panelSpots( l ).at( 1 ), vr, 0 ) && sameSpot( first, panelSpots( l ).at( i + 1 ), vr, -i ) );
    }
    CHECK( !addPanel( l, 5, true, added ) );
    for( int id = 1; id < (int)MAX_PANELS; ++id )
    {
        CHECK( removePanel( l, id ) );
        l = reread( l );
        CHECK( sameSpot( first, panelSpots( l ).at( 5 ), vr, -4 ) );
    }
    CHECK( l.stacks[0].top == -4 && l.stacks[0].panels.size() == 1 );

    // The same downwards
    l = oneStack( 2 );
    CHECK( removePanel( l, 1 ) );
    CHECK( l.stacks[0].top == 1 && l.stacks[0].panels.size() == 1 );
    CHECK( sameSpot( first, panelSpots( reread( l ) ).at( 2 ), vr, 1 ) );
}

static void test_layout_operations()
{
    const Metric me = { "slip", "me" };
    Layout l = oneStack( 3 );
    const std::string text = layoutText( l );
    for( const int unknown : { 0, -1, 4 } )
    {
        CHECK( !findPanel( l, unknown ) );
        CHECK( !addPanel( l, unknown, true, me ) && !movePanel( l, unknown, true ) && !removePanel( l, unknown ) );
    }
    CHECK( !addPanel( l, 1, true, Metric() ) && !addStack( l, Metric(), 1920, 1080 ) );
    CHECK( layoutText( l ) == text );

    // Ids: the largest + 1 across the stacks, except at the limit
    CHECK( addStack( l, me, 1920, 1080 ) && l.stacks[1].id == 2 && l.stacks[1].panels[0].id == 4 );
    const Stack* stack = nullptr;
    CHECK( findPanel( l, 4, &stack ) && stack == &l.stacks[1] && stack == findStack( l, 2 ) && !findStack( l, 3 ) );
    CHECK( addPanel( l, 1, false, me ) && l.stacks[0].panels[1].id == 5 );
    CHECK( removePanel( l, 4 ) && l.stacks.size() == 1 && !findStack( l, 2 ) );
    l.stacks[0].id = l.stacks[0].panels[0].id = MAX_LAYOUT_ID;
    CHECK( addPanel( l, 5, false, me ) && findPanel( l, 1 ) );
    CHECK( addStack( l, me, 1920, 1080 ) && findStack( l, 1 ) && findPanel( l, 4 ) );
    CHECK( reread( l ).stacks.size() == 2 );
}

// Dragging a panel in the window: next to any other, or to a stack of its own
static void test_layout_place()
{
    const auto ids = []( const Stack& s )
    {
        std::string text;
        for( const Panel& p : s.panels )
            text += std::to_string( p.id );
        return text;
    };

    // Within a stack: the window stays where it is
    for( const int top : { -2, 0, 1 } )
    {
        const Layout l = oneStack( 4, top );
        const auto placed = [&]( int panel, bool above, int next )
        {
            Layout now = l;
            const bool ok = placePanel( now, panel, above, next );
            CHECK( now.stacks.size() == 1 && now.stacks[0].top == top );
            CHECK( ok != ( layoutText( now ) == layoutText( l ) ) );
            return ids( now.stacks[0] );
        };
        CHECK( placed( 1, false, 4 ) == "2341" && placed( 4, true, 1 ) == "4123" );
        CHECK( placed( 1, true, 3 ) == "2134" && placed( 3, false, 1 ) == "1324" );
        CHECK( placed( 2, false, 1 ) == "1234" && placed( 2, true, 3 ) == "1234" && placed( 2, true, 2 ) == "1234" );  // already there
    }

    // To another stack: the panels that stay in the old one and the one it is placed next to don't move
    Layout two = oneStack( 3 );
    two.stacks[0].panels[0].back = { { "slip", "reference" } };
    CHECK( addStack( two, { "speed", "me" }, 1920, 1080 ) && addPanel( two, 4, false, { "yaw", "me" } ) );
    const std::map<int,PanelSpot> before = panelSpots( two );
    for( const bool above : { true, false } )
    {
        Layout l = two;
        CHECK( placePanel( l, 1, above, 4 ) );
        CHECK( ids( l.stacks[0] ) == "23" && ids( l.stacks[1] ) == ( above ? "145" : "415" ) );
        CHECK( metricsText( *findPanel( l, 1 ) ) == "slip mate1 / slip reference" );
        const std::map<int,PanelSpot> after = panelSpots( reread( l ) );
        for( const int id : { 2, 3, 4 } )
            CHECK( sameRect( before.at( id ).rect, after.at( id ).rect ) );
    }

    // The last one takes its stack with it
    Layout l = two;
    CHECK( placePanel( l, 4, false, 3 ) && placePanel( l, 5, true, 1 ) );
    CHECK( l.stacks.size() == 1 && ids( l.stacks[0] ) == "51234" );

    // Not into a full stack, but within it
    CHECK( addStack( l, { "g", "me" }, 1920, 1080 ) );
    std::string text = layoutText( l );
    CHECK( !placePanel( l, 6, true, 1 ) && layoutText( l ) == text );
    CHECK( placePanel( l, 5, false, 4 ) && ids( l.stacks[0] ) == "12345" );

    // To a stack of its own, as itself
    const_cast<Panel*>( findPanel( l, 2 ) )->back = { { "slip", "me" }, { "slip", "reference" } };
    const std::string metrics = metricsText( *findPanel( l, 2 ) );
    CHECK( splitPanel( l, 2, 1920, 1080 ) );
    CHECK( l.stacks.size() == 3 && ids( l.stacks[0] ) == "1345" && ids( l.stacks[2] ) == "2" );
    CHECK( metricsText( *findPanel( l, 2 ) ) == metrics );
    text = layoutText( l );
    CHECK( !splitPanel( l, 2, 1920, 1080 ) && layoutText( l ) == text );    // it has one already
    CHECK( splitPanel( l, 1, 1920, 1080 ) && l.stacks.size() == MAX_STACKS );
    text = layoutText( l );
    CHECK( !splitPanel( l, 3, 1920, 1080 ) && layoutText( l ) == text );

    for( const int unknown : { 0, -1, 99 } )
        CHECK( !placePanel( l, unknown, true, 3 ) && !placePanel( l, 3, true, unknown ) && !splitPanel( l, unknown, 1920, 1080 ) );
    CHECK( layoutText( l ) == text );
}

static void test_layout_start()
{
    const Layout start = orStartLayout( Layout() );
    CHECK( start.stacks.size() == 1 && start.stacks[0].panels.size() == 1 );
    CHECK( findStack( start, 1 ) && findPanel( start, 1 ) && metricsText( *findPanel( start, 1 ) ) == "slip me" );
    CHECK( layoutText( orStartLayout( Layout() ) ) == layoutText( start ) );    // it is read many times before it is saved
    CHECK( layoutText( orStartLayout( start ) ) == layoutText( start ) );
    const Layout other = oneStack( 2 );
    CHECK( layoutText( orStartLayout( other ) ) == layoutText( other ) );

    // The last panel of a stack can go while there is another stack
    Layout l = start;
    CHECK( addStack( l, { "speed", "me" }, 1920, 1080 ) && removePanel( l, 1 ) );
    CHECK( l.stacks.size() == 1 && findPanel( l, 2 ) );
    const std::string text = layoutText( l );
    CHECK( !removePanel( l, 2 ) && layoutText( l ) == text );
}

static void test_layout_new_stack()
{
    const Metric me = { "slip", "me" };
    const auto windowOf = []( const Stack& s ) { return stackWindow( s ); };
    const auto overlap = []( const RowRect& a, const RowRect& b ) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; };
    const auto onScreen = []( const RowRect& r, int w, int h ) { return r.x >= 0 && r.y >= 0 && r.x + r.w <= w && r.y + r.h <= h; };
    const auto separate = [&]( const Layout& l )
    {
        for( size_t i = 0; i < l.stacks.size(); ++i )
            for( size_t j = 0; j < i; ++j )
                if( overlap( windowOf( l.stacks[i] ), windowOf( l.stacks[j] ) ) || fabsf( l.stacks[i].vr.posX - l.stacks[j].vr.posX ) < 0.4f )
                    return false;
        return true;
    };

    Layout l;
    for( size_t i = 0; i < MAX_STACKS; ++i )
    {
        CHECK( addStack( l, me, 1920, 1080 ) && l.stacks.size() == i + 1 );
        CHECK( onScreen( l.stacks[i].row, 1920, 1080 ) && separate( l ) );
        CHECK( l.stacks[i].top == 0 && l.stacks[i].panels.size() == 1 && metricsText( l.stacks[i].panels[0] ) == "slip me" );
        CHECK( l.stacks[i].vr.posY == VrPlacement().posY && l.stacks[i].vr.posZ == VrPlacement().posZ );
        l = reread( l );    // rounded numbers must still count as used
    }
    CHECK( sameRect( l.stacks[0].row, { 40, 40, 1000, 120 } ) && sameRect( l.stacks[1].row, { 40, 200, 1000, 120 } ) && sameRect( l.stacks[2].row, { 40, 360, 1000, 120 } ) );
    CHECK( l.stacks[0].vr.posX == 0 && l.stacks[1].vr.posX == 0.44f && l.stacks[2].vr.posX == -0.44f && l.stacks[3].vr.posX == 0.88f );
    const std::string text = layoutText( l );
    CHECK( !addStack( l, me, 1920, 1080 ) && layoutText( l ) == text );

    // The spot of a removed one is free again
    CHECK( removePanel( l, 2 ) && addStack( l, me, 1920, 1080 ) );
    CHECK( sameRect( l.stacks[3].row, { 40, 200, 1000, 120 } ) && fabsf( l.stacks[3].vr.posX - 0.44f ) < 1e-6f );

    // In VR next to stacks as wide as new ones used to be
    l = Layout();
    CHECK( addStack( l, me, 1920, 1080 ) && addStack( l, me, 1920, 1080 ) );
    l.stacks[0].vr.widthM = l.stacks[1].vr.widthM = 0.3f;
    l.stacks[1].vr.posX = 0.33f;
    CHECK( addStack( l, me, 1920, 1080 ) && fabsf( l.stacks[2].vr.posX + 0.44f ) < 1e-6f );

    // One so wide that only the outer places are free
    l = Layout();
    CHECK( addStack( l, me, 1920, 1080 ) );
    l.stacks[0].vr.widthM = 1.5f;
    CHECK( addStack( l, me, 1920, 1080 ) && fabsf( l.stacks[1].vr.posX - 1.32f ) < 1e-6f );

    // The whole window counts, not only the anchor row
    l = Layout();
    CHECK( addStack( l, me, 1920, 1080 ) );
    l.stacks[0].row.y = 460;
    for( int i = 1; i <= 3; ++i )
        CHECK( addPanel( l, i, true, me ) );
    CHECK( addStack( l, me, 1920, 1080 ) && separate( l ) && sameRect( l.stacks[1].row, { 40, 680, 1000, 120 } ) );

    // Nothing free: next to the newest, and on screen
    l = Layout();
    for( size_t i = 0; i < MAX_STACKS; ++i )
    {
        CHECK( addStack( l, me, 1200, 300 ) );
        CHECK( onScreen( l.stacks[i].row, 1200, 300 ) );
    }
    CHECK( sameRect( l.stacks[1].row, { 80, 80, 1000, 120 } ) );
    l.stacks.resize( 1 );
    l.stacks[0].row = { -3000, -3000, 5000, 5000 };
    CHECK( addStack( l, me, 1920, 1080 ) && sameRect( l.stacks[1].row, { 0, 0, 1000, 120 } ) );
    l.stacks[1].row = { 5000, 5000, 1000, 120 };
    CHECK( addStack( l, me, 1920, 1080 ) && sameRect( l.stacks[2].row, { 920, 960, 1000, 120 } ) );

    // A screen smaller than a stack
    l = Layout();
    CHECK( addStack( l, me, 640, 100 ) && addStack( l, me, 640, 100 ) );
    CHECK( sameRect( l.stacks[0].row, { 0, 0, 1000, 120 } ) && sameRect( l.stacks[1].row, { 0, 0, 1000, 120 } ) );
}

static void test_layout_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( addPanelJson( "new" ), c ) && c.type == PanelCommand::AddPanel && c.at == "new" && c.panel == 0 );
    for( const char* at : { "above", "below" } )
        CHECK( parsePanelCommand( addPanelJson( at, 3 ), c ) && c.type == PanelCommand::AddPanel && c.at == at && c.panel == 3 );
    for( const bool on : { true, false } )
    {
        CHECK( parsePanelCommand( movePanelJson( 3, on ), c ) && c.type == PanelCommand::MovePanel && c.panel == 3 && c.on == on );
    }
    for( const char* at : { "above", "below" } )
        CHECK( parsePanelCommand( std::string( "{\"cmd\":\"placePanel\",\"panel\":3,\"next\":4,\"at\":\"" ) + at + "\"}", c ) && c.type == PanelCommand::PlacePanel && c.panel == 3 && c.next == 4 && c.at == at );
    CHECK( parsePanelCommand( "{\"cmd\":\"placePanel\",\"panel\":3,\"at\":\"new\"}", c ) && c.type == PanelCommand::PlacePanel && c.panel == 3 && c.next == 0 && c.at == "new" );
    CHECK( parsePanelCommand( removePanelJson( 3 ), c ) && c.type == PanelCommand::RemovePanel && c.panel == 3 );

    const PanelCommand kept = c;
    const auto rejects = [&]( const std::string& json )
    {
        const bool ok = !parsePanelCommand( json, c ) && c.type == kept.type && c.panel == kept.panel;
        if( !ok )
            printf( "  accepted %s\n", json.c_str() );
        return ok;
    };
    for( const char* panel : { "", ",\"panel\":0", ",\"panel\":-1", ",\"panel\":1.5", ",\"panel\":100001", ",\"panel\":\"3\"", ",\"panel\":null" } )
    {
        CHECK( rejects( std::string( "{\"cmd\":\"addPanel\",\"at\":\"above\"" ) + panel + "}" ) );
        CHECK( rejects( std::string( "{\"cmd\":\"movePanel\",\"up\":true" ) + panel + "}" ) );
        CHECK( rejects( std::string( "{\"cmd\":\"removePanel\"" ) + panel + "}" ) );
        CHECK( rejects( std::string( "{\"cmd\":\"placePanel\",\"at\":\"new\"" ) + panel + "}" ) );
        CHECK( rejects( std::string( "{\"cmd\":\"placePanel\",\"at\":\"above\",\"next\":4" ) + panel + "}" ) );
    }
    for( const char* next : { "", ",\"next\":0", ",\"next\":1.5", ",\"next\":\"4\"" } )
        CHECK( rejects( std::string( "{\"cmd\":\"placePanel\",\"panel\":3,\"at\":\"below\"" ) + next + "}" ) );
    CHECK( rejects( "{\"cmd\":\"placePanel\",\"panel\":3,\"next\":4}" ) && rejects( "{\"cmd\":\"placePanel\",\"panel\":3,\"next\":4,\"at\":\"left\"}" ) );
    CHECK( rejects( addPanelJson( "left", 3 ) ) && rejects( "{\"cmd\":\"addPanel\",\"panel\":3}" ) && rejects( "{\"cmd\":\"addPanel\",\"at\":7,\"panel\":3}" ) );
    CHECK( rejects( "{\"cmd\":\"movePanel\",\"panel\":3}" ) && rejects( "{\"cmd\":\"movePanel\",\"panel\":3,\"up\":1}" ) );
}

// ---- Metrics ----

static std::string metricsText( const Layout& l )
{
    std::string text;
    for( const Stack& s : l.stacks )
    {
        text += text.empty() ? "#" : " #";
        text += std::to_string( s.id );
        for( const Panel& p : s.panels )
            text += " [" + std::to_string( p.id ) + ": " + metricsText( p ) + "]";
    }
    return text;
}

static const char* const DROP_RESULTS[] = { "Done", "WentToBack", "Promoted", "AlreadyHere", "Full", "Clash", "NeedsForeground", "TooManyPanels", "TooManyStacks", "LastMetric", "Invalid" };

// The page's own function runs through the same table
static void test_metric_drops()
{
    std::ifstream f( TESTDATA_DIR "/metric_drops.json", std::ios::binary );
    CHECK( f.good() );
    const std::string json( (std::istreambuf_iterator<char>( f )), std::istreambuf_iterator<char>() );
    picojson::value table;
    CHECK( picojson::parse( table, json ).empty() && table.is<picojson::array>() );
    if( !table.is<picojson::array>() )
        return;

    std::map<std::string,int> seen;
    for( const picojson::value& c : table.get<picojson::array>() )
    {
        const std::string name = c.get( "name" ).get<std::string>();
        const Layout before = layoutFromJson( c.get( "before" ), c.get( "mates" ) );
        const Layout after = layoutFromJson( c.get( "after" ), c.get( "mates" ) );
        // The table itself follows the rules, or reading it would leave something out
        CHECK( before.stacks.size() == c.get( "before" ).get<picojson::array>().size() && after.stacks.size() == c.get( "after" ).get<picojson::array>().size() );

        const picojson::value drop = c.get( "drop" );
        picojson::object command = drop.get<picojson::object>();
        command["cmd"] = picojson::value( "dropMetric" );
        PanelCommand cmd;
        const bool valid = parsePanelCommand( picojson::value( command ).serialize(), cmd );
        if( !valid )    // an unknown graph or driver: dropMetric() must refuse it too
        {
            cmd.metric = { drop.get( "graph" ).get<std::string>(), drop.get( "who" ).get<std::string>() };
            cmd.panel = (int)drop.get( "panel" ).get<double>();
        }
        Layout l = before;
        const std::string result = DROP_RESULTS[(int)dropMetric( l, cmd.metric, cmd.source, cmd.dropAt, cmd.panel, 1920, 1080 )];
        const std::string want = c.get( "result" ).get<std::string>();
        seen[want]++;
        CHECK( valid || want == "Invalid" );
        CHECK( result == want && metricsText( l ) == metricsText( after ) );
        if( result != want || metricsText( l ) != metricsText( after ) )
            printf( "  %s: %s, %s\n", name.c_str(), result.c_str(), metricsText( l ).c_str() );
        if( want != "Done" && want != "WentToBack" && want != "Promoted" )
            CHECK( layoutText( l ) == layoutText( before ) );
        CHECK( l.mates[0] == before.mates[0] && l.mates[1] == before.mates[1] );
        CHECK( layoutText( reread( l ) ) == layoutText( l ) );  // nothing in it that reading leaves out
    }
    for( const char* result : DROP_RESULTS )
        CHECK( seen[result] > 0 );
}

// Panels that stay keep their place on screen and in VR
static void test_metric_drop_places()
{
    Layout l = oneStack( 3, -1 );   // slip, inputs and throttle of mate1 in panels 1 to 3
    CHECK( addStack( l, { "speed", "me" }, 1920, 1080 ) );
    const VrPlacement vr = l.stacks[0].vr;
    const std::map<int,PanelSpot> before = panelSpots( l );
    const auto dropped = [&]( const Metric& m, int from, DropAt at, int panel )
    {
        Layout now = l;
        const DropResult r = dropMetric( now, m, from, at, panel, 1920, 1080 );
        CHECK( r == DropResult::Done );
        return panelSpots( reread( now ) );
    };
    // The top panel goes, because its metric does: onto another panel, away, to a new panel and to a new stack
    for( const std::map<int,PanelSpot>& after : { dropped( { "slip", "mate1" }, 1, DropAt::Front, 4 ), dropped( { "slip", "mate1" }, 1, DropAt::Remove, 0 ),
                                                  dropped( { "slip", "mate1" }, 1, DropAt::Below, 4 ), dropped( { "slip", "mate1" }, 1, DropAt::NewStack, 0 ) } )
    {
        CHECK( !after.count( 1 ) );
        for( const int id : { 2, 3, 4 } )
            CHECK( after.count( id ) && sameRect( before.at( id ).rect, after.at( id ).rect ) );
    }
    // New panels: the one it is next to stays
    std::map<int,PanelSpot> after = dropped( { "g", "me" }, 0, DropAt::Above, 1 );
    for( const int id : { 1, 2, 3, 4 } )
        CHECK( sameSpot( before.at( id ), after.at( id ), vr, 0 ) );
    CHECK( sameSpot( before.at( 1 ), after.at( 5 ), vr, -1 ) );
    after = dropped( { "slip", "mate1" }, 1, DropAt::Above, 2 );
    for( const int id : { 2, 3 } )
        CHECK( sameSpot( before.at( id ), after.at( id ), vr, 0 ) );
    CHECK( sameSpot( before.at( 1 ), after.at( 5 ), vr, 0 ) );
}

static void test_metrics_json()
{
    const auto list = []( const std::string& metrics )  // "slip me, brake mate1" as JSON
    {
        std::string json;
        for( size_t at = 0; at < metrics.size(); )
        {
            const size_t end = std::min( metrics.find( ", ", at ), metrics.size() ), space = metrics.find( ' ', at );
            json += ( json.empty() ? "" : "," ) + std::string( "{\"graph\":\"" ) + metrics.substr( at, space - at ) + "\",\"who\":\"" + metrics.substr( space + 1, end - space - 1 ) + "\"}";
            at = end + 2;
        }
        return "[" + json + "]";
    };
    const auto read = [&]( const std::string& front, const std::string& back )
    {
        const Layout l = layoutFromText( "[{\"id\":1,\"panels\":[{\"id\":1,\"front\":" + front + ",\"back\":" + back + "}]}]" );
        return l.stacks.empty() ? "" : metricsText( l.stacks[0].panels[0] );
    };
    const auto text = [&]( const std::string& front, const std::string& back ) { return read( list( front ), list( back ) ); };
    CHECK( text( "slip me", "" ) == "slip me" );
    CHECK( text( "slip me, speed mate1, g reference", "slip reference, slip mate2" ) == "slip me, speed mate1, g reference / slip reference, slip mate2" );
    CHECK( text( "", "" ).empty() );
    // Surplus, repeated, clashing and invalid ones
    CHECK( text( "slip me, speed me, g me, yaw me, delta me, gear me", "slip reference, speed reference, g reference, yaw reference, delta reference, gear reference" )
        == "slip me, speed me, g me, yaw me, delta me / slip reference, speed reference, g reference, yaw reference, delta reference below gear me, gear reference" );
    CHECK( text( "slip me, slip me, speed me", "yaw me, yaw me, g me" ) == "slip me, speed me / yaw me, g me" );
    CHECK( text( "slip me", "slip me, yaw me" ) == "slip me / yaw me" );
    CHECK( text( "slip me, slip reference, g me", "" ) == "slip me, g me" );
    CHECK( text( "inputs me, brake reference, speed me", "brake me" ) == "inputs me, speed me / brake me" );
    CHECK( text( "steering me, inputs me", "inputs me" ) == "steering me / inputs me" );
    CHECK( text( "fuel me, slip me, slip mate3", "g mate, yaw me" ) == "slip me / yaw me" );
    // Without one in front the first from behind moves up
    CHECK( text( "", "slip me, yaw me" ) == "slip me / yaw me" );
    CHECK( text( "fuel me", "slip me" ) == "slip me" );
    // Rows of another type
    for( const char* bad : { "\"slip me\"", "7", "null", "{}", "{\"graph\":\"slip\",\"who\":\"me\"}", "[7,null,\"slip\",[],{}]" } )
        CHECK( read( bad, list( "g me" ) ) == "g me" && read( list( "g me" ), bad ) == "g me" && read( bad, bad ).empty() );

    // Who the teammates are
    const auto mates = []( const std::string& json )
    {
        picojson::value v;
        CHECK( picojson::parse( v, json ).empty() );
        const Layout l = layoutFromJson( picojson::value(), v );
        return l.mates[0] + "|" + l.mates[1];
    };
    CHECK( mates( "[\"Austin\",\"\"]" ) == "Austin|" && mates( "[\"\",\"Austin\"]" ) == "|Austin" && mates( "[\"J\xc3\xb6rg\",\"Austin\",\"Zed\"]" ) == "J\xc3\xb6rg|Austin" );
    CHECK( mates( "[]" ) == "|" && mates( "{}" ) == "|" && mates( "\"Austin\"" ) == "|" && mates( "[7,\"Austin\"]" ) == "|Austin" && mates( "[\"Austin\"]" ) == "Austin|" );
    CHECK( mates( "[\"Austin\",\"Austin\"]" ) == "Austin|" );
    CHECK( mates( "[\"" + std::string( 128, 'x' ) + "\",\"" + std::string( 129, 'x' ) + "\"]" ) == std::string( 128, 'x' ) + "|" );

    CHECK( metricsClash( { "slip", "me" }, { "slip", "mate1" } ) && metricsClash( { "brake", "me" }, { "inputs", "mate1" } ) && metricsClash( { "inputs", "me" }, { "steering", "me" } ) );
    CHECK( !metricsClash( { "inputs", "me" }, { "speed", "me" } ) && !metricsClash( { "brake", "me" }, { "throttle", "me" } ) );
}

static void test_mates()
{
    Layout l;
    CHECK( setMate( l, 0, "Austin" ) && setMate( l, 0, "Austin" ) );
    CHECK( !setMate( l, 1, "Austin" ) && l.mates[1].empty() );  // one person can't be both
    CHECK( setMate( l, 1, "Pauly" ) && setMate( l, 0, "" ) && setMate( l, 1, "" ) && setMate( l, 1, "Austin" ) );
    CHECK( !setMate( l, 2, "Zed" ) && !setMate( l, -1, "Zed" ) && !setMate( l, 0, std::string( 129, 'x' ) ) );
    CHECK( l.mates[0].empty() && l.mates[1] == "Austin" );

    // My own name changes
    CHECK( setMate( l, 0, "Old" ) );
    CHECK( renameMate( l, "Old", "New" ) && l.mates[0] == "New" && l.mates[1] == "Austin" );
    CHECK( renameMate( l, "Austin", "New" ) && l.mates[0] == "New" && l.mates[1].empty() );    // nobody is there twice
    CHECK( !renameMate( l, "Austin", "Zed" ) && !renameMate( l, "", "Zed" ) && !renameMate( l, "New", "" ) );
    CHECK( l.mates[0] == "New" && l.mates[1].empty() );
}

static void test_metrics_convert()
{
    // stacks: ids 1, 2... at `top`, with panels 11, 12... in stack 1, 21, 22... in stack 2, as "slip me" or "brake mate Pauly"
    const auto old = []( const std::vector<std::vector<std::string>>& stacks, int top )
    {
        std::string json;
        for( size_t s = 0; s < stacks.size(); ++s )
        {
            std::string panels;
            for( size_t i = 0; i < stacks[s].size(); ++i )
            {
                const std::string& text = stacks[s][i];
                const size_t a = text.find( ' ' ), b = text.find( ' ', a + 1 );
                panels += ( i ? "," : "" ) + std::string( "{\"id\":" ) + std::to_string( 10 * ( s + 1 ) + i + 1 ) + ",\"graph\":\"" + text.substr( 0, a ) + "\",\"who\":\"" + text.substr( a + 1, b == std::string::npos ? b : b - a - 1 ) + "\""
                        + ( b == std::string::npos ? "" : ",\"name\":\"" + text.substr( b + 1 ) + "\",\"lined_up\":\"off\"" ) + "}";
            }
            json += ( s ? "," : "" ) + std::string( "{\"id\":" ) + std::to_string( s + 1 ) + ",\"x\":100,\"y\":900,\"w\":640,\"h\":150,\"top\":" + std::to_string( top ) + ",\"vr_yaw\":30,\"panels\":[" + panels + "]}";
        }
        picojson::value v;
        CHECK( picojson::parse( v, "[" + json + "]" ).empty() );
        return v;
    };
    std::vector<std::string> leftOut;
    Layout l;
    const auto converted = [&]( const std::vector<std::vector<std::string>>& stacks, const std::string& myName = "Own" )
    {
        l = Layout();
        CHECK( convertOldLayout( old( stacks, -1 ), myName, l, leftOut ) );
        std::string text = metricsText( l ) + " " + l.mates[0] + "|" + l.mates[1];
        for( const std::string& name : leftOut )
            text += " -" + name;
        CHECK( layoutText( reread( l ) ) == layoutText( l ) );
        Layout again;
        CHECK( !convertOldLayout( layoutToJson( l ), myName, again, leftOut ) && again.stacks.empty() );    // once is enough
        return text;
    };

    CHECK( converted( { { "slip me", "g reference" }, { "brake me" } } ) == "#1 [11: slip me] [12: g reference] #2 [21: brake me] |" );
    CHECK( l.stacks[0].top == -1 && sameRect( l.stacks[0].row, { 100, 900, 640, 150 } ) && l.stacks[0].vr.yawDeg == 30 );
    CHECK( converted( { { "slip mate Pauly", "slip me" }, { "brake mate Austin", "slip mate Pauly" } } ) == "#1 [11: slip mate1] [12: slip me] #2 [21: brake mate2] [22: slip mate1] Pauly|Austin" );

    // Mine comes last, wherever it was
    CHECK( converted( { { "slip mate Own", "slip mate Pauly", "slip mate Austin" } } ) == "#1 [12: slip mate1] [13: slip mate2] Pauly|Austin -Own" );
    CHECK( converted( { { "slip mate Pauly", "slip mate Own" } } ) == "#1 [11: slip mate1] [12: slip mate2] Pauly|Own" );
    CHECK( converted( { { "slip mate Own", "slip mate Pauly" } } ) == "#1 [11: slip mate2] [12: slip mate1] Pauly|Own" );
    CHECK( converted( { { "slip mate Own" } } ) == "#1 [11: slip mate1] Own|" );
    CHECK( converted( { { "slip mate Own", "slip mate Pauly", "slip mate Austin" } }, "" ) == "#1 [11: slip mate1] [12: slip mate2] Own|Pauly -Austin" );

    // A third one: in the middle, at the bottom, and as a stack's only panel
    CHECK( converted( { { "slip mate A", "slip mate B", "slip mate C", "slip me", "brake mate C" }, { "slip mate C" }, { "g mate D" }, { "yaw mate B" } } )
           == "#1 [11: slip mate1] [12: slip mate2] [14: slip me] #4 [41: yaw mate2] A|B -C -D" );
    CHECK( l.stacks[0].top == -1 );

    // At the top: the panels that stay don't move
    CHECK( converted( { { "g mate A" }, { "slip mate Own", "brake mate Own", "slip me", "speed mate Own", "slip mate B" } } ) == "#1 [11: g mate1] #2 [23: slip me] [25: slip mate2] A|B -Own" );
    CHECK( l.stacks[0].top == -1 && l.stacks[1].top == 1 );

    // Nothing to convert, also nothing valid
    const std::string untouched = metricsText( l );
    for( const char* text : { "null", "7", "{}", "[]", "[3,{\"id\":1}]", "[{\"id\":1,\"panels\":[]}]", "[{\"id\":2,\"panels\":[{\"id\":1,\"graph\":\"fuel\",\"who\":\"me\"},{\"id\":2,\"graph\":\"slip\",\"who\":\"mate\"},{\"graph\":\"slip\",\"who\":\"me\"}]}]" } )
    {
        picojson::value v;
        CHECK( picojson::parse( v, text ).empty() );
        CHECK( !convertOldLayout( v, "Own", l, leftOut ) && metricsText( l ) == untouched );
    }
    // Invalid panels are left out, and don't count as one at the top
    CHECK( converted( { { "fuel me", "slip me", "slip left" } } ) == "#1 [12: slip me] |" && l.stacks[0].top == -1 );
}

static void test_metric_commands()
{
    PanelCommand c;
    const char* const places[] = { "front", "back", "above", "below", "stripAbove", "stripBelow", "new", "remove" };
    for( int i = 0; i < 8; ++i )
    {
        const bool needsPanel = i < 6;
        for( const int from : { 0, 3 } )
        {
            for( const int panel : { 0, 4 } )
            {
                c = PanelCommand();
                const bool ok = parsePanelCommand( dropMetricJson( { "slip", "mate1" }, from, places[i], panel ), c );
                CHECK( ok == ( panel || !needsPanel ) );
                if( ok )
                    CHECK( c.type == PanelCommand::DropMetric && c.metric == Metric( { "slip", "mate1" } ) && c.source == from && c.dropAt == (DropAt)i && c.at == places[i] && c.panel == ( needsPanel ? panel : 0 ) );
            }
        }
    }
    for( const Graph& g : GRAPHS )
        for( const char* who : { "me", "reference", "mate1", "mate2" } )
        {
            const bool ok = parsePanelCommand( dropMetricJson( { g.id, who }, 0, "back", MAX_LAYOUT_ID ), c );
            CHECK( ok == validMetric( { g.id, who } ) );
            if( ok )
                CHECK( c.metric == Metric( { g.id, who } ) && c.panel == MAX_LAYOUT_ID );
        }

    for( const int slot : { 0, 1 } )
        for( const std::string& name : { std::string(), std::string( "J\xc3\xb6rg \"&\\\" <b>" ), std::string( 128, 'x' ) } )
            CHECK( parsePanelCommand( setMateJson( slot, name ), c ) && c.type == PanelCommand::SetMate && c.slot == slot && c.text == name );
    CHECK( parsePanelCommand( "{\"cmd\":\"setMate\",\"slot\":1,\"name\":\"Austin\"}", c ) && c.slot == 0 );

    const auto rejects = [&]( const std::string& json )
    {
        const bool ok = !parsePanelCommand( json, c ) && c.type == PanelCommand::SetMate && c.text == "Austin";
        if( !ok )
            printf( "  accepted %s\n", json.c_str() );
        return ok;
    };
    CHECK( rejects( dropMetricJson( { "fuel", "me" }, 0, "front", 4 ) ) && rejects( dropMetricJson( { "slip", "mate" }, 0, "front", 4 ) ) && rejects( dropMetricJson( { "slip", "mate3" }, 0, "front", 4 ) ) );
    CHECK( rejects( dropMetricJson( { "slip", "me" }, 0, "left", 4 ) ) && rejects( dropMetricJson( { "slip", "me" }, -1, "front", 4 ) ) && rejects( dropMetricJson( { "slip", "me" }, 0, "front", 100001 ) ) );
    CHECK( rejects( "{\"cmd\":\"dropMetric\",\"graph\":\"slip\",\"at\":\"new\"}" ) && rejects( "{\"cmd\":\"dropMetric\",\"who\":\"me\",\"at\":\"new\"}" ) && rejects( "{\"cmd\":\"dropMetric\",\"graph\":\"slip\",\"who\":\"me\"}" ) );
    for( const char* from : { "0", "1.5", "\"3\"", "null", "-1" } )
        CHECK( rejects( std::string( "{\"cmd\":\"dropMetric\",\"graph\":\"slip\",\"who\":\"me\",\"at\":\"new\",\"from\":" ) + from + "}" ) );
    CHECK( rejects( setMateJson( -1, "Zed" ) ) && rejects( setMateJson( 2, "Zed" ) ) && rejects( setMateJson( 0, std::string( 129, 'x' ) ) ) );
    CHECK( rejects( "{\"cmd\":\"setMate\",\"slot\":1}" ) && rejects( "{\"cmd\":\"setMate\",\"name\":\"Zed\"}" ) && rejects( "{\"cmd\":\"setMate\",\"slot\":\"1\",\"name\":\"Zed\"}" ) && rejects( "{\"cmd\":\"setMate\",\"slot\":1,\"name\":null}" ) );
}

static void test_metric_names()
{
    const std::string mates[2] = { "J\xc3\xb6rg", "" };
    CHECK( metricName( { "slip", "me" }, mates ) == "Slip Angle" && metricName( { "g", "reference" }, mates ) == "G-Forces (Reference)" );
    CHECK( metricName( { "delta", "mate1" }, mates ) == "Lap Delta (J\xc3\xb6rg)" && metricName( { "yaw", "mate2" }, mates ) == "Yaw Rate (Teammate 2)" );
    const std::string nobody[2];
    CHECK( metricName( { "slip", "mate1" }, nobody ) == "Slip Angle (Teammate 1)" );
    CHECK( metricName( { "slip", "mate1" }, mates, "not here yet" ) == "Slip Angle (J\xc3\xb6rg, not here yet)" && metricName( { "delta", "me" }, mates, "no best lap yet" ) == "Lap Delta (no best lap yet)" );
    CHECK( metricName( { "speed", "mate1" }, mates, "", "0-200 mph" ) == "Speed 0-200 mph (J\xc3\xb6rg)" && metricName( { "speed", "me" }, mates, "", "0-200 mph" ) == "Speed 0-200 mph" );
}

static void test_config_values()
{
    CHECK( g_cfg.getValue( "Values", "list" ).is<picojson::null>() );
    CHECK( g_cfg.getValue( "Values", "list" ).is<picojson::null>() );   // reading didn't add it
    picojson::array list;
    list.push_back( picojson::value( 7.0 ) );
    g_cfg.setValue( "Values", "list", picojson::value( list ) );
    CHECK( g_cfg.getValue( "Values", "list" ) == picojson::value( list ) );
    CHECK( g_cfg.getValue( "Values", "other" ).is<picojson::null>() );
    g_cfg.setValue( "Values", "list", picojson::value( "text" ) );
    CHECK( g_cfg.getString( "Values", "list", "" ) == "text" );
}

static VrSharedHeader showingSlot( uint64_t heartbeatMs )
{
    VrSharedHeader h = {};
    h.magic = VR_SHARED_MAGIC;
    h.version = VR_SHARED_VERSION;
    h.visible = 1;
    h.heartbeatMs = heartbeatMs;
    return h;
}

// Runs a test in an empty working directory, because the settings file is always in the working directory
static void inScratchFolder( const std::function<void()>& test )
{
    char old[MAX_PATH], dir[MAX_PATH];
    GetCurrentDirectoryA( MAX_PATH, old );
    GetTempPathA( MAX_PATH, dir );
    const std::string folder = std::string( dir ) + "slide-guide-config-test-" + std::to_string( GetCurrentProcessId() );
    CreateDirectoryA( folder.c_str(), NULL );
    const bool entered = SetCurrentDirectoryA( folder.c_str() ) != 0;
    CHECK( entered );
    if( !entered )
        return;
    test();
    for( const char* name : { "config.json", "config.json.tmp", "config.damaged.json", "config.before-widgets.json", "config.before-widgets-2.json", "link.json" } )
        DeleteFileA( name );
    SetCurrentDirectoryA( old );
    CHECK( RemoveDirectoryA( folder.c_str() ) );   // no other files are left
}

static std::string textOf( const char* name )
{
    std::string text;
    return loadFile( name, text ) ? text : "(no file)";
}

static bool fileExists( const char* name )
{
    return GetFileAttributesA( name ) != INVALID_FILE_ATTRIBUTES;
}

static void test_config_file()
{
    Config c;
    CHECK( !c.load() );
    CHECK( saveFile( L"config.json", "{\"A\":{\"x\":1}}" ) );
    CHECK( c.load() );
    CHECK( c.getInt( "A", "x", 0 ) == 1 );

    c.setInt( "A", "x", 2 );
    CHECK( c.save() );
    Config saved;
    CHECK( saved.load() );
    CHECK( saved.getInt( "A", "x", 0 ) == 2 );
    CHECK( !fileExists( "config.damaged.json" ) );

    CHECK( saveFile( L"config.json", "{ broken" ) );
    CHECK( !c.load() );
    CHECK( c.getInt( "A", "x", 0 ) == 2 );  // a damaged file changes nothing
}

// A new file takes the place of the old one, so a crash during a save can't leave half a file
static void test_config_save_replaces()
{
    const std::string before = "{\"A\":{\"x\":1}}";
    CHECK( saveFile( L"config.json", before ) );
    CHECK( CreateHardLinkA( "link.json", "config.json", NULL ) );  // still names the old file afterwards
    Config c;
    CHECK( c.load() );
    c.setInt( "A", "x", 2 );
    CHECK( c.save() );
    CHECK( textOf( "link.json" ) == before );
    CHECK( textOf( "config.json" ) != before );
    CHECK( !fileExists( "config.json.tmp" ) );
}

static void test_config_save_fails()
{
    const std::string before = "{\"A\":{\"x\":1}}";
    CHECK( saveFile( L"config.json", before ) );
    Config c;
    CHECK( c.load() );
    c.setInt( "A", "x", 2 );
    CHECK( CreateDirectoryA( "config.json.tmp", NULL ) );   // the new file can't be written
    CHECK( !c.save() && !c.notSaved().empty() );
    CHECK( textOf( "config.json" ) == before );
    CHECK( RemoveDirectoryA( "config.json.tmp" ) );
    CHECK( c.save() && c.notSaved().empty() );
}

// A virus scanner or an editor can have the file open for a moment
static void test_config_save_waits_for_reader()
{
    CHECK( saveFile( L"config.json", "{\"A\":{\"x\":1}}" ) );
    Config c;
    CHECK( c.load() );
    c.setInt( "A", "x", 2 );
    HANDLE reader = CreateFileA( "config.json", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL );
    CHECK( reader != INVALID_HANDLE_VALUE );
    std::thread closes( [reader]() { Sleep( 15 ); CloseHandle( reader ); } );
    CHECK( c.save() );
    closes.join();
    Config saved;
    CHECK( saved.load() );
    CHECK( saved.getInt( "A", "x", 0 ) == 2 );
}

static void test_config_keeps_damaged()
{
    for( const std::string damaged : { "{ broken", "", "[1,2]", "7" } )   // the last two are JSON, but not settings
    {
        CHECK( saveFile( L"config.json", damaged ) );
        Config c;
        CHECK( !c.load() );
        CHECK( textOf( "config.json" ) == damaged );    // loading alone moves nothing
        c.setInt( "A", "x", 3 );
        CHECK( c.save() );
        CHECK( textOf( "config.damaged.json" ) == damaged );

        c.setInt( "A", "x", 4 );
        CHECK( c.save() );
        CHECK( textOf( "config.damaged.json" ) == damaged );    // a good file doesn't replace it
        Config saved;
        CHECK( saved.load() );
        CHECK( saved.getInt( "A", "x", 0 ) == 4 );
    }
}

// Before the first save in a form that older versions can't read
static void test_config_keeps_old()
{
    const std::string first = "{\"A\":{\"x\":1}}", second = "{\"A\":{\"x\":7}}";
    CHECK( saveFile( L"config.json", first ) );
    Config c;
    CHECK( c.load() );
    c.setInt( "A", "x", 2 );
    c.keepOldFile( true );
    CHECK( !fileExists( "config.before-widgets.json" ) );   // only a save changes the file
    CHECK( c.save() );
    CHECK( textOf( "config.before-widgets.json" ) == first && textOf( "config.json" ) != first );
    c.setInt( "A", "x", 3 );
    CHECK( c.save() );
    CHECK( textOf( "config.before-widgets.json" ) == first && !fileExists( "config.before-widgets-2.json" ) );

    // Someone went back to an older version, changed something there and updated again: that is worth a copy too
    CHECK( saveFile( L"config.json", second ) );
    CHECK( c.load() );
    c.keepOldFile( true );
    CHECK( c.save() );
    CHECK( textOf( "config.before-widgets.json" ) == first && textOf( "config.before-widgets-2.json" ) == second );
    CHECK( !fileExists( "config.before-widgets.json.tmp" ) && !fileExists( "config.before-widgets-2.json.tmp" ) );
}

// Without the copy nothing is saved, and it is tried again
static void test_config_keeps_old_fails()
{
    const std::string before = "{\"A\":{\"x\":1}}";
    CHECK( saveFile( L"config.json", before ) );
    Config c;
    CHECK( c.load() );
    c.setInt( "A", "x", 2 );
    c.keepOldFile( true );
    CHECK( CreateDirectoryA( "config.before-widgets.json.tmp", NULL ) );
    CHECK( c.notSaved().empty() && !c.save() );
    CHECK( c.notSaved().find( "config.before-widgets.json" ) != std::string::npos );     // the window says so
    CHECK( textOf( "config.json" ) == before && !fileExists( "config.before-widgets.json" ) );
    CHECK( RemoveDirectoryA( "config.before-widgets.json.tmp" ) );
    CHECK( c.save() );
    CHECK( textOf( "config.before-widgets.json" ) == before && textOf( "config.json" ) != before && c.notSaved().empty() );
}

static void test_config_keeps_old_without_file()
{
    Config c;
    c.setInt( "A", "x", 2 );
    c.keepOldFile( true );
    CHECK( c.save() );
    CHECK( fileExists( "config.json" ) && !fileExists( "config.before-widgets.json" ) );
}

// Settings that couldn't be read must not be overwritten with the defaults
static void test_config_locked_at_start()
{
    const std::string before = "{\"A\":{\"x\":1}}";
    CHECK( saveFile( L"config.json", before ) );
    Config c;
    HANDLE lock = CreateFileA( "config.json", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL );
    CHECK( lock != INVALID_HANDLE_VALUE );
    CHECK( !c.load() );
    c.setInt( "A", "x", 2 );
    CHECK( !c.save() );
    CloseHandle( lock );
    CHECK( textOf( "config.json" ) == before );
    CHECK( c.save() );
    CHECK( textOf( "config.damaged.json" ) == before );
}

// The file can be edited by hand: a value of the wrong type counts as missing
static void test_config_wrong_types()
{
    const std::string text = "{\"A\":{\"bool\":1,\"int\":\"7\",\"float\":null,\"text\":true,"
        "\"color\":[1,2,3],\"color2\":[1,2,3,\"4\"],\"color3\":{}},\"B\":3}";
    const auto fresh = [&]() { CHECK( saveFile( L"config.json", text ) ); Config c; CHECK( c.load() ); return c; };
    const auto isDefault = []( const float4& f ) { return f.x == 5 && f.y == 6 && f.z == 7 && f.w == 8; };
    try
    {
        Config c = fresh();
        CHECK( c.getBool( "A", "bool", true ) );
        CHECK( c.getInt( "A", "int", 3 ) == 3 );
        CHECK( c.getFloat( "A", "float", 1.5f ) == 1.5f );
        CHECK( c.getString( "A", "text", "abc" ) == "abc" );
        for( const char* key : { "color", "color2", "color3" } )
            CHECK( isDefault( c.getFloat4( "A", key, float4( 5, 6, 7, 8 ) ) ) );
        CHECK( c.getValue( "A", "int" ) == picojson::value( 3.0 ) );    // the default takes its place

        // Setting works whatever was there, also in a section that is missing or isn't one
        Config d = fresh();
        d.setBool( "A", "int", true );
        CHECK( d.getBool( "A", "int", false ) );
        d.setInt( "B", "x", 4 );
        CHECK( d.getInt( "B", "x", 0 ) == 4 );
        d.setFloat( "New", "x", 2.5f );
        CHECK( d.getFloat( "New", "x", 0 ) == 2.5f );
    }
    catch( const std::exception& e )
    {
        printf( "%s\n", e.what() );
        CHECK( !"a wrong type ended it" );
    }
}

// ---- Saved layouts ----

static picojson::value parsed( const std::string& json )
{
    picojson::value v;
    CHECK( picojson::parse( v, json ).empty() );
    return v;
}

// "1 Race*|2 Practice": the ids and names, with a * for the open one
static std::string layoutsText( const Layouts& l )
{
    std::string text;
    for( const SavedLayout& s : l.all )
        text += ( text.empty() ? "" : "|" ) + std::to_string( s.id ) + " " + s.name + ( s.id == l.open ? "*" : "" );
    return text;
}

// As they are after saving and loading
static Layouts reread( const Layouts& l )
{
    return layoutsFromJson( parsed( layoutsToJson( l ).serialize( true ) ), parsed( picojson::value( (double)l.open ).serialize() ) );
}

// Practice has 1 panel, Race 2 and Enduro 3
static Layouts threeLayouts()
{
    Layouts l;
    CHECK( addLayout( l, "Practice", oneStack( 1 ).stacks ) && addLayout( l, "Race", oneStack( 2 ).stacks ) && addLayout( l, "Enduro", oneStack( 3 ).stacks ) );
    return l;
}

static size_t panelCount( const Layout& l )
{
    return l.stacks.empty() ? 0 : l.stacks[0].panels.size();
}

static void test_layouts()
{
    // The first one
    Layouts l;
    Layout inUse = oneStack( 2 );
    inUse.mates[0] = "Austin";
    CHECK( !findLayout( l, 1 ) && !hasUnsaved( l, inUse ) && !saveLayout( l, inUse ) );
    CHECK( ensureLayouts( l, inUse ) && layoutsText( l ) == "1 My layout*" && !hasUnsaved( l, inUse ) );
    CHECK( !ensureLayouts( l, oneStack( 1 ) ) && panelCount( layoutFromJson( layoutsToJson( l ).get( 0 ).get( "stacks" ), picojson::value() ) ) == 2 );

    // Opening
    l = threeLayouts();
    inUse.stacks = findLayout( l, 1 )->stacks;
    CHECK( layoutsText( l ) == "1 Practice*|2 Race|3 Enduro" && !hasUnsaved( l, inUse ) );
    CHECK( openLayout( l, 3, inUse ) && l.open == 3 && panelCount( inUse ) == 3 && !hasUnsaved( l, inUse ) );
    CHECK( inUse.mates[0] == "Austin" );
    CHECK( !openLayout( l, 4, inUse ) && !openLayout( l, 0, inUse ) && l.open == 3 && panelCount( inUse ) == 3 );

    // Saving
    CHECK( removePanel( inUse, 1 ) && hasUnsaved( l, inUse ) );
    CHECK( saveLayout( l, inUse ) && !hasUnsaved( l, inUse ) );
    CHECK( findLayout( l, 3 )->stacks[0].panels.size() == 2 && findLayout( l, 2 )->stacks[0].panels[0].id == 1 );
    CHECK( !saveLayout( l, Layout() ) && findLayout( l, 3 )->stacks.size() == 1 );

    // Adding doesn't open it
    CHECK( addLayout( l, "Race", inUse.stacks ) && layoutsText( l ) == "1 Practice|2 Race|3 Enduro*|4 Race (2)" );
    CHECK( !addLayout( l, "", inUse.stacks ) && !addLayout( l, "Empty", {} ) && l.all.size() == 4 );

    // Deleting: another one, the open one in the middle, the first, and the only one
    CHECK( deleteLayout( l, 4, inUse ) && l.open == 3 && panelCount( inUse ) == 2 );
    CHECK( !deleteLayout( l, 4, inUse ) );
    l = threeLayouts();
    CHECK( openLayout( l, 2, inUse ) && deleteLayout( l, 2, inUse ) && layoutsText( l ) == "1 Practice*|3 Enduro" && panelCount( inUse ) == 1 );
    CHECK( deleteLayout( l, 1, inUse ) && layoutsText( l ) == "3 Enduro*" && panelCount( inUse ) == 3 && !hasUnsaved( l, inUse ) );
    CHECK( !deleteLayout( l, 3, inUse ) && layoutsText( l ) == "3 Enduro*" );

    // The limit, and an id that is free
    while( l.all.size() < MAX_LAYOUTS )
        CHECK( addLayout( l, "Race", inUse.stacks ) );
    CHECK( l.all.back().name == "Race (19)" && !addLayout( l, "One more", inUse.stacks ) && l.all.size() == 20 );
    CHECK( layoutsText( reread( l ) ) == layoutsText( l ) );
    l = threeLayouts();
    l.all[1].id = MAX_LAYOUT_ID;
    CHECK( addLayout( l, "Next", inUse.stacks ) && l.all.back().id == 2 );
}

static void test_layouts_file()
{
    size_t leftOut = 99;
    for( const char* none : { "null", "[]", "{}", "3", "\"x\"" } )
        CHECK( layoutsFromJson( parsed( none ), parsed( "1" ), &leftOut ).all.empty() && leftOut == 0 );

    Layouts l = threeLayouts();
    Layout inUse;
    CHECK( openLayout( l, 2, inUse ) );
    const Layouts again = reread( l );
    CHECK( layoutsText( again ) == "1 Practice|2 Race*|3 Enduro" && layoutsToJson( again ).serialize() == layoutsToJson( l ).serialize() );
    for( const char* open : { "null", "4", "2.5", "\"2\"", "-1" } )
        CHECK( layoutsFromJson( layoutsToJson( l ), parsed( open ) ).open == 1 );

    // Each of these between two good ones is left out, and nothing else
    const std::string stacks = layoutText( oneStack( 1 ) );
    const auto entry = [&]( const std::string& id, const std::string& name, const std::string& s ) { return "{\"id\":" + id + ",\"name\":" + name + ",\"stacks\":" + s + "}"; };
    for( const std::string& bad : { std::string( "null" ), std::string( "7" ), std::string( "{}" ),
        entry( "0", "\"X\"", stacks ), entry( "1.5", "\"X\"", stacks ), entry( "\"3\"", "\"X\"", stacks ), entry( "100001", "\"X\"", stacks ), entry( "1", "\"X\"", stacks ),
        entry( "3", "\"\"", stacks ), entry( "3", "\"  \"", stacks ), entry( "3", "5", stacks ), entry( "3", "\"A\"", stacks ), entry( "3", "\"a\\nb\"", stacks ),
        entry( "3", "\"" + std::string( 33, 'x' ) + "\"", stacks ),
        entry( "3", "\"X\"", "[]" ), entry( "3", "\"X\"", "null" ), entry( "3", "\"X\"", "[{\"id\":1,\"panels\":[]}]" ), entry( "3", "\"X\"", "{}" ) } )
    {
        l = layoutsFromJson( parsed( "[" + entry( "1", "\"A\"", stacks ) + "," + bad + "," + entry( "2", "\"B\"", stacks ) + "]" ), parsed( "2" ), &leftOut );
        CHECK( layoutsText( l ) == "1 A|2 B*" && leftOut == 1 );
    }

    std::string many;
    for( int i = 1; i <= 22; ++i )
        many += ( i > 1 ? "," : "" ) + entry( std::to_string( i ), "\"L" + std::to_string( i ) + "\"", stacks );
    l = layoutsFromJson( parsed( "[" + many + "]" ), parsed( "21" ), &leftOut );
    CHECK( l.all.size() == 20 && leftOut == 2 && l.open == 1 );
}

static void test_layouts_names()
{
    CHECK( layoutName( " \t Race wet \r\n" ) == "Race wet" && layoutName( " \n" ).empty() && layoutName( "a\tb" ).empty() && layoutName( "a\x7f" ).empty() );
    CHECK( layoutName( "a\xc2\x85" ).empty() && layoutName( "a\xc2\xa9" ) == "a\xc2\xa9" );     // U+0085 and the copyright sign
    std::string flags;      // 32 characters of 4 bytes
    for( int i = 0; i < 32; ++i )
        flags += "\xf0\x9f\x8f\x81";
    CHECK( layoutName( flags ) == flags && layoutName( flags + "x" ).empty() && layoutName( std::string( 32, 'x' ) ).size() == 32 );

    Layouts l;
    const std::vector<Stack> stacks = oneStack( 1 ).stacks;
    CHECK( freeLayoutName( l, "Race" ) == "Race" );
    CHECK( addLayout( l, " Race ", stacks ) && addLayout( l, "Race", stacks ) && addLayout( l, "Race", stacks ) && addLayout( l, "race", stacks ) );
    CHECK( layoutsText( l ) == "1 Race*|2 Race (2)|3 Race (3)|4 race" );
    CHECK( freeLayoutName( l, "Race (2)" ) == "Race (2) (2)" );

    CHECK( addLayout( l, flags, stacks ) && addLayout( l, flags, stacks ) );
    CHECK( l.all.back().name == flags.substr( 0, 28 * 4 ) + " (2)" && layoutName( l.all.back().name ) == l.all.back().name );
    const std::string words = std::string( 27, 'x' ) + " yyyy";     // the space would be the last character before the number
    CHECK( addLayout( l, words, stacks ) && addLayout( l, words, stacks ) && l.all.back().name == std::string( 27, 'x' ) + " (2)" );

    // Renaming
    CHECK( renameLayout( l, 1, " Race " ) && l.all[0].name == "Race" );      // its own name is free
    CHECK( renameLayout( l, 1, "Race (2)" ) && l.all[0].name == "Race (2) (2)" );
    CHECK( renameLayout( l, 3, "Wet" ) && l.all[2].name == "Wet" && l.open == 1 );
    CHECK( !renameLayout( l, 99, "Dry" ) && !renameLayout( l, 3, " " ) && !renameLayout( l, 3, flags + "x" ) && l.all[2].name == "Wet" );
}

static void test_layouts_unsaved()
{
    // A number is another text in memory than in the file, and for some a third one when that is written again
    for( const float x : { 0.123f, 0.997f, -0.997f, -0.003f, 0.0f, -0.0f, 0.125f, 12.3456f } )
    {
        Layout inUse = oneStack( 2, -1, 0.123f );
        inUse.stacks[0].vr.posX = inUse.stacks[0].vr.yawDeg = x;
        Layouts l;
        CHECK( ensureLayouts( l, inUse ) );
        Layout fileInUse = inUse;
        for( int i = 0; i < 3; ++i )
        {
            CHECK( !hasUnsaved( l, inUse ) && !hasUnsaved( reread( l ), inUse ) && !hasUnsaved( l, fileInUse ) && !hasUnsaved( reread( l ), fileInUse ) );
            fileInUse = reread( fileInUse );
            l = reread( l );
        }
    }

    Layouts l;
    Layout inUse = oneStack( 2 );
    CHECK( ensureLayouts( l, inUse ) );
    const Layout before = inUse;
    const auto changed = [&]( const std::function<void( Layout& )>& change )
    {
        inUse = before;
        change( inUse );
        return hasUnsaved( l, inUse ) && hasUnsaved( reread( l ), reread( inUse ) );
    };
    CHECK( changed( []( Layout& c ) { c.stacks[0].row.x++; } ) );
    CHECK( changed( []( Layout& c ) { c.stacks[0].row.h++; } ) );
    CHECK( changed( []( Layout& c ) { c.stacks[0].vr.posX += 0.01f; } ) );
    CHECK( changed( []( Layout& c ) { c.stacks[0].vr.pitchDeg++; } ) );
    CHECK( changed( []( Layout& c ) { addPanel( c, 1, true, { "slip", "me" } ); } ) );
    CHECK( changed( []( Layout& c ) { c.stacks[0].panels[0].back.push_back( { "yaw", "me" } ); } ) );
    CHECK( changed( []( Layout& c ) { addStack( c, { "slip", "me" }, 1920, 1080 ); } ) );

    // Undone by hand
    CHECK( changed( []( Layout& c ) { movePanel( c, 1, false ); } ) && movePanel( inUse, 1, true ) && !hasUnsaved( l, inUse ) );
    CHECK( addPanel( inUse, 1, true, { "yaw", "me" } ) && hasUnsaved( l, inUse ) && removePanel( inUse, 3 ) && !hasUnsaved( l, inUse ) );

    // The teammates are the same in all layouts
    CHECK( setMate( inUse, 0, "Austin" ) && !hasUnsaved( l, inUse ) );
}

// "My layout" with the same panels, from the panel format of today and the one with a graph for each panel
static void test_layouts_old_formats()
{
    const std::string place = "\"id\":1,\"x\":100,\"y\":900,\"w\":640,\"h\":150,\"top\":-1,\"vr_yaw\":30,\"vr_pos_x\":0.12,";
    const picojson::value old = parsed( "[{" + place + "\"panels\":[{\"id\":1,\"graph\":\"slip\",\"who\":\"me\"},{\"id\":2,\"graph\":\"brake\",\"who\":\"mate\",\"name\":\"Austin\",\"lined_up\":\"off\"}]}]" );
    const picojson::value now = parsed( "[{" + place + "\"panels\":[{\"id\":1,\"front\":[{\"graph\":\"slip\",\"who\":\"me\"}],\"back\":[]},{\"id\":2,\"front\":[{\"graph\":\"brake\",\"who\":\"mate1\"}],\"back\":[]}]}]" );
    Layout converted;
    std::vector<std::string> leftOut;
    CHECK( convertOldLayout( old, "Own", converted, leftOut ) );
    const Layout current = layoutFromJson( now, picojson::value() );
    CHECK( layoutText( converted ) == layoutText( current ) );
    for( const Layout& inUse : { converted, current, orStartLayout( Layout() ) } )
    {
        Layouts l = layoutsFromJson( picojson::value(), picojson::value() );
        CHECK( ensureLayouts( l, inUse ) && layoutsText( l ) == "1 My layout*" && !hasUnsaved( l, inUse ) );
        CHECK( layoutsText( reread( l ) ) == "1 My layout*" && !hasUnsaved( reread( l ), reread( inUse ) ) );
        Layout opened;
        CHECK( openLayout( l, 1, opened ) && layoutText( opened ) == layoutText( inUse ) );
    }
}

static void test_layouts_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"newLayout\"}", c ) && c.type == PanelCommand::NewLayout );
    CHECK( parsePanelCommand( "{\"cmd\":\"duplicateLayout\"}", c ) && c.type == PanelCommand::DuplicateLayout );
    CHECK( parsePanelCommand( "{\"cmd\":\"openLayout\",\"layout\":2}", c ) && c.type == PanelCommand::OpenLayout && c.layout == 2 );
    CHECK( parsePanelCommand( "{\"cmd\":\"deleteLayout\",\"layout\":3}", c ) && c.type == PanelCommand::DeleteLayout && c.layout == 3 );
    CHECK( parsePanelCommand( "{\"cmd\":\"renameLayout\",\"layout\":2,\"name\":\" Race wet \"}", c ) && c.type == PanelCommand::RenameLayout && c.layout == 2 && c.text == "Race wet" );
    for( const char* cmd : { "openLayout", "deleteLayout", "renameLayout" } )
        for( const char* id : { "", ",\"layout\":0", ",\"layout\":1.5", ",\"layout\":\"2\"", ",\"layout\":-1", ",\"layout\":100001" } )
            CHECK( !parsePanelCommand( std::string( "{\"cmd\":\"" ) + cmd + "\",\"name\":\"X\"" + id + "}", c ) );
    for( const std::string& name : { std::string(), std::string( ",\"name\":\" \"" ), std::string( ",\"name\":5" ), std::string( ",\"name\":\"a\\u0007\"" ), ",\"name\":\"" + std::string( 33, 'x' ) + "\"" } )
        CHECK( !parsePanelCommand( "{\"cmd\":\"renameLayout\",\"layout\":2" + name + "}", c ) );

    PanelState s;
    s.layouts = threeLayouts();
    s.layouts.open = 2;
    const picojson::value v = parsed( panelStateJson( s ) );
    const picojson::array layouts = v.get( "layouts" ).get<picojson::array>();
    CHECK( layouts.size() == 3 && layouts[1].get( "id" ).get<double>() == 2 && layouts[1].get( "name" ).get<std::string>() == "Race" && layouts[1].get<picojson::object>().size() == 2 );
    CHECK( v.get( "openLayout" ).get<double>() == 2 );
}

// ---- Keeping changes and undo ----

static std::string stacksOf( const Layouts& l, int id )
{
    Layout copy;
    copy.stacks = findLayout( l, id )->stacks;
    return layoutText( copy );
}

static void test_autosave_keep()
{
    Layouts l = threeLayouts();
    Layout inUse;
    LayoutUndo undo;
    CHECK( openLayout( l, 2, inUse ) && setMate( inUse, 0, "Austin" ) );
    CHECK( !undoChange( l, inUse, undo ) );

    // Nothing to keep. The teammates are no change.
    std::string before = layoutsToJson( l ).serialize();
    CHECK( !keepChange( l, inUse, undo, false, 0 ) && !keepChange( l, inUse, undo, true, 0 ) && undo.steps.empty() );
    CHECK( !keepChange( l, Layout(), undo, false, 0 ) && undo.steps.empty() );
    CHECK( layoutsToJson( l ).serialize() == before );

    // Three different changes, in the open layout and in no other
    const std::string first = stacksOf( l, 1 ), third = stacksOf( l, 3 );
    std::vector<std::string> states = { layoutText( inUse ) };
    const auto change = [&]( bool ok )
    {
        CHECK( ok && keepChange( l, inUse, undo, false, 1 ) && !keepChange( l, inUse, undo, false, 1 ) );
        states.push_back( layoutText( inUse ) );
        CHECK( stacksOf( l, 2 ) == states.back() && stacksOf( l, 1 ) == first && stacksOf( l, 3 ) == third );
        CHECK( undo.steps.size() == states.size() - 1 );
    };
    change( addPanel( inUse, 1, true, { "yaw", "me" } ) );
    inUse.stacks[0].row.x += 50;
    change( true );
    change( addStack( inUse, { "slip", "me" }, 1920, 1080 ) );
    CHECK( setMate( inUse, 1, "Pauly" ) );
    for( size_t i = states.size() - 1; i-- > 0; )
    {
        CHECK( undoChange( l, inUse, undo ) && layoutText( inUse ) == states[i] && stacksOf( l, 2 ) == states[i] );
        CHECK( !hasUnsaved( l, inUse ) && undo.steps.size() == i );
    }
    CHECK( inUse.mates[0] == "Austin" && inUse.mates[1] == "Pauly" );
    CHECK( !undoChange( l, inUse, undo ) && layoutText( inUse ) == states[0] && layoutsToJson( l ).serialize() == before );

    // At most 50 steps
    for( int n : { 50, 51 } )
    {
        l = threeLayouts();
        CHECK( openLayout( l, 2, inUse ) );
        undo = LayoutUndo();
        const int x = inUse.stacks[0].row.x;
        for( int i = 0; i < n; ++i )
        {
            inUse.stacks[0].row.x++;
            CHECK( keepChange( l, inUse, undo, false, i ) );
        }
        int undone = 0;
        while( undoChange( l, inUse, undo ) )
            ++undone;
        CHECK( undone == 50 && inUse.stacks[0].row.x == x + n - 50 );
    }

    // A number that is only written in another way
    for( const float x : { 0.123f, 0.997f, -0.997f, -0.003f, 0.0f, -0.0f, 0.125f, 12.3456f } )
    {
        inUse = oneStack( 2, -1, 0.123f );
        inUse.stacks[0].vr.posX = inUse.stacks[0].vr.yawDeg = x;
        l = Layouts();
        undo = LayoutUndo();
        CHECK( ensureLayouts( l, inUse ) );
        l = reread( l );
        CHECK( !keepChange( l, inUse, undo, false, 0 ) && !keepChange( l, reread( inUse ), undo, false, 0 ) && undo.steps.empty() );
    }
}

static void test_autosave_keys()
{
    Layouts l;
    Layout inUse;
    LayoutUndo undo;
    const auto start = [&]()
    {
        inUse = oneStack( 1 );
        l = Layouts();
        undo = LayoutUndo();
        CHECK( ensureLayouts( l, inUse ) );
    };
    const auto move = [&]( int by, bool keys, double now )
    {
        inUse.stacks[0].row.x += by;
        CHECK( keepChange( l, inUse, undo, keys, now ) && !hasUnsaved( l, inUse ) );
    };
    const auto undone = [&]() { return undoChange( l, inUse, undo ) ? inUse.stacks[0].row.x : -1; };

    // One step for keys less than a second apart, however long it takes
    start();
    for( const double now : { 10.0, 10.5, 11.49, 12.48 } )
        move( 1, true, now );
    CHECK( undo.steps.size() == 1 && undone() == 100 && undone() == -1 );

    start();
    move( 1, true, 10 );
    move( 1, true, 11 );
    CHECK( undo.steps.size() == 2 && undone() == 101 && undone() == 100 );

    // There and back, and then on
    start();
    move( 5, false, 9 );
    move( 1, true, 10 );
    move( -1, true, 10.2 );
    CHECK( undo.steps.size() == 1 );
    move( 1, true, 10.4 );
    CHECK( undo.steps.size() == 2 && undone() == 105 && undone() == 100 && undone() == -1 );

    // A drag between keys
    start();
    move( 1, true, 10 );
    move( 10, false, 10.2 );
    move( 1, true, 10.4 );
    CHECK( undo.steps.size() == 3 && undone() == 111 && undone() == 101 && undone() == 100 );

    // A call without a change between them doesn't end the step
    start();
    move( 1, true, 10 );
    CHECK( !keepChange( l, inUse, undo, false, 10.2 ) );
    move( 1, true, 10.4 );
    CHECK( undo.steps.size() == 1 );

    // Undo does
    start();
    move( 1, false, 9 );
    move( 1, true, 10 );
    CHECK( undone() == 101 );
    move( 1, true, 10.2 );
    CHECK( undo.steps.size() == 2 && undone() == 101 && undone() == 100 );
}

// The rows of the table for reading the settings. As in the app: from the text in the file.
static void test_autosave_settle()
{
    const auto settle = []( Layouts& l, const std::string& saved, const std::string& open, const std::string& stacks, Layout& inUse )
    {
        bool openFound = true;
        l = layoutsFromJson( parsed( saved ), parsed( open ), nullptr, &openFound );
        inUse = layoutFromJson( parsed( stacks ), parsed( "[\"Austin\",\"\"]" ) );
        const bool kept = settleLayouts( l, openFound, inUse );
        CHECK( findLayout( l, l.open ) && !hasUnsaved( l, inUse ) && inUse.mates[0] == "Austin" );
        return kept;
    };
    const std::string saved = layoutsToJson( threeLayouts() ).serialize();
    Layout changed = oneStack( 2 );
    changed.stacks[0].row.x = 777;
    const std::string other = layoutText( changed );
    const std::string startText = layoutText( orStartLayout( Layout() ) );
    const std::string one = layoutText( oneStack( 1 ) ), two = layoutText( oneStack( 2 ) ), three = layoutText( oneStack( 3 ) );
    const char* const unusable[] = { "null", "[]", "{}", "\"x\"", "[{\"id\":1,\"panels\":[]}]" };
    Layouts l;
    Layout inUse;

    // No layouts
    CHECK( settle( l, "null", "null", other, inUse ) && layoutsText( l ) == "1 My layout*" && stacksOf( l, 1 ) == other && layoutText( inUse ) == other );
    for( const char* bad : unusable )
        CHECK( settle( l, "[]", "3", bad, inUse ) && layoutsText( l ) == "1 My layout*" && stacksOf( l, 1 ) == startText && layoutText( inUse ) == startText );

    // The panels in use win, as with changes that an older version didn't save
    CHECK( settle( l, saved, "2", other, inUse ) && layoutsText( l ) == "1 Practice|2 Race*|3 Enduro" );
    CHECK( stacksOf( l, 1 ) == one && stacksOf( l, 2 ) == other && stacksOf( l, 3 ) == three && layoutText( inUse ) == other );

    // Without usable ones, the open layout, or the first
    for( const char* bad : unusable )
    {
        CHECK( settle( l, saved, "2", bad, inUse ) && layoutsText( l ) == "1 Practice|2 Race*|3 Enduro" && layoutText( inUse ) == two );
        CHECK( layoutsToJson( l ).get( 1 ).serialize() == layoutsToJson( threeLayouts() ).get( 1 ).serialize() );
        CHECK( settle( l, saved, "9", bad, inUse ) && layoutsText( l ) == "1 Practice*|2 Race|3 Enduro" && layoutText( inUse ) == one );
        CHECK( stacksOf( l, 2 ) == two && stacksOf( l, 3 ) == three );
    }

    // Without a usable open one: the layout with the same panels, or a new one
    CHECK( settle( l, saved, "null", three, inUse ) && layoutsText( l ) == "1 Practice|2 Race|3 Enduro*" && layoutText( inUse ) == three );
    CHECK( layoutsToJson( l ).serialize() == layoutsToJson( threeLayouts() ).serialize() );
    CHECK( settle( l, saved, "9", other, inUse ) && layoutsText( l ) == "1 Practice|2 Race|3 Enduro|4 My layout*" && layoutText( inUse ) == other );
    CHECK( stacksOf( l, 1 ) == one && stacksOf( l, 2 ) == two && stacksOf( l, 3 ) == three && stacksOf( l, 4 ) == other );
    Layouts taken = threeLayouts();
    CHECK( renameLayout( taken, 1, "My layout" ) );
    CHECK( settle( l, layoutsToJson( taken ).serialize(), "9", other, inUse ) && layoutsText( l ) == "1 My layout|2 Race|3 Enduro|4 My layout (2)*" );

    // No room for a new one
    while( taken.all.size() < MAX_LAYOUTS )
        CHECK( addLayout( taken, "Race", oneStack( 1 ).stacks ) );
    CHECK( !settle( l, layoutsToJson( taken ).serialize(), "null", other, inUse ) && l.open == 1 && layoutText( inUse ) == one );
    CHECK( layoutsToJson( l ).serialize() == layoutsToJson( taken ).serialize() );
}

static void test_autosave_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"undoLayout\"}", c ) && c.type == PanelCommand::UndoLayout );
    for( const char* gone : { "saveLayout", "resetLayout" } )
        CHECK( !parsePanelCommand( std::string( "{\"cmd\":\"" ) + gone + "\"}", c ) );

    for( const bool can : { false, true } )
    {
        PanelState s;
        s.canUndo = can;
        const picojson::value v = parsed( panelStateJson( s ) );
        CHECK( v.get( "canUndo" ).is<bool>() && v.get( "canUndo" ).get<bool>() == can && !v.contains( "unsaved" ) );
    }
}

// ---- Layout files ----

static PortableLayout portable( const Layout& l, const std::string& name = "Race" )
{
    PortableLayout p;
    p.name = name;
    p.screenW = 2560;
    p.screenH = 1440;
    p.stacks = l.stacks;
    return p;
}

static std::string stacksText( const std::vector<Stack>& stacks )
{
    Layout l;
    l.stacks = stacks;
    return layoutText( l );
}

// Every stack, panel and metric there can be, with the longest name
static PortableLayout largestLayout()
{
    std::string name;
    for( size_t i = 0; i < MAX_LAYOUT_NAME; ++i )
        name += "\xf0\x9f\x8f\x81";
    PortableLayout p = portable( Layout(), name );
    for( int i = 0; i < (int)MAX_STACKS; ++i )
    {
        Stack s = oneStack( MAX_PANELS, -2, 0.123f ).stacks[0];
        s.id = MAX_LAYOUT_ID - i;
        s.row = { -100000, 100000, 16384, 16384 };
        for( Panel& panel : s.panels )
        {
            panel.id += 90000 + 10 * i;
            panel.front = { { "throttle", "reference" }, { "steering", "reference" }, { "brake", "reference" }, { "delta", "reference" }, { "speed", "reference" } };
            panel.back = { { "throttle", "me" }, { "steering", "mate1" }, { "throttle", "mate1" }, { "steering", "mate2" }, { "inputs", "reference" } };
            CHECK( panel.front.size() == MAX_FRONT && panel.back.size() == MAX_BACK );
        }
        p.stacks.push_back( s );
    }
    return p;
}

static void test_layoutfile()
{
    Layout l = oneStack( 3, -1, 0.12f );
    l.stacks[0].panels[1].back = { { "slip", "reference" } };
    CHECK( setMate( l, 0, "Austin" ) );
    for( const PortableLayout& p : { portable( l ), portable( l, "J\xc3\xb6rg \"<b>\\" ), largestLayout() } )
    {
        const std::string text = layoutFileText( p );
        PortableLayout read;
        std::string error;
        CHECK( text.size() <= MAX_LAYOUT_FILE && text.find( "Austin" ) == std::string::npos );
        CHECK( parseLayoutFile( text, read, error ) && error.empty() );
        CHECK( read.name == p.name && read.screenW == 2560 && read.screenH == 1440 && read.stacks.size() == p.stacks.size() );
        Layout same;
        same.stacks = p.stacks;
        CHECK( stacksText( read.stacks ) == layoutText( reread( same ) ) );
        CHECK( parseLayoutFile( text + "\r\n", read, error ) );
    }
    const picojson::value v = parsed( layoutFileText( portable( l ) ) );
    CHECK( v.get<picojson::object>().size() == 4 && v.get( "slide_guide_layout" ).get<double>() == 2 );
}

static void test_layoutfile_refused()
{
    const std::string stacks = ",\"stacks\":" + layoutText( oneStack( 1 ) ) + "}";
    const std::string good = "{\"slide_guide_layout\":1,\"name\":\"Race\"" + stacks;
    const std::string other = "This isn't a Slide Guide layout", damaged = "This layout file is damaged",
        newer = "This layout was made by a newer version of Slide Guide", empty = "This layout has no panels that can be shown";
    const auto why = []( const std::string& text )
    {
        PortableLayout p;
        p.name = "unchanged";
        std::string error;
        if( parseLayoutFile( text, p, error ) )
            return std::string();
        CHECK( p.name == "unchanged" && p.stacks.empty() );
        return error;
    };
    const auto numbered = [&]( const std::string& number ) { return why( "{\"slide_guide_layout\":" + number + ",\"name\":\"Race\"" + stacks ); };
    const auto named = [&]( const std::string& name ) { return why( "{\"slide_guide_layout\":1" + name + stacks ); };
    CHECK( why( good ).empty() );

    const std::string config = "{\"General\":{\"team_key\":\"\"},\"Layout\":{\"mates\":[\"\",\"\"]" + stacks + "}";
    for( const std::string& text : { std::string(), std::string( " \n" ), std::string( "not json" ), std::string( "\x00\xff\x01", 3 ), std::string( "[]" ), std::string( "1e999" ), std::string( "\"slide_guide\"" ), config } )
        CHECK( why( text ) == other );
    for( size_t cut = 25; cut < good.size(); cut += 7 )
        CHECK( why( good.substr( 0, cut ) ) == damaged );
    CHECK( why( good + "x" ) == damaged && why( good + good ) == damaged );

    CHECK( numbered( "2" ).empty() );
    for( const char* number : { "3", "99" } )
        CHECK( numbered( number ) == newer );
    CHECK( why( "{\"slide_guide_layout\":3,\"panels\":true}" ) == newer );   // the rest can be anything
    for( const char* number : { "0", "-1", "1.5", "\"1\"", "\"2\"", "null", "true", "[1]", "1e999" } )
        CHECK( numbered( number ) == damaged );

    for( const std::string& name : { std::string(), std::string( ",\"name\":\"\"" ), std::string( ",\"name\":\" \"" ), std::string( ",\"name\":5" ), std::string( ",\"name\":\"a\\u0007\"" ), ",\"name\":\"" + std::string( 33, 'x' ) + "\"" } )
        CHECK( named( name ) == damaged );
    CHECK( named( ",\"name\":\"" + std::string( 32, 'x' ) + "\"" ).empty() );

    for( const char* none : { "", ",\"stacks\":[]", ",\"stacks\":5", ",\"stacks\":[{\"id\":1,\"panels\":[]}]", ",\"stacks\":[{\"id\":1,\"panels\":[{\"id\":1,\"front\":[{\"graph\":\"new\",\"who\":\"me\"}]}]}]" } )
        CHECK( why( std::string( "{\"slide_guide_layout\":1,\"name\":\"Race\"" ) + none + "}" ) == empty );

    CHECK( why( good + std::string( MAX_LAYOUT_FILE - good.size(), ' ' ) ).empty() );
    CHECK( why( good + std::string( MAX_LAYOUT_FILE - good.size() + 1, ' ' ) ) == "This file is too large to be a layout" );

    // No stack overflow
    const auto nested = [&]( std::string text, const std::string& deeper )
    {
        while( text.size() + deeper.size() <= MAX_LAYOUT_FILE )
            text += deeper;
        return why( text );
    };
    for( const char* deeper : { "[", "{\"\":", "[{\"\":" } )
    {
        CHECK( nested( "", deeper ) == other );
        CHECK( nested( "{\"slide_guide_layout\":1,\"x\":", deeper ) == damaged );
    }

    // Some editors add a byte order mark
    CHECK( why( "\xEF\xBB\xBF" + good ).empty() );
    CHECK( why( "\xEF\xBB\xBF" ) == other && why( "\xEF\xBB\xBF\xEF\xBB\xBF" + good ) == damaged && why( "\xEF\xBB" + good ) == damaged );
}

static void test_layoutfile_center()
{
    std::vector<Stack> stacks = { oneStack( 2 ).stacks[0], oneStack( 1 ).stacks[0] };
    stacks[1].row = { -300, 41, 333, 77 };
    stacks[1].vr.posX = 0.5f;
    const std::string before = stacksText( stacks );
    centerStacks( stacks, 2560, 1440, 1920, 1080 );
    CHECK( stacks[0].row.x == 100 - 320 && stacks[0].row.y == 900 - 180 && stacks[1].row.x == -300 - 320 && stacks[1].row.y == 41 - 180 );
    CHECK( stacks[0].row.w == 800 && stacks[0].row.h == 150 && stacks[1].row.w == 333 && stacks[1].vr.posX == 0.5f );
    centerStacks( stacks, 1920, 1080, 2560, 1440 );
    CHECK( stacksText( stacks ) == before );
    centerStacks( stacks, 1921, 1081, 2560, 1440 );     // odd differences
    centerStacks( stacks, 2560, 1440, 1921, 1081 );
    CHECK( stacksText( stacks ) == before );

    // Sizes that can't be
    const int bad[][4] = { { 0, 0, 1920, 1080 }, { 2560, 0, 1920, 1080 }, { -2560, 1440, 1920, 1080 }, { 2560, 1440, 0, 0 }, { 2147483647, 1440, 1920, 1080 } };
    for( const auto& b : bad )
        centerStacks( stacks, b[0], b[1], b[2], b[3] );
    CHECK( stacksText( stacks ) == before );
    for( const char* screen : { "", ",\"screen\":[2560]", ",\"screen\":[2560,1440,1]", ",\"screen\":[0,-5]", ",\"screen\":[2560.5,1e300]", ",\"screen\":[\"2560\",null]", ",\"screen\":\"big\"" } )
    {
        PortableLayout p;
        std::string error;
        CHECK( parseLayoutFile( std::string( "{\"slide_guide_layout\":1,\"name\":\"Race\"" ) + screen + ",\"stacks\":" + before + "}", p, error ) && p.screenW == 0 && p.screenH == 0 );
    }
}

static void test_layoutfile_name()
{
    const std::pair<const char*, const char*> names[] =
    {
        { "Race", "Race" }, { "Race v1.2", "Race v1.2" }, { "J\xc3\xb6rg", "J\xc3\xb6rg" }, { "Race (2)", "Race (2)" },
        { "<b>a/b\\c:d\"e|f?g*", "babcdefg" }, { "Race...", "Race" }, { "? Race .", "Race" }, { "???", "Layout" }, { "..", "Layout" },
        { "..\\..\\x", "....x" }, { "CON", "_CON" }, { "nul", "_nul" }, { "Aux.wet", "_Aux.wet" }, { "com1", "_com1" }, { "LPT9 .x", "_LPT9 .x" }, { "Console", "Console" }, { "COM10", "COM10" }
    };
    for( const auto& n : names )
        CHECK( layoutFileName( n.first ) == std::string( n.second ) + ".sglayout" );
}

static void test_layoutfile_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"exportLayout\"}", c ) && c.type == PanelCommand::ExportLayout );
    CHECK( parsePanelCommand( "{\"cmd\":\"importLayout\"}", c ) && c.type == PanelCommand::ImportLayout );
    for( const std::string& gone : { std::string( "share" ) + "Layout", std::string( "add" ) + "Shared", std::string( "dismiss" ) + "Shared" } )
        CHECK( !parsePanelCommand( "{\"cmd\":\"" + gone + "\",\"from\":\"Austin\",\"id\":5}", c ) );
    PanelState s;
    CHECK( parsed( panelStateJson( s ) ).get( "notSaved" ).get<std::string>().empty() );
    s.notSaved = "why, in C:\\J\xC3\xB6rg";
    CHECK( parsed( panelStateJson( s ) ).get( "notSaved" ).get<std::string>() == s.notSaved );
    s.layoutNote = "\"<b>\" added";
    CHECK( parsed( panelStateJson( s ) ).get( "layoutNote" ).get<std::string>() == s.layoutNote );
}

static void test_vr_slot_places()
{
    // Slot 0 is the header that older builds know. The others never move.
    static uint64_t mapping[VR_SHARED_MAPPING_SIZE / sizeof(uint64_t)];
    char* const base = (char*)mapping;
    const void* const readOnly = mapping;
    for( int slot = 0; slot < VR_SHARED_SLOTS; ++slot )
    {
        CHECK( (char*)vrSlot( base, slot ) == base + 1024 * slot );
        CHECK( (const char*)vrSlot( readOnly, slot ) == base + 1024 * slot );
        CHECK( (char*)(vrSlot( base, slot ) + 1) <= base + VR_SHARED_MAPPING_SIZE );
    }
    CHECK( MAX_STACKS <= VR_SHARED_STACK_SLOTS );
}

static void test_vr_free_slot()
{
    // A new stack gets the lowest free slot of those for stacks, so every stack has its own and the first has slot 0
    uint32_t used = 0;
    for( int want = 0; want < VR_SHARED_STACK_SLOTS; ++want )
    {
        CHECK( vrFreeSlot( used ) == want );
        used |= 1u << want;
    }
    CHECK( vrFreeSlot( used ) == -1 );
    CHECK( vrFreeSlot( used & ~1u ) == 0 );
    CHECK( vrFreeSlot( used & ~4u ) == 2 );
    CHECK( vrFreeSlot( used & ~(2u | 8u) ) == 1 );
}

static void test_vr_slot_showing()
{
    const uint64_t now = 5000000;
    for( const uint64_t beat : { now, now - 1, now - 1000, now + 1, now + 16 } )    // it can be a little newer than `now`
        CHECK( vrSlotShowing( showingSlot( beat ), now ) );
    for( const uint64_t beat : { now - 1001, now - 60000, (uint64_t)1, (uint64_t)0 } )
        CHECK( !vrSlotShowing( showingSlot( beat ), now ) );
    CHECK( !vrSlotShowing( showingSlot( 0 ), 500 ) );   // hidden by the exe just after Windows started

    VrSharedHeader h = showingSlot( now );
    h.visible = 0;
    CHECK( !vrSlotShowing( h, now ) );
    h = showingSlot( now );
    h.magic = 0;
    CHECK( !vrSlotShowing( h, now ) );
    h = showingSlot( now );
    h.version = VR_SHARED_VERSION + 1;
    CHECK( !vrSlotShowing( h, now ) );
    CHECK( !vrSlotShowing( VrSharedHeader(), now ) );   // never used, as with an older exe

    // One that a crash left behind, among others that show
    static uint64_t mapping[VR_SHARED_MAPPING_SIZE / sizeof(uint64_t)];
    for( const int slot : { 0, 1, 2 } )
        *vrSlot( mapping, slot ) = showingSlot( slot == 1 ? now - 5000 : now - 10 );
    CHECK( vrSlotShowing( *vrSlot( mapping, 0 ), now ) );
    CHECK( !vrSlotShowing( *vrSlot( mapping, 1 ), now ) );
    CHECK( vrSlotShowing( *vrSlot( mapping, 2 ), now ) );
    CHECK( !vrSlotShowing( *vrSlot( mapping, 3 ), now ) );
}

static void test_vr_quad_room()
{
    CHECK( vrQuadRoom( 0, 16, 4 ) == 4 );
    CHECK( vrQuadRoom( 12, 16, 4 ) == 4 );
    CHECK( vrQuadRoom( 13, 16, 4 ) == 3 );
    CHECK( vrQuadRoom( 15, 16, 4 ) == 1 );
    CHECK( vrQuadRoom( 16, 16, 4 ) == 0 );
    CHECK( vrQuadRoom( 17, 16, 4 ) == 0 );
    CHECK( vrQuadRoom( 0, 0, 4 ) == 0 );
    CHECK( vrQuadRoom( 1, 0, 4 ) == 0 );
    CHECK( vrQuadRoom( 0, 0xFFFFFFFFu, 4 ) == 4 );
    CHECK( vrQuadRoom( 1, 16, 1 ) == 1 );
    CHECK( vrQuadRoom( 1, 16, 0 ) == 0 );
    CHECK( vrQuadRoom( 1, 16, -1 ) == 0 );
}

static void test_vr_nine_slots()
{
    CHECK( VR_SHARED_SLOTS == 9 && VR_SHARED_MAPPING_SIZE == 12288 && VR_SHARED_MAPPING_SIZE_8 == 8192 && VR_SHARED_OLD_MAPPING_SIZE == 4096 );
    CHECK( VR_SHARED_VERSION == 1 && sizeof(VrSharedHeader) == 456 );      // or older builds would show nothing
    static uint64_t mapping[VR_SHARED_MAPPING_SIZE / sizeof(uint64_t)];
    for( int slot = 0; slot < 4; ++slot )
        CHECK( (char*)vrSlot( mapping, slot ) == (char*)mapping + 1024 * slot );
    CHECK( (char*)(vrSlot( mapping, 8 ) + 1) <= (char*)mapping + VR_SHARED_MAPPING_SIZE );

    CHECK( vrMappedSlots( 4096 ) == 4 && vrMappedSlots( 8192 ) == 8 && vrMappedSlots( 12288 ) == 9 );
    CHECK( vrMappedSlots( 0 ) == 0 && vrMappedSlots( 1023 ) == 0 && vrMappedSlots( 5000 ) == 4 && vrMappedSlots( 1 << 20 ) == 9 );  // a newer build may have more

    // Stacks have the slots that every mapping has, and never one of another overlay. The others never have one of a stack.
    CHECK( VR_SHARED_STACK_SLOTS == vrMappedSlots( VR_SHARED_OLD_MAPPING_SIZE ) );
    CHECK( vrFreeSlot( 0x0f ) == -1 && vrFreeSlot( 0xf0 ) == 0 && vrFreeSlot( 0xf7 ) == 3 );
    const std::set<int> others = { VR_SLOT_CORNER_LIST, VR_SLOT_CORNER_MARKER_LEFT, VR_SLOT_CORNER_MARKER_RIGHT, VR_SLOT_REFERENCE_SIDE, VR_SLOT_CORNER_TIME };
    CHECK( others.size() == 5 && *others.begin() >= VR_SHARED_STACK_SLOTS && *others.rbegin() < VR_SHARED_SLOTS );

    // With all of them in use the stacks come first when there isn't room for all
    CHECK( vrQuadRoom( 1, 16, 9 ) == 9 && vrQuadRoom( 12, 16, 9 ) == 4 && vrQuadRoom( 1, 6, 4 ) == 4 );
}

// The memory of an app and a layer, each of which can be older than the other
static void test_vr_mapping()
{
    const wchar_t* const name = L"Local\\SlideGuideOverlaysTestVR";
    const auto mapped = []( HANDLE mapping, DWORD access, int& slots ) { return vrMap( [&]( size_t bytes ) { return MapViewOfFile( mapping, access, 0, 0, bytes ); }, slots ); };
    for( const int size : { VR_SHARED_OLD_MAPPING_SIZE, VR_SHARED_MAPPING_SIZE_8, VR_SHARED_MAPPING_SIZE } )
    {
        const int want = std::min( size / 1024, VR_SHARED_SLOTS );
        const HANDLE first = CreateFileMappingW( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, size, name );
        CHECK( first && GetLastError() != ERROR_ALREADY_EXISTS );
        // The app gets that one, whatever it asks for
        const HANDLE exe = CreateFileMappingW( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, VR_SHARED_MAPPING_SIZE, name );
        CHECK( exe && GetLastError() == ERROR_ALREADY_EXISTS );
        const HANDLE layer = OpenFileMappingW( FILE_MAP_READ, FALSE, name );
        int exeSlots = -1, layerSlots = -1;
        void* const written = mapped( exe, FILE_MAP_ALL_ACCESS, exeSlots );
        const void* const read = mapped( layer, FILE_MAP_READ, layerSlots );
        CHECK( written && read && exeSlots == want && layerSlots == want );
        if( written && read )
        {
            // Every mapped slot in use, the last one up to its end
            for( int slot = 0; slot < exeSlots; ++slot )
            {
                *vrSlot( written, slot ) = showingSlot( 5000 + slot );
                vrSlot( written, slot )->bufferedGen = 7 + slot;
            }
            for( int slot = 0; slot < layerSlots; ++slot )
                CHECK( vrSlotShowing( *vrSlot( read, slot ), 5000 ) && vrSlot( read, slot )->bufferedGen == 7u + slot );
        }
        if( written ) UnmapViewOfFile( written );
        if( read ) UnmapViewOfFile( read );
        for( const HANDLE h : { first, exe, layer } )
            CloseHandle( h );
    }

    int slots = -1;
    CHECK( !vrMap( []( size_t ) { return (void*)NULL; }, slots ) && slots == 0 );
}

// ---- Slip graph curves ----

static void test_smoothed()
{
    const auto near_ = []( float a, float b ) { return fabsf( a - b ) < 1e-5f; };

    CHECK( smoothed( {} ).empty() );
    CHECK( smoothed( { 0.4f } ) == std::vector<float>( { 0.4f } ) );

    // A constant stays the same, also at the ends
    for( float v : smoothed( std::vector<float>( 20, 0.3f ) ) )
        CHECK( near_( v, 0.3f ) );

    // One sample is spread over 0.1 s (6 samples at 60 Hz), evenly to both sides, so nothing moves in time
    std::vector<float> spike( 21, 0.0f );
    spike[10] = 6.0f;
    const std::vector<float> s = smoothed( spike );
    CHECK( s.size() == spike.size() );
    CHECK( near_( s[6], 0 ) && near_( s[14], 0 ) );
    CHECK( near_( s[7], 0.5f ) && near_( s[13], 0.5f ) );
    for( int i = 8; i <= 12; ++i )
        CHECK( near_( s[i], 1.0f ) );

    // The newest sample counts only what is there: itself and the three before it
    std::vector<float> step( 10, 0.0f );
    step[9] = 7.0f;
    CHECK( near_( smoothed( step )[9], 2.0f ) );
}

static void test_gap_areas()
{
    typedef std::vector<GapPoint> Area;
    const auto same = []( const Area& a, const Area& b )
    {
        if( a.size() != b.size() )
            return false;
        for( size_t i = 0; i < a.size(); ++i )
            if( fabsf( a[i].x - b[i].x ) > 1e-5f || fabsf( a[i].y - b[i].y ) > 1e-5f )
                return false;
        return true;
    };

    CHECK( gapAreas( {}, {} ).empty() );
    CHECK( gapAreas( { 0.5f, 0.5f }, { 0.5f, 0.5f } ).empty() );    // no gap
    CHECK( gapAreas( { 0.8f, 0.8f }, { 0.2f, 0.2f } ).empty() );    // the other one is above

    // Above all the time, by however little: along the upper line and back along the lower one
    std::vector<Area> r = gapAreas( { 0.50f, 0.50f }, { 0.51f, 0.51f } );
    CHECK( r.size() == 1 && same( r[0], { { 0, 0.50f }, { 1, 0.50f }, { 1, 0.51f }, { 0, 0.51f } } ) );

    // The lines cross between samples: the areas of both sides meet there
    const std::vector<float> a = { 0.2f, 0.6f, 0.2f }, b = { 0.4f, 0.4f, 0.4f };
    r = gapAreas( a, b );
    CHECK( r.size() == 2 );
    CHECK( r.size() == 2 && same( r[0], { { 0, 0.2f }, { 0.5f, 0.4f }, { 0, 0.4f } } ) );
    CHECK( r.size() == 2 && same( r[1], { { 1.5f, 0.4f }, { 2, 0.2f }, { 2, 0.4f } } ) );
    r = gapAreas( b, a );
    CHECK( r.size() == 1 && same( r[0], { { 0.5f, 0.4f }, { 1, 0.4f }, { 1.5f, 0.4f }, { 1, 0.6f } } ) );
}

// ---- Updates ----

static void test_versions()
{
    int v[4] = {};
    CHECK( parseVersion( "2026.12.27", v ) && v[0] == 2026 && v[1] == 12 && v[2] == 27 && v[3] == 0 );
    CHECK( parseVersion( "2027.1.5.999", v ) && v[0] == 2027 && v[1] == 1 && v[2] == 5 && v[3] == 999 );
    for( const char* bad : { "", "dev", "2026", "2026.1", "2026.01.05", "2026.1.05", "2026.1.5.0", "2026.1.5.01", "2026.1.5.1000", "2026.1.5.1.1",
                             "2026.0.5", "2026.13.5", "2026.1.0", "2026.1.32", "26.1.5", "02026.1.5", "99999999999999999999.1.5", "2026.1.99999999999999999999",
                             " 2026.1.5", "2026.1.5 ", "2026.1.5\n", "2026. 1.5", "+2026.1.5", "2026.-1.5", "2026.1.5.", ".2026.1.5", "2026..5", "2026.1.5a", "v2026.1.5", "2026,1,5" } )
    {
        if( parseVersion( bad, v ) )
            printf( "accepted as a version: '%s'\n", bad );
        CHECK( !parseVersion( bad, v ) );
    }
    CHECK( !parseVersion( std::string( "2026.1.5\0", 9 ), v ) );

    const char* sorted[] = { "2025.12.31.999", "2026.1.9", "2026.1.10", "2026.2.1", "2026.10.1", "2026.12.27", "2026.12.27.1", "2026.12.27.2", "2026.12.27.10", "2026.12.28", "2027.1.1" };
    for( size_t a = 0; a < std::size( sorted ); ++a )
        for( size_t b = 0; b < std::size( sorted ); ++b )
        {
            const int c = compareVersions( sorted[a], sorted[b] );
            CHECK( a < b ? c < 0 : a > b ? c > 0 : c == 0 );
        }
}

// A key of this run, for bodies that sign-update.sh would never sign
class TestSigner
{
public:
    TestSigner()
    {
        uint8_t blob[72] = {};
        ULONG n = 0;
        CHECK( BCRYPT_SUCCESS( BCryptGenerateKeyPair( BCRYPT_ECDSA_P256_ALG_HANDLE, &m_key, 256, 0 ) ) && BCRYPT_SUCCESS( BCryptFinalizeKeyPair( m_key, 0 ) ) );
        CHECK( BCRYPT_SUCCESS( BCryptExportKey( m_key, NULL, BCRYPT_ECCPUBLIC_BLOB, blob, sizeof(blob), &n, 0 ) ) && n == sizeof(blob) );
        publicKey = hex( blob + 8, 64 );
    }
    ~TestSigner() { BCryptDestroyKey( m_key ); }

    std::string sign( const std::string& body ) const
    {
        uint8_t hash[32], sig[64] = {};
        ULONG n = 0;
        CHECK( BCRYPT_SUCCESS( BCryptHash( BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)body.data(), (ULONG)body.size(), hash, sizeof(hash) ) ) );
        CHECK( BCRYPT_SUCCESS( BCryptSignHash( m_key, NULL, hash, sizeof(hash), sig, sizeof(sig), &n, 0 ) ) && n == sizeof(sig) );
        return hex( sig, 64 ) + "\n" + body;
    }

    std::string publicKey;

private:
    static std::string hex( const uint8_t* p, size_t n )
    {
        std::string s;
        for( size_t i = 0; i < n; ++i )
        {
            char b[3];
            sprintf( b, "%02x", p[i] );
            s += b;
        }
        return s;
    }
    BCRYPT_KEY_HANDLE m_key = NULL;
};

// Signed by installer/sign-update.sh with openssl
static void test_signed_update()
{
    std::ifstream f( TESTDATA_DIR "/update_vector.txt" );
    CHECK( f.good() );
    std::string line, key, signature, body;
    while( std::getline( f, line ) )
    {
        if( !line.empty() && line.back() == '\r' ) line.pop_back();
        if( line.rfind( "key=", 0 ) == 0 ) key = line.substr( 4 );
        if( line.rfind( "signature=", 0 ) == 0 ) signature = line.substr( 10 );
        if( line.rfind( "body=", 0 ) == 0 ) body = line.substr( 5 );
    }
    const std::vector<uint8_t> bytes = unhex( body );
    body.assign( bytes.begin(), bytes.end() );
    CHECK( key.size() == 128 && signature.size() == 128 && body.size() > 100 );
    if( key.size() != 128 || signature.size() != 128 || body.size() <= 100 )
        return;
    const std::string text = signature + "\n" + body;

    UpdateInfo info;
    std::string error;
    CHECK( parseSignedUpdate( text, key, info, error ) && error.empty() );
    CHECK( info.version == "2026.12.28" && info.size == 26 && info.sha256 == "6823270ea4494cb95942430c7764d263c2096c0fbcb48a1d7d5acda5ac4454e6" );

    const auto rejects = [&]( const std::string& t, const std::string& k, const char* why )
    {
        UpdateInfo i;
        std::string e;
        const bool rejected = !parseSignedUpdate( t, k, i, e ) && e.find( why ) != std::string::npos && i.version.empty();
        if( !rejected )
            printf( "expected '%s', got '%s'\n", why, e.c_str() );
        return rejected;
    };
    const auto flip = [&]( size_t at ) { std::string t = text; t[at] = t[at] == '1' ? '2' : '1'; return t; };
    for( const size_t at : { (size_t)0, (size_t)63, (size_t)64, (size_t)127, text.find( "2026" ), text.size() - 1 } )
        CHECK( rejects( flip( at ), key, "signature doesn't match" ) );
    CHECK( rejects( text + "\n", key, "signature doesn't match" ) );
    CHECK( rejects( signature + "\r\n" + body, key, "signature" ) );
    CHECK( rejects( signature + body, key, "signature" ) );
    CHECK( rejects( signature, key, "signature" ) );
    CHECK( rejects( "", key, "signature" ) );
    CHECK( rejects( "\n" + body, key, "signature" ) );
    CHECK( rejects( signature.substr( 1 ) + "\n" + body, key, "signature" ) );
    CHECK( rejects( signature + "0\n" + body, key, "signature" ) );
    CHECK( rejects( "g" + signature.substr( 1 ) + "\n" + body, key, "signature" ) );
    CHECK( rejects( std::string( 128, '0' ) + "\n" + body, key, "signature doesn't match" ) );
    CHECK( rejects( "<html>Not found</html>\n", key, "signature" ) );

    // Other keys, and ones that are none
    const TestSigner signer;
    CHECK( rejects( text, signer.publicKey, "signature doesn't match" ) );
    std::string offCurve = key;
    offCurve[127] = offCurve[127] == '1' ? '2' : '1';
    for( const std::string& bad : { offCurve, std::string( 128, '0' ), std::string(), key.substr( 2 ), key + "00", "x" + key.substr( 1 ) } )
        CHECK( rejects( text, bad, "" ) );

    // Signed, but not what it should be
    const std::string sha( 64, 'a' );
    const auto json = [&]( const std::string& version, const std::string& size, const std::string& hash )
    {
        return "{\"version\":" + version + ",\"size\":" + size + ",\"sha256\":" + hash + "}";
    };
    const std::string good = json( "\"2026.12.28\"", "104857600", "\"" + std::string( 64, 'A' ) + "\"" );
    info = UpdateInfo();
    CHECK( parseSignedUpdate( signer.sign( good ), signer.publicKey, info, error ) && info.size == 104857600 && info.sha256 == sha );
    CHECK( parseSignedUpdate( signer.sign( json( "\"2026.12.28\"", "1", "\"" + sha + "\"" ) ), signer.publicKey, info, error ) && info.size == 1 );
    const auto rejectsBody = [&]( const std::string& b, const char* why ) { return rejects( signer.sign( b ), signer.publicKey, why ); };
    for( const char* version : { "\"2026.01.05\"", "\"2026.1\"", "\"2026.1.5.0\"", "\"dev\"", "\"\"", "2026", "null" } )
        CHECK( rejectsBody( json( version, "5", "\"" + sha + "\"" ), "version" ) );
    for( const char* size : { "0", "-1", "1.5", "104857601", "1e300", "\"5\"", "null" } )
        CHECK( rejectsBody( json( "\"2026.12.28\"", size, "\"" + sha + "\"" ), "size" ) );
    for( const std::string& hash : { "\"" + sha + "a\"", "\"" + sha.substr( 1 ) + "\"", "\"" + sha.substr( 1 ) + "g\"", std::string( "5" ) } )
        CHECK( rejectsBody( json( "\"2026.12.28\"", "5", hash ), "checksum" ) );
    CHECK( rejectsBody( "{\"size\":5,\"sha256\":\"" + sha + "\"}", "version" ) );
    CHECK( rejectsBody( "{\"version\":\"2026.12.28\",\"sha256\":\"" + sha + "\"}", "size" ) );
    CHECK( rejectsBody( "{\"version\":\"2026.12.28\",\"size\":5}", "checksum" ) );
    for( const std::string& b : { std::string(), std::string( "[]" ), std::string( "{" ), good + "x", good + "\n", json( "\"2026.12.28\"", "1e999", "\"" + sha + "\"" ) } )
        CHECK( rejectsBody( b, "JSON" ) );

    // As long as it may be, and one byte more
    std::string padded = signer.sign( std::string( 4096 - 129 - good.size(), ' ' ) + good );
    CHECK( padded.size() == 4096 && parseSignedUpdate( padded, signer.publicKey, info, error ) );
    padded = signer.sign( std::string( 4097 - 129 - good.size(), ' ' ) + good );
    CHECK( padded.size() == 4097 && rejects( padded, signer.publicKey, "too long" ) );
}

static void test_update_source()
{
    const std::string builtIn( 128, 'b' ), testKey( 128, 'c' ), placeholder( 128, '0' );
    std::map<std::string, std::string> vars;
    const auto source = [&]( const std::string& version, const std::string& key )
    {
        return updateSource( version, key, [&]( const char* name ) { return vars.count( name ) ? vars[name] : std::string(); } );
    };
    const std::map<std::string, std::string> all = {
        { "SLIDE_GUIDE_TEST_VERSION", "2026.1.2" }, { "SLIDE_GUIDE_TEST_UPDATE_URL", "http://127.0.0.1:1" }, { "SLIDE_GUIDE_TEST_UPDATE_KEY", testKey } };

    const auto released = [&]( const UpdateSource& s )
    {
        return s.enabled && s.why.empty() && s.version == "2026.12.27" && s.publicKey == builtIn && s.baseUrl == "https://github.com/tinetti/slide-guide-overlays/releases";
    };
    CHECK( released( source( "2026.12.27", builtIn ) ) );
    vars = all;
    CHECK( released( source( "2026.12.27", builtIn ) ) );  // a released app takes no other key, address or version
    UpdateSource s = source( "2026.12.27", placeholder );
    CHECK( !s.enabled && !s.why.empty() && s.version == "2026.12.27" && s.publicKey != testKey );

    s = source( "dev", builtIn );
    CHECK( s.enabled && s.version == "2026.1.2" && s.baseUrl == "http://127.0.0.1:1" && s.publicKey == testKey );
    CHECK( source( "dev", placeholder ).enabled );  // the built-in key doesn't matter then
    for( const auto& kv : all )
    {
        vars = all;
        vars.erase( kv.first );
        s = source( "dev", builtIn );
        CHECK( !s.enabled && !s.why.empty() && s.version == "dev" );
        vars = { kv };
        s = source( "dev", builtIn );
        CHECK( !s.enabled && !s.why.empty() && s.version == "dev" );
    }
    vars = all;
    vars["SLIDE_GUIDE_TEST_UPDATE_KEY"] = placeholder;
    CHECK( !source( "dev", builtIn ).enabled );
    vars = all;
    vars["SLIDE_GUIDE_TEST_VERSION"] = "2026.01.02";
    CHECK( !source( "dev", builtIn ).enabled );
    vars.clear();
    CHECK( !source( "dev", builtIn ).enabled );
    CHECK( !source( "2026.01.02", builtIn ).enabled && !source( "", builtIn ).enabled );

    CHECK( std::string( UPDATE_PUBLIC_KEY ).size() == 128 );
}

static void test_packet_version()
{
    // Sent whether driving or not
    for( const char* version : { "2026.12.27", "2026.12.27.1", "dev", "" } )
        for( bool driving : { true, false } )
        {
            Packet in = sample(), out;
            in.app = version;
            in.driving = driving;
            const std::string d = encodePacket( in, KEY );
            CHECK( decodeStr( d, KEY, out ) && out.app == version && out.driving == driving );
            CHECK( ( d.find( "\"app\"" ) != std::string::npos ) == !in.app.empty() );
        }

    Packet echo = sample(), out;
    echo.echo = true;
    echo.app = "2026.12.27";
    CHECK( encodePacket( echo, KEY ).find( "\"app\"" ) == std::string::npos );
    CHECK( decodeStr( signedBody( "{\"v\":1,\"echo\":true,\"name\":\"A\",\"seq\":5,\"app\":\"2026.12.27\"}" ), KEY, out ) && out.app.empty() );

    // Anything malformed counts as not sent, and the packet stays valid
    const auto with = [&]( const std::string& app )
    {
        out = Packet();
        return decodeStr( signedBody( "{\"v\":1,\"name\":\"A\",\"seq\":1" + app +
            ",\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
            ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}" ), KEY, out );
    };
    CHECK( with( ",\"app\":\"2026.12.27.1\"" ) && out.app == "2026.12.27.1" );
    CHECK( with( "" ) && out.app.empty() );
    const std::string tooLong = "\"" + std::string( 900, '1' ) + "\"";  // about as long as fits in a packet
    for( const std::string& bad : { std::string( "7" ), std::string( "2026.12" ), std::string( "null" ), std::string( "true" ), std::string( "{}" ), std::string( "[\"dev\"]" ),
                                    std::string( "\"\"" ), std::string( "\"2026.1\"" ), std::string( "\"DEV\"" ), std::string( "\"dev \"" ), std::string( "\"2026.12.27 \"" ),
                                    std::string( "\"2026.12.27\\u0000\"" ), std::string( "\"<b>\"" ), tooLong } )
        CHECK( with( ",\"app\":" + bad ) && out.app.empty() );
}

// Versions up to 2026.12.29 also sent layouts, and answers to them. They are dropped, as if they never came.
static void test_old_layout_packets()
{
    const std::string telemetry = ",\"slip\":{\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0,\"SteeringWheelAngle\":0}"
                                  ",\"geom\":{\"cg_to_front_axle_m\":1.3,\"cg_to_rear_axle_m\":1.4,\"steering_ratio\":14}}";
    PeerTable peers;
    Packet out;
    const auto hear = [&]( const std::string& body, double now )
    {
        return decodeStr( signedBody( body ), KEY, out ) && peerAccept( peers, out, now );
    };
    CHECK( hear( "{\"v\":1,\"name\":\"Austin\",\"seq\":8,\"driving\":true,\"app\":\"2026.12.29\",\"shares\":true" + telemetry, 100 ) );
    CHECK( out.name == "Austin" && out.seq == 8 && out.driving && out.app == "2026.12.29" && out.data.slip.vx == 1 );

    for( const char* body : { "{\"v\":1,\"name\":\"Austin\",\"seq\":9,\"ts\":0,\"share\":{\"id\":9,\"n\":\"Race\",\"s\":[2560,1440],\"k\":[[100,100,240,120,0,0,0,-0.6,0,0,0.3,0,\"A\"]]}}",
                              "{\"v\":1,\"name\":\"Austin\",\"seq\":10,\"ts\":0,\"got\":{\"from\":\"John\",\"id\":9}}",
                              "{\"v\":1,\"name\":\"Pauly\",\"seq\":10,\"ts\":0,\"got\":{\"from\":\"John\",\"id\":9}}" } )
    {
        CHECK( !hear( body, 105 ) );
        CHECK( out.name == "Austin" && out.seq == 8 && out.driving && out.app == "2026.12.29" && out.data.slip.vx == 1 );
    }
    CHECK( peers.size() == 1 && peers["Austin"].last.seq == 8 && peers["Austin"].lastSeen == 100 );

    // The flag in their telemetry changes nothing, whatever it is
    for( const char* flag : { "", ",\"shares\":true", ",\"shares\":5" } )
    {
        Packet p;
        CHECK( decodeStr( signedBody( std::string( "{\"v\":1,\"name\":\"Austin\",\"seq\":11,\"driving\":true" ) + flag + telemetry ), KEY, p ) );
        CHECK( encodePacket( p, KEY ) == signedBody( "{\"driving\":true,\"geom\":{\"cg_to_front_axle_m\":1.29999995,\"cg_to_rear_axle_m\":1.39999998,\"steering_ratio\":14},\"name\":\"Austin\",\"seq\":11,"
                                                     "\"slip\":{\"SteeringWheelAngle\":0,\"VelocityX\":1,\"VelocityY\":0,\"YawRate\":0},\"ts\":0,\"v\":1}" ) );
    }
}

static void test_outdated_peers()
{
    PeerTable peers;
    uint64_t seq = 0;
    const auto hear = [&]( const char* name, const char* version )
    {
        Packet p = sample();
        p.name = name;
        p.app = version;
        p.driving = false;
        p.seq = ++seq;
        CHECK( peerAccept( peers, p, (double)seq ) );
    };
    const auto outdated = [&]( const char* myName, const char* myVersion )
    {
        std::string text;
        for( const std::string& name : outdatedPeers( peers, myName, myVersion ) )
            text += name + " ";
        return text;
    };
    CHECK( outdated( "Me", "2026.12.27.10" ).empty() );

    hear( "Same", "2026.12.27.10" );
    hear( "Newer", "2026.12.28" );
    hear( "Older", "2026.12.27.9" );
    hear( "Day", "2026.12.27" );
    hear( "Dev", "dev" );
    hear( "Before", "" );       // a version from before this field
    hear( "Me", "2020.1.1" );   // another PC with my name, or from before I changed it
    CHECK( outdated( "Me", "2026.12.27.10" ) == "Before Day Older " );
    CHECK( outdated( "", "2026.12.27.10" ) == "Before Day Me Older " );     // my name isn't known yet
    CHECK( outdated( "Me", "2026.12.27" ) == "Before " );
    for( const char* unknown : { "dev", "", "2026.1" } )
        CHECK( outdated( "Me", unknown ).empty() );

    hear( "Older", "2026.12.27.10" );   // they updated
    CHECK( outdated( "Me", "2026.12.27.10" ) == "Before Day " );
}

// A new folder in %TEMP%, without a \ at the end
static std::wstring scratchFolder()
{
    wchar_t temp[MAX_PATH + 1] = {};
    GetTempPathW( MAX_PATH, temp );
    const std::wstring dir = std::wstring( temp ) + L"slide-guide-update-test-" + std::to_wstring( GetCurrentProcessId() );
    CHECK( CreateDirectoryW( dir.c_str(), NULL ) );
    return dir;
}

static void test_open_package()
{
    const std::wstring dir = scratchFolder(), path = dir + L"\\package";
    UpdateInfo info;
    info.size = 3;
    info.sha256 = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";  // of "abc", from FIPS 180

    std::string error = "x", detail = "x";
    writeBytes( path, "abc" );
    HANDLE h = openPackage( path, info, error, detail );
    CHECK( h != INVALID_HANDLE_VALUE && error.empty() );

    // It can be read, which starting it needs, but neither changed nor replaced
    const auto open = [&]( DWORD access )
    {
        const HANDLE other = CreateFileW( path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL );
        if( other != INVALID_HANDLE_VALUE )
            CloseHandle( other );
        return other != INVALID_HANDLE_VALUE;
    };
    CHECK( open( GENERIC_READ | GENERIC_EXECUTE ) && !open( GENERIC_WRITE ) && !open( DELETE ) );
    CHECK( !DeleteFileW( path.c_str() ) && !MoveFileW( path.c_str(), ( path + L"2" ).c_str() ) && !MoveFileW( dir.c_str(), ( dir + L"2" ).c_str() ) );
    DWORD flags = 0;
    CHECK( GetHandleInformation( h, &flags ) && !( flags & HANDLE_FLAG_INHERIT ) );
    CloseHandle( h );

    const auto rejects = [&]( const char* why )
    {
        std::string e;
        const HANDLE bad = openPackage( path, info, e, detail );
        if( bad != INVALID_HANDLE_VALUE )
            CloseHandle( bad );
        if( e.find( why ) == std::string::npos )
            printf( "expected '%s', got '%s'\n", why, e.c_str() );
        return bad == INVALID_HANDLE_VALUE && e.find( why ) != std::string::npos;
    };
    for( const char* bad : { "abd", "ab", "abcd", "" } )
    {
        writeBytes( path, bad );
        CHECK( rejects( "damaged" ) );
        CHECK( detail == ( strlen( bad ) == 3 ? "its checksum is wrong" : "it has " + std::to_string( strlen( bad ) ) + " bytes, not 3" ) );
    }
    writeBytes( path, "abc" );
    info.size = 4;
    CHECK( rejects( "damaged" ) );
    info.size = 3;
    info.sha256.clear();
    CHECK( rejects( "damaged" ) );
    info.sha256 = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";

    // Somebody still writes to it
    h = CreateFileW( path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    CHECK( h != INVALID_HANDLE_VALUE && rejects( "could not start (error 32)" ) );
    CloseHandle( h );
    CHECK( DeleteFileW( path.c_str() ) && rejects( "antivirus" ) );  // as if it had been removed

    // More than one piece
    const std::string large( 200000, 'a' );
    uint8_t hash[32];
    CHECK( BCRYPT_SUCCESS( BCryptHash( BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)large.data(), (ULONG)large.size(), hash, sizeof(hash) ) ) );
    info.size = large.size();
    info.sha256.clear();
    for( const uint8_t b : hash )
    {
        char two[3];
        sprintf( two, "%02x", b );
        info.sha256 += two;
    }
    writeBytes( path, large );
    h = openPackage( path, info, error, detail );
    CHECK( h != INVALID_HANDLE_VALUE && error.empty() );
    CloseHandle( h );
    writeBytes( path, large.substr( 1 ) + "b" );
    CHECK( rejects( "damaged" ) );
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( dir.c_str() ) );
}

static void test_update_state()
{
    // A start deletes what an earlier update left, also when it doesn't check
    const std::wstring dir = scratchFolder(), package = dir + L"\\SlideGuideOverlays.msi";
    writeBytes( package, "old" );
    writeBytes( dir + L"\\slide-guide-updater.exe", "old" );
    CHECK( exists( package ) );
    Updater off( dir );
    UpdateSource nowhere;
    nowhere.why = "this is a dev build";
    off.start( nowhere, true );
    CHECK( !exists( package ) && !exists( dir ) );
    off.tick();
    CHECK( off.state().status == "none" && off.state().version.empty() );
    CHECK( !off.install( "" ) && !off.install( "2026.12.28" ) && !off.startPackage( false ) && off.state().status == "none" );  // nothing to install

    // A check that the user asks for always gets an answer
    CHECK( off.state().checks == 0 && off.check() && off.state().checks == 1 && off.state().status == "unchecked" );
    CHECK( off.state().error == "can't check for updates: this is a dev build" && off.state().version.empty() );
    off.tick();
    CHECK( off.check() && off.state().checks == 2 && !off.install( "" ) );

    // Not beside config.json, whose folder is watched
    const std::wstring folder = updateFolder(), end = L"\\SlideGuideOverlays\\update";
    CHECK( folder.size() > end.size() && folder.substr( folder.size() - end.size() ) == end && folder.find( L"\\Local\\" ) != std::wstring::npos );

    PanelState s;
    s.version = "2026.12.27";
    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() && v.contains( "version" ) && v.contains( "update" ) );
    if( !v.contains( "version" ) || !v.contains( "update" ) )
        return;
    CHECK( v.get( "version" ).get<std::string>() == "2026.12.27" );
    CHECK( v.get( "update" ).get( "status" ).get<std::string>() == "none" && v.get( "update" ).get( "version" ).get<std::string>().empty() );
    s.update.status = "available";
    s.update.version = "2026.12.28";
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() );
    CHECK( v.get( "update" ).get( "status" ).get<std::string>() == "available" && v.get( "update" ).get( "version" ).get<std::string>() == "2026.12.28" );
    s.update.checks = 3;
    s.update.percent = 45;
    s.update.error = "it's \"damaged\"";
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() );
    CHECK( v.get( "update" ).get( "checks" ).get<double>() == 3 );
    CHECK( v.get( "update" ).get( "percent" ).get<double>() == 45 && v.get( "update" ).get( "error" ).get<std::string>() == s.update.error );
}

static void test_window_size()
{
    const auto text = []( WindowSize s ) { return std::to_string( s.w ) + "x" + std::to_string( s.h ); };
    const auto size = [&]( WindowSize saved, int workW, int workH, int dpi ) { return text( panelClientSize( saved, workW, workH, dpi ) ); };
    const WindowSize none = { 0, 0 };
    CHECK( size( none, 2560, 1400, 96 ) == "960x1000" );
    CHECK( size( none, 3840, 2100, 144 ) == "1440x1500" );
    CHECK( size( none, 3840, 2100, 192 ) == "1920x2000" );
    CHECK( size( { 700, 801 }, 3840, 2100, 96 ) == "700x801" );
    CHECK( size( { 700, 801 }, 3840, 2100, 144 ) == "1050x1202" );
    CHECK( size( { 700, 801 }, 3840, 2100, 192 ) == "1400x1602" );
    // Each side is cut to the screen by itself
    CHECK( size( none, 1920, 990, 96 ) == "960x990" && size( none, 900, 1400, 96 ) == "900x1000" );
    CHECK( size( none, 1920, 990, 144 ) == "1440x990" );
    CHECK( size( { 5000, 5000 }, 1920, 990, 96 ) == "1920x990" && size( { 10000, 10000 }, 3840, 2100, 480 ) == "3840x2100" );
    // Smaller than the smallest, and a screen that is smaller still
    CHECK( size( { 100, 100 }, 1920, 990, 96 ) == "560x600" && size( { 100, 800 }, 1920, 990, 144 ) == "840x990" );
    CHECK( size( { 100, 100 }, 500, 400, 96 ) == "500x400" && size( none, 1000, 700, 192 ) == "1000x700" );
    // Half a size, or numbers that can't be one
    for( const WindowSize damaged : { WindowSize{ 700, 0 }, WindowSize{ 0, 700 }, WindowSize{ -700, 700 }, WindowSize{ 99, 700 }, WindowSize{ 700, 10001 } } )
        CHECK( size( damaged, 2560, 1400, 96 ) == "960x1000" );

    // A side that wasn't dragged keeps what is saved, also if the screen cut it
    CHECK( text( panelResized( none, { 960, 990 }, { 700, 990 }, 96 ) ) == "700x1000" );
    CHECK( text( panelResized( { 700, 1000 }, { 700, 990 }, { 700, 650 }, 96 ) ) == "700x650" );
    CHECK( text( panelResized( none, { 1440, 1500 }, { 1051, 1200 }, 144 ) ) == "701x800" );
    CHECK( text( panelResized( { 700, 801 }, { 700, 801 }, { 700, 801 }, 96 ) ) == "700x801" );
    // Saved and shown again it is the same number of pixels, give or take one
    for( const int dpi : { 96, 120, 144, 168, 192 } )
        for( int w = 1200; w < 1300; ++w )
            CHECK( abs( panelClientSize( panelResized( none, { 1, 1 }, { w, w }, dpi ), 9999, 9999, dpi ).w - w ) <= 1 );

    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"windowSize\",\"w\":960,\"h\":1000}", c ) && c.type == PanelCommand::WindowSize && c.width == 960 && c.height == 1000 );
    CHECK( parsePanelCommand( "{\"cmd\":\"windowSize\",\"w\":100,\"h\":10000}", c ) && c.width == 100 && c.height == 10000 );
    for( const char* bad : { "", ",\"w\":960", ",\"h\":1000", ",\"w\":99,\"h\":1000", ",\"w\":960,\"h\":10001", ",\"w\":960.5,\"h\":1000", ",\"w\":\"960\",\"h\":1000", ",\"w\":-960,\"h\":1000" } )
        CHECK( !parsePanelCommand( std::string( "{\"cmd\":\"windowSize\"" ) + bad + "}", c ) );
}

static void test_clock()
{
    const std::string name = "Local\\SlideGuideTestClock-unit-" + std::to_string( GetCurrentProcessId() );
    CHECK( testClockName( "dev", name ) == name );
    CHECK( testClockName( "dev", "" ).empty() );
    for( const char* version : { "2026.12.27", "2026.12.27.1", "" } )   // a release never takes it
        CHECK( testClockName( version, name ).empty() );

    const auto ahead = []( double seconds )     // of real time
    {
        const auto real = []() { return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch() ).count(); };
        const double before = real(), now = clock_sec(), after = real();
        return now >= before + seconds - 1e-6 && now <= after + seconds + 1e-6;
    };
    const auto isReal = [&]()
    {
        clock_latch();
        const bool ok = ahead( 0 ) && !clock_skipping();
        clock_done();
        return ok;
    };
    CHECK( isReal() );
    CHECK( clock_open( "" ) && isReal() );
    CHECK( !clock_open( name ) && isReal() );   // there is no such memory

    CHECK( sizeof(TestClockShared) == 24 );     // as the smoke tests write it
    HANDLE map = CreateFileMappingA( INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(TestClockShared), name.c_str() );
    TestClockShared* shared = map ? (TestClockShared*)MapViewOfFile( map, FILE_MAP_WRITE, 0, 0, sizeof(TestClockShared) ) : NULL;
    CHECK( shared != NULL );
    if( !shared )
        return;
    CHECK( clock_open( name ) && isReal() );
    CHECK( shared->seen == 0 && shared->frames == 1 );

    // Nothing changes within a loop
    shared->offsetUs = 20000000;
    shared->step = 7;
    shared->skipping = 1;
    CHECK( ahead( 0 ) && !clock_skipping() );
    clock_latch();
    CHECK( ahead( 20 ) && clock_skipping() );
    shared->offsetUs = 21500000;
    shared->step = 8;
    shared->skipping = 0;
    CHECK( ahead( 20 ) && clock_skipping() );
    clock_done();
    CHECK( shared->seen == 7 && shared->frames == 1 );  // the step it has done, not the newer one, and nothing was drawn

    // The end of a skip, with a new step and without one
    clock_latch();
    CHECK( ahead( 21.5 ) && !clock_skipping() );
    clock_done();
    CHECK( shared->seen == 8 && shared->frames == 2 );
    shared->skipping = 1;
    clock_latch();
    CHECK( clock_skipping() );
    shared->skipping = 0;
    clock_latch();
    CHECK( !clock_skipping() );
    clock_done();
    CHECK( shared->seen == 8 && shared->frames == 3 );

    // An app that starts again goes on with the same offset
    CHECK( clock_open( name ) );
    clock_latch();
    CHECK( ahead( 21.5 ) );

    // Closed, also by a name that isn't there
    shared->skipping = 1;
    clock_latch();
    CHECK( !clock_open( name + "-gone" ) && isReal() );
    CHECK( clock_open( name ) );
    clock_latch();
    CHECK( clock_open( "" ) && isReal() );
    CHECK( shared->seen == 8 && shared->frames == 3 );
    UnmapViewOfFile( shared );
    CloseHandle( map );
}

// ---- Recorded sessions ----

static SessionInfo sessionInfo( int session, const std::string& track = "spa gp", const std::string& car = "gt3" )
{
    SessionInfo info;
    info.track = track;
    info.car = car;
    info.trackName = "Spa (GP)";
    info.carName = "J\xc3\xb6rg GT3";
    info.session = session;
    info.started = 1766900000;
    info.geom.cgToFront = 1.1f;
    info.geom.cgToRear = 1.2f;
    info.geom.steeringRatio = 13;
    return info;
}

// Another one for every i, 1/60 s apart
static SessionSample sessionSample( int i )
{
    SessionSample s;
    s.t = 100 + i / 60.0;
    s.pos = makeLapPos( i % 5000 / 5000.0, "spa gp", 0, i % 7 == 0 );
    s.pos.incidents = i % 5 - 1;
    s.row.slip.vx = 40 + sinf( (float)i );
    s.row.slip.vy = 3 * cosf( (float)i );
    s.row.slip.yawRate = sinf( i * 0.1f );
    s.row.slip.steer = -2 * sinf( i * 0.2f );
    s.row.gear = i % 17 == 0 ? GEAR_UNKNOWN : i % 8 - 1;
    s.row.extra = i % 11 != 0;
    s.row.throttle = i % 101 / 100.0f;
    s.row.brake = 1 - s.row.throttle;
    s.row.lat = 15 * sinf( i * 0.3f );
    s.row.lon = -12 * cosf( i * 0.3f );
    s.sessionNum = 2;
    return s;
}

static bool sameSample( const SessionSample& a, const SessionSample& b )
{
    // Within half a step
    const auto close = []( float x, float y, float scale ) { return fabsf( x - y ) <= 0.5f / scale + 1e-5f; };
    return fabs( a.t - b.t ) < 0.00051 && a.pos.valid && b.pos.valid && a.pos.pct == b.pos.pct && a.pos.onPit == b.pos.onPit && a.pos.incidents == b.pos.incidents &&
           close( a.row.slip.vx, b.row.slip.vx, 250 ) && close( a.row.slip.vy, b.row.slip.vy, 250 ) && close( a.row.slip.yawRate, b.row.slip.yawRate, 2000 ) &&
           close( a.row.slip.steer, b.row.slip.steer, 2000 ) && close( a.row.throttle, b.row.throttle, 30000 ) && close( a.row.brake, b.row.brake, 30000 ) &&
           close( a.row.lat, b.row.lat, 250 ) && close( a.row.lon, b.row.lon, 250 ) &&
           a.row.gear == b.row.gear && a.row.extra == b.row.extra && a.sessionNum == b.sessionNum;
}

static SessionBatch sessionBatch( const std::wstring& folder, const SessionInfo& info, const std::vector<SessionSample>& samples, int part = 0 )
{
    SessionBatch b;
    b.folder = folder;
    b.part = part;
    b.info = info;
    for( const SessionSample& s : samples )
        CHECK( sessionRecord( s, b.records ) );
    return b;
}

static std::vector<SessionSample> sessionSamples( int from, int n )
{
    std::vector<SessionSample> all;
    for( int i = from; i < from + n; ++i )
        all.push_back( sessionSample( i ) );
    return all;
}

static std::wstring sessionFolder()
{
    return testFolder() + L"-sessions";
}

static std::vector<std::wstring> filesIn( const std::wstring& folder )
{
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW d;
    const HANDLE h = FindFirstFileW( ( folder + L"\\*" ).c_str(), &d );
    if( h == INVALID_HANDLE_VALUE )
        return names;
    do
        if( !( d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
            names.push_back( d.cFileName );
    while( FindNextFileW( h, &d ) );
    FindClose( h );
    std::sort( names.begin(), names.end() );
    return names;
}

static void removeFolder( const std::wstring& folder )
{
    for( const std::wstring& name : filesIn( folder ) )
        CHECK( DeleteFileW( ( folder + L"\\" + name ).c_str() ) );
    CHECK( RemoveDirectoryW( folder.c_str() ) );
}

// As if it was last written to at this minute
static void setWritten( const std::wstring& path, int minute )
{
    const HANDLE f = CreateFileW( path.c_str(), FILE_WRITE_ATTRIBUTES, 0, NULL, OPEN_EXISTING, 0, NULL );
    CHECK( f != INVALID_HANDLE_VALUE );
    const uint64_t t = 133500000000000000ull + minute * 600000000ull;
    const FILETIME written = { (DWORD)t, (DWORD)( t >> 32 ) };
    CHECK( SetFileTime( f, NULL, NULL, &written ) );
    CloseHandle( f );
}

static size_t samplesIn( const std::wstring& path )
{
    SessionInfo info;
    std::vector<SessionSample> samples;
    return sessionRead( path, info, samples ) ? samples.size() : (size_t)-1;
}

static void test_session_format()
{
    const std::wstring folder = sessionFolder();
    for( const int n : { 0, 1, 10000 } )
    {
        const std::vector<SessionSample> in = sessionSamples( 0, n );
        SessionWriter w;
        CHECK( w.write( sessionBatch( folder, sessionInfo( 7 ), in ), 0 ) );
        w.release();
        SessionInfo info;
        std::vector<SessionSample> out( 3 );
        CHECK( sessionRead( w.path(), info, out ) && out.size() == in.size() );
        CHECK( info.track == "spa gp" && info.car == "gt3" && info.trackName == "Spa (GP)" && info.carName == "J\xc3\xb6rg GT3" );
        CHECK( info.session == 7 && info.started == 1766900000 && info.geom.cgToFront == 1.1f && info.geom.cgToRear == 1.2f && info.geom.steeringRatio == 13 );
        int same = 0;
        for( size_t i = 0; i < in.size() && i < out.size(); ++i )
            same += sameSample( in[i], out[i] ) && out[i].pos.track == "spa gp" && out[i].pos.car == "gt3";
        CHECK( same == n );
        const std::wstring name = w.path().substr( folder.size() + 1 );  // 2025-12-28_05-33-20__spa_gp__gt3.sgsession, in local time
        CHECK( name.size() == 42 && name.substr( 19 ) == L"__spa_gp__gt3.sgsession" && name[4] == L'-' && name[10] == L'_' );
        CHECK( DeleteFileW( w.path().c_str() ) );
    }

    // Extreme values are cut to what fits, and what isn't known stays unknown
    SessionSample s = sessionSample( 1 ), back;
    s.row.slip.vx = 1e9f;
    s.row.slip.vy = -1e9f;
    s.row.throttle = 1;
    s.row.gear = 99;
    s.pos.incidents = 100000;
    s.sessionNum = 1000;
    s.pos.pct = nextafterf( 1, 0 );
    SessionSample unknown = sessionSample( 2 );
    unknown.pos.incidents = -5;
    unknown.sessionNum = -1;
    std::wstring path;
    {
        SessionWriter w;
        CHECK( w.write( sessionBatch( folder, sessionInfo( 7 ), { s, unknown } ), 0 ) );
        path = w.path();
    }
    SessionInfo info;
    std::vector<SessionSample> out;
    CHECK( sessionRead( path, info, out ) && out.size() == 2 );
    if( out.size() == 2 )
    {
        CHECK( fabsf( out[0].row.slip.vx - 131.068f ) < 0.001f && fabsf( out[0].row.slip.vy + 131.068f ) < 0.001f && out[0].row.throttle == 1 );
        CHECK( out[0].row.gear == GEAR_UNKNOWN && out[0].pos.incidents == 32767 && out[0].sessionNum == 63 && out[0].pos.pct == nextafterf( 1, 0 ) );
        CHECK( out[1].pos.incidents == -1 && out[1].sessionNum == 0 );
    }
    CHECK( DeleteFileW( path.c_str() ) );

    // Nothing is written of a sample without a position, or that isn't numbers
    std::string record;
    s = sessionSample( 1 );
    CHECK( sessionRecord( s, record ) && record.size() == SESSION_RECORD );
    s.pos.valid = false;
    CHECK( !sessionRecord( s, record ) );
    for( const float bad : { (float)NAN, (float)INFINITY } )
    {
        s = sessionSample( 1 );
        s.row.lat = bad;
        CHECK( !sessionRecord( s, record ) );
        s = sessionSample( 1 );
        s.t = bad;
        CHECK( !sessionRecord( s, record ) );
    }
    s = sessionSample( 1 );
    s.t = -1;
    CHECK( !sessionRecord( s, record ) && record.size() == SESSION_RECORD );

    // The longest names; the ones to show are cut between two characters
    SessionInfo longest = sessionInfo( 7, std::string( 64, 't' ), std::string( 128, 'c' ) );
    longest.trackName = std::string( 127, 'x' ) + "\xc3\xb6";
    {
        SessionWriter w;
        CHECK( w.write( sessionBatch( folder, longest, sessionSamples( 0, 1 ) ), 0 ) );
        path = w.path();
    }
    CHECK( sessionRead( path, info, out ) && info.car == longest.car && info.trackName == std::string( 127, 'x' ) && out.size() == 1 );
    CHECK( DeleteFileW( path.c_str() ) );
    removeFolder( folder );
}

static void test_session_cut()
{
    const std::wstring folder = sessionFolder(), path = folder + L"\\cut.sgsession";
    SessionWriter w;
    CHECK( w.write( sessionBatch( folder, sessionInfo( 7 ), sessionSamples( 0, 3 ) ), 0 ) );
    w.release();
    const std::string good = readBytes( w.path() );
    const size_t head = good.size() - 3 * SESSION_RECORD;
    CHECK( DeleteFileW( w.path().c_str() ) );

    SessionInfo info;
    std::vector<SessionSample> out;
    for( size_t n = 0; n < head; ++n )
    {
        writeBytes( path, good.substr( 0, n ) );
        CHECK( !sessionRead( path, info, out ) && info.track.empty() && out.empty() );
        CHECK( sessionsLatest( folder ).empty() );
    }
    for( size_t n = head; n <= good.size(); ++n )
    {
        writeBytes( path, good.substr( 0, n ) );
        CHECK( samplesIn( path ) == ( n - head ) / SESSION_RECORD );
    }
    // Going on after any cut in the last two samples: everything whole is there, before and after it
    for( size_t n = head + SESSION_RECORD; n <= good.size(); ++n )
    {
        writeBytes( path, good.substr( 0, n ) );
        SessionWriter next;
        CHECK( next.write( sessionBatch( folder, sessionInfo( 7 ), sessionSamples( 10, 2 ) ), 0 ) && next.path() == path );
        next.release();
        const size_t whole = ( n - head ) / SESSION_RECORD;
        CHECK( sessionRead( path, info, out ) && out.size() == whole + 2 && sameSample( out[whole], sessionSample( 10 ) ) && sameSample( out[whole + 1], sessionSample( 11 ) ) );
    }

    // A damaged head, and a damaged sample between good ones
    for( const size_t at : { 0, 3 } )
    {
        std::string bad = good;
        bad[at] ^= 0x40;
        writeBytes( path, bad );
        CHECK( !sessionRead( path, info, out ) );
    }
    std::string bad = good;
    memset( &bad[head + SESSION_RECORD + 4], 0xff, 4 );     // the position isn't a number
    writeBytes( path, bad );
    CHECK( samplesIn( path ) == 2 );
    // Zeros at the end, as a power loss can leave them, also when the session goes on after them
    writeBytes( path, good + std::string( 2 * SESSION_RECORD, '\0' ) );
    CHECK( samplesIn( path ) == 3 );
    {
        SessionWriter next;
        CHECK( next.write( sessionBatch( folder, sessionInfo( 7 ), sessionSamples( 10, 2 ) ), 0 ) && next.path() == path );
    }
    CHECK( samplesIn( path ) == 5 );
    CHECK( samplesIn( folder + L"\\none.sgsession" ) == (size_t)-1 );
    removeFolder( folder );
}

static void test_session_time()
{
    const std::wstring folder = sessionFolder();
    std::vector<SessionSample> in = sessionSamples( 0, 300 );
    // Active Reset: the position jumps back while the time goes on
    for( int i = 0; i < 100; ++i )
        in[200 + i].pos.pct = in[i].pos.pct;
    SessionWriter w;
    CHECK( w.write( sessionBatch( folder, sessionInfo( 7 ), in ), 0 ) );
    SessionInfo info;
    std::vector<SessionSample> out;
    CHECK( sessionRead( w.path(), info, out ) && out.size() == 300 );   // also while it is open
    int same = 0;
    for( size_t i = 0; i < out.size(); ++i )
        same += sameSample( in[i], out[i] );
    CHECK( same == 300 );

    // The next part of the session, with another time that starts again, then the same part with less time, as after a restart
    std::vector<SessionSample> race = sessionSamples( 0, 10 ), again = sessionSamples( 5, 10 ), later = sessionSamples( 60000, 10 );
    for( auto* part : { &race, &again } )
        for( SessionSample& s : *part )
            s.sessionNum = 3;
    for( const auto* part : { &race, &again, &later } )     // later: part 2 once more, with more time
        CHECK( w.write( sessionBatch( folder, sessionInfo( 7 ), *part ), 0 ) );
    CHECK( sessionRead( w.path(), info, out ) && out.size() == 330 );
    for( size_t i = 1; i < out.size(); ++i )
        CHECK( i == 300 || i == 310 || i == 320 ? out[i].t - out[i - 1].t >= 10 - 1e-6 : out[i].t > out[i - 1].t && out[i].t - out[i - 1].t < 0.02 );
    w.release();
    removeFolder( folder );
}

static void test_session_which_file()
{
    const std::wstring folder = sessionFolder();
    CHECK( sessionToContinue( folder, sessionInfo( 7 ) ).empty() && sessionsLatest( folder ).empty() );    // no folder
    // One file for each of these
    const SessionInfo infos[] = { sessionInfo( 7 ), sessionInfo( 8 ), sessionInfo( 7, "monza" ), sessionInfo( 7, "spa gp", "gt4" ), sessionInfo( 7, "spa_gp" ) };
    std::vector<std::wstring> paths;
    SessionWriter w;
    for( const SessionInfo& info : infos )
    {
        CHECK( w.write( sessionBatch( folder, info, sessionSamples( 0, 2 ) ), 0 ) );
        paths.push_back( w.path() );
    }
    CHECK( filesIn( folder ).size() == 5 );
    // Back to the first one, then as after a restart of the app
    CHECK( w.write( sessionBatch( folder, infos[0], sessionSamples( 10, 2 ) ), 0 ) && w.path() == paths[0] );
    CHECK( sessionsLatest( folder ) == paths[0] );
    w.release();
    for( int i = 0; i < 5; ++i )
    {
        SessionWriter next;
        CHECK( next.write( sessionBatch( folder, infos[i], sessionSamples( 20, 2 ) ), 0 ) && next.path() == paths[i] );
    }
    CHECK( samplesIn( paths[0] ) == 6 && samplesIn( paths[4] ) == 4 && filesIn( folder ).size() == 5 );
    for( int i = 0; i < 5; ++i )
        setWritten( paths[i], i == 1 ? 9 : i );
    CHECK( sessionsLatest( folder ) == paths[1] );

    // Of two for the same session, the newest. Never a damaged one.
    const std::wstring copy = folder + L"\\copy.sgsession";
    CHECK( CopyFileW( paths[0].c_str(), copy.c_str(), TRUE ) );
    setWritten( copy, 20 );
    CHECK( sessionToContinue( folder, infos[0] ) == copy );
    setWritten( paths[0], 21 );
    CHECK( sessionToContinue( folder, infos[0] ) == paths[0] );
    writeBytes( copy, "SGS1" );
    CHECK( sessionToContinue( folder, infos[0] ) == paths[0] && sessionToContinue( folder, sessionInfo( 9 ) ).empty() );

    // Without a number: a new file for every connection and every start of the app, also in the same second
    const size_t before = filesIn( folder ).size();
    const SessionInfo offline = sessionInfo( 0 );
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 0, 2 ), 1 ), 0 ) );
    const std::wstring first = w.path();
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 2, 2 ), 1 ), 0 ) && w.path() == first );
    w.release();
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 4, 2 ), 1 ), 0 ) && w.path() == first && samplesIn( first ) == 6 );
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 6, 2 ), 2 ), 0 ) && w.path() != first );
    SessionWriter restarted;
    CHECK( restarted.write( sessionBatch( folder, offline, sessionSamples( 8, 2 ), 1 ), 0 ) && restarted.path() != first && restarted.path() != w.path() );
    CHECK( filesIn( folder ).size() == before + 3 && sessionToContinue( folder, offline ).empty() );
    restarted.release();

    // A file that was deleted meanwhile starts again
    w.release();
    CHECK( DeleteFileW( w.path().c_str() ) );
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 0, 3 ), 2 ), 0 ) && samplesIn( w.path() ) == 3 );
    w.release();
    removeFolder( folder );
}

// A drive letter for a folder, which can go away like a drive that is unplugged
class SubstDrive
{
public:
    explicit SubstDrive( const std::wstring& folder ) : m_folder( folder )
    {
        for( wchar_t c = L'Z'; c > L'C' && m_name.empty(); --c )
            if( !( GetLogicalDrives() & 1 << ( c - L'A' ) ) )
                m_name = std::wstring( 1, c ) + L":";
    }
    ~SubstDrive() { unplug(); }
    SubstDrive( const SubstDrive& ) = delete;
    SubstDrive& operator=( const SubstDrive& ) = delete;

    bool plug()
    {
        return !m_name.empty() && !m_there && ( m_there = DefineDosDeviceW( 0, m_name.c_str(), m_folder.c_str() ) != 0 );
    }
    bool unplug()
    {
        if( !m_there || !DefineDosDeviceW( DDD_REMOVE_DEFINITION | DDD_EXACT_MATCH_ON_REMOVE, m_name.c_str(), m_folder.c_str() ) )
            return false;
        m_there = false;
        return true;
    }
    const std::wstring& name() const { return m_name; }

private:
    std::wstring m_folder, m_name;
    bool         m_there = false;
};

static void test_session_lost_drive()
{
    const std::wstring root = sessionFolder();
    CHECK( CreateDirectoryW( root.c_str(), NULL ) );
    SubstDrive drive( root );
    CHECK( drive.plug() );
    const std::wstring folder = drive.name() + L"\\sessions";
    const SessionInfo offline = sessionInfo( 0 );   // without a number nothing else finds its file again
    SessionWriter w;
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 0, 2 ) ), 0 ) );
    const std::wstring path = w.path();
    w.release();

    // Without the drive Windows gives the same error as without the folder
    CHECK( drive.unplug() );
    CHECK( GetFileAttributesW( path.c_str() ) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_PATH_NOT_FOUND );
    for( int i = 0; i < 2; ++i )
        CHECK( !w.write( sessionBatch( folder, offline, sessionSamples( 2, 2 ) ), 0 ) && w.path() == path );
    CHECK( drive.plug() );
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 2, 2 ) ), 0 ) && w.path() == path );
    CHECK( samplesIn( path ) == 4 && filesIn( folder ).size() == 1 );

    // A folder that was deleted starts again
    w.release();
    removeFolder( folder );
    CHECK( w.write( sessionBatch( folder, offline, sessionSamples( 4, 3 ) ), 0 ) && samplesIn( w.path() ) == 3 );
    w.release();
    removeFolder( folder );
    CHECK( drive.unplug() );
    removeFolder( root );
}

static void test_session_limit()
{
    const std::wstring folder = sessionFolder();
    CHECK( sessionsTrimBytes( folder, 1, L"" ) == 0 );      // no folder
    std::vector<std::wstring> paths;
    int64_t size = 0;
    for( int i = 0; i < 4; ++i )
    {
        SessionWriter w;
        CHECK( w.write( sessionBatch( folder, sessionInfo( 10 + i ), sessionSamples( 0, 100 ) ), 0 ) );
        paths.push_back( w.path() );
        w.release();
        size = (int64_t)readBytes( w.path() ).size();
    }
    for( int i = 0; i < 4; ++i )
        setWritten( paths[i], i );
    // Not sessions: a foreign one, another extension, a longer one, and one in a folder
    const std::wstring others[] = { folder + L"\\foreign.sgsession", folder + L"\\notes.txt", folder + L"\\old.sgsession2" };
    const std::wstring inner = folder + L"\\inner.sgsession", hidden = inner + L"\\a.sgsession";
    writeBytes( others[0], std::string( 5000, 'x' ) );
    writeBytes( others[1], std::string( 5000, 'x' ) );
    CHECK( CopyFileW( paths[0].c_str(), others[2].c_str(), TRUE ) && CreateDirectoryW( inner.c_str(), NULL ) && CopyFileW( paths[0].c_str(), hidden.c_str(), TRUE ) );
    for( const std::wstring& other : others )
        setWritten( other, -100 );

    CHECK( sessionsTrimBytes( folder, 0, L"" ) == 4 * size );
    CHECK( sessionsTrimBytes( folder, 4 * size, L"" ) == 4 * size && exists( paths[0] ) );      // exactly at the limit
    CHECK( sessionsTrimBytes( folder, 4 * size - 1, L"" ) == 3 * size && !exists( paths[0] ) && exists( paths[1] ) );
    CHECK( sessionsTrimBytes( folder, 2 * size, paths[1] ) == 2 * size && exists( paths[1] ) && !exists( paths[2] ) && exists( paths[3] ) );  // the oldest is the current one
    CHECK( sessionsTrimBytes( folder, 1, paths[1] ) == size && exists( paths[1] ) && !exists( paths[3] ) );     // it alone is over the limit
    for( const std::wstring& other : others )
        CHECK( exists( other ) );
    CHECK( exists( hidden ) );
    CHECK( sessionsTrimBytes( others[1], 1, L"" ) == 0 && exists( others[1] ) );      // a path that is a file
    CHECK( DeleteFileW( hidden.c_str() ) && RemoveDirectoryW( inner.c_str() ) );
    removeFolder( folder );
}

// The writer itself keeps to the limit
static void test_session_writer_limit()
{
    const std::wstring folder = sessionFolder();
    std::vector<std::wstring> paths;
    int64_t size = 0;
    for( int i = 0; i < 3; ++i )
    {
        SessionWriter old;
        CHECK( old.write( sessionBatch( folder, sessionInfo( 10 + i ), sessionSamples( 0, 100 ) ), 0 ) );
        paths.push_back( old.path() );
        size = old.used() / ( i + 1 );
    }
    for( int i = 0; i < 3; ++i )
        setWritten( paths[i], i );

    // When it opens a file
    SessionWriter w( 40 * SESSION_RECORD );
    const auto write = [&]( int from, int n, int64_t maxBytes ) { return w.write( sessionBatch( folder, sessionInfo( 20 ), sessionSamples( from, n ) ), maxBytes ); };
    CHECK( write( 0, 100, 3 * size ) && w.used() == 3 * size );
    CHECK( !exists( paths[0] ) && exists( paths[1] ) && exists( paths[2] ) && exists( w.path() ) );
    // Not before it has grown enough, then again
    CHECK( write( 100, 20, 3 * size ) && exists( paths[1] ) && w.used() == 3 * size + 20 * (int64_t)SESSION_RECORD );
    CHECK( write( 120, 20, 3 * size ) && !exists( paths[1] ) && exists( paths[2] ) && w.used() == 2 * size + 40 * (int64_t)SESSION_RECORD );
    // At once with another limit. The file that is being written stays, although it is the oldest now and over the limit alone.
    setWritten( paths[2], 50000000 );
    CHECK( write( 140, 1, 1 ) && !exists( paths[2] ) && samplesIn( w.path() ) == 141 && w.used() == size + 41 * (int64_t)SESSION_RECORD );
    CHECK( write( 141, 1, 1 ) && samplesIn( w.path() ) == 142 );
    w.release();
    for( const std::wstring& path : paths )
        DeleteFileW( path.c_str() );    // if a check failed
    removeFolder( folder );
}

static bool waitFor( const std::function<bool()>& test, double seconds )
{
    for( const ULONGLONG end = GetTickCount64() + (ULONGLONG)( seconds * 1000 ); !test(); Sleep( 10 ) )
        if( GetTickCount64() > end )
            return false;
    return true;
}

static void test_session_recorder()
{
    const std::wstring folder = sessionFolder(), other = folder + L"-2";
    SessionSettings s;
    CHECK( !s.on && s.maxGb == 2 );
    s.folder = folder;

    // Off, which is the default
    {
        SessionRecorder r;
        r.add( sessionInfo( 7 ), sessionSample( 0 ) );
        r.configure( s );
        for( const SessionSample& sample : sessionSamples( 0, 10 ) )
            r.add( sessionInfo( 7 ), sample );
        CHECK( r.waiting() == 0 && r.error().empty() );
        r.shutdown( 5000 );
        CHECK( !exists( folder ) );
    }

    // On, to another folder, and off
    s.on = true;
    SessionRecorder r;
    r.configure( s );
    for( int i = 0; i < 10; ++i )
        r.add( sessionInfo( 7 ), sessionSample( i ) );
    s.folder = other;
    r.configure( s );
    for( int i = 10; i < 30; ++i )
        r.add( sessionInfo( 7 ), sessionSample( i ) );
    s.on = false;
    r.configure( s );
    for( int i = 30; i < 40; ++i )
        r.add( sessionInfo( 7 ), sessionSample( i ) );
    CHECK( waitFor( [&]() { return r.used() > 0; }, 5 ) && r.waiting() == 0 && r.error().empty() );
    CHECK( samplesIn( sessionsLatest( folder ) ) == 10 && samplesIn( sessionsLatest( other ) ) == 20 );
    CHECK( r.used() == (int64_t)readBytes( sessionsLatest( other ) ).size() );
    // Off: it lets go of the file
    CHECK( waitFor( [&]() { return MoveFileW( sessionsLatest( other ).c_str(), ( other + L"\\a.sgsession" ).c_str() ) != 0; }, 5 ) );

    // The rest is written at the end, to the same file for a session with a number, and to one per connection without
    s.on = true;
    r.configure( s );
    r.add( sessionInfo( 7 ), sessionSample( 50 ) );
    r.newPart();
    r.add( sessionInfo( 7 ), sessionSample( 51 ) );
    r.add( sessionInfo( 0 ), sessionSample( 52 ) );
    r.newPart();
    r.add( sessionInfo( 0 ), sessionSample( 53 ) );
    r.shutdown( 5000 );
    CHECK( samplesIn( other + L"\\a.sgsession" ) == 22 && filesIn( other ).size() == 3 );
    removeFolder( folder );
    removeFolder( other );
}

static void test_session_no_folder()
{
    const std::wstring blocked = sessionFolder(), good = blocked + L"-2";
    writeBytes( blocked, "a file, not a folder" );
    SessionSettings s;
    s.on = true;
    s.folder = blocked;
    SessionRecorder r;
    r.configure( s );
    for( int i = 0; i < SESSION_QUEUE + 100; ++i )
        r.add( sessionInfo( 7 ), sessionSample( i ) );
    CHECK( r.waiting() == SESSION_QUEUE );
    CHECK( waitFor( [&]() { return !r.error().empty(); }, 5 ) && r.error() == "The folder for sessions can't be written" );
    CHECK( waitFor( [&]() { return r.waiting() == SESSION_QUEUE; }, 5 ) );
    r.add( sessionInfo( 7 ), sessionSample( SESSION_QUEUE + 100 ) );
    CHECK( r.waiting() == SESSION_QUEUE );

    // It is there again: the last five minutes are in the file
    CHECK( DeleteFileW( blocked.c_str() ) );
    r.shutdown( 5000 );
    SessionInfo info;
    std::vector<SessionSample> out;
    CHECK( sessionRead( sessionsLatest( blocked ), info, out ) && out.size() == (size_t)SESSION_QUEUE );
    CHECK( !out.empty() && sameSample( out[0], sessionSample( 101 ) ) && sameSample( out.back(), sessionSample( SESSION_QUEUE + 100 ) ) );
    removeFolder( blocked );

    // Another folder: the error goes, and nothing meant for the old one ends up in it
    writeBytes( blocked, "a file, not a folder" );
    s.folder = blocked;
    r.configure( s );
    r.add( sessionInfo( 7 ), sessionSample( 0 ) );
    CHECK( waitFor( [&]() { return !r.error().empty(); }, 5 ) );
    s.folder = good;
    r.configure( s );
    r.add( sessionInfo( 7 ), sessionSample( 1 ) );
    CHECK( waitFor( [&]() { return r.error().empty() && r.waiting() == 0; }, 5 ) );
    r.shutdown( 5000 );
    CHECK( samplesIn( sessionsLatest( good ) ) == 1 && readBytes( blocked ) == "a file, not a folder" );
    CHECK( DeleteFileW( blocked.c_str() ) );
    removeFolder( good );
}

static void test_session_settings()
{
    const auto load = []( const std::string& general )
    {
        std::ofstream( "config.json" ) << "{\"General\":{" << general << "}}";
        CHECK( g_cfg.load() );
        return sessions_settings();
    };
    const SessionSettings none = load( "" );
    CHECK( !none.on && none.maxGb == 2 && none.folder.size() > 28 && none.folder.substr( none.folder.size() - 28 ) == L"\\SlideGuideOverlays\\sessions" );
    const SessionSettings all = load( "\"record_sessions\":true,\"sessions_folder\":\"D:\\\\J\xc3\xb6rg\",\"sessions_max_gb\":50" );
    CHECK( all.on && all.maxGb == 50 && all.folder == L"D:\\J\x00f6rg" );
    CHECK( load( "\"sessions_max_gb\":0" ).maxGb == 0 && load( "\"sessions_max_gb\":10000" ).maxGb == 10000 );
    for( const char* bad : { "-1", "10001", "2.5", "\"50\"", "true", "null", "[5]" } )
        CHECK( load( std::string( "\"sessions_max_gb\":" ) + bad ).maxGb == 2 );
    const SessionSettings wrong = load( "\"record_sessions\":1,\"sessions_folder\":7" );
    CHECK( !wrong.on && wrong.folder == none.folder );
    load( "" );
}

static void test_session_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( "{\"cmd\":\"recordSessions\",\"on\":true}", c ) && c.type == PanelCommand::RecordSessions && c.on );
    CHECK( parsePanelCommand( "{\"cmd\":\"recordSessions\",\"on\":false}", c ) && c.type == PanelCommand::RecordSessions && !c.on );
    for( const int gb : { 0, 2, 1000, 10000 } )
        CHECK( parsePanelCommand( "{\"cmd\":\"sessionsMaxGb\",\"value\":" + std::to_string( gb ) + "}", c ) && c.type == PanelCommand::SessionsMaxGb && c.maxGb == gb );
    CHECK( parsePanelCommand( "{\"cmd\":\"pickSessionsFolder\"}", c ) && c.type == PanelCommand::PickSessionsFolder );
    CHECK( parsePanelCommand( "{\"cmd\":\"sessionsFolderDefault\"}", c ) && c.type == PanelCommand::SessionsFolderDefault );
    for( const char* bad : { "{\"cmd\":\"recordSessions\"}", "{\"cmd\":\"recordSessions\",\"on\":1}", "{\"cmd\":\"sessionsMaxGb\"}", "{\"cmd\":\"sessionsMaxGb\",\"value\":-1}",
                             "{\"cmd\":\"sessionsMaxGb\",\"value\":10001}", "{\"cmd\":\"sessionsMaxGb\",\"value\":2.5}", "{\"cmd\":\"sessionsMaxGb\",\"value\":\"2\"}" } )
        CHECK( !parsePanelCommand( bad, c ) );

    PanelState s;
    s.sessions.on = true;
    s.sessions.folder = "D:\\J\xc3\xb6rg";
    s.sessions.maxGb = 0;
    s.sessions.usedMb = 153;
    s.sessions.error = "No \"x\"";
    picojson::value v;
    CHECK( picojson::parse( v, panelStateJson( s ) ).empty() && v.contains( "sessions" ) );
    const picojson::value sessions = v.get( "sessions" );
    CHECK( sessions.get( "on" ).get<bool>() && sessions.get( "folder" ).get<std::string>() == s.sessions.folder && sessions.get( "maxGb" ).get<double>() == 0 );
    CHECK( sessions.get( "usedMb" ).get<double>() == 153 && sessions.get( "error" ).get<std::string>() == s.sessions.error && sessions.get<picojson::object>().size() == 5 );
}

// ---- Corners of the reference and the user's times in them ----

// Part of a made-up lap at 40 m/s
struct Section { double seconds; float throttle, brake = 0, yawRate = 0; };

static Lap sectionLap( const std::vector<Section>& sections )
{
    double total = 0;
    for( const Section& s : sections )
        total += s.seconds;
    std::vector<Piece> pieces;
    for( const Section& s : sections )
        pieces.push_back( { s.seconds / total, s.seconds, s.throttle } );
    Lap lap = pieceLap( pieces );
    size_t k = 0;
    double from = 0;
    for( int i = 0; i < LAP_BINS; ++i )
    {
        while( k + 1 < sections.size() && (double)i / LAP_BINS >= from + pieces[k].length - 1e-9 )
            from += pieces[k++].length;
        RowData d;
        lap.trace.getBin( i, d );
        d.slip.vx = 40;
        d.slip.yawRate = sections[k].yawRate;
        d.brake = sections[k].brake;
        lap.trace.setBin( i, d );
    }
    return lap;
}

static CornerRules cornerRules( int full, int off, int border )
{
    CornerRules r;
    r.fullMs = full;
    r.offMs = off;
    r.borderM = border;
    return r;
}

static bool near2( int a, double b ) { return fabs( a - b ) <= 2; }

// Three corners of 3 s with 2 s of straight between them and 3 s across the line: 16 s, so 500 bins a second.
// The lifts are at 1, 6 and 11 s.
static std::vector<Section> threeSections()
{
    return { { 1, 1 }, { 0.4, 0, 0, 0.4f }, { 0.6, 0, 1, 0.4f }, { 2, 0.5f, 0, 0.4f }, { 2, 1 }, { 1, 0, 0.5f, -0.4f }, { 2, 0.5f, 0, -0.4f }, { 2, 1 },
             { 3, 0.8f, 0, 0.4f }, { 2, 1 } };
}

static void test_full_throttle_stretches()
{
    std::vector<double> at;
    for( int i = 0; i <= LAP_BINS; ++i )
        at.push_back( i / 400.0 );      // 20 s
    const auto find = [&]( const std::vector<std::pair<double, double>>& lifts, bool around )
    {
        std::vector<bool> full( LAP_BINS, true );
        for( const auto& l : lifts )
            std::fill( full.begin() + (int)( l.first * 400 ), full.begin() + (int)( l.second * 400 ), false );
        std::string out;
        for( const Stretch& s : fullThrottleStretches( full, at, 0.3, 1, around ) )
            out += std::to_string( s.first ) + "-" + std::to_string( s.end ) + " ";
        return out;
    };
    CHECK( find( { { 4, 8 }, { 12, 16 } }, false ) == "0-1600 3200-4800 6400-8000 " );
    CHECK( find( { { 4, 8 }, { 12, 16 } }, true ) == "3200-4800 6400-9600 " );
    // A lift across the line is one lift, but two for the optimum laps, which are too short here
    CHECK( find( { { 0, 0.2 }, { 8, 12 }, { 19.8, 20 } }, false ) == "0-3200 4800-8000 " );
    CHECK( find( { { 0, 0.2 }, { 8, 12 }, { 19.8, 20 } }, true ) == "4800-7920 8080-11200 " );
    // A short lift at the line belongs to the straight
    CHECK( find( { { 0, 0.1 }, { 8, 12 }, { 19.9, 20 } }, true ) == "4800-11200 " );
    CHECK( find( {}, true ).empty() && find( { { 0, 20 } }, true ).empty() && find( { { 5, 5.2 } }, true ).empty() );
}

static void test_find_corners()
{
    const CornerRules normal;
    CHECK( normal.fullMs == 1000 && normal.offMs == 300 && normal.borderM == 30 );
    const Lap lap = sectionLap( threeSections() );
    std::vector<Corner> c = findCorners( lap, normal );
    CHECK( c.size() == 3 );
    if( c.size() == 3 )
        for( int i = 0; i < 3; ++i )    // 30 m are 0.75 s
            CHECK( near2( c[i].lift, 500 + 2500 * i ) && near2( c[i].start, 500 + 2500 * i - 375 ) );

    // Without times, they come from the speed, which is the same everywhere here
    const std::vector<Corner> estimated = findCorners( withoutTimes( lap ), normal );
    CHECK( estimated.size() == 3 );
    for( size_t i = 0; i < estimated.size() && i < c.size(); ++i )
        CHECK( near2( estimated[i].start, c[i].start ) && estimated[i].lift == c[i].lift && estimated[i].turn == c[i].turn );

    // Each rule just below and above its limit
    CHECK( findCorners( lap, cornerRules( 1990, 300, 30 ) ).size() == 3 && findCorners( lap, cornerRules( 2010, 300, 30 ) ).size() == 1 );
    CHECK( findCorners( lap, cornerRules( 2990, 300, 30 ) ).size() == 1 );      // the straight across the line is one
    CHECK( findCorners( lap, cornerRules( 3010, 300, 30 ) ).empty() );
    CHECK( findCorners( lap, cornerRules( 1000, 2000, 30 ) ).size() == 3 );
    const std::vector<Section> kink = { { 5, 1 }, { 0.5, 0 }, { 5, 1 }, { 5, 0 }, { 0.5, 1 } };
    CHECK( findCorners( sectionLap( kink ), cornerRules( 1000, 490, 30 ) ).size() == 2 );
    c = findCorners( sectionLap( kink ), cornerRules( 1000, 510, 30 ) );
    CHECK( c.size() == 1 && near2( c[0].lift, 10.5 / 16 * LAP_BINS ) );
    c = findCorners( lap, cornerRules( 1000, 300, 0 ) );
    CHECK( c.size() == 3 && c[0].start == c[0].lift && c[2].start == c[2].lift );
    c = findCorners( lap, cornerRules( 1000, 300, 60 ) );       // 1.5 s, over the line
    CHECK( c.size() == 3 && near2( c[0].start, LAP_BINS - 250 ) && near2( c[1].start, 3000 - 750 ) );
    c = findCorners( lap, cornerRules( 1000, 300, 200 ) );      // not before the straight, which begins 2 s before the line
    CHECK( c.size() == 3 && near2( c[0].start, LAP_BINS - 1000 ) && near2( c[1].start, 2000 ) && near2( c[2].start, 4500 ) );

    // A lift exactly at the line
    c = findCorners( sectionLap( { { 3, 0 }, { 5, 1 }, { 4, 0 }, { 4, 1 } } ), normal );
    CHECK( c.size() == 2 && c[0].lift == 0 && near2( c[0].start, LAP_BINS - 375 ) && near2( c[1].lift, 4000 ) );
    // One lift, also across the line
    c = findCorners( sectionLap( { { 1, 0 }, { 14, 1 }, { 1, 0 } } ), normal );
    CHECK( c.size() == 1 && near2( c[0].lift, 7500 ) && near2( c[0].start, 7500 - 375 ) );
    c = findCorners( sectionLap( { { 0.2, 0 }, { 15.6, 1 }, { 0.2, 0 } } ), normal );
    CHECK( c.size() == 1 && near2( c[0].lift, 7900 ) );
    c = findCorners( sectionLap( { { 0.1, 0 }, { 7, 1 }, { 1.8, 0 }, { 7, 1 }, { 0.1, 0 } } ), normal );
    CHECK( c.size() == 1 && near2( c[0].lift, 3550 ) );

    // None, and many
    CHECK( findCorners( sectionLap( { { 16, 1 } } ), normal ).empty() && findCorners( sectionLap( { { 16, 0.94f } } ), normal ).empty() && findCorners( Lap(), normal ).empty() );
    std::vector<Section> many;
    for( int i = 0; i < 40; ++i )
        many.insert( many.end(), { { 2, 1 }, { 2, 0, 1, i % 2 ? 1.0f : -1.0f } } );
    c = findCorners( sectionLap( many ), normal );
    CHECK( c.size() == 40 );
    for( size_t i = 0; i < c.size(); ++i )
        CHECK( near2( c[i].lift, 100 + 200.0 * i ) && c[i].turn == ( i % 2 ? 1 : -1 ) && c[i].brake == c[i].lift );

    // Positions that aren't known: in a straight no lift, and in a corner no blip
    Lap gaps = lap;
    gaps.trace.clear();
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        lap.trace.getBin( i, d );
        if( !( i >= 2100 && i < 2300 ) && !( i >= 3500 && i < 3600 ) && i >= 60 && i < 7950 )
            gaps.trace.setBin( i, d );
    }
    CHECK( findCorners( gaps, normal ).size() == 3 );
}

static void test_corner_details()
{
    const CornerRules normal;
    std::vector<Corner> c = findCorners( sectionLap( threeSections() ), normal );
    CHECK( c.size() == 3 );
    if( c.size() == 3 )
    {
        CHECK( near2( c[0].brake, 700 ) && near2( c[1].brake, 3000 ) && c[2].brake == -1 );     // 0.4 s after the lift, at it, never
        CHECK( c[0].turn == 1 && c[1].turn == -1 && c[2].turn == 1 );
    }
    // One corner in 16 s, with this after 5 s
    const auto corner = [&]( std::vector<Section> parts )
    {
        double rest = 11;
        for( const Section& s : parts )
            rest -= s.seconds;
        parts.insert( parts.begin(), { 5, 1 } );
        parts.push_back( { rest, 1 } );
        const std::vector<Corner> found = findCorners( sectionLap( parts ), normal );
        CHECK( found.size() == 1 );
        return found.size() == 1 ? found[0] : Corner{ -9, -9, -9, -9 };
    };
    // Too short or too weak to be braking, then long enough
    CHECK( near2( corner( { { 1, 0 }, { 0.08, 0, 1 }, { 1, 0, 0.04f }, { 0.12, 0, 0.06f }, { 1, 0 } } ).brake, 2500 + 1040 ) );
    CHECK( corner( { { 1, 0 }, { 0.08, 0, 1 }, { 1, 0, 0.04f } } ).brake == -1 );
    // Braking that begins before the lift, with the time before it counting too
    std::vector<Section> early = { { 4.5, 1 }, { 0.5, 1, 0.3f }, { 0.05, 0, 0.3f }, { 2, 0 }, { 8.95, 1 } };
    c = findCorners( sectionLap( early ), normal );
    CHECK( c.size() == 1 && near2( c[0].brake, 2250 ) && near2( c[0].lift, 2500 ) );
    // But not if it had ended by then
    early = { { 4.5, 1 }, { 0.4, 1, 0.3f }, { 0.1, 1 }, { 1, 0 }, { 1, 0, 0.3f }, { 9, 1 } };
    c = findCorners( sectionLap( early ), normal );
    CHECK( c.size() == 1 && near2( c[0].brake, 3000 ) );
    // Not before the straight, and over the line
    early = { { 0.2, 1, 0.3f }, { 2, 0, 0.3f }, { 4, 1 }, { 2, 0, 0.3f }, { 7.8, 1, 0.3f } };
    c = findCorners( sectionLap( early ), normal );
    CHECK( c.size() == 2 && near2( c[0].lift, 100 ) && near2( c[0].brake, 4100 ) );
    early = { { 0.2, 1, 0.3f }, { 2, 0, 0.3f }, { 13.4, 1 }, { 0.4, 1, 0.3f } };
    c = findCorners( sectionLap( early ), normal );
    CHECK( c.size() == 1 && near2( c[0].lift, 100 ) && near2( c[0].brake, LAP_BINS - 200 ) );

    // A chicane goes the way of its first part. 0.2 rad/s are 11.5 degrees in a second.
    CHECK( corner( { { 1, 0, 0, 0.2f }, { 3, 0, 0, -0.5f } } ).turn == 1 && corner( { { 1, 0, 0, -0.2f }, { 3, 0, 0, 0.5f } } ).turn == -1 );
    CHECK( corner( { { 0.5, 0, 0, 0.2f }, { 3, 0, 0, -0.5f } } ).turn == -1 );  // 5.7 degrees are only a wiggle
    // A slight one: 2.3 degrees, and 1.7
    CHECK( corner( { { 1, 0, 0, -0.04f } } ).turn == -1 && corner( { { 1, 0, 0, 0.03f } } ).turn == 0 );
}

static void test_drove_on()
{
    CHECK( droveOn( 0.5f, 0.501f, 0.02 ) && droveOn( 0.5f, 0.5f, 0.02 ) && droveOn( 0.9995f, 0.0005f, 0.02 ) && droveOn( 0.5f, 0.53f, 0.24 ) );
    CHECK( !droveOn( 0.5f, 0.499f, 0.02 ) && !droveOn( 0.5f, 0.501f, 0 ) && !droveOn( 0.5f, 0.501f, -1 ) && !droveOn( 0.5f, 0.501f, 0.26 ) && !droveOn( 0.5f, 0.51f, 0.02 ) );
}

// Drives at a constant speed, a lap in `lap` seconds, and gives each sample to `add`
struct TestDriver
{
    std::function<void( const LapPos&, double )> add;
    double t = 100, place = 0.5, lap = 20, hz = 60;
    int    incidents = 0;

    void sample()
    {
        LapPos p;
        p.valid = true;
        p.track = "spa";
        p.pct = std::min( (float)( place - floor( place ) ), 0.99999f );
        p.incidents = incidents;
        add( p, t );
    }
    void drive( double seconds )
    {
        for( const double end = t + seconds; t < end - 1e-6; )
        {
            t += 1 / hz;
            place += 1 / hz / lap;
            sample();
        }
    }
    void driveTo( double to ) { drive( ( to - place ) * lap ); }
    // As in John's recordings: from one sample to the next, while the time goes on
    void reset( double to )
    {
        t += 1 / hz;
        place = to;
        sample();
    }
};

static bool isTime( float a, double b ) { return fabs( a - b ) < 0.003; }

static void test_drive_history()
{
    for( const double hz : { 60, 30 } )
    {
        DriveHistory h;
        TestDriver car;
        car.hz = hz;
        car.add = [&]( const LapPos& p, double t ) { h.add( p, t ); h.add( p, t ); };   // the main loop can be faster than iRacing's data
        CHECK( h.passes( 1000, 2000 ).empty() && isnan( h.since( 1000 ) ) );
        car.sample();
        car.driveTo( 1.5 );
        CHECK( h.passes( 4100, 5000 ).size() == 1 && isTime( h.passes( 4100, 5000 )[0].time, 900 / 400.0 ) );
        CHECK( h.passes( 5000, 1000 ).size() == 1 && isTime( h.passes( 5000, 1000 )[0].time, 10 ) );    // over the line
        CHECK( h.passes( 5000, 0 ).size() == 1 && isTime( h.passes( 5000, 0 )[0].time, 7.5 ) );
        CHECK( h.passes( 0, 1000 ).size() == 1 && isTime( h.passes( 0, 1000 )[0].time, 2.5 ) );
        CHECK( h.passes( 3000, 5000 ).empty() && h.passes( 3000, 3000 ).empty() );
        CHECK( isTime( h.since( 1000 ), 7.5 ) && isTime( h.since( 5000 ), 17.5 ) );
        car.lap = 25;
        car.driveTo( 2.6 );
        CHECK( h.passes( 4100, 4100 ).size() == 2 && h.passes( 1000, 1000 ).size() == 1 );      // whole laps
        const std::vector<Pass> two = h.passes( 1000, 2000 );
        CHECK( two.size() == 2 && isTime( two[0].time, 3.125 ) && isTime( two[1].time, 2.5 ) && two[0].end > two[1].end );
        CHECK( h.passes( 1000, 1000 )[0].time > 22 );

        // A corner from 2000 to 3000 three times, without finishing a lap
        h.clear();
        car.lap = 20;
        car.place = 0.2;
        car.sample();
        for( int i = 0; i < 3; ++i )
        {
            car.lap = 20 + 4 * i;
            car.driveTo( 0.4 );
            car.reset( 0.2 );
        }
        std::vector<Pass> three = h.passes( 2000, 3000 );
        CHECK( three.size() == 3 );
        for( size_t i = 0; i < three.size(); ++i )
            CHECK( isTime( three[i].time, ( 28 - 4.0 * i ) / 8 ) && three[i].clean );
        // Reset in the corner: neither the part before nor the one after counts
        car.driveTo( 0.3 );
        car.reset( 0.28 );
        CHECK( isnan( h.since( 2000 ) ) );
        car.driveTo( 0.4 );
        CHECK( h.passes( 2000, 3000 ).size() == 3 && isnan( h.since( 2000 ) ) && !isnan( h.since( 3000 ) ) );
        // Forward past the corner
        car.reset( 0.2 );
        car.driveTo( 0.3 );
        car.reset( 0.7 );
        car.driveTo( 0.8 );
        CHECK( h.passes( 2000, 3000 ).size() == 3 );
        // Back over the line, and forward over it
        car.reset( 1.95 );
        car.driveTo( 2.3 );
        CHECK( h.passes( 7800, 1000 ).size() == 1 );
        car.reset( 2.95 );
        car.driveTo( 3.01 );
        car.reset( 2.95 );
        car.driveTo( 3.02 );
        CHECK( h.passes( 7800, 1000 ).size() == 1 && h.passes( 7800, 100 ).size() == 2 );

        // Time that goes back, a gap, not driving, pit road
        const size_t before = h.passes( 2000, 3000 ).size();
        const std::function<void()> breaks[] = { [&]() { car.t -= 50; }, [&]() { car.t += 1; }, [&]() { h.interrupt(); }, [&]()
        {
            LapPos p;
            p.valid = true;
            p.pct = 0.31f;
            p.onPit = true;
            h.add( p, car.t + 0.01 );
        }, [&]() { h.add( LapPos(), car.t + 0.01 ); } };
        for( const auto& stop : breaks )
        {
            car.reset( 0.2 );
            car.driveTo( 0.31 );
            stop();
            car.driveTo( 0.4 );
            CHECK( h.passes( 2000, 3000 ).size() == before && isnan( h.since( 2000 ) ) );
        }
        h.interrupt();
        CHECK( isnan( h.since( 3000 ) ) );
    }
}

static void test_drive_incidents()
{
    DriveHistory h;
    TestDriver car;
    car.add = [&]( const LapPos& p, double t ) { h.add( p, t ); };
    // Whether the pass from 2000 to 3000 (2.5 s) is clean, after driving on for `after` seconds
    const auto clean = [&]( const std::function<void()>& before, const std::function<void()>& in, const std::function<void()>& after )
    {
        car.reset( 0.2 );
        before();
        car.driveTo( 0.3 );
        in();
        car.driveTo( 0.3752 );
        after();
        const std::vector<Pass> p = h.passes( 2000, 3000 );
        CHECK( !p.empty() );
        return !p.empty() && p[0].clean;
    };
    const auto nothing = []() {};
    const auto hit = [&]() { car.incidents++; };
    const auto on = [&]( double s ) { return [&car, s]() { car.drive( s ); }; };
    car.sample();
    CHECK( !clean( nothing, nothing, on( 2.4 ) ) && clean( nothing, nothing, on( 2.6 ) ) );     // not known yet
    CHECK( clean( hit, nothing, on( 3 ) ) && !clean( nothing, hit, on( 3 ) ) );
    CHECK( !clean( nothing, nothing, [&]() { car.drive( 2 ); hit(); car.drive( 2 ); } ) );
    CHECK( clean( nothing, nothing, [&]() { car.drive( 3 ); hit(); car.drive( 2 ); } ) );
    CHECK( !clean( nothing, [&]() { car.incidents = 0; }, on( 3 ) ) );     // a count that goes down is another one too
    // The wait ends at a reset. An incident with it, or 0.03 s after it as iRacing does, is no longer from the pass that counts.
    CHECK( clean( nothing, nothing, [&]() { car.drive( 0.5 ); car.reset( 0.2 ); } ) );
    CHECK( clean( nothing, nothing, [&]() { car.drive( 0.5 ); hit(); car.reset( 0.2 ); } ) );
    CHECK( clean( nothing, nothing, [&]() { car.drive( 0.5 ); car.reset( 0.2 ); car.sample(); hit(); car.drive( 0.5 ); } ) );
    CHECK( !clean( nothing, nothing, [&]() { car.drive( 0.5 ); hit(); car.drive( 0.1 ); car.reset( 0.2 ); } ) );
    CHECK( clean( nothing, nothing, [&]() { h.interrupt(); } ) );
    // A count that isn't known
    CHECK( !clean( [&]() { car.incidents = -1; }, nothing, on( 3 ) ) );
    car.incidents = 7;
    CHECK( clean( nothing, nothing, on( 3 ) ) );

    // Over the line, with the incident in the next lap
    car.reset( 0.9 );
    car.drive( 3 );
    CHECK( h.passes( 7400, 7900 ).size() >= 1 && !h.passes( 7400, 7900 )[0].clean );
    hit();
    car.drive( 3 );
    CHECK( !h.passes( 7400, 7900 )[0].clean && !h.passes( 7900, 200 )[0].clean && !h.passes( 1000, 1200 )[0].clean );
    car.drive( 3 );
    CHECK( h.passes( 1200, 1400 )[0].clean );
}

static void test_drive_pieces()
{
    DriveHistory h;
    TestDriver car;
    car.add = [&]( const LapPos& p, double t ) { h.add( p, t ); };
    car.sample();
    for( int i = 0; i < 501; ++i )
    {
        car.lap = i == 0 ? 10 : 20;     // the first is the quickest
        car.reset( 0.2 );
        car.drive( 0.2 );
    }
    CHECK( h.passes( 1610, 1650 ).size() == 500 && isTime( h.passes( 1610, 1650 )[499].time, 0.1 ) );
    // Rolling back and forth takes no room
    for( int i = 0; i < 2000; ++i )
        car.reset( 0.5 - i * 0.00005 );
    CHECK( h.passes( 1610, 1650 ).size() == 499 );
}

static std::string timesText( const CornerBoard& b )
{
    std::string out;
    for( size_t i = 0; i < b.corners().size(); ++i )
    {
        const CornerTimes t = b.times( (int)i );
        for( const float v : { t.ref, t.best, t.last } )
        {
            char s[32];
            snprintf( s, sizeof(s), "%.2f ", v );
            out += isnan( v ) ? "- " : s;
        }
        out += "| ";
    }
    return out;
}

// The reference takes 16 s: corners start at 0.25, 5.25 and 10.25 s, which are bins 125, 2625 and 5125
static void test_corner_board()
{
    const Lap lap = sectionLap( threeSections() );
    CornerBoard b;
    CHECK( b.corners().empty() && !b.hasTimes() && b.current() == -1 && b.pass() == -1 && isnan( b.delta( -1 ) ) && isnan( b.delta( 0 ) ) );
    TestDriver car;
    car.lap = 16;
    car.place = 0.9;
    car.add = [&]( const LapPos& p, double t ) { b.setReference( &lap, 1, CornerRules() ); b.add( p, t ); b.add( p, t ); };
    car.sample();
    CHECK( b.corners().size() == 3 && b.hasTimes() && b.current() == 2 && b.pass() >= 0 && isnan( b.delta( b.pass() ) ) );
    CHECK( timesText( b ) == "5.00 - - | 5.00 - - | 6.00 - - | " );
    const int first = b.pass();
    car.driveTo( 1.01 );
    CHECK( b.current() == 2 && b.pass() == first );     // on over the line
    car.driveTo( 1.1 );
    CHECK( b.cornerOf( first ) == 2 && b.cornerOf( first + 1 ) == 0 && b.cornerOf( first + 2 ) == -1 && b.cornerOf( -1 ) == -1 );
    CHECK( b.current() == 0 && b.pass() == first + 1 && isnan( b.delta( first ) ) && fabs( b.delta( first + 1 ) ) < 0.003 );

    // Slower by a quarter: 0.25 s for each second of the reference
    car.driveTo( 1.0157 );
    car.lap = 20;
    car.driveTo( 1.2 );
    const float live = b.delta( first + 1 );
    CHECK( live > 0.3f && live < 0.5f );
    car.driveTo( 1.4 );
    const float final0 = b.delta( first + 1 );
    CHECK( b.current() == 1 && final0 > live && fabs( final0 - ( b.times( 0 ).last - 5 ) ) < 0.003 );
    car.driveTo( 1.64 );
    CHECK( b.current() == 1 && fabs( b.delta( b.pass() ) - 1.25 ) < 0.02 );
    // To the end of the lap and on: the last corner goes over the line
    car.driveTo( 2.1 );
    CHECK( b.current() == 0 && isTime( b.times( 1 ).last, 6.25 ) && isTime( b.times( 2 ).last, 7.5 ) && b.delta( first + 1 ) == final0 );
    CHECK( isnan( b.times( 2 ).best ) && isTime( b.times( 1 ).best, 6.25 ) );       // the last one isn't clean yet
    car.driveTo( 2.15 );
    CHECK( isTime( b.times( 2 ).best, 7.5 ) );

    // Active Reset in the corner: its difference stays, and what comes after it has none
    const int broken = b.pass();
    const float stayed = b.delta( broken );
    CHECK( stayed > 0 );
    car.reset( 2.1 );
    CHECK( b.current() == 0 && b.pass() == broken + 1 && b.delta( broken ) == stayed && isnan( b.delta( broken + 1 ) ) );
    car.driveTo( 2.4 );
    CHECK( isnan( b.delta( broken + 1 ) ) && b.delta( broken ) == stayed && b.current() == 1 );

    // The second corner again and again, faster each time; one with an incident is only the last one
    for( int i = 0; i < 3; ++i )
    {
        car.reset( 2.3 );
        car.lap = 16 - 0.8 * i;
        if( i == 2 )
            car.incidents++;
        car.driveTo( 2.5 );
        car.incidents += i == 2;
        car.driveTo( 2.65 );
        CHECK( isTime( b.times( 1 ).last, 5 - 0.25 * i ) && fabs( b.delta( b.pass() - 1 ) + 0.25 * i ) < 0.004 );
    }
    car.reset( 2.3 );
    CHECK( isTime( b.times( 1 ).best, 4.75 ) && isTime( b.times( 1 ).last, 4.5 ) );

    // Pit road, and not driving
    LapPos pit;
    pit.valid = pit.onPit = true;
    pit.pct = 0.3f;
    b.add( pit, car.t + 0.01 );
    CHECK( b.current() == -1 && b.pass() == -1 );
    car.reset( 2.3 );
    CHECK( b.current() == 0 );
    b.add( LapPos(), car.t + 0.01 );
    CHECK( b.current() == -1 && b.pass() == -1 && isTime( b.times( 1 ).best, 4.75 ) );

    // Another session, car or track starts again
    for( int i = 0; i < 4; ++i )
    {
        b.setSession( i == 3 ? "monza" : "spa", i >= 2 ? "gt3" : "gt4", i >= 1 ? 7 : 6 );
        CHECK( timesText( b ) == "5.00 - - | 5.00 - - | 6.00 - - | " );
        car.reset( 2.3 );
        car.driveTo( 2.7 );
        b.setSession( i == 3 ? "monza" : "spa", i >= 2 ? "gt3" : "gt4", i >= 1 ? 7 : 6 );
        CHECK( !isnan( b.times( 1 ).last ) );
    }
    b.clear();
    CHECK( timesText( b ) == "5.00 - - | 5.00 - - | 6.00 - - | " && b.pass() == -1 );
}

static void test_corner_board_reference()
{
    const Lap lap = sectionLap( threeSections() );
    const Lap* shown = NULL;
    unsigned version = 0;
    CornerRules rules;
    CornerBoard b;
    TestDriver car;
    car.lap = 16;
    car.place = 0.9;
    car.add = [&]( const LapPos& p, double t ) { b.setReference( shown, version, rules ); b.add( p, t ); };
    car.sample();
    car.driveTo( 2.1 );
    CHECK( b.corners().empty() && b.current() == -1 && b.pass() == -1 );
    // What was driven before there was a reference counts, also what isn't clean yet by then
    shown = &lap;
    version = 1;
    car.driveTo( 2.12 );
    CHECK( b.current() == 0 && isTime( b.times( 0 ).best, 5 ) && isTime( b.times( 1 ).best, 5 ) && isTime( b.times( 2 ).last, 6 ) && isnan( b.times( 2 ).best ) );
    CHECK( fabs( b.delta( b.pass() ) ) < 0.003 );
    car.driveTo( 2.2 );
    CHECK( isTime( b.times( 2 ).best, 6 ) );

    // Another reference, with other corners: one from 7.25 s on, for the whole lap
    const Lap one = sectionLap( { { 8, 1 }, { 4, 0 }, { 4, 1 } } );
    const int before = b.pass();
    const float stays = b.delta( before );
    shown = &one;
    version = 2;
    car.driveTo( 2.6 );
    CHECK( b.corners().size() == 1 && b.pass() > before && b.delta( before ) == stays && isTime( b.times( 0 ).ref, 16 ) && isTime( b.times( 0 ).last, 16 ) );
    const int whole = b.pass();
    car.driveTo( 3.6 );
    CHECK( b.pass() == whole + 1 && fabs( b.delta( whole ) ) < 0.004 && isTime( b.times( 0 ).last, 16 ) );

    // The rules
    shown = &lap;
    version = 3;
    car.drive( 0.1 );
    CHECK( b.corners().size() == 3 );
    rules.fullMs = 2500;
    car.drive( 0.1 );
    CHECK( b.corners().size() == 1 );
    rules = CornerRules();
    rules.borderM = 0;
    car.drive( 0.1 );
    CHECK( b.corners().size() == 3 && b.corners()[0].start == b.corners()[0].lift );
    rules = CornerRules();
    car.drive( 0.1 );

    // An optimum that gets better while it is shown: its times change, the corners and the pass don't
    Lap better = lap;
    for( float& at : better.at )
        at *= 0.9f;
    better.time *= 0.9f;
    const std::vector<Corner> corners = b.corners();
    const int pass = b.pass();
    shown = &better;
    car.drive( 0.1 );
    CHECK( b.pass() == pass && b.corners().size() == corners.size() && b.corners()[1].start == corners[1].start );
    CHECK( isTime( b.times( 0 ).ref, 4.5 ) && isTime( b.times( 2 ).ref, 5.4 ) && isTime( b.times( 0 ).best, 5 ) && b.delta( pass ) > 0 );

    // Another track with the same version
    Lap other = one;
    other.track = "monza";
    shown = &other;
    car.drive( 0.1 );
    CHECK( b.corners().size() == 1 );

    // Without times there are corners and the user's times, but none of the reference
    const Lap old = withoutTimes( lap );
    shown = &old;
    version = 4;
    car.drive( 0.1 );
    CHECK( b.corners().size() == 3 && !b.hasTimes() && isnan( b.times( 1 ).ref ) && isTime( b.times( 1 ).best, 5 ) && isnan( b.delta( b.pass() ) ) );
    car.drive( 16 );
    CHECK( isnan( b.delta( b.pass() - 1 ) ) && isTime( b.times( 1 ).last, 5 ) );

    const int third = b.pass() - ( b.current() + 1 ) % 3;     // the last pass of the third corner
    CHECK( b.cornerOf( third ) == 2 );
    shown = NULL;
    car.drive( 0.1 );
    CHECK( b.cornerOf( third ) == 2 );      // as it was then
    CHECK( b.corners().empty() && b.current() == -1 && b.pass() == -1 && !b.hasTimes() );
}

// Any driving: the difference that a pass ends with is its time minus the reference's, however it was sampled
static void test_corner_board_random()
{
    const Lap lap = sectionLap( threeSections() );
    CornerBoard b;
    b.setReference( &lap, 1, CornerRules() );
    unsigned seed = 1;
    const auto any = [&]( double low, double high ) { seed = seed * 1103515245 + 12345; return low + ( high - low ) * ( seed >> 16 & 0x7fff ) / 32767.0; };
    double t = 0, place = 0.3;
    LapPos p;
    p.valid = true;
    p.incidents = 0;
    int pass = -1, corner = -1, checked = 0, wrong = 0;
    bool drove = false;
    for( int i = 0; i < 60000; ++i )
    {
        const double dt = any( 0.01, 0.04 );
        t += dt;
        const bool reset = any( 0, 1 ) < 0.001;
        place = reset ? any( 0, 1 ) : place + dt * any( 0.03, 0.14 );
        place -= floor( place );
        p.pct = std::min( (float)place, 0.99999f );
        b.add( p, t );
        if( pass >= 0 && b.pass() != pass && !reset && drove && !isnan( b.delta( pass ) ) )
        {
            const CornerTimes times = b.times( corner );
            wrong += fabs( b.delta( pass ) - ( times.last - times.ref ) ) > 0.002 || b.current() != ( corner + 1 ) % 3;
            checked++;
        }
        drove = !reset;
        pass = b.pass();
        corner = b.current();
    }
    CHECK( wrong == 0 && checked > 100 );
}

static void test_last_lap_time()
{
    Lap lap = pieceLap( threeCorners( 4, 4, 8 ) );
    LapStore s;
    s.load( L"", "spa", "gt3", 6 );
    CHECK( s.lastTime() == 0 );
    CHECK( s.offer( lap ) && s.lastTime() == lap.time );
    lap.mark = LapMark::Incident;       // one with an incident counts too
    lap.time += 1;
    CHECK( !s.offer( lap ) && s.lastTime() == lap.time && s.preset( "sessionBest" )->time == lap.time - 1 );
    s.endSession();
    CHECK( s.lastTime() == lap.time );  // it can go on
    s.setSession( 6 );
    CHECK( s.lastTime() == lap.time );
    s.setSession( 0 );
    CHECK( s.lastTime() == 0 );
    s.offer( lap );
    CHECK( s.lastTime() == lap.time );
    s.endSession();
    CHECK( s.lastTime() == 0 );
    s.offer( lap );
    s.load( L"", "monza", "gt3", 0 );
    CHECK( s.lastTime() == 0 );
    CHECK( !s.offer( lap ) && s.lastTime() == 0 );      // from another track
}

static void test_garage61_times()
{
    const std::wstring folder = testFolder();
    CHECK( CreateDirectoryW( folder.c_str(), NULL ) );
    const std::wstring path = folder + L"\\" + CSV_NAME + L".csv", other = folder + L"\\lap.csv";
    const auto check = [&]( const TestCsv& c, const std::wstring& file, double perBin )
    {
        writeBytes( file, c.bytes() );
        const IbtLaps r = garage61ReadLap( file, SlipGeom(), always );
        CHECK( DeleteFileW( file.c_str() ) && r.laps.size() == 1 );
        if( r.laps.size() != 1 )
            return;
        const Lap& lap = r.laps[0];
        CHECK( lap.at.size() == LAP_BINS && lap.at[0] == 0 && lap.mark == LapMark::Unknown );
        bool ok = lap.at.size() == LAP_BINS;
        for( int i = 1; ok && i < LAP_BINS; ++i )
            ok = lap.at[i] >= lap.at[i - 1] && lap.at[i] <= lap.time && fabs( lap.at[i] - i * perBin ) < 0.002;
        CHECK( ok );
    };
    TestCsv c;
    for( const int rows : { 1201, 1200, 1199, 1205 } )      // past the line, up to it, and just before it
        for( const double start : { 0.0002, 0.0, 0.0008, 0.005 } )
        {
            c.rows = rows;
            c.start = start;
            check( c, path, 20.0 / LAP_BINS );
        }
    c = TestCsv();
    check( c, other, 1201 / 60.0 / LAP_BINS );  // without a time in the name
    c.badRow = 1199;
    c.badColumn = "LapDistPct";
    for( const char* line : { "1", "0.99999999" } )
    {
        c.badText = line;
        writeBytes( path, c.bytes() );
        const IbtLaps r = garage61ReadLap( path, SlipGeom(), always );
        CHECK( r.laps.size() == 1 && r.laps[0].at.back() <= r.laps[0].time && fabs( r.laps[0].at[4000] - 10 ) < 0.01 );
    }
    CHECK( DeleteFileW( path.c_str() ) && RemoveDirectoryW( folder.c_str() ) );
}

static void test_corner_rules()
{
    PanelCommand c;
    for( int i = 0; i < 3; ++i )
    {
        const CornerRule& r = CORNER_RULES[i];
        const auto parse = [&]( const std::string& value ) { return parsePanelCommand( std::string( R"({"cmd":"cornerRule","rule":")" ) + r.id + R"(","value":)" + value + "}", c ); };
        for( const int value : { r.least, r.most } )
            CHECK( parse( std::to_string( value ) ) && c.type == PanelCommand::CornerRule && c.rule == i && c.ruleValue == value );
        for( const std::string& bad : { std::to_string( r.least - 1 ), std::to_string( r.most + 1 ), std::string( "150.5" ), std::string( "\"150\"" ), std::string( "true" ), std::string( "null" ) } )
            CHECK( !parse( bad ) );
        const CornerRules d;
        CHECK( d.*r.value >= r.least && d.*r.value <= r.most );
    }
    for( const char* bad : { R"("rule":"full")", R"("value":500)", R"("rule":"both","value":500)", R"("rule":1,"value":500)", R"("rule":"","value":500)" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"cornerRule",)" ) + bad + "}", c ) );

    // From the settings, which can hold anything
    const auto read = []( const char* key, const picojson::value& v ) { g_cfg.setValue( "General", key, v ); return corners_readRules(); };
    CHECK( read( "corner_full_ms", picojson::value( 1500.0 ) ).fullMs == 1500 && read( "corner_full_ms", picojson::value( 1e300 ) ).fullMs == 5000 );
    CHECK( read( "corner_full_ms", picojson::value( -1e300 ) ).fullMs == 100 && read( "corner_full_ms", picojson::value( "700" ) ).fullMs == 1000 );
    CHECK( read( "corner_off_ms", picojson::value( 0.0 ) ).offMs == 50 && read( "corner_border_m", picojson::value( -3.0 ) ).borderM == 0 );
    for( int i = 0; i < 3; ++i )
        corners_writeRule( i, CORNER_RULES[i].most );
    const CornerRules most = corners_readRules();
    CHECK( most.fullMs == 5000 && most.offMs == 2000 && most.borderM == 200 );
    for( const CornerRule& r : CORNER_RULES )
        g_cfg.setValue( "General", r.key, picojson::value() );
    CHECK( corners_readRules().fullMs == 1000 );
}

static void test_corner_colors()
{
    const unsigned equal = cornerColor( 0 ), unknown = cornerColor( NAN );
    const auto part = []( unsigned rgb, int shift ) { return (int)( rgb >> shift & 255 ); };
    const auto apart = [&]( unsigned a, unsigned b ) { return abs( part( a, 16 ) - part( b, 16 ) ) + abs( part( a, 8 ) - part( b, 8 ) ) + abs( part( a, 0 ) - part( b, 0 ) ); };
    CHECK( cornerColor( 0.05f ) == equal && cornerColor( -0.05f ) == equal );
    CHECK( part( unknown, 16 ) < part( equal, 16 ) && part( unknown, 8 ) < part( equal, 8 ) && apart( unknown, equal ) > 100 );
    // The weak colors are already another one than gray
    const unsigned faster = cornerColor( -0.051f ), slower = cornerColor( 0.051f );
    CHECK( apart( faster, equal ) > 100 && apart( slower, equal ) > 100 && apart( faster, slower ) > 100 );
    CHECK( part( faster, 8 ) > part( faster, 16 ) + 50 && part( slower, 16 ) > part( slower, 8 ) + 50 );
    CHECK( cornerColor( -0.3f ) == 0x22e04a && cornerColor( -1 ) == 0x22e04a && cornerColor( -INFINITY ) == 0x22e04a );
    CHECK( cornerColor( 0.3f ) == 0xff3030 && cornerColor( 1 ) == 0xff3030 );
    // Evenly from the one to the other, without a jump
    for( float size = 0.051f; size < 0.35f; size += 0.001f )
    {
        CHECK( apart( cornerColor( size ), cornerColor( size + 0.001f ) ) <= 6 && apart( cornerColor( -size ), cornerColor( -size - 0.001f ) ) <= 6 );
        CHECK( part( cornerColor( size + 0.001f ), 16 ) >= part( cornerColor( size ), 16 ) && part( cornerColor( -size - 0.001f ), 8 ) >= part( cornerColor( -size ), 8 ) );
    }

    CHECK( cornerTextColor( 0xffffff ) == 0x14171c && cornerTextColor( 0 ) == 0xffffff && cornerTextColor( 0x22e04a ) == 0x14171c && cornerTextColor( unknown ) == 0xffffff );
    for( float delta = -0.4f; delta < 0.4f; delta += 0.01f )
    {
        const unsigned color = cornerColor( delta ), text = cornerTextColor( color ), other = text == 0xffffff ? 0x14171c : 0xffffff;
        CHECK( colorContrast( color, text ) >= colorContrast( color, other ) && colorContrast( color, text ) > 3.9f );
    }
    CHECK( fabsf( colorContrast( 0, 0xffffff ) - 21 ) < 0.01f && colorContrast( 0x123456, 0x123456 ) == 1 );
}

static void test_corner_texts()
{
    CHECK( cornerDeltaText( 0.09f ) == "+0.09" && cornerDeltaText( -0.15f ) == "-0.15" && cornerDeltaText( 12.345f ) == "+12.35" && cornerDeltaText( NAN ) == "" );
    CHECK( cornerDeltaText( 0 ) == "0.00" && cornerDeltaText( -0.004f ) == "0.00" && cornerDeltaText( 0.004f ) == "0.00" && cornerDeltaText( -0.006f ) == "-0.01" );
}

// "5 +0.21", or the reason, and that the colors are those of the corner delta
static std::string timeText( const CornerTimeView& v, float delta )
{
    CHECK( v.color == cornerColor( delta ) && v.textColor == cornerTextColor( v.color ) );
    return v.note.empty() ? cornerTimeText( v ) : v.note + ( v.corner.empty() && v.delta.empty() ? "" : "?" );
}

static void test_corner_time()
{
    const Lap lap = sectionLap( threeSections() );
    CornerBoard b;
    CHECK( timeText( cornerTimeView( b, false ), NAN ) == "no reference lap" && timeText( cornerTimeView( b, true ), NAN ) == "no corners found" );
    TestDriver car;
    car.lap = 16;
    car.place = 0.9;
    car.add = [&]( const LapPos& p, double t ) { b.setReference( &lap, 1, CornerRules() ); b.add( p, t ); };
    car.sample();
    CHECK( timeText( cornerTimeView( b, true ), NAN ) == "3" );     // its start wasn't driven
    car.driveTo( 1.1 );
    CHECK( timeText( cornerTimeView( b, true ), 0 ) == "1   0.00" );
    car.lap = 20;
    car.driveTo( 1.3 );
    const float slower = b.delta( b.pass() );
    CHECK( slower > 0.3f && timeText( cornerTimeView( b, true ), slower ) == "1  " + cornerDeltaText( slower ) );
    car.driveTo( 1.4 );
    car.lap = 12;
    car.driveTo( 1.6 );
    const float faster = b.delta( b.pass() );
    CHECK( faster < -0.3f && timeText( cornerTimeView( b, true ), faster ) == "2  " + cornerDeltaText( faster ) );

    // Not in a pass: neither a number nor a reason. Without a reference there is one, whatever else is known.
    car.add = [&]( LapPos p, double t ) { p.onPit = true; b.add( p, t ); };
    car.drive( 0.1 );
    CHECK( b.pass() == -1 && timeText( cornerTimeView( b, true ), NAN ) == "" && timeText( cornerTimeView( b, false ), NAN ) == "no reference lap" );
    const Lap old = withoutTimes( lap );
    CornerBoard untimed;
    untimed.setReference( &old, 1, CornerRules() );
    CHECK( timeText( cornerTimeView( untimed, true ), NAN ) == "import the reference again" );

    // The difference is always at the same place, and longer ones make room at the right
    CHECK( cornerTimeText( cornerTimeView( "5", 0.21f, "" ) ) == "5  +0.21" && cornerTimeText( cornerTimeView( "12", -0.05f, "" ) ) == "12 -0.05" );
    CHECK( cornerTimeText( cornerTimeView( "12", NAN, "" ) ) == "12" && cornerTimeText( cornerTimeView( "5", 12.3f, "" ) ) == "5  +12.30" && cornerTimeText( cornerTimeView( "123", 0.21f, "" ) ) == "123 +0.21" );
    CHECK( cornerTimeText( cornerTimeView( "88", 8.88f, "" ) ).size() == CORNER_TIME_CHARS );
    CHECK( timeText( sampleCornerTimeView(), -0.12f ) == "1  -0.12" );
}

static void test_corner_sections()
{
    // Of a history of passes: each one is a section, also two of the same corner, and nothing where there is none
    std::vector<int> passes( 12, NO_PASS );
    CHECK( driverSections( passes ).empty() );
    addGears( passes, 4, 3 );
    addGears( passes, 5, 2 );
    addGears( passes, NO_PASS, 2 );
    addGears( passes, 6, 1 );
    std::string text;
    for( const DriverSection& s : driverSections( passes ) )
        text += std::to_string( s.from ) + "-" + std::to_string( s.to ) + ":" + std::to_string( s.id ) + " ";
    CHECK( text == "4-6:4 7-8:5 11-11:6 " );
    // More than there are gears
    addGears( passes, 5000, 12 );
    CHECK( driverSections( passes ).size() == 1 && driverSections( passes )[0].id == 5000 );

    // The made-up ones are green, gray and red
    CHECK( SAMPLE_CORNER_DELTAS[0] < -CORNER_EQUAL && cornerColor( SAMPLE_CORNER_DELTAS[1] ) == cornerColor( 0 ) && SAMPLE_CORNER_DELTAS[2] > CORNER_EQUAL );
    CHECK( sampleCornerPass( 0 ) == 0 && sampleCornerPass( 2.9 ) == 0 && sampleCornerPass( 3.1 ) == 1 && sampleCornerPass( 1e7 ) > 0 );
}

// "1 5.00 4.75 4.77 4.80", with a * before the corner the car is in: the number, the reference, then the columns
static std::string listText( const CornerListRow& r )
{
    std::string text = ( r.current ? "*" : "" ) + r.number + " " + r.ref;
    for( const CornerListCell& c : r.cells )
        text += " " + c.text;
    return text;
}

static std::string listText( const std::vector<CornerListRow>& rows )
{
    std::string text;
    for( const CornerListRow& r : rows )
        text += listText( r ) + " | ";
    return text;
}

// "+100 -50 =12 none": red, green or gray, and how much of the cell in percent
static std::string barText( const std::vector<CornerBar>& bars )
{
    std::string text;
    for( const CornerBar& b : bars )
    {
        const int red = b.color >> 16 & 255, green = b.color >> 8 & 255;
        text += ( text.empty() ? "" : " " ) + ( b.length <= 0 ? std::string( "none" ) : ( b.color == CORNER_BAR_EQUAL ? "=" : red > green ? "+" : "-" ) + std::to_string( lroundf( b.length * 100 ) ) );
    }
    return text;
}

static std::string barText( const std::vector<CornerListRow>& rows, int column )
{
    std::vector<CornerBar> bars;
    for( const CornerListRow& r : rows )
        bars.push_back( r.cells[column].bar );
    return barText( bars );
}

static void test_corner_bars()
{
    CHECK( cornerBars( {} ).empty() );
    // The worst is full, the others follow by rank and not by size, and faster ones have a ranking of their own
    CHECK( barText( cornerBars( { 0.1f, 0.2f, 9, 0.3f } ) ) == "+25 +50 +100 +75" );
    CHECK( barText( cornerBars( { -0.1f, 0.2f, -0.4f, 0.1f } ) ) == "-50 +100 -100 +50" );
    CHECK( barText( cornerBars( { 0.06f } ) ) == "+100" && barText( cornerBars( { -0.06f } ) ) == "-100" );
    // As fast as the reference, and not known: neither counts for the others
    CHECK( barText( cornerBars( { 0.05f, 0, -0.05f, NAN, 0.3f } ) ) == "=12 =12 =12 none +100" );
    // Equal ones are equal, also if they were calculated in different ways
    CHECK( barText( cornerBars( { 4.1f - 3.5f, 0.6f, 5.6f - 5, 0.2f } ) ) == "+100 +100 +100 +25" );
    // None is too short to see
    const std::vector<CornerBar> many = cornerBars( std::vector<float>( { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1, 1.1f, 1.2f } ) );
    CHECK( barText( { many[0], many[11] } ) == "+12 +100" );
    CHECK( many[11].color == 0xc72121 && many[0].color != many[11].color && cornerBars( { -1 } )[0].color == 0x14843c );

    // The times are white on all of them, and on the cell
    std::vector<float> deltas = { 0 };
    for( int i = 1; i <= 40; ++i )
    {
        deltas.push_back( i * 0.1f );
        deltas.push_back( i * -0.1f );
    }
    for( const CornerBar& b : cornerBars( deltas ) )
        CHECK( colorContrast( b.color, 0xffffff ) >= 4.5f );
    CHECK( colorContrast( CORNER_CELL, 0xffffff ) >= 4.5f );

    // The size of the text in the default window is what it was with the differences in a column of their own
    CHECK( CORNER_LIST_CHARS == 36 && fabsf( cornerListFit( 316, 256, 3, 12 ).px - 316 / ( 36 * 0.55f ) ) < 0.001f );
}

static void test_corner_list_rows()
{
    // The reference takes 16 s: three corners of 5, 5 and 6 s
    const Lap lap = sectionLap( threeSections() );
    CornerBoard b;
    CHECK( listText( cornerListRows( b, 0, 0, 0 ) ) == "LAP - - - - | " );
    CHECK( listText( cornerListRows( b, 0, 107.234f, 119.999f ) ) == "LAP - 1:47.23 - 2:00.00 | " );
    CHECK( cornerListRows( b, 0, 107.234f, 119.999f )[0].cells[0].color == 0xffffff );
    CHECK( isnan( b.running() ) );

    const Lap* shown = &lap;
    unsigned version = 1;
    TestDriver car;
    car.lap = 16;
    car.place = 0.9;
    car.add = [&]( const LapPos& p, double t ) { b.setReference( shown, version, CornerRules() ); b.add( p, t ); };
    car.sample();
    std::vector<CornerListRow> rows = cornerListRows( b, 16, 0, 0 );
    CHECK( listText( rows ) == "1 5.00 - - - | 2 5.00 - - - | *3 6.00 - - - | LAP 16.00 - - - | " );
    for( int column = 0; column < CORNER_LIST_COLUMN_COUNT; ++column )
        CHECK( barText( rows, column ) == "none none none none" );

    // The first corner live, a quarter slower: 2 s of the reference take 2.5 s. It has no bar until it is finished.
    car.driveTo( 0.25 / 16 + 1 );
    car.lap = 20;
    car.driveTo( 2.25 / 16 + 1 );
    CHECK( fabs( b.running() - 2.5 ) < 0.02 );
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( rows[0].current && !rows[2].current && fabs( atof( rows[0].cells[CORNER_LIST_LAST].text.c_str() ) - 2.5 ) < 0.02 );
    CHECK( rows[0].ref == "5.00" && rows[0].cells[0].text == "-" && barText( rows, CORNER_LIST_LAST ) == "none none none none" );

    car.driveTo( 1.4 );
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( !rows[0].current && rows[1].current && rows[0].cells[CORNER_LIST_LAST].text == "6.25" && barText( rows, CORNER_LIST_LAST ) == "+100 none none none" );
    car.driveTo( 2.15 );
    // The third is 1.5 s slower and the others 1.25 s. The first runs, without a bar, but keeps its place in the ranking.
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( listText( rows[1] ) == "2 5.00 6.25 6.25 6.25" && rows[0].current );
    CHECK( barText( rows, CORNER_LIST_LAST ) == "none +67 +100 none" && barText( rows, 0 ) == "+67 +67 +100 none" );
    const float before = rows[1].cells[CORNER_LIST_LAST].bar.length;
    car.driveTo( 2.3 );
    CHECK( cornerListRows( b, 16, 0, 0 )[1].cells[CORNER_LIST_LAST].bar.length == before );

    // Reset into the second corner: without its start there is nothing live, so it shows its last whole pass and its bar
    car.reset( 2.4 );
    CHECK( b.current() == 1 && isnan( b.running() ) );
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( listText( rows[1] ) == "*2 5.00 6.25 6.25 6.25" && rows[1].cells[CORNER_LIST_LAST].bar.length == before );
    // Reset to before it, and faster than the reference
    car.reset( 2.3 );
    car.lap = 15.2;
    car.driveTo( 2.65 );
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( rows[1].cells[CORNER_LIST_LAST].text == "4.75" && rows[2].current && atof( rows[2].cells[CORNER_LIST_LAST].text.c_str() ) < 1 );
    CHECK( barText( rows, CORNER_LIST_LAST ) == "+50 -100 none none" );

    // The lap has times of its own, and only colored text
    rows = cornerListRows( b, 107.2f, 106.95f, 107.35f );
    const CornerListRow& last = rows.back();
    CHECK( last.ref == "1:47.20" && last.cells[0].text == "1:46.95" && last.cells[CORNER_LIST_LAST].text == "1:47.35" && !last.current );
    CHECK( last.cells[0].color == 0x22e04a && last.cells[CORNER_LIST_LAST].color == 0xff5050 && rows[1].cells[0].color == 0xffffff );
    for( const CornerListCell& c : last.cells )
        CHECK( c.bar.length == 0 );
    CHECK( cornerListRows( b, 107.2f, 0, 107.2f ).back().cells[CORNER_LIST_LAST].color == 0xaab2bd );

    // Without times by position the reference has only a lap time
    const Lap old = withoutTimes( lap );
    shown = &old;
    version = 2;
    car.driveTo( 2.7 );
    rows = cornerListRows( b, 16, 0, 0 );
    CHECK( rows.size() == 4 && rows[1].ref == "-" && rows[1].cells[CORNER_LIST_LAST].text == "4.75" && barText( rows, CORNER_LIST_LAST ) == "none none none none" && rows[3].ref == "16.00" );

    CHECK( std::string( cornerListNote( false, 0, false ) ) == "No reference lap" );
    CHECK( std::string( cornerListNote( true, 0, true ) ) == "No corners found" && std::string( cornerListNote( true, 0, false ) ) == "No corners found" );
    CHECK( std::string( cornerListNote( true, 3, false ) ) == "Import or save the reference again" );
    CHECK( std::string( cornerListNote( true, 3, true ) ).empty() );

    // The made-up ones show what the list can show: a full red bar, green and gray ones, and a corner that runs
    const std::vector<CornerListRow> made = sampleCornerListRows();
    CHECK( made.size() > 4 && made.back().number == "LAP" && std::count_if( made.begin(), made.end(), []( const CornerListRow& r ) { return r.current; } ) == 1 );
    for( int column = 0; column < CORNER_LIST_COLUMN_COUNT; ++column )
    {
        const std::string bars = barText( made, column );
        CHECK( bars.find( "+100" ) != std::string::npos && bars.find( '-' ) != std::string::npos && bars.find( '=' ) != std::string::npos );
    }
}

static void test_corner_average()
{
    CHECK( isnan( cornerAverage( {} ) ) && cornerAverage( { 5 } ) == 5 && cornerAverage( { 5, 7 } ) == 6 );
    CHECK( cornerAverage( { 9, 5, 7, 6, 8 } ) == 6 );

    const Lap lap = sectionLap( threeSections() );
    CornerBoard b;
    TestDriver car;
    car.lap = 16;
    car.place = 0.9;
    car.add = [&]( const LapPos& p, double t ) { b.setReference( &lap, 1, CornerRules() ); b.add( p, t ); };
    car.sample();
    CHECK( isnan( b.times( 1 ).avg ) && isnan( b.lapAverage() ) );

    // The second corner again and again with Active Reset, in 5 s times `pace`. Then 3 s more, until it counts as clean.
    const auto pass = [&]( double pace, bool incident = false )
    {
        car.reset( 1.3 );
        car.lap = 16 * pace;
        car.driveTo( 1.5 );
        car.incidents += incident;
        car.driveTo( 1.66 );
        car.lap = 16;
        car.drive( 3 );
    };
    pass( 1.2 );
    CHECK( isTime( b.times( 1 ).avg, 6 ) );
    pass( 1 );
    CHECK( isTime( b.times( 1 ).avg, 5.5 ) );
    pass( 1.4 );
    CHECK( isTime( b.times( 1 ).avg, 6 ) );         // 6, 5 and 7
    pass( 0.8, true );
    CHECK( isTime( b.times( 1 ).avg, 6 ) && isTime( b.times( 1 ).last, 4 ) );      // an incident doesn't count, nor take a place
    pass( 1.4 );
    pass( 1.4 );
    CHECK( isTime( b.times( 1 ).avg, 6 ) );         // the best three of five
    pass( 1.4 );
    CHECK( isTime( b.times( 1 ).avg, 19 / 3.0 ) );  // the first is too long ago: 5, 7 and 7
    pass( 1.4 );
    CHECK( isTime( b.times( 1 ).avg, 7 ) && isTime( b.times( 1 ).best, 5 ) );
    CHECK( isnan( b.lapAverage() ) );               // none of that was a lap

    // Whole laps, from the line
    b.clear();
    CHECK( isnan( b.times( 1 ).avg ) );
    car.reset( 1.9 );
    car.driveTo( 2 );
    for( int i = 0; i < 2; ++i )
    {
        car.lap = 16 + 2 * i;
        car.driveTo( 3 + i );
    }
    car.lap = 16;
    car.drive( 1 );
    CHECK( isTime( b.lapAverage(), 16 ) );          // the second isn't clean yet
    car.drive( 2 );
    CHECK( fabs( b.lapAverage() - 17 ) < 0.02 );
    CHECK( fabs( atof( cornerListRows( b, 16, 0, 0 ).back().cells[CORNER_LIST_LAST - 1].text.c_str() ) - 17 ) < 0.03 );
    b.clear();
    CHECK( isnan( b.lapAverage() ) );
}

static void test_corner_list_room()
{
    // All of them, or as many as fit with the current one among them
    for( const int corners : { 0, 1, 3, 40 } )
        for( const int room : { 0, 1, 5, corners } )
            for( int current = -1; current < corners; ++current )
            {
                const int first = firstShownCorner( corners, room, current ), shown = std::min( room, corners );
                CHECK( first >= 0 && first + shown <= corners );
                CHECK( current < 0 || shown == 0 || current >= first && current < first + shown );
            }
    CHECK( firstShownCorner( 40, 5, -1 ) == 0 && firstShownCorner( 40, 5, 0 ) == 0 && firstShownCorner( 40, 5, 1 ) == 0 );
    CHECK( firstShownCorner( 40, 5, 20 ) == 18 && firstShownCorner( 40, 5, 39 ) == 35 && firstShownCorner( 3, 5, 2 ) == 0 );

    // The default window. 12 pixels are the least that can be read.
    const CornerListFit few = cornerListFit( 316, 256, 3, 12 ), many = cornerListFit( 316, 256, 40, 12 );
    CHECK( few.corners == 3 && few.px >= 14 && few.rowH > few.px );
    CHECK( many.corners >= 10 && many.corners < 40 && many.px >= 12 && many.px < few.px );
    CHECK( cornerListFit( 632, 512, 3, 12 ).px > 1.9f * few.px );       // it follows the size of the window
    CHECK( cornerListFit( 316, 1000, 40, 12 ).corners == 40 );
    // Header and lap show whatever the window's size, down to the smallest, and never leave it
    for( const float w : { 26.0f, 100.0f, 316.0f, 2000.0f } )
        for( const float h : { 26.0f, 60.0f, 256.0f, 2000.0f } )
            for( const int corners : { 0, 1, 17, 60 } )
            {
                const CornerListFit f = cornerListFit( w, h, corners, 12 );
                CHECK( f.corners >= 0 && f.corners <= corners && f.px >= 1 && f.rowH >= f.px && ( f.corners + 2 ) * f.rowH <= h + 0.01f );
            }
}

// "2:1@250" for each flash: the number of the corner, which flash, and its bin
static std::string flashText( const std::vector<Flash>& flashes )
{
    std::string text;
    for( const Flash& f : flashes )
        text += ( text.empty() ? "" : " " ) + std::to_string( f.corner + 1 ) + ":" + std::to_string( f.count ) + "@" + std::to_string( f.bin );
    return text;
}

static bool nearFlashes( const std::vector<Flash>& got, const std::vector<Flash>& want )
{
    bool same = got.size() == want.size();
    for( size_t i = 0; same && i < got.size(); ++i )
        same = got[i].corner == want[i].corner && got[i].count == want[i].count && near2( got[i].bin, want[i].bin );
    if( !same )
        printf( "flashes: %s\n", flashText( got ).c_str() );
    return same;
}

static void test_corner_flashes()
{
    // 500 bins a second, lifts at 1, 6 and 11 s, the first one brakes 0.4 s later, the third doesn't
    Lap lap = sectionLap( threeSections() );
    const std::vector<Corner> corners = findCorners( lap, CornerRules() );
    for( const bool times : { true, false } )
    {
        if( !times )
            lap = withoutTimes( lap );
        const std::vector<double> at = binTimes( lap );
        CHECK( nearFlashes( cornerFlashes( corners, at, 0.25, false ), { { 250, 0, 1 }, { 375, 0, 2 }, { 500, 0, 3 }, { 2750, 1, 1 }, { 2875, 1, 2 }, { 3000, 1, 3 }, { 5250, 2, 1 }, { 5375, 2, 2 }, { 5500, 2, 3 } } ) );
        CHECK( nearFlashes( cornerFlashes( corners, at, 0.25, true ), { { 450, 0, 1 }, { 575, 0, 2 }, { 700, 0, 3 }, { 2750, 1, 1 }, { 2875, 1, 2 }, { 3000, 1, 3 }, { 5250, 2, 1 }, { 5375, 2, 2 }, { 5500, 2, 3 } } ) );
        CHECK( nearFlashes( cornerFlashes( corners, at, 0.1, false ), { { 400, 0, 1 }, { 450, 0, 2 }, { 500, 0, 3 }, { 2900, 1, 1 }, { 2950, 1, 2 }, { 3000, 1, 3 }, { 5400, 2, 1 }, { 5450, 2, 2 }, { 5500, 2, 3 } } ) );
        // Over the line, 3 s before it
        CHECK( nearFlashes( cornerFlashes( corners, at, 2, false ), { { 6500, 0, 1 }, { 7500, 0, 2 }, { 500, 0, 3 }, { 1000, 1, 1 }, { 2000, 1, 2 }, { 3000, 1, 3 }, { 3500, 2, 1 }, { 4500, 2, 2 }, { 5500, 2, 3 } } ) );
        // The first one would come before the third of the corner before
        CHECK( nearFlashes( cornerFlashes( corners, at, 2.6, false ), { { 5900, 0, 1 }, { 7200, 0, 2 }, { 500, 0, 3 }, { 1700, 1, 2 }, { 3000, 1, 3 }, { 4200, 2, 2 }, { 5500, 2, 3 } } ) );
    }

    const std::vector<double> at = binTimes( lap );
    // 0.3 s apart, and one right after the line
    CHECK( nearFlashes( cornerFlashes( { { 900, 1000, -1, 1 }, { 1100, 1150, -1, -1 } }, at, 0.25, false ), { { 750, 0, 1 }, { 875, 0, 2 }, { 1000, 0, 3 }, { 1025, 1, 2 }, { 1150, 1, 3 } } ) );
    CHECK( nearFlashes( cornerFlashes( { { 7990, 5, -1, 1 } }, at, 0.25, false ), { { 7755, 0, 1 }, { 7880, 0, 2 }, { 5, 0, 3 } } ) );
    // At the same spot as the third of the corner before, which must not be hidden by it. The third always stays.
    const std::vector<Flash> same = cornerFlashes( { { 900, 1000, -1, 1 }, { 1100, 1125, -1, -1 } }, at, 0.25, false );
    CHECK( same.size() == 4 && same.back().count == 3 );
    CHECK( nearFlashes( cornerFlashes( { { 900, 1000, 1200, 1 }, { 1100, 1150, 1200, -1 } }, at, 0.25, true ), { { 950, 0, 1 }, { 1075, 0, 2 }, { 1200, 0, 3 }, { 1200, 1, 3 } } ) );
    // With a single corner the one before is itself, a lap earlier
    CHECK( cornerFlashes( { { 900, 1000, -1, 1 } }, at, 7.9, false ).size() == 3 && cornerFlashes( { { 900, 1000, -1, 1 } }, at, 8.1, false ).size() == 2 );
    CHECK( cornerFlashes( {}, at, 0.25, false ).empty() && cornerFlashes( {}, {}, 0.25, false ).empty() );
}

// Drives with a marker, and notes each flash as "2:1" and for how long and in how many updates it showed
struct TestMarker
{
    std::vector<Flash> flashes;
    double      interval;
    MarkerTimer timer;
    TestDriver  driver;
    std::string text;
    int         now = -1, updates = 0;
    double      since = 0, shortest = 1e9, longest = 0, shortestLast = 1e9, longestLast = 0;     // the last: the third flashes
    bool        third = false;
    int         fewest = 1000;

    TestMarker( const std::vector<Flash>& f, double interval, double lap, double hz ) : flashes( f ), interval( interval )
    {
        driver.lap = lap;
        driver.hz = hz;
        driver.add = [this]( const LapPos& p, double t ) { update( p.pct, t, t ); };
    }
    TestMarker( const TestMarker& ) = delete;

    void update( float pct, double driven, double t )
    {
        const int before = now;
        now = timer.update( flashes, interval, pct, driven, t );
        if( before >= 0 && ( now < 0 || timer.started() ) )
        {
            double& least = third ? shortestLast : shortest;
            double& most = third ? longestLast : longest;
            least = std::min( least, t - since );
            most = std::max( most, t - since );
            fewest = std::min( fewest, updates );
        }
        if( timer.started() )
        {
            text += ( text.empty() ? "" : " " ) + std::to_string( timer.started()->corner + 1 ) + ":" + std::to_string( timer.started()->count );
            since = t;
            updates = 0;
            third = timer.started()->count == 3;
            CHECK( now == timer.started()->corner );
        }
        if( now >= 0 )
            ++updates;
    }
};

static void test_marker_timer()
{
    const Lap lap = sectionLap( threeSections() );
    const std::vector<Corner> corners = findCorners( lap, CornerRules() );
    const auto flashes = [&]( double interval ) { return cornerFlashes( corners, binTimes( lap ), interval, false ); };
    const std::string ahead = "3:1 3:2 3:3 1:1 1:2 1:3 2:1 2:2 2:3";      // a lap from the middle

    // As fast as the reference, faster and slower. Nothing at the start.
    for( const double seconds : { 16.0, 12.0, 25.0 } )
        for( const double hz : { 60.0, 30.0, 144.0 } )
            for( const double interval : { 0.1, 0.25, 2.0 } )
            {
                TestMarker m( flashes( interval ), interval, seconds, hz );
                m.driver.place = 0.4;       // no flash for corner 3 before this one at 2 s
                m.driver.sample();
                CHECK( m.now == -1 );
                m.driver.driveTo( 1.4 );
                CHECK( m.text == ahead );
                const double least = std::min( 0.175, interval * 0.6 );
                CHECK( m.fewest >= 2 && m.shortest > least - 0.001 && m.longest < std::max( least, 2 / hz ) + 1 / hz + 0.001 );
                // The third stays for a second, or until the next corner's first one: the reference takes 5 s from lift to lift, and 6 s over the line
                const double last = std::min( 1.0, ( 5 - 2 * interval ) * seconds / 16 );
                CHECK( m.shortestLast > last - 1 / hz - 0.005 && m.longestLast > 1 - 0.005 && m.longestLast < 1 + 1 / hz + 0.005 );
            }

    // The next one takes over
    {
        TestMarker m( { { 4100, 0, 3 }, { 4130, 1, 2 }, { 4400, 1, 3 } }, 0.25, 16, 60 );
        m.driver.driveTo( 0.63 );
        CHECK( m.text == "1:3 2:2 2:3" && m.shortestLast < 0.08 && m.now == -1 );
    }
    // Several in one update: the last one
    {
        TestMarker m( { { 4103, 0, 3 }, { 4104, 1, 3 } }, 0.25, 16, 60 );
        m.driver.driveTo( 0.6 );
        CHECK( m.text == "2:3" );
        // Across the line too, whatever their order
        TestMarker line( { { 2, 0, 3 }, { 7999, 1, 3 } }, 0.25, 16, 60 );
        line.driver.place = 0.99;
        line.driver.sample();
        line.driver.driveTo( 1.01 );
        CHECK( line.text == "1:3" );
    }
    // A jump past flashes shows nothing, and ends one that shows. From where it lands the car drives on.
    {
        TestMarker m( flashes( 0.25 ), 0.25, 16, 60 );
        m.driver.place = 0.3;
        m.driver.sample();
        m.driver.reset( 0.66 );
        CHECK( m.text == "" && m.now == -1 );
        m.driver.driveTo( 0.675 );
        CHECK( m.text == "3:2" && m.now == 2 );
        m.driver.reset( 0.5 );
        CHECK( m.now == -1 && m.text == "3:2" );
        m.driver.reset( ( m.flashes[6].bin + 0.5 ) / LAP_BINS );    // onto one
        CHECK( m.now == -1 && m.text == "3:2" );
        m.driver.driveTo( 0.7 );
        CHECK( m.text == "3:2 3:2 3:3" );
        // Repeating a corner with Active Reset shows them again
        m.driver.reset( 0.62 );
        m.driver.driveTo( 0.7 );
        CHECK( m.text == "3:2 3:2 3:3 3:1 3:2 3:3" );
    }
    // On pit road or not driving
    {
        TestMarker m( flashes( 0.25 ), 0.25, 16, 60 );
        m.driver.place = 0.65;
        m.driver.sample();
        m.driver.driveTo( 0.657 );
        CHECK( m.now == 2 );
        m.update( -1, m.driver.t, m.driver.t );
        CHECK( m.now == -1 );
        m.driver.place = 0.69;
        m.driver.sample();      // past the third
        CHECK( m.now == -1 && m.text == "3:1" );
    }
    // Going back a little and on again doesn't repeat it, also across the line
    for( const double place : { 0.6, 0.0 } )
    {
        TestMarker m( { { (int)( place * LAP_BINS ), 0, 3 } }, 0.25, 16, 60 );
        const auto at = [&]( double by ) { m.driver.t += 1 / 60.0; const double p = 1 + place + by; m.update( (float)( p - floor( p ) ), m.driver.t, m.driver.t ); };
        for( const double by : { -0.0006, 0.0001, -0.0001, 0.0001, -0.0002, 0.0002 } )
            at( by );
        CHECK( m.text == "1:3" && m.now == 0 );
        for( int i = 0; i < 70; ++i )
            at( i % 2 ? 0.0002 : -0.0002 );
        CHECK( m.text == "1:3" && m.now == -1 );
    }
    // It ends by the clock, also when iRacing's data stops or its rows come two at a time
    {
        TestMarker m( { { 4100, 0, 3 } }, 0.25, 11, 60 );
        double t = 50;
        for( int i = 0; i < 90; ++i )
        {
            t += i % 2 ? 0.030 : 0.003;
            m.update( (float)( 0.5 + 0.0015 * i ), 100 + i / 60.0, t );
        }
        CHECK( m.text == "1:3" && m.now == -1 );
        TestMarker stopped( { { 4100, 0, 3 } }, 0.25, 16, 60 );
        stopped.driver.sample();
        stopped.driver.driveTo( 4102.0 / LAP_BINS );
        CHECK( stopped.now == 0 );
        for( int i = 1; i < 65; ++i )
            stopped.update( 4102.0f / LAP_BINS, stopped.driver.t, stopped.driver.t + i / 60.0 );
        CHECK( stopped.now == -1 && stopped.text == "1:3" );
    }
    // Without flashes nothing happens
    {
        TestMarker m( {}, 0.25, 16, 60 );
        m.driver.drive( 20 );
        CHECK( m.text == "" && m.now == -1 );
    }

    CHECK( DEFAULT_FLASH_MS == 333 );
}

// A lap with these gears, in parts of the same length
static Lap withGears( Lap lap, const std::vector<int>& gears )
{
    for( int i = 0; i < LAP_BINS; ++i )
    {
        RowData d;
        lap.trace.getBin( i, d );
        d.gear = gears[i * gears.size() / LAP_BINS];
        lap.trace.setBin( i, d );
    }
    return lap;
}

static void test_marker_marks()
{
    // 500 bins and 40 m a second, lifts at bins 500, 3000 and 5500. Their straights are 3, 2 and 2 s.
    const Lap lap = sectionLap( threeSections() );
    const auto marks = []( const Lap& l, int border )
    {
        const CornerRules rules = cornerRules( 1000, 300, border );
        return cornerMarks( l, findCorners( l, rules ), rules );
    };
    const auto places = [&]( const Lap& l, int border, int a, int b, int c )
    {
        const std::vector<CornerMark> m = marks( l, border );
        const bool same = m.size() == 3 && near2( m[0].place, a ) && near2( m[1].place, b ) && near2( m[2].place, c );
        if( !same )
            for( const CornerMark& k : m )
                printf( "place %d, gear %d\n", k.place, k.gear );
        return same;
    };
    CHECK( places( lap, 10, 250, 2750, 5250 ) );        // 20 m are 0.5 s
    CHECK( places( lap, 30, 7750, 2250, 4750 ) );       // over the line
    CHECK( places( withoutTimes( lap ), 30, 7750, 2250, 4750 ) );
    CHECK( places( lap, 0, 500, 3000, 5500 ) );
    CHECK( places( lap, 200, 7000, 2000, 4500 ) );      // where the straights begin
    CHECK( marks( lap, 30 )[0].gear == GEAR_UNKNOWN && marks( lap, 30 )[2].gear == GEAR_UNKNOWN );

    // 16 parts of 1 s. The corners start 0.75 s before the lifts, so they have the parts 1 to 5, 6 to 10 and 11 to 0 for their gears.
    const std::vector<int> gears = { 5, 6, 0, 3, 4, 6, 5, -1, 4, 5, 6, GEAR_UNKNOWN, 7, 7, 6, 6 };
    std::vector<CornerMark> m = marks( withGears( lap, gears ), 30 );
    CHECK( m.size() == 3 && m[0].gear == 3 && m[1].gear == 4 && m[2].gear == 5 );
    m = marks( withGears( lap, { 0 } ), 30 );
    CHECK( m.size() == 3 && m[0].gear == GEAR_UNKNOWN );
    m = marks( withGears( lap, { -1 } ), 30 );
    CHECK( m.size() == 3 && m[1].gear == GEAR_UNKNOWN && gearText( m[1].gear ) == "-" );

    // A single corner has the whole lap
    const CornerRules one = cornerRules( 2500, 300, 0 );
    const Lap geared = withGears( lap, gears );
    m = cornerMarks( geared, findCorners( geared, one ), one );
    CHECK( m.size() == 1 && m[0].gear == 3 && near2( m[0].place, 500 ) );
    CHECK( cornerMarks( lap, {}, CornerRules() ).empty() );

    // An optimum that gets better while it is the reference
    CornerBoard board;
    CHECK( board.marks().empty() );
    board.setReference( &geared, 1, CornerRules() );
    CHECK( board.marks().size() == 3 && board.marks()[0].gear == 3 && near2( board.marks()[1].place, 2250 ) );
    Lap better = withGears( lap, { 2 } );
    for( float& at : better.at )
        at *= 0.8f;
    better.time *= 0.8f;
    board.setReference( &better, 1, CornerRules() );
    CHECK( board.corners().size() == 3 && board.marks().size() == 3 && board.marks()[0].gear == 2 );
    CHECK( near2( board.marks()[1].place, 3000 - 750 / 0.8 ) );     // as many meters take less time there
    board.setReference( &better, 1, cornerRules( 1000, 300, 0 ) );
    CHECK( near2( board.marks()[1].place, 3000 ) );
    board.setReference( NULL, 2, CornerRules() );
    CHECK( board.marks().empty() );
}

static void test_marker_number()
{
    const Lap lap = sectionLap( threeSections() );
    const CornerRules rules;
    const std::vector<Corner> corners = findCorners( lap, rules );
    const std::vector<double> at = binTimes( lap );
    const auto places = [&]( int border, double interval, bool atBrake, int a, int b, int c )
    {
        const std::vector<int> p = numberPlaces( cornerMarks( lap, corners, cornerRules( 1000, 300, border ) ), cornerFlashes( corners, at, interval, atBrake ) );
        const bool same = p.size() == 3 && near2( p[0], a ) && near2( p[1], b ) && near2( p[2], c );
        if( !same && p.size() == 3 )
            printf( "places: %d %d %d\n", p[0], p[1], p[2] );
        return same;
    };
    CHECK( places( 30, 0.333, false, 7750, 2250, 4750 ) && places( 30, 0.1, false, 7750, 2250, 4750 ) );
    CHECK( places( 0, 0.25, false, 250, 2750, 5250 ) );     // the first flash is earlier
    CHECK( places( 30, 2, false, 6500, 1000, 3500 ) );      // also over the line
    CHECK( places( 0, 0.1, true, 500, 2900, 5400 ) );       // the first one brakes 0.4 s after the lift, so its flashes come after the place
    CHECK( numberPlaces( {}, {} ).empty() );

    // From its place up to the third flash, which then shows it itself. Nothing between corners.
    const std::vector<int> p = { 7750, 2250, 4750 };
    const std::vector<Flash> flashes = { { 300, 0, 1 }, { 400, 0, 2 }, { 500, 0, 3 }, { 2900, 1, 2 }, { 3000, 1, 3 }, { 5500, 2, 3 } };
    const auto shows = [&]( int bin ) { return numberAt( p, flashes, ( bin + 0.5f ) / LAP_BINS ); };
    CHECK( shows( 7749 ) == -1 && shows( 7750 ) == 0 && shows( 7999 ) == 0 && shows( 0 ) == 0 && shows( 450 ) == 0 && shows( 499 ) == 0 );
    CHECK( shows( 500 ) == -1 && shows( 2249 ) == -1 && shows( 2250 ) == 1 && shows( 2999 ) == 1 && shows( 3000 ) == -1 );
    CHECK( shows( 4749 ) == -1 && shows( 4750 ) == 2 && shows( 5499 ) == 2 && shows( 5500 ) == -1 );
    CHECK( numberAt( {}, {}, 0.5f ) == -1 );
    CHECK( numberAt( { 100 }, { { 200, 0, 3 } }, 0 ) == -1 && numberAt( { 100 }, { { 200, 0, 3 } }, 150.5f / LAP_BINS ) == 0 );
    CHECK( numberAt( { 100 }, { { 100, 0, 3 } }, 100.5f / LAP_BINS ) == -1 );     // only the flash itself

    CHECK( gearFlashesOn( 1, true ) && !gearFlashesOn( 1, false ) && !gearFlashesOn( -1, true ) && gearFlashesOn( -1, false ) );
    CHECK( gearFlashesOn( 0, true ) && gearFlashesOn( 0, false ) );
    const unsigned green = 0x22e04a, gray = 0xaab2bd;
    CHECK( numberColor( 1, true ) == green && numberColor( 1, false ) == gray && numberColor( -1, true ) == gray && numberColor( -1, false ) == green );
    CHECK( numberColor( 0, true ) == gray && numberColor( 0, false ) == gray );
}

static void test_marker_room()
{
    // Digits of 40 x 60 at 100 px, with up to 6 px around them. DirectWrite refuses a size of 0 or less, which would close the app.
    CHECK( near2( markerTextPx( 212, 132, 40, 60, 6 ), 200 ) && near2( markerTextPx( 52, 500, 40, 60, 6 ), 100 ) );
    for( const float size : { 0.0f, 1.0f, 5.0f, 8.0f, 12.0f, 12.1f } )
        CHECK( markerTextPx( 375, size, 40, 60, 6 ) >= 1 && markerTextPx( size, 375, 40, 60, 6 ) == 1 && markerTextPx( size, size, 40, 60, 6 ) >= 1 );
    // Corner and gear in windows of several shapes: both can be read, and fit with their icons and outlines
    const float shapes[][2] = { { 220, 220 }, { 400, 40 }, { 40, 400 } };
    for( const auto& s : shapes )
    {
        const float bottom = s[1] * NUMBER_SHARE, top = s[1] - bottom;
        const float number = markerTextPx( s[0], bottom, 40 + 60 * ( 1 + ICON_GAP ), 60, 6 );
        const float outline = std::min( 6.0f, std::max( 1.0f, number / 16 ) );
        CHECK( number > 10 && number * 0.6f + 2 * outline <= bottom + 0.1f );
        CHECK( number * ( 0.4f + 0.6f * ( 1 + ICON_GAP ) ) + 2 * outline <= s[0] + 0.1f );
        const float radius = cogRadius( s[0], top, 6 ), gear = cogTextPx( radius, 40, 60 );
        CHECK( radius > 10 && 2 * radius < std::min( s[0], top ) && gear >= number * 0.9f );
        CHECK( hypotf( gear * 0.2f, gear * 0.3f ) < COG_HOLE * radius );     // its corners stay inside the ring
    }
    CHECK( cogRadius( 0, 0, 6 ) >= 1 && cogRadius( 300, 1, 6 ) >= 1 && cogTextPx( 1, 40, 60 ) >= 1 );
}

static void test_marker_icons()
{
    // Around 0, between the hole and 1, with eight teeth
    const std::vector<IconPoint> cog = cogOutline();
    int teeth = 0;
    for( size_t i = 0; i < cog.size(); ++i )
    {
        const float r = hypotf( cog[i].x, cog[i].y ), next = hypotf( cog[( i + 1 ) % cog.size()].x, cog[( i + 1 ) % cog.size()].y );
        CHECK( r > COG_HOLE + 0.05f && r < 1.001f );
        teeth += r < 0.9f && next > 0.9f;
    }
    CHECK( teeth == 8 );

    // An arrow to the side the corner goes, in a square of 1 x 1. Without a direction it has no side.
    const auto middle = []( const std::vector<IconPoint>& icon )
    {
        float top = 0;      // where the point of the arrow is
        for( const IconPoint& p : icon )
        {
            CHECK( p.x >= -0.001f && p.x <= 1.001f && p.y >= -0.001f && p.y <= 1.001f );
            if( p.y < 0.5f && fabsf( p.x - 0.5f ) > fabsf( top ) )
                top = p.x - 0.5f;
        }
        return top;
    };
    const std::vector<IconPoint> left = cornerIcon( 1 ), right = cornerIcon( -1 ), none = cornerIcon( 0 );
    CHECK( near2( middle( left ) * 100, -50 ) && near2( middle( right ) * 100, 50 ) && left.size() == right.size() );
    for( size_t i = 0; i < left.size() && i < right.size(); ++i )
        CHECK( fabsf( left[i].x + right[i].x - 1 ) < 0.001f && left[i].y == right[i].y );
    float sum = 0;
    for( const IconPoint& p : none )
        sum += p.x - 0.5f;
    CHECK( none.size() > 8 && fabsf( sum ) < 0.01f );
    middle( none );
}

static void test_bell()
{
    double pitch[2];
    for( const bool last : { false, true } )
    {
        const std::string wav = bellWav( last, 100 );
        const auto number = [&]( size_t at, int bytes ) { unsigned n = 0; for( int i = bytes; i-- > 0; ) n = n << 8 | (unsigned char)wav[at + i]; return n; };
        const size_t count = ( wav.size() - 44 ) / 2;
        CHECK( wav.substr( 0, 4 ) == "RIFF" && wav.substr( 8, 8 ) == "WAVEfmt " && wav.substr( 36, 4 ) == "data" );
        CHECK( number( 4, 4 ) == wav.size() - 8 && number( 40, 4 ) == wav.size() - 44 && number( 16, 4 ) == 16 );
        CHECK( number( 20, 2 ) == 1 && number( 22, 2 ) == 1 && number( 24, 4 ) == 44100 && number( 28, 4 ) == 88200 && number( 32, 2 ) == 2 && number( 34, 2 ) == 16 );
        // Loud, not cut off, without a click at either end, and most of it over before the usual next flash
        const auto sample = [&]( size_t i ) { return (int)(short)number( 44 + 2 * i, 2 ); };
        int peak = 0, late = 0, crossings = 0;
        for( size_t i = 0; i < count; ++i )
        {
            peak = std::max( peak, abs( sample( i ) ) );
            if( i > 44100 / 4 )
                late = std::max( late, abs( sample( i ) ) );
            if( i > 44100 / 4 && ( sample( i ) < 0 ) != ( sample( i - 1 ) < 0 ) )
                crossings++;    // only the lowest tone is left
        }
        CHECK( peak > 16000 && peak < 32000 && late < peak / 4 );
        CHECK( abs( sample( 0 ) ) < 50 && abs( sample( count - 1 ) ) < 50 );
        pitch[last] = crossings / 2.0 / ( ( count - 44100 / 4 ) / 44100.0 );
    }
    // Quieter as it sounds to the ear: half the volume is a quarter of the height
    const auto peak = []( int volume )
    {
        const std::string wav = bellWav( true, volume );
        int most = 0;
        for( size_t i = 44; i < wav.size(); i += 2 )
            most = std::max( most, abs( (int)(short)( (unsigned char)wav[i] | (unsigned char)wav[i + 1] << 8 ) ) );
        return most;
    };
    CHECK( abs( peak( 50 ) - peak( 100 ) / 4 ) < 5 && peak( MIN_BELL_VOLUME ) > 20 && peak( MIN_BELL_VOLUME ) < peak( 10 ) );
    CHECK( limitBellVolume( 0 ) == MIN_BELL_VOLUME && limitBellVolume( 1e99 ) == 100 && limitBellVolume( 42.4 ) == 42 );
    CHECK( fabs( pitch[0] - 880 ) < 15 && fabs( pitch[1] - 1320 ) < 15 );
}

static void test_marker_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( R"({"cmd":"cornerBell","on":true})", c ) && c.type == PanelCommand::CornerBell && c.on );
    CHECK( parsePanelCommand( R"({"cmd":"cornerBell","on":false})", c ) && c.type == PanelCommand::CornerBell && !c.on );
    CHECK( !parsePanelCommand( R"({"cmd":"cornerBell"})", c ) && !parsePanelCommand( R"({"cmd":"cornerBell","on":1})", c ) );
    for( const int volume : { 5, 42, 100 } )
        CHECK( parsePanelCommand( R"({"cmd":"bellVolume","value":)" + std::to_string( volume ) + "}", c ) && c.type == PanelCommand::BellVolume && c.bellVolume == volume );
    for( const char* bad : { "4", "101", "50.5", "\"50\"", "null" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"bellVolume","value":)" ) + bad + "}", c ) );
    CHECK( !parsePanelCommand( R"({"cmd":"bellVolume"})", c ) );
    CHECK( parsePanelCommand( R"({"cmd":"cornerMarkerAt","at":"brake"})", c ) && c.type == PanelCommand::CornerMarkerAt && c.on );
    CHECK( parsePanelCommand( R"({"cmd":"cornerMarkerAt","at":"lift"})", c ) && c.type == PanelCommand::CornerMarkerAt && !c.on );
    for( const int ms : { 100, 250, 2000 } )
        CHECK( parsePanelCommand( R"({"cmd":"cornerFlash","value":)" + std::to_string( ms ) + "}", c ) && c.type == PanelCommand::CornerFlash && c.flashMs == ms );
    for( const char* bad : { R"("toggle","overlay":"CornerMarkerLeft","on":true)", R"("toggle","overlay":"CornerMarkerRight","on":true)", R"("cornerMarkerAt")", R"("cornerMarkerAt","at":"")", R"("cornerMarkerAt","at":"turn")", R"("cornerMarkerAt","at":true)",
                             R"("cornerFlash")", R"("cornerFlash","value":99)", R"("cornerFlash","value":2001)", R"("cornerFlash","value":250.5)", R"("cornerFlash","value":"250")", R"("cornerFlash","value":null)" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":)" ) + bad + "}", c ) );
}

static void test_corner_metric()
{
    CHECK( validMetric( { "cornerDelta", "me" } ) && std::string( graphLabel( "cornerDelta" ) ) == "Corner Delta" );
    for( const char* who : { "reference", "mate1", "mate2", "" } )
        CHECK( !validMetric( { "cornerDelta", who } ) );
    CHECK( metricsClash( { "cornerDelta", "me" }, { "cornerDelta", "me" } ) && !metricsClash( { "cornerDelta", "me" }, { "delta", "me" } ) );

    // Read, also from a file: only the user's stays
    const auto isRead = []( const std::vector<Stack>& stacks )
    {
        return stacks.size() == 1 && stacks[0].panels.size() == 2 && metricsText( stacks[0].panels[0] ) == "slip me above cornerDelta me below gear me" &&
               metricsText( stacks[0].panels[1] ) == "slip me above cornerDelta me";
    };
    const Layout l = layoutFromText( R"([{"id":1,"x":1,"y":2,"w":300,"h":100,"panels":[
        {"id":1,"front":[{"graph":"cornerDelta","who":"mate1"},{"graph":"cornerDelta","who":"me"},{"graph":"slip","who":"me"}],"back":[{"graph":"cornerDelta","who":"reference"},{"graph":"gear","who":"me"}]},
        {"id":2,"front":[{"graph":"slip","who":"me"}],"back":[{"graph":"cornerDelta","who":"me"}]},
        {"id":3,"front":[{"graph":"cornerDelta","who":"mate2"}],"back":[]}]}])" );
    CHECK( isRead( l.stacks ) );
    CHECK( metricsText( reread( l ) ) == metricsText( l ) );
    PortableLayout file;
    std::string error;
    CHECK( parseLayoutFile( layoutFileText( portable( l ) ), file, error ) && isRead( file.stacks ) );
}

static bool near1( float a, float b )
{
    return fabsf( a - b ) < 1e-3f;
}

static Side sideOf( float offset, float turn )
{
    Side s;
    s.known = s.headingKnown = true;
    s.offset = offset;
    s.turn = turn;
    return s;
}

static void test_side_place()
{
    // On the side where the user is, so away from the reference. In the middle of that half from 3 m on.
    const float half = 200;
    for( const float way : { -1.0f, 1.0f } )
    {
        const auto place = [&]( float right ) { return way * sidePlace( sideOf( -way * right, 5 ), half ); };
        CHECK( place( 0 ) == 0 && near1( place( 1.5f ), 50 ) && near1( place( 3 ), 100 ) && near1( place( 10 ), 100 ) );
    }
    Side s = sideOf( 2, 5 );
    s.known = false;
    CHECK( sidePlace( s, half ) == 0 );
}

static void test_side_chevrons()
{
    // 0.8 of the height, and up to half of the strip at 20 degrees per second: one for each 0.62 of the height
    const auto count = []( float turn ) { return sideChevrons( sideOf( 0, turn ), 200, 24 ).size(); };
    CHECK( count( 0 ) == 0 && count( 1.9f ) == 0 && count( -1.9f ) == 0 );
    CHECK( count( 2 ) == 2 && count( 10 ) == 7 && count( 20 ) == 13 && count( 90 ) == 13 && count( -10 ) == 7 );
    Side unknown = sideOf( 0, 10 );
    unknown.headingKnown = false;
    CHECK( sideChevrons( unknown, 200, 24 ).empty() );
    // Without a known side they are in the middle
    unknown = sideOf( 3, 10 );
    unknown.known = false;
    CHECK( near1( sideChevrons( unknown, 200, 24 )[0][0].x, sideChevrons( sideOf( 0, 10 ), 200, 24 )[0][0].x ) );

    // Inside the strip with their outline, whatever its size: of the window and of VR, narrow and wide
    for( const float half : { 10.0f, 49.0f, 198.0f, 700.0f, 2040.0f } )
        for( const float row : { 8.0f, 26.0f, 116.0f, 400.0f } )
            for( const int percent : { 100, 150, 300 } )
                for( const float turn : { -40.0f, -2.0f, 2.0f, 12.0f, 40.0f } )
                    for( const float offset : { -5.0f, -1.0f, 0.0f, 3.0f } )
                    {
                        const float h = cornerStripHeight( row, percent ), edge = sideOutline( h );
                        const auto list = sideChevrons( sideOf( offset, turn ), half, h );
                        CHECK( !list.empty() );
                        float first = INFINITY, last = -INFINITY;
                        for( const auto& points : list )
                        {
                            float from = INFINITY, to = -INFINITY;
                            for( const IconPoint& p : points )
                            {
                                CHECK( p.y - edge >= -0.01f && p.y + edge <= h + 0.01f );
                                from = std::min( from, p.x );
                                to = std::max( to, p.x );
                            }
                            CHECK( to > from );
                            // The tip is where to turn, halfway down
                            const float tip = turn > 0 ? to : from;
                            CHECK( std::any_of( points.begin(), points.end(), [&]( const IconPoint& p ) { return p.x == tip && near1( p.y, h / 2 ); } ) );
                            first = std::min( first, from - edge );
                            last = std::max( last, to + edge );
                        }
                        CHECK( first >= -half - 0.01f && last <= half + 0.01f );
                        CHECK( fabsf( ( first + last ) / 2 - sidePlace( sideOf( offset, turn ), half ) ) < 0.01f );
                        if( offset >= 3 )
                            CHECK( last <= 0.01f );
                        if( offset <= -3 )
                            CHECK( first >= -0.01f );
                    }
}

static void test_side_sample()
{
    // It is a widget now, and no metric. Its size isn't a setting any more either.
    CHECK( !validMetric( { "referenceSide", "me" } ) && !graphLabel( "referenceSide" ) );
    PanelCommand c;
    CHECK( !parsePanelCommand( R"({"cmd":"sideSize","value":150})", c ) );

    // Made up for Move & resize: on both sides, with chevrons both ways
    int seen = 0;
    for( double t = 0; t < 40; t += 0.1 )
    {
        const Side s = sampleSide( t );
        CHECK( s.known && s.headingKnown && fabsf( s.offset ) <= SIDE_FULL && fabsf( s.turn ) <= TURN_FULL );
        if( fabsf( s.offset ) > 2 && fabsf( s.turn ) > TURN_LEAST )
            seen |= 1 << ( ( s.offset > 0 ) + 2 * ( s.turn > 0 ) );
    }
    CHECK( seen == 15 );
}

// ---- Strips above and below the panels ----

// Panels of one stack, each as "front | back" with metrics like "slip me, gear me"
static std::string oldStack( const std::vector<std::string>& panels, int top = 0 )
{
    const auto list = []( const std::string& metrics )
    {
        std::string json;
        std::istringstream in( metrics );
        for( std::string graph, who; in >> graph >> who; )
            json += ( json.empty() ? "" : "," ) + std::string( "{\"graph\":\"" ) + graph + "\",\"who\":\"" + who + "\"}";
        return "[" + json + "]";
    };
    std::string json;
    for( size_t i = 0; i < panels.size(); ++i )
    {
        const size_t bar = panels[i].find( '|' );
        json += ( i ? "," : "" ) + std::string( "{\"id\":" ) + std::to_string( i + 1 ) + ",\"front\":" + list( panels[i].substr( 0, bar ) )
              + ",\"back\":" + list( bar == std::string::npos ? "" : panels[i].substr( bar + 1 ) ) + "}";
    }
    return "[{\"id\":1,\"x\":100,\"y\":600,\"w\":800,\"h\":120,\"top\":" + std::to_string( top ) + ",\"panels\":[" + json + "]}]";
}

static void test_strip_convert()
{
    const auto isRead = []( const std::vector<std::string>& panels, const std::string& want, int top = 0 )
    {
        const Layout l = layoutFromText( oldStack( panels, -1 ) );
        const std::string text = metricsText( l );
        CHECK( text == want && l.stacks[0].top == top - 1 );
        if( text != want || l.stacks[0].top != top - 1 )
            printf( "  %s, top %d\n", text.c_str(), l.stacks[0].top );
        CHECK( layoutText( reread( l ) ) == layoutText( l ) );  // nothing more to move the second time
    };
    // Among the curves
    isRead( { "slip me gear me" }, "#1 [1: slip me below gear me]" );
    isRead( { "gear me slip me" }, "#1 [1: slip me below gear me]" );
    isRead( { "slip me gear me | gear reference gear mate1" }, "#1 [1: slip me below gear me, gear reference, gear mate1]" );
    isRead( { "slip me | cornerDelta me speed me" }, "#1 [1: slip me / speed me above cornerDelta me]" );
    isRead( { "cornerDelta me | speed me gear me" }, "#1 [1: speed me above cornerDelta me below gear me]" );
    isRead( { "slip me | gear reference gear me gear reference cornerDelta mate1" }, "#1 [1: slip me below gear reference, gear me]" );

    // Panels with only strips: the first, one in the middle, the last, several, and the first two
    isRead( { "gear me", "slip me", "speed me" }, "#1 [2: slip me above gear me] [3: speed me]", 1 );
    isRead( { "slip me", "gear me", "speed me" }, "#1 [1: slip me below gear me] [3: speed me]" );
    isRead( { "slip me", "speed me", "gear me" }, "#1 [1: slip me] [2: speed me below gear me]" );
    isRead( { "slip me gear me", "gear me | gear reference", "cornerDelta me" }, "#1 [1: slip me below gear me, gear reference, cornerDelta me]" );
    isRead( { "gear me", "cornerDelta me | gear reference", "slip me | cornerDelta me gear mate1" },
            "#1 [3: slip me above gear me, gear reference, cornerDelta me below gear mate1]", 2 );
    // No panel has a curve
    isRead( { "gear me" }, "#1 [1: slip me below gear me]" );
    isRead( { "cornerDelta me | gear reference" }, "#1 [1: slip me above cornerDelta me below gear reference]" );
    isRead( { "gear me", "cornerDelta me", "gear mate1" }, "#1 [1: slip me below gear me, cornerDelta me, gear mate1]" );
    // Nothing valid
    CHECK( layoutFromText( oldStack( { "cornerDelta mate1", "fuel me" } ) ).stacks.empty() );

    // The new form. A strip is on one side only, curves aren't strips, and at most all five are on a side
    const Layout l = layoutFromText( R"([{"id":1,"panels":[{"id":1,"front":[{"graph":"slip","who":"me"},{"graph":"gear","who":"me"}],"back":[],
        "above":[{"graph":"gear","who":"me"},{"graph":"speed","who":"me"},{"graph":"gear","who":"me"},7,{"graph":"cornerDelta","who":"mate1"}],
        "below":[{"graph":"cornerDelta","who":"me"},{"graph":"gear","who":"me"},{"graph":"gear","who":"mate2"}]}]}])" );
    CHECK( metricsText( l ) == "#1 [1: slip me above gear me below cornerDelta me, gear mate2]" );
    CHECK( layoutText( reread( l ) ) == layoutText( l ) );
    CHECK( metricsText( layoutFromText( R"([{"id":1,"panels":[{"id":1,"front":[],"back":[],"above":"gear","below":{"graph":"gear"}},{"id":2,"front":[{"graph":"g","who":"me"}],"above":null}]}])" ) ) == "#1 [2: g me]" );

    // From before panels had several metrics
    const auto converted = []( const std::string& panels, Layout& out )
    {
        picojson::value v;
        CHECK( picojson::parse( v, "[{\"id\":1,\"x\":1,\"y\":600,\"w\":600,\"h\":100,\"top\":0,\"panels\":[" + panels + "]}]" ).empty() );
        std::vector<std::string> leftOut;
        out = Layout();
        CHECK( convertOldLayout( v, "Own", out, leftOut ) && layoutText( reread( out ) ) == layoutText( out ) );
        return metricsText( out );
    };
    Layout old;
    CHECK( converted( R"({"id":1,"graph":"gear","who":"me"},{"id":2,"graph":"slip","who":"me"},{"id":3,"graph":"gear","who":"mate","name":"Pauly"})", old ) == "#1 [2: slip me above gear me below gear mate1]" );
    CHECK( old.stacks[0].top == 1 && old.mates[0] == "Pauly" );
    CHECK( converted( R"({"id":1,"graph":"gear","who":"me"})", old ) == "#1 [1: slip me below gear me]" && old.stacks[0].top == 0 );

    // Files and saved layouts are read the same way
    PortableLayout file;
    std::string error;
    CHECK( parseLayoutFile( R"({"slide_guide_layout":1,"name":"Race","screen":[1920,1080],"stacks":)" + oldStack( { "slip me gear me", "cornerDelta me" } ) + "}", file, error ) );
    Layout fromFile;
    fromFile.stacks = file.stacks;
    CHECK( metricsText( fromFile ) == "#1 [1: slip me below gear me, cornerDelta me]" );
}

static void test_strip_rules()
{
    CHECK( isStrip( "gear" ) && isStrip( "cornerDelta" ) && !isStrip( "slip" ) && !isStrip( "" ) );
    Layout l = oneStack( 2 );
    const std::string text = layoutText( l );
    CHECK( !addPanel( l, 1, true, { "gear", "me" } ) && !addStack( l, { "cornerDelta", "me" }, 1920, 1080 ) && layoutText( l ) == text );

    // The anchor row stays when a panel goes with its strips
    CHECK( dropMetric( l, { "gear", "me" }, 0, DropAt::StripAbove, 1, 1920, 1080 ) == DropResult::Done );
    CHECK( dropMetric( l, { GRAPHS[0].id, "mate1" }, 1, DropAt::Remove, 0, 1920, 1080 ) == DropResult::Done );
    CHECK( l.stacks[0].top == 1 && l.stacks[0].panels.size() == 1 && l.stacks[0].panels[0].above.empty() );

    for( const char* at : { "stripAbove", "stripBelow" } )
    {
        PanelCommand c;
        CHECK( parsePanelCommand( dropMetricJson( { "gear", "me" }, 0, at, 2 ), c ) && c.type == PanelCommand::DropMetric && c.panel == 2 );
        CHECK( c.dropAt == ( std::string( at ) == "stripAbove" ? DropAt::StripAbove : DropAt::StripBelow ) );
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"dropMetric","graph":"gear","who":"me","at":")" ) + at + "\"}", c ) );    // no panel
    }
}

// Panels with strips on none, the middle one or all of them
static Stack stripStack( int panels, int strips, int top, int rowH )
{
    Stack s = oneStack( panels, top ).stacks[0];
    s.row.h = rowH;
    for( int i = 0; i < panels; ++i )
        if( strips == 2 || strips == 1 && i == panels / 2 )
        {
            s.panels[i].above = { { "cornerDelta", "me" }, { "gear", "me" } };
            s.panels[i].below = { { "gear", "reference" }, { "gear", "mate1" } };
        }
    return s;
}

static void test_strip_heights()
{
    Panel p;
    p.above = { { "gear", "me" }, { "cornerDelta", "me" } };
    p.below = { { "gear", "reference" } };
    const float h = 116;    // inside the border of a row of 120
    const int full = (int)gearStripHeight( h, false ), thin = (int)gearStripHeight( h, true );
    std::vector<StripShape> s = stripShapes( p, true, 120, 200, true );
    CHECK( s.size() == 2 && s[0].metric == &p.above[0] && s[0].height == full && !s[0].thin && s[1].height == (int)cornerStripHeight( h, 200 ) && !s[1].thin );
    s = stripShapes( p, false, 120, 200, true );
    CHECK( s.size() == 2 && s[0].height == thin && s[0].thin && !s[1].metric && s[1].height == full );  // who was quickest is the lowest one
    CHECK( stripShapes( p, false, 120, 200, false ).size() == 1 );
    p.above.erase( p.above.begin() );
    CHECK( !stripShapes( p, false, 120, 100, false )[0].thin );     // now it is the panel's first gear

    Stack stack = stripStack( 3, 1, 0, 120 );
    const std::vector<ItemShape> items = stackShape( stack, stack.row.w, 120, 100, 100, { true } );
    const int corners = (int)cornerStripHeight( h, 100 );
    CHECK( items.size() == 3 && items[0].above == 0 && items[0].body == 120 && items[0].below == full && items[0].height() == 120 + full );
    CHECK( items[1].above == corners + full && items[1].body == 120 && items[1].below == 2 * thin && items[2].height() == 120 );
    // Where the anchor row is
    const int all = items[0].height() + items[1].height() + items[2].height();
    const auto isSpan = [&]( int top, int before ) { const StackSpan span = stackSpan( items, top, 120 ); return span.before == before && span.height == all; };
    CHECK( isSpan( 0, 0 ) && isSpan( -1, items[0].height() + items[1].above ) && isSpan( -2, all - 120 ) );
    CHECK( isSpan( 1, -120 ) && isSpan( 2, -240 ) && isSpan( -3, all ) && isSpan( -4, all + 120 ) );
}

static void test_strip_geometry()
{
    const int W = 2560, H = 1440;
    for( int panels = 1; panels <= (int)MAX_PANELS; ++panels )
    for( int strips = 0; strips <= 2; ++strips )
    for( int top = -6; top <= 2; ++top )
    for( const int rowH : { 32, 120, 143, 144, 400 } )
    for( const int cornerSize : { 100, 300 } )
    for( const bool drivers : { false, true } )
    {
        const Stack s = stripStack( panels, strips, top, rowH );
        const std::vector<bool> shown( panels, drivers );
        const auto span = [&]( int h ) { return stackSpan( stackShape( s, s.row.w, h, 100, cornerSize, shown ), s.top, h ); };
        const auto total = [&]( int h ) { return span( h ).height; };
        for( const int percent : { 25, 100, 200 } )
        {
            const RowRect row = zoomRow( s.row, percent, W, H );
            const RowRect window = stackWindow( row, span( row.h ) );
            const int least = minShownRow( percent );
            const int h = rowHeightFor( window.h, total, least );
            CHECK( h == row.h );
            const RowRect back = stackRow( window, h, span( h ) );
            CHECK( sameRect( back, row ) && sameRect( stackWindow( back, span( back.h ) ), window ) );
            CHECK( sameRect( unzoomRow( back, true, s.row, percent, W, H ), s.row ) );

            // The anchor row's panel is there, with the others and all strips in the window
            const std::vector<ItemShape> items = stackShape( s, row.w, row.h, percent, cornerSize, shown );
            int y = window.y;
            for( int i = 0; i < panels; ++i )
            {
                CHECK( items[i].body == row.h && items[i].above >= 0 && items[i].below >= 0 );
                if( i == -top )
                    CHECK( y + items[i].above == row.y );
                y += items[i].height();
            }
            CHECK( y == window.y + window.h );

            // Made higher or lower by single pixels: rows never go the other way, and what is left over is less than one step
            int last = h;
            for( int more = 1; more <= 40; ++more )
            {
                const int now = rowHeightFor( window.h + more, total, least );
                CHECK( now >= last && total( now ) <= window.h + more && total( now + 1 ) > window.h + more );
                last = now;
            }
            last = h;
            for( int less = 1; less <= 40; ++less )
            {
                const int now = rowHeightFor( window.h - less, total, least );
                CHECK( now <= last && now >= least && ( now == least || total( now ) <= window.h - less ) );
                last = now;
            }
        }

        // In VR the anchor row is in the same place too, also with a height of its own
        for( const float height : { 0.0f, 0.12f } )
        for( const float pitch : { 0.0f, 25.0f } )
        for( const float yaw : { 0.0f, -40.0f } )
        {
            VrPlacement vr = s.vr;
            vr.heightM = height; vr.pitchDeg = pitch; vr.yawDeg = yaw;
            const StackSpan px = span( rowH );
            const VrPlacement whole = stackVr( vr, (float)s.row.w, (float)rowH, px );
            const float rowM = height > 0 ? height : vr.widthM * rowH / s.row.w;
            const float wholeM = whole.heightM > 0 ? whole.heightM : rowM;
            CHECK( fabsf( wholeM - rowM * px.height / rowH ) < 1e-5f && whole.widthM == vr.widthM );
            PanelSpot spot = { {}, whole.posX, whole.posY, whole.posZ, 0 };
            moveUp( spot, whole, wholeM / 2 - ( px.before + rowH / 2.0f ) * rowM / rowH );
            CHECK( fabsf( spot.x - vr.posX ) < 1e-4f && fabsf( spot.y - vr.posY ) < 1e-4f && fabsf( spot.z - vr.posZ ) < 1e-4f );
        }
    }

    // A new stack isn't put on another one's strips
    Layout l;
    l.stacks.push_back( stripStack( 1, 2, 0, 120 ) );
    l.stacks[0].row = { 40, 40, 1000, 120 };
    CHECK( addStack( l, { "slip", "me" }, 1920, 1080 ) );
    const RowRect a = stackWindow( l.stacks[0] ), b = stackWindow( l.stacks[1] );
    CHECK( a.h > 120 && ( b.y >= a.y + a.h || b.y + b.h <= a.y || b.x >= a.x + a.w || b.x + b.w <= a.x ) );
}

// ---- Widgets in stacks ----

// Like "#1 top 0 [1 cornerList 3] #2 top 0 [2]": a number is a panel, a name a widget
static std::string itemsText( const Layout& l )
{
    std::string text;
    for( const Stack& s : l.stacks )
    {
        text += ( text.empty() ? "#" : " #" ) + std::to_string( s.id ) + " top " + std::to_string( s.top ) + " [";
        for( const Panel& p : s.panels )
            text += ( &p == &s.panels[0] ? "" : " " ) + ( p.isWidget() ? p.widget : std::to_string( p.id ) );
        text += "]";
    }
    return text;
}

// On screen, and where its middle is in VR and how large it is there. In a stack with panels: a panel's row.
struct ItemSpot
{
    RowRect rect;
    float   x, y, z, w, h;
};

static std::map<int,ItemSpot> itemSpots( const Layout& l )
{
    std::map<int,ItemSpot> spots;
    for( const Stack& s : l.stacks )
    {
        const std::vector<ItemShape> items = stackShape( s, s.row.w, s.row.h, 100, DEFAULT_CORNER_SIZE, {} );
        const StackSpan span = stackSpan( items, s.top, s.row.h );
        const RowRect window = stackWindow( s.row, span );
        const VrPlacement whole = stackVr( s.vr, (float)s.row.w, (float)s.row.h, span );
        const float perX = s.vr.widthM / s.row.w, perY = s.vr.heightM > 0 ? s.vr.heightM / s.row.h : perX;
        int y = 0;
        for( size_t i = 0; i < items.size(); ++i )
        {
            y += items[i].above;
            VrPlacement at = whole;
            moveVrUp( at, ( span.height / 2.0f - y - items[i].body / 2.0f ) * perY );
            spots[s.panels[i].id] = { { window.x + ( window.w - items[i].width ) / 2, window.y + y, items[i].width, items[i].body },
                                      at.posX, at.posY, at.posZ, items[i].width * perX, items[i].body * perY };
            y += items[i].body + items[i].below;
        }
    }
    return spots;
}

// Whole pixels: half of one can be lost, and VR moves with it
static bool sameItemSpot( const ItemSpot& a, const ItemSpot& b )
{
    const auto near1 = []( int x, int y ) { return abs( x - y ) <= 1; };
    const auto close = []( float x, float y ) { return fabsf( x - y ) < 0.0015f; };
    return near1( a.rect.x, b.rect.x ) && near1( a.rect.y, b.rect.y ) && near1( a.rect.w, b.rect.w ) && near1( a.rect.h, b.rect.h )
        && close( a.x, b.x ) && close( a.y, b.y ) && close( a.z, b.z ) && close( a.w, b.w ) && close( a.h, b.h );
}

static bool place( Layout& l, const char* widget, DropAt at, int next = 0 ) { return placeWidget( l, widget, at, next, 1920, 1080 ); }
static int widgetId( const Layout& l, const char* widget )
{
    const Panel* const p = findWidget( l, widget );
    return p ? p->id : 0;
}

// Reading what was written gives the same, and nothing is left out
static bool staysReadable( const Layout& l )
{
    const std::string text = layoutText( reread( l ) );
    return layoutText( reread( reread( l ) ) ) == text && itemsText( reread( l ) ) == itemsText( l );
}

static void test_items_kinds()
{
    CHECK( vrSlotOf( "cornerList" ) == VR_SLOT_CORNER_LIST && vrSlotOf( "cornerMarkerLeft" ) == VR_SLOT_CORNER_MARKER_LEFT && vrSlotOf( "cornerMarkerRight" ) == VR_SLOT_CORNER_MARKER_RIGHT );
    CHECK( vrSlotOf( "referenceSide" ) == VR_SLOT_REFERENCE_SIDE && vrSlotOf( "cornerTime" ) == VR_SLOT_CORNER_TIME );
    CHECK( vrSlotOf( "" ) == -1 && vrSlotOf( "slip" ) == -1 && !widgetKind( "" ) && !widgetKind( "slip" ) );
    for( const WidgetKind& k : WIDGETS )
        CHECK( vrSlotOf( k.id ) >= (int)MAX_STACKS && widgetKind( k.id ) == &k && k.h >= k.minH );

    Layout l = oneStack( 1 );
    CHECK( widgetSlot( l.stacks[0] ) == -1 && place( l, "cornerMarkerRight", DropAt::NewStack ) && widgetSlot( l.stacks[1] ) == VR_SLOT_CORNER_MARKER_RIGHT );
    CHECK( place( l, "cornerMarkerLeft", DropAt::Below, widgetId( l, "cornerMarkerRight" ) ) && widgetSlot( l.stacks[1] ) == VR_SLOT_CORNER_MARKER_LEFT );
    CHECK( place( l, "cornerList", DropAt::Below, 1 ) && widgetSlot( l.stacks[0] ) == -1 );
}

static void test_items_json()
{
    const std::string items = R"([{"id":1,"x":10,"y":20,"w":600,"h":100,"top":-1,"panels":[{"id":7,"widget":"cornerList","w":400,"h":300},)"
        R"({"id":1,"front":[{"graph":"slip","who":"me"}]},{"id":8,"widget":"cornerMarkerLeft"},{"id":9,"widget":"cornerList"},{"id":10,"widget":"new"},{"id":7,"widget":"cornerMarkerRight"}]},)"
        R"({"id":2,"w":10,"h":10,"panels":[{"id":11,"widget":"cornerMarkerLeft"},{"id":12,"widget":"cornerMarkerRight","w":1,"h":1e9}]}])";
    const Layout l = layoutFromText( items );
    CHECK( itemsText( l ) == "#1 top -1 [cornerList 1 cornerMarkerLeft] #2 top 0 [cornerMarkerRight]" );
    CHECK( l.stacks.at( 0 ).panels.at( 0 ).w == 400 && l.stacks[0].panels[0].h == 300 && l.stacks[0].panels.at( 2 ).w == 220 && l.stacks[0].panels[2].h == 220 );
    CHECK( l.stacks.at( 1 ).panels.at( 0 ).w == MIN_ROW_HEIGHT && l.stacks[1].panels[0].h == 16384 && l.stacks[1].row.w == MIN_ROW_HEIGHT && l.stacks[1].row.h == 16384 );
    CHECK( staysReadable( l ) );
    const picojson::value v = layoutToJson( l );
    CHECK( v.get( 0 ).get( "panels" ).get( 0 ).serialize() == R"({"h":300,"id":7,"w":400,"widget":"cornerList"})" );
    CHECK( layoutText( layoutFromText( layoutText( l ) ) ) == layoutText( l ) );

    // More than fit: 5 panels, and widgets after them; 4 stacks with panels, and widgets after them
    std::string panels, stacks;
    for( int i = 1; i <= 6; ++i )
        panels += R"({"id":)" + std::to_string( i ) + R"(,"front":[{"graph":"slip","who":"me"}]},)";
    CHECK( itemsText( layoutFromText( R"([{"id":1,"panels":[)" + panels + R"({"id":9,"widget":"cornerList"}]}])" ) ) == "#1 top 0 [1 2 3 4 5 cornerList]" );
    for( int i = 1; i <= 5; ++i )
        stacks += R"({"id":)" + std::to_string( i ) + R"(,"panels":[{"id":)" + std::to_string( i ) + R"(,"front":[{"graph":"slip","who":"me"}]}]},)";
    CHECK( itemsText( layoutFromText( "[" + stacks + R"({"id":9,"panels":[{"id":9,"widget":"cornerList"}]}])" ) ) == "#1 top 0 [1] #2 top 0 [2] #3 top 0 [3] #4 top 0 [4] #9 top 0 [cornerList]" );

    // Settings from before panels had several metrics, and strips that look for a panel
    Layout old;
    std::vector<std::string> leftOut;
    CHECK( convertOldLayout( parsed( R"([{"id":1,"panels":[{"id":1,"graph":"slip","who":"me"},{"id":2,"widget":"cornerList"}]}])" ), "Own", old, leftOut ) && itemsText( old ) == "#1 top 0 [1 cornerList]" );
    CHECK( itemsText( layoutFromText( R"([{"id":1,"panels":[{"id":2,"widget":"cornerList"},{"id":1,"front":[{"graph":"gear","who":"me"}]}]}])" ) ) == "#1 top 0 [cornerList 1]" );
    const Layout strips = layoutFromText( R"([{"id":1,"top":-2,"panels":[{"id":1,"front":[{"graph":"slip","who":"me"}]},{"id":2,"widget":"cornerList"},{"id":3,"front":[{"graph":"gear","who":"me"}]}]}])" );
    CHECK( itemsText( strips ) == "#1 top -2 [1 cornerList]" && metricsText( strips.stacks[0].panels[0] ) == "slip me below gear me" );
}

static void test_items_start()
{
    Layout l;
    CHECK( place( l, "cornerList", DropAt::NewStack ) && l.stacks.size() == 1 );
    const std::string list = layoutText( l );
    const Layout start = orStartLayout( l );
    CHECK( itemsText( start ) == "#1 top 0 [cornerList] #2 top 0 [2]" && metricsText( start.stacks[1].panels[0] ) == "slip me" );
    CHECK( layoutText( orStartLayout( start ) ) == layoutText( start ) && layoutText( l ) == list );
}

static void test_items_float()
{
    Layout l = oneStack( 1 );
    CHECK( place( l, "cornerList", DropAt::NewStack ) && place( l, "cornerMarkerLeft", DropAt::NewStack ) && place( l, "cornerMarkerRight", DropAt::NewStack ) );
    CHECK( itemsText( l ) == "#1 top 0 [1] #2 top 0 [cornerList] #3 top 0 [cornerMarkerLeft] #4 top 0 [cornerMarkerRight]" );
    // Where they were before they were widgets
    CHECK( sameRect( l.stacks[1].row, { 0, 160, 320, 260 } ) && fabsf( l.stacks[1].vr.posX + 0.35f ) < 1e-6f && l.stacks[1].vr.widthM == 0.25f && l.stacks[1].vr.posY == VrPlacement().posY );
    CHECK( sameRect( l.stacks[2].row, { 0, 430, 220, 220 } ) && l.stacks[2].vr.posX == -0.45f && l.stacks[2].vr.posY == 0 && l.stacks[2].vr.pitchDeg == 0 && l.stacks[2].vr.widthM == 0.15f );
    CHECK( sameRect( l.stacks[3].row, { 1700, 430, 220, 220 } ) && l.stacks[3].vr.posX == 0.45f );
    // The new ones are in the middle
    Layout more = oneStack( 1 );
    CHECK( place( more, "referenceSide", DropAt::NewStack ) && place( more, "cornerTime", DropAt::NewStack ) );
    CHECK( sameRect( more.stacks[1].row, { 704, 0, 512, 24 } ) && more.stacks[1].vr.posX == 0 && more.stacks[1].vr.posY == 0.12f && more.stacks[1].vr.widthM == 0.4f );
    CHECK( sameRect( more.stacks[2].row, { 860, 596, 200, 56 } ) && more.stacks[2].vr.posX == 0 && more.stacks[2].vr.posY == -0.1f && more.stacks[2].vr.widthM == 0.12f );

    // It floats already, and every panel is the layout's only one
    const std::string text = layoutText( l );
    for( const char* widget : { "cornerList", "cornerMarkerLeft", "cornerMarkerRight", "new", "" } )
        CHECK( !place( l, widget, DropAt::NewStack ) && !place( l, widget, DropAt::Front, 1 ) && !place( l, widget, DropAt::Remove, 1 ) && !place( l, widget, DropAt::Above, 99 ) );
    CHECK( !place( l, "cornerList", DropAt::Above, widgetId( l, "cornerList" ) ) && !removePanel( l, 1 ) && !addPanel( l, widgetId( l, "cornerList" ), true, { "slip", "me" } ) );
    CHECK( layoutText( l ) == text );
    CHECK( removePanel( l, widgetId( l, "cornerList" ) ) && l.stacks.size() == 3 && !findWidget( l, "cornerList" ) && staysReadable( l ) );

    // As large as it was in the stack, also in VR
    for( const float height : { 0.0f, 0.12f } )
    {
        l = oneStack( 2, 0, height );
        CHECK( place( l, "cornerMarkerRight", DropAt::Below, 1 ) );
        const int id = widgetId( l, "cornerMarkerRight" );
        l.stacks[0].panels[1].w = 300;
        l.stacks[0].panels[1].h = 100;
        const ItemSpot before = itemSpots( l )[id], one = itemSpots( l )[1];
        CHECK( splitPanel( l, id, 1920, 1080 ) && itemsText( l ) == "#1 top 0 [1 2] #2 top 0 [cornerMarkerRight]" );
        const ItemSpot after = itemSpots( l )[id];
        CHECK( sameRect( l.stacks[1].row, { 1620, 490, 300, 100 } ) && fabsf( after.w - before.w ) < 1e-5f && fabsf( after.h - before.h ) < 1e-5f );
        CHECK( sameItemSpot( itemSpots( l )[1], one ) );
    }
}

static void test_items_operations()
{
    // Between panels: whatever is in the anchor row stays in it
    for( int top = -2; top <= 0; ++top )
        for( int next = 1; next <= 3; ++next )
            for( const DropAt at : { DropAt::Above, DropAt::Below } )
            {
                Layout l = oneStack( 3, top );
                const int anchor = l.stacks[0].panels[-top].id;
                const ItemSpot before = itemSpots( l )[anchor];
                CHECK( place( l, "cornerList", at, next ) && l.stacks[0].panels[-l.stacks[0].top].id == anchor && sameItemSpot( itemSpots( l )[anchor], before ) );
                const int id = widgetId( l, "cornerList" );
                CHECK( l.stacks.size() == 1 && l.stacks[0].panels[next - ( at == DropAt::Above )].id == id && staysReadable( l ) );
                CHECK( !place( l, "cornerList", at, next ) );   // it is there already

                // Up and down through the stack, and out of it
                for( const bool up : { true, false } )
                    while( movePanel( l, id, up ) )
                        CHECK( l.stacks[0].panels[-l.stacks[0].top].id == anchor && sameItemSpot( itemSpots( l )[anchor], before ) );
                CHECK( l.stacks[0].panels.back().id == id && removePanel( l, id ) && layoutText( l ) == layoutText( oneStack( 3, top ) ) );
            }

    // To another stack, with its size
    Layout l = oneStack( 2 );
    CHECK( addStack( l, { "speed", "me" }, 1920, 1080 ) && place( l, "cornerList", DropAt::Above, 2 ) );
    const int list = widgetId( l, "cornerList" );
    l.stacks[0].panels[1].w = 111;
    CHECK( place( l, "cornerList", DropAt::Below, 3 ) && itemsText( l ) == "#1 top 0 [1 2] #2 top 0 [3 cornerList]" && findPanel( l, list )->w == 111 );
    CHECK( placePanel( l, 1, false, list ) && itemsText( l ) == "#1 top 1 [2] #2 top 0 [3 cornerList 1]" );
    CHECK( placePanel( l, 2, true, list ) && itemsText( l ) == "#2 top 0 [3 2 cornerList 1]" && staysReadable( l ) );

    // Metrics don't go to widgets
    const std::string text = layoutText( l );
    for( const DropAt at : { DropAt::Front, DropAt::Back, DropAt::Above, DropAt::Below, DropAt::StripAbove, DropAt::StripBelow } )
        CHECK( dropMetric( l, { "slip", "reference" }, 0, at, list, 1920, 1080 ) == DropResult::Invalid && dropMetric( l, { "slip", "reference" }, list, at, 1, 1920, 1080 ) == DropResult::Invalid );
    CHECK( layoutText( l ) == text );
}

// With nothing in the anchor row: what the widget is placed next to stays where it is, and also when the widget goes again
static void test_items_no_anchor()
{
    for( const float height : { 0.0f, 0.12f } )
        for( const int count : { 1, 3 } )
            for( const int top : { 1, 2, -count, -count - 1 } )
                for( int next = 1; next <= count; ++next )
                    for( const DropAt at : { DropAt::Above, DropAt::Below } )
                    {
                        Layout l = oneStack( count, top, height );
                        const ItemSpot before = itemSpots( l )[next];
                        CHECK( place( l, "cornerList", at, next ) && sameItemSpot( itemSpots( l )[next], before ) && staysReadable( l ) );
                        CHECK( removePanel( l, widgetId( l, "cornerList" ) ) && sameItemSpot( itemSpots( l )[next], before ) );
                    }

    // The example of a list above the only panel, one row below the anchor row
    Layout l = oneStack( 2, 0 );
    CHECK( removePanel( l, 1 ) && l.stacks[0].top == 1 );
    const int y = itemSpots( l )[2].rect.y;
    CHECK( place( l, "cornerList", DropAt::Above, 2 ) && itemSpots( l )[2].rect.y == y );

    // The one in the anchor row goes: the item above it stays, or else the one below it
    for( const int first : { 0, 1, 2 } )
    {
        l = oneStack( 2 );
        CHECK( place( l, "cornerList", DropAt::Above, 1 ) );
        const int list = widgetId( l, "cornerList" );
        for( int i = 0; i < first; ++i )
            CHECK( movePanel( l, list, false ) );
        l.stacks[0].top = -first;
        CHECK( dropMetric( l, { "gear", "me" }, 0, DropAt::StripAbove, 2, 1920, 1080 ) == DropResult::Done );
        const int stays = first == 2 ? 2 : 1;
        const ItemSpot before = itemSpots( l )[stays];
        CHECK( removePanel( l, list ) && sameItemSpot( itemSpots( l )[stays], before ) );
    }
}

static void test_items_limits()
{
    const Metric me = { "slip", "me" };
    Layout l = oneStack( MAX_PANELS );
    for( const WidgetKind& k : WIDGETS )
        CHECK( place( l, k.id, DropAt::Below, 1 ) );
    CHECK( l.stacks[0].panels.size() == MAX_PANELS + 5 && !canAddPanel( l, l.stacks[0] ) && canAddStack( l ) && staysReadable( l ) );
    CHECK( !addPanel( l, 1, true, me ) && dropMetric( l, me, 0, DropAt::Below, 1, 1920, 1080 ) == DropResult::TooManyPanels );

    // 4 stacks with panels, and all widgets floating
    l = oneStack( 2 );
    while( l.stacks.size() < MAX_STACKS )
        CHECK( addStack( l, me, 1920, 1080 ) );
    for( const WidgetKind& k : WIDGETS )
        CHECK( place( l, k.id, DropAt::NewStack ) );
    CHECK( l.stacks.size() == MAX_STACKS + 5 && staysReadable( l ) );
    const std::string text = layoutText( l );
    const int list = widgetId( l, "cornerList" );
    CHECK( !canAddStack( l ) && !canAddPanel( l, *findStack( l, 5 ) ) && canAddPanel( l, l.stacks[0] ) );
    CHECK( !addStack( l, me, 1920, 1080 ) && !splitPanel( l, 1, 1920, 1080 ) && !placePanel( l, 1, true, list ) && !placePanel( l, 3, true, list ) );
    CHECK( dropMetric( l, me, 0, DropAt::NewStack, 0, 1920, 1080 ) == DropResult::TooManyStacks && layoutText( l ) == text );

    // The only panel of all stays, whatever else there is
    l = oneStack( 1 );
    CHECK( place( l, "cornerList", DropAt::Above, 1 ) && !removePanel( l, 1 ) );
    CHECK( dropMetric( l, { GRAPHS[0].id, "mate1" }, 1, DropAt::Remove, 0, 1920, 1080 ) == DropResult::LastMetric );
    // But it can go somewhere else
    CHECK( splitPanel( l, 1, 1920, 1080 ) && itemsText( l ) == "#1 top 0 [cornerList] #2 top 0 [1]" && staysReadable( l ) );
    CHECK( placePanel( l, 1, false, widgetId( l, "cornerList" ) ) && itemsText( l ) == "#1 top -1 [cornerList 1]" );
}

// A stack changes from panels to widgets and back. What stays in it doesn't move, and is as large.
static void test_items_change_kind()
{
    for( const float height : { 0.0f, 0.12f } )
        for( const int first : { 0, 1, 2 } )    // where the panel is
        {
            Layout l = oneStack( 1, 0, height );
            CHECK( place( l, "cornerMarkerLeft", DropAt::Below, 1 ) && place( l, "cornerList", DropAt::Below, widgetId( l, "cornerMarkerLeft" ) ) );
            for( int i = 0; i < first; ++i )
                CHECK( movePanel( l, 1, false ) );
            CHECK( addStack( l, { "speed", "me" }, 1920, 1080 ) );
            const std::map<int,ItemSpot> before = itemSpots( l );
            const int marker = widgetId( l, "cornerMarkerLeft" ), list = widgetId( l, "cornerList" );
            CHECK( removePanel( l, 1 ) );
            const Stack& s = l.stacks[0];
            CHECK( panelCount( s ) == 0 && s.row.w == 320 && s.row.h == s.panels[-s.top].h && staysReadable( l ) );
            const std::map<int,ItemSpot> after = itemSpots( l );
            for( const int id : { marker, list } )
            {
                CHECK( after.at( id ).rect.w == before.at( id ).rect.w && after.at( id ).rect.h == before.at( id ).rect.h );
                CHECK( fabsf( after.at( id ).w - before.at( id ).w ) < 1e-5f && fabsf( after.at( id ).h - before.at( id ).h ) < 1e-5f );
            }
            // Those above it stay, those below it close the gap
            if( first == 1 )
                CHECK( sameItemSpot( after.at( marker ), before.at( marker ) ) && abs( after.at( list ).rect.y - before.at( list ).rect.y + 150 ) <= 1 );
            if( first != 1 )
                CHECK( sameItemSpot( after.at( marker ), before.at( marker ) ) && sameItemSpot( after.at( list ), before.at( list ) ) );

            // A panel comes with the size that it had, and the widget next to it stays
            for( const bool above : { true, false } )
            {
                Layout back = l;
                CHECK( addPanel( back, 4, true, { "slip", "me" } ) );   // so that its stack stays
                const std::map<int,ItemSpot> was = itemSpots( back );
                CHECK( placePanel( back, 4, above, marker ) && staysReadable( back ) );
                const std::map<int,ItemSpot> now = itemSpots( back );
                const Stack& with = back.stacks[0];
                CHECK( with.panels[-with.top].id == 4 && with.row.w == 1000 && with.row.h == 120 );
                CHECK( abs( now.at( marker ).rect.x + now.at( marker ).rect.w / 2 - was.at( marker ).rect.x - was.at( marker ).rect.w / 2 ) <= 1 && abs( now.at( marker ).rect.y - was.at( marker ).rect.y ) <= 1 );
                CHECK( fabsf( now.at( marker ).x - was.at( marker ).x ) < 0.002f && fabsf( now.at( marker ).y - was.at( marker ).y ) < 0.002f && fabsf( now.at( marker ).z - was.at( marker ).z ) < 0.002f );
                CHECK( fabsf( now.at( 4 ).w - was.at( 4 ).w ) < 1e-5f && fabsf( now.at( 4 ).h - was.at( 4 ).h ) < 1e-5f );
            }
        }
}

static void test_items_settle()
{
    // Widgets that join and leave each other stay in the middle, and nothing moves that stays
    Layout l = oneStack( 1 );
    CHECK( place( l, "cornerMarkerLeft", DropAt::NewStack ) );
    const int left = widgetId( l, "cornerMarkerLeft" );
    const ItemSpot before = itemSpots( l )[left];
    for( const DropAt at : { DropAt::Above, DropAt::Below } )
    {
        CHECK( place( l, "cornerList", at, left ) && l.stacks[1].row.w == 320 && l.stacks[1].row.h == 220 && sameItemSpot( itemSpots( l )[left], before ) );
        CHECK( fabsf( itemSpots( l )[widgetId( l, "cornerList" )].w - 320 * 0.15f / 220 ) < 1e-4f && staysReadable( l ) );
        CHECK( place( l, "cornerMarkerRight", at, left ) && sameItemSpot( itemSpots( l )[left], before ) );
        CHECK( removePanel( l, widgetId( l, "cornerList" ) ) && l.stacks[1].row.w == 220 && sameItemSpot( itemSpots( l )[left], before ) );
        CHECK( splitPanel( l, widgetId( l, "cornerMarkerRight" ), 1920, 1080 ) && l.stacks.size() == 3 && sameItemSpot( itemSpots( l )[left], before ) );
        CHECK( removePanel( l, widgetId( l, "cornerMarkerRight" ) ) );
    }

    // The one in the anchor row goes
    CHECK( place( l, "cornerList", DropAt::Below, left ) );
    const int list = widgetId( l, "cornerList" );
    const ItemSpot listBefore = itemSpots( l )[list];
    CHECK( removePanel( l, left ) && itemsText( l ) == "#1 top 0 [1] #2 top 0 [cornerList]" && l.stacks[1].row.h == 260 && sameItemSpot( itemSpots( l )[list], listBefore ) );
}

static void test_items_shape()
{
    Layout l = oneStack( 2 );
    CHECK( place( l, "cornerList", DropAt::Below, 1 ) );
    const Stack& s = l.stacks[0];
    const auto shape = [&]( int w, int h, int zoom ) { return stackShape( s, w, h, zoom, 100, {} )[1]; };
    ItemShape i = shape( 800, 150, 100 );
    CHECK( i.above == 0 && i.below == 0 && i.width == 320 && i.body == 260 );
    i = shape( 400, 75, 50 );
    CHECK( i.width == 160 && i.body == 130 );
    i = shape( 1600, 300, 200 );
    CHECK( i.width == 640 && i.body == 520 );
    i = shape( 160, 150, 100 );     // wider than the panels: smaller, in its own shape
    CHECK( i.width == 160 && i.body == 130 );
    CHECK( stackShape( s, 800, 150, 100, 100, {} )[0].width == 800 );
    for( const int w : { 1, 2, 30 } )
        CHECK( shape( w, 30, 25 ).width >= 1 && shape( w, 30, 25 ).body >= 1 && shape( w, 30, 25 ).width <= w );

    // From the window back to the row
    for( const int zoom : { 25, 100, 200 } )
    {
        const RowRect row = zoomRow( s.row, zoom, 2560, 1440 );
        const auto span = [&]( int h ) { return stackSpan( stackShape( s, row.w, h, zoom, 100, {} ), s.top, h ); };
        const RowRect window = stackWindow( row, span( row.h ) );
        const int h = rowHeightFor( window.h, [&]( int rowH ) { return span( rowH ).height; }, minShownRow( zoom ) );
        CHECK( h == row.h && sameRect( unzoomRow( stackRow( window, h, span( h ) ), true, s.row, zoom, 2560, 1440 ), s.row ) );
    }
}

static void test_items_resize()
{
    Layout l = oneStack( 1 );
    CHECK( place( l, "cornerList", DropAt::NewStack ) );
    Stack from = l.stacks[1], s = from;
    resizeWidgets( s, from, { 5, 6, 640, 130 } );
    CHECK( sameRect( s.row, { 5, 6, 640, 130 } ) && s.panels[0].w == 640 && s.panels[0].h == 130 );

    // All grow with the window, and small ones stop at their least size
    CHECK( place( l, "cornerMarkerLeft", DropAt::Below, widgetId( l, "cornerList" ) ) );
    from = s = l.stacks[1];
    const RowRect window = stackWindow( s );
    CHECK( window.w == 320 && window.h == 480 );
    const auto total = [&]( int h ) { return stackSpan( stackShape( from, 640, h, 100, 100, {} ), from.top, h ).height; };
    const int h = rowHeightFor( 960, total, leastRowHeight( from ) );
    resizeWidgets( s, from, { 0, 0, 640, h } );
    CHECK( h == 520 && s.panels[0].w == 640 && s.panels[0].h == 520 && s.panels[1].w == 440 && s.panels[1].h == 440 );
    CHECK( stackWindow( s ).h == 960 );
    resizeWidgets( s, from, { 0, 0, 30, 30 } );
    CHECK( s.panels[0].w == 30 && s.panels[0].h == 30 && s.panels[1].w == 30 && s.panels[1].h == 30 );
    CHECK( leastRowHeight( l.stacks[0] ) == MIN_ROW_HEIGHT );
}

static void test_items_commands()
{
    PanelCommand c;
    CHECK( parsePanelCommand( placeWidgetJson( "cornerList", "above", 4 ), c ) && c.type == PanelCommand::PlaceWidget && c.widget == "cornerList" && c.dropAt == DropAt::Above && c.next == 4 );
    CHECK( parsePanelCommand( placeWidgetJson( "cornerMarkerLeft", "below", 4 ), c ) && c.dropAt == DropAt::Below );
    CHECK( parsePanelCommand( placeWidgetJson( "cornerMarkerRight", "new" ), c ) && c.dropAt == DropAt::NewStack && c.widget == "cornerMarkerRight" );
    for( const char* bad : { "", R"(,"widget":"cornerList")", R"(,"widget":"cornerList","at":"above")", R"(,"widget":"cornerList","at":"front","next":1)", R"(,"widget":"cornerList","at":"remove","next":1)",
                             R"(,"widget":"new","at":"new")", R"(,"widget":5,"at":"new")", R"(,"at":"new")", R"(,"widget":"cornerList","at":"below","next":0)" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"placeWidget")" ) + bad + "}", c ) );
    for( const char* gone : { "CornerList", "CornerMarker" } )
        CHECK( !parsePanelCommand( std::string( R"({"cmd":"toggle","overlay":")" ) + gone + R"(","on":true})", c ) );

    PanelState state;
    state.layout = oneStack( 1 );
    CHECK( place( state.layout, "cornerList", DropAt::Below, 1 ) && place( state.layout, "cornerMarkerLeft", DropAt::NewStack ) );
    state.needRestart = { "cornerMarkerLeft" };
    const picojson::value v = parsed( panelStateJson( state ) );
    CHECK( v.get( "stacks" ).get( 0 ).get( "panels" ).get( 1 ).serialize() == R"({"id":2,"widget":"cornerList"})" );
    CHECK( v.get( "stacks" ).get( 1 ).get( "canAdd" ).get<bool>() && v.get( "canAddStack" ).get<bool>() && v.get( "needRestart" ).serialize() == R"(["cornerMarkerLeft"])" );
    while( canAddStack( state.layout ) )
        CHECK( addStack( state.layout, { "slip", "me" }, 1920, 1080 ) );
    const picojson::value full = parsed( panelStateJson( state ) );
    CHECK( full.get( "stacks" ).get( 0 ).get( "canAdd" ).get<bool>() && !full.get( "stacks" ).get( 1 ).get( "canAdd" ).get<bool>() && !full.get( "canAddStack" ).get<bool>() );
}

// ---- Reference Side from before it was a widget ----

// The metrics of the panels alone: "slip me above gear me | speed me"
static std::string panelsText( const Layout& l )
{
    std::string text;
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            if( !p.isWidget() )
                text += ( text.empty() ? "" : " | " ) + metricsText( p );
    return text;
}

static void test_side_convert()
{
    const auto isRead = []( const std::vector<std::string>& panels, int top, const std::string& items, const std::string& metrics )
    {
        const Layout l = layoutFromText( oldStack( panels, top ) );
        const Panel* const side = findWidget( l, "referenceSide" );
        CHECK( itemsText( l ) == items && panelsText( l ) == metrics && staysReadable( l ) && layoutText( reread( l ) ) == layoutText( l ) );
        CHECK( side && side->w == 800 && side->h == 16 );   // 14% of what is inside the border of a row of 120
        if( itemsText( l ) != items || panelsText( l ) != metrics )
            printf( "  %s, %s\n", itemsText( l ).c_str(), panelsText( l ).c_str() );
        return l;
    };
    for( const char* panel : { "slip me referenceSide me", "referenceSide me slip me", "slip me | referenceSide me", "| slip me referenceSide me" } )
        CHECK( sameRect( itemSpots( isRead( { panel }, 0, "#1 top -1 [referenceSide 1]", "slip me" ) )[1].rect, { 100, 600, 800, 120 } ) );
    // A layout has it once: at the first panel that had it. No panel moves: also with nothing in the anchor row.
    for( int top = -3; top <= 1; ++top )
    {
        const Layout with = layoutFromText( oldStack( { "slip me", "speed me referenceSide me", "throttle me | referenceSide me" }, top ) );
        const Layout without = layoutFromText( oldStack( { "slip me", "speed me", "throttle me" }, top ) );
        CHECK( panelsText( with ) == "slip me | speed me | throttle me" && with.stacks[0].panels[1].widget == "referenceSide" && with.stacks[0].panels.size() == 4 && staysReadable( with ) );
        CHECK( sameItemSpot( itemSpots( with )[top == 0 ? 1 : 2], itemSpots( without )[top == 0 ? 1 : 2] ) );
        CHECK( top != -2 || sameItemSpot( itemSpots( with )[3], itemSpots( without )[3] ) );
    }
    // Nothing else in the panel: the widget takes its place, and what is in the anchor row stays in it
    isRead( { "referenceSide me", "slip me" }, 0, "#1 top 0 [referenceSide 2]", "slip me" );
    isRead( { "referenceSide me", "slip me" }, -1, "#1 top -1 [referenceSide 2]", "slip me" );
    isRead( { "slip me", "| referenceSide me", "speed me" }, 0, "#1 top 0 [1 referenceSide 3]", "slip me | speed me" );
    isRead( { "slip me", "speed me", "referenceSide me" }, 0, "#1 top 0 [1 2 referenceSide]", "slip me | speed me" );
    isRead( { "slip me referenceSide me", "referenceSide me", "speed me" }, -2, "#1 top -2 [referenceSide 1 3]", "slip me | speed me" );
    // With strips, which need a panel
    isRead( { "slip me referenceSide me gear me | cornerDelta me" }, 0, "#1 top -1 [referenceSide 1]", "slip me above cornerDelta me below gear me" );
    isRead( { "referenceSide me gear me" }, 0, "#1 top -1 [referenceSide 1]", "slip me below gear me" );
    // As many panels as there can be
    isRead( { "slip me", "speed me", "yaw me", "g me", "throttle me referenceSide me" }, 0, "#1 top 0 [1 2 3 4 referenceSide 5]", "slip me | speed me | yaw me | g me | throttle me" );

    // Alone in the layout: a panel comes too, because there is always one
    const Layout alone = layoutFromText( oldStack( { "referenceSide me" } ) );
    CHECK( itemsText( alone ) == "#1 top 0 [referenceSide] #2 top 0 [2]" && panelsText( alone ) == "slip me" && staysReadable( alone ) );
    CHECK( alone.stacks.at( 0 ).row.h == 16 && alone.stacks[0].row.w == 800 );

    // Two stacks, the second with nothing but that. And it is there as a widget already.
    const std::string side = R"([{"graph":"referenceSide","who":"me"}])", slip = R"([{"graph":"slip","who":"me"}])";
    CHECK( itemsText( layoutFromText( R"([{"id":1,"panels":[{"id":1,"front":)" + slip + R"(,"back":)" + side + R"(}]},{"id":2,"panels":[{"id":2,"front":)" + side + "}]}]" ) ) == "#1 top -1 [referenceSide 1]" );
    CHECK( itemsText( layoutFromText( R"([{"id":1,"panels":[{"id":1,"front":)" + slip + R"(,"back":)" + side + R"(}]},{"id":2,"panels":[{"id":2,"widget":"referenceSide","h":50}]}])" ) ) == "#1 top 0 [1] #2 top 0 [referenceSide]" );
    CHECK( itemsText( layoutFromText( R"([{"id":1,"panels":[{"id":1,"front":[{"graph":"referenceSide","who":"mate1"}]}]}])" ) ) == "" );   // never possible

    // As low as it was in the lowest row, and it can be read again like that
    const Layout low = layoutFromText( R"([{"id":1,"w":30,"h":30,"panels":[{"id":1,"front":)" + slip + R"(,"back":)" + side + "}]}]" );
    CHECK( findWidget( low, "referenceSide" ) && findWidget( low, "referenceSide" )->h == 4 && staysReadable( low ) );

    // Layout files of both older forms
    for( const char* form : { "1", "2" } )
    {
        PortableLayout file;
        std::string error;
        CHECK( parseLayoutFile( std::string( R"({"slide_guide_layout":)" ) + form + R"(,"name":"Race","screen":[1920,1080],"stacks":)" + oldStack( { "slip me referenceSide me" } ) + "}", file, error ) );
        Layout read;
        read.stacks = file.stacks;
        CHECK( itemsText( read ) == "#1 top -1 [referenceSide 1]" );
    }
}

static void test_side_convert_size()
{
    // In every layout: above a panel, on its own, and not at all
    const Layout inStack = layoutFromText( oldStack( { "slip me referenceSide me" } ) );
    Layout floating = oneStack( 1 );
    CHECK( place( floating, "referenceSide", DropAt::NewStack ) && place( floating, "cornerList", DropAt::Below, widgetId( floating, "referenceSide" ) ) );
    const int id = widgetId( floating, "referenceSide" ), list = widgetId( floating, "cornerList" );
    Layouts l;
    CHECK( addLayout( l, "A", inStack.stacks ) && addLayout( l, "B", floating.stacks ) && addLayout( l, "C", oneStack( 1 ).stacks ) );
    l.open = 1;
    for( const int percent : { 100, 150, 300 } )
    {
        Layouts now = l;
        Layout inUse = inStack;
        CHECK( convertSideSize( now, inUse, percent ) && !hasUnsaved( now, inUse ) );
        CHECK( findWidget( inUse, "referenceSide" )->h == (int)lround( 16 * percent / 100.0 ) );
        CHECK( sameItemSpot( itemSpots( inUse )[1], itemSpots( inStack )[1] ) && staysReadable( inUse ) );
        Layout b, c;
        CHECK( openLayout( now, 2, b ) && openLayout( now, 3, c ) && layoutText( c ) == layoutText( oneStack( 1 ) ) );
        const ItemSpot before = itemSpots( floating )[id], after = itemSpots( b )[id];
        CHECK( findWidget( b, "referenceSide" )->h == 24 * percent / 100 && staysReadable( b ) );
        CHECK( abs( after.rect.y + after.rect.h / 2 - before.rect.y - before.rect.h / 2 ) <= 1 && fabsf( after.y - before.y ) < 0.0015f );
        CHECK( fabsf( after.w - before.w ) < 1e-5f && fabsf( after.h - before.h * percent / 100 ) < 1e-5f );
        CHECK( itemSpots( b )[list].rect.h == itemSpots( floating )[list].rect.h );
    }
    Layouts none;
    CHECK( addLayout( none, "C", oneStack( 1 ).stacks ) );
    Layout c = oneStack( 1 );
    const std::string text = layoutsToJson( none ).serialize();
    CHECK( !convertSideSize( none, c, 300 ) && layoutsToJson( none ).serialize() == text && layoutText( c ) == layoutText( oneStack( 1 ) ) );
}

// ---- Settings from before the corner list and marker were widgets ----

typedef std::map<std::string,std::string> OldSettings;      // "section.key" -> JSON
static std::vector<OldWidget> oldWidgetsOf( const OldSettings& settings )
{
    return oldWidgets( [&]( const char* section, const char* key )
    {
        const auto it = settings.find( std::string( section ) + "." + key );
        return it == settings.end() ? picojson::value() : parsed( it->second );
    }, 1920, 1080 );
}

static void test_widget_convert_read()
{
    const auto names = []( const std::vector<OldWidget>& widgets )
    {
        std::string text;
        for( const OldWidget& w : widgets )
            text += w.widget + " ";
        return text;
    };
    CHECK( names( oldWidgetsOf( {} ) ).empty() );
    CHECK( names( oldWidgetsOf( { { "CornerList.enabled", "false" }, { "CornerMarker.enabled", "false" }, { "CornerList.window_pos_x", "7" }, { "CornerMarkerLeft.enabled", "true" } } ) ).empty() );
    CHECK( names( oldWidgetsOf( { { "CornerList.enabled", "\"true\"" }, { "CornerMarker.enabled", "1" } } ) ).empty() );
    CHECK( names( oldWidgetsOf( { { "CornerList.enabled", "true" } } ) ) == "cornerList " );
    CHECK( names( oldWidgetsOf( { { "CornerMarker.enabled", "true" } } ) ) == "cornerMarkerLeft cornerMarkerRight " );
    CHECK( names( oldWidgetsOf( { { "CornerList.enabled", "true" }, { "CornerMarker.enabled", "true" } } ) ) == "cornerList cornerMarkerLeft cornerMarkerRight " );

    const std::vector<OldWidget> widgets = oldWidgetsOf( { { "CornerList.enabled", "true" }, { "CornerMarker.enabled", "true" },
        { "CornerList.window_pos_x", "-50" }, { "CornerList.window_pos_y", "60" }, { "CornerList.window_size_x", "500" }, { "CornerList.window_size_y", "300" },
        { "CornerList.vr_pos_x", "0.5" }, { "CornerList.vr_pos_y", "-0.25" }, { "CornerList.vr_pos_z", "-1.5" }, { "CornerList.vr_yaw", "20" }, { "CornerList.vr_pitch", "10" },
        { "CornerList.vr_width", "0.5" }, { "CornerList.vr_height", "0.125" },
        { "CornerMarkerRight.window_size_x", "5" }, { "CornerMarkerRight.window_size_y", "\"x\"" }, { "CornerMarkerRight.vr_yaw", "900" }, { "CornerMarkerRight.vr_width", "0" } } );
    CHECK( widgets.size() == 3 );
    const WidgetPlace list = widgets.at( 0 ).place, left = widgets.at( 1 ).place, right = widgets.at( 2 ).place;
    CHECK( sameRect( list.row, { -50, 60, 500, 300 } ) && list.vr.posX == 0.5f && list.vr.posY == -0.25f && list.vr.posZ == -1.5f && list.vr.yawDeg == 20 && list.vr.pitchDeg == 10 && list.vr.widthM == 0.5f && list.vr.heightM == 0.125f );
    CHECK( sameRect( left.row, { 0, 430, 220, 220 } ) && left.vr.posX == -0.45f && left.vr.widthM == 0.15f );   // never moved, so never saved
    CHECK( sameRect( right.row, { 1700, 430, MIN_ROW_HEIGHT, 220 } ) && right.vr.yawDeg == 90 && right.vr.widthM == 0.02f );
}

// Whether the app has to keep a copy of the settings before it saves them for the first time
static void test_widget_convert_needed()
{
    const auto needed = []( const OldSettings& settings )
    {
        return needsConversion( [&]( const char* section, const char* key )
        {
            const auto it = settings.find( std::string( section ) + "." + key );
            return it == settings.end() ? picojson::value() : parsed( it->second );
        } );
    };
    const auto stacks = []( const std::string& panel ) { return R"([{"id":1,"panels":[{"id":1,"front":[{"graph":"slip","who":"me"}]},)" + panel + "]}]"; };
    const auto saved = [&]( const std::string& panel ) { return R"([{"id":1,"name":"A","stacks":[]},{"id":2,"name":"B","stacks":)" + stacks( panel ) + "}]"; };

    CHECK( !needed( {} ) );
    CHECK( needed( { { "CornerList.enabled", "true" } } ) && needed( { { "CornerMarker.enabled", "true" } } ) );
    CHECK( !needed( { { "CornerList.enabled", "false" }, { "CornerMarker.enabled", "1" } } ) );
    for( const std::string graph : { "gear", "cornerDelta", "referenceSide" } )
    {
        const std::string metric = R"({"graph":")" + graph + R"(","who":"me"})";
        for( const std::string panel : { R"({"id":2,"front":[)" + metric + "]}", R"({"id":2,"front":[{"graph":"speed","who":"me"}],"back":[{"graph":"slip","who":"me"},)" + metric + "]}", R"({"id":2,"graph":")" + graph + R"(","who":"me"})" } )
            CHECK( needed( { { "Layout.stacks", stacks( panel ) } } ) && needed( { { "Layout.saved", saved( panel ) } } ) );
    }
    for( const std::string panel : { R"({"id":2,"front":[{"graph":"speed","who":"me"}],"above":[{"graph":"gear","who":"me"}],"below":[{"graph":"cornerDelta","who":"me"}]})",
                                     R"({"id":2,"widget":"referenceSide","w":512,"h":24})", R"({"id":2,"graph":"slip","who":"me"})" } )
        CHECK( !needed( { { "Layout.stacks", stacks( panel ) }, { "Layout.saved", saved( panel ) } } ) );
    for( const std::string odd : { "7", "[]", "[7]", R"([{"panels":7}])", R"([{"panels":[7,{"front":7},{"back":[7,{"graph":7}]}]}])", R"([{"stacks":7}])" } )
        CHECK( !needed( { { "Layout.stacks", odd }, { "Layout.saved", odd } } ) );

    // Not again once it is saved
    const std::string old = stacks( R"({"id":2,"front":[{"graph":"gear","who":"me"},{"graph":"referenceSide","who":"me"}]})" );
    const Layout l = layoutFromJson( parsed( old ), picojson::value() );
    CHECK( needed( { { "Layout.stacks", old } } ) && !needed( { { "Layout.stacks", layoutToJson( l ).serialize() } } ) );
}

static void test_widget_convert()
{
    const OldSettings on = { { "CornerList.enabled", "true" }, { "CornerMarker.enabled", "true" }, { "CornerList.window_pos_x", "77" }, { "CornerList.window_size_x", "400" } };
    const std::vector<OldWidget> widgets = oldWidgetsOf( on );

    Layouts l = threeLayouts();
    l.open = 2;
    Layout inUse;
    CHECK( openLayout( l, 2, inUse ) );
    inUse.mates[0] = "Austin";
    const std::string before = layoutsToJson( l ).serialize(), inUseBefore = layoutText( inUse );
    convertWidgets( l, inUse, {} );
    CHECK( layoutsToJson( l ).serialize() == before && layoutText( inUse ) == inUseBefore );
    convertWidgets( l, inUse, widgets );
    CHECK( itemsText( inUse ) == "#1 top 0 [1 2] #2 top 0 [cornerList] #3 top 0 [cornerMarkerLeft] #4 top 0 [cornerMarkerRight]" && inUse.mates[0] == "Austin" );
    CHECK( sameRect( inUse.stacks[1].row, { 77, 160, 400, 260 } ) && inUse.stacks[1].panels[0].w == 400 && !hasUnsaved( l, inUse ) );
    for( const SavedLayout& s : l.all )
    {
        Layout one;
        one.stacks = s.stacks;
        CHECK( s.stacks.size() == 4 && findWidget( one, "cornerList" ) && findWidget( one, "cornerMarkerLeft" ) && findWidget( one, "cornerMarkerRight" ) && staysReadable( one ) );
    }
    // Again: nothing is there twice
    const std::string after = layoutsToJson( l ).serialize();
    convertWidgets( l, inUse, widgets );
    CHECK( layoutsToJson( l ).serialize() == after && !hasUnsaved( l, inUse ) );

    // One that a layout has already stays where it is
    l = Layouts();
    inUse = oneStack( 1 );
    CHECK( place( inUse, "cornerList", DropAt::Above, 1 ) && addLayout( l, "Race", inUse.stacks ) );
    l.open = 1;
    convertWidgets( l, inUse, widgets );
    CHECK( itemsText( inUse ) == "#1 top -1 [cornerList 1] #2 top 0 [cornerMarkerLeft] #3 top 0 [cornerMarkerRight]" && !hasUnsaved( l, inUse ) );

    // As many as there can be: 20 layouts with 4 stacks
    Layout full;
    while( canAddStack( full ) )
        CHECK( addStack( full, { "slip", "me" }, 1920, 1080 ) );
    l = Layouts();
    while( l.all.size() < MAX_LAYOUTS )
        CHECK( addLayout( l, "Race", full.stacks ) );
    l.open = 1;
    inUse = full;
    convertWidgets( l, inUse, widgets );
    CHECK( l.all.size() == MAX_LAYOUTS && !hasUnsaved( l, inUse ) );
    for( const SavedLayout& s : reread( l ).all )
        CHECK( s.stacks.size() == MAX_STACKS + 3 );
    CHECK( reread( inUse ).stacks.size() == MAX_STACKS + 3 );
}

// A layout never comes without a panel from the settings, neither the panels in use nor a saved one
static void test_widget_convert_only()
{
    const std::string only = R"([{"id":1,"panels":[{"id":1,"widget":"cornerList"}]}])";
    Layouts l = layoutsFromJson( parsed( R"([{"id":1,"name":"Race","stacks":)" + only + "}]" ), picojson::value( 1.0 ) );
    Layout inUse = layoutFromJson( parsed( only ), picojson::value() );
    CHECK( settleLayouts( l, true, inUse ) && itemsText( inUse ) == "#1 top 0 [cornerList] #2 top 0 [2]" && !hasUnsaved( l, inUse ) );
    Layout saved;
    saved.stacks = l.all.at( 0 ).stacks;
    CHECK( itemsText( saved ) == itemsText( inUse ) );
}

static void test_widget_file()
{
    Layout l = oneStack( 2 );
    CHECK( place( l, "cornerList", DropAt::Below, 1 ) && place( l, "cornerMarkerLeft", DropAt::NewStack ) );
    CHECK( dropMetric( l, { "gear", "me" }, 0, DropAt::StripBelow, 1, 1920, 1080 ) == DropResult::Done );
    PortableLayout read;
    std::string error;
    const std::string text = layoutFileText( portable( l ) );
    CHECK( text.find( "\"slide_guide_layout\":2" ) != std::string::npos && parseLayoutFile( text, read, error ) && stacksText( read.stacks ) == layoutText( reread( l ) ) );

    const auto why = [&]( const std::string& number, const std::string& stacks )
    {
        error.clear();
        parseLayoutFile( "{\"slide_guide_layout\":" + number + ",\"name\":\"Race\",\"stacks\":" + stacks + "}", read, error );
        return error;
    };
    // Of the first form, with a gear strip in the panel
    CHECK( why( "1", R"([{"id":1,"panels":[{"id":1,"front":[{"graph":"slip","who":"me"},{"graph":"gear","who":"me"}],"back":[]}]}])" ).empty() );
    Layout first;
    first.stacks = read.stacks;
    CHECK( metricsText( first ) == "#1 [1: slip me below gear me]" );
    CHECK( why( "3", layoutText( l ) ) == "This layout was made by a newer version of Slide Guide" );
    for( const char* number : { "1", "2" } )
        CHECK( why( number, R"([{"id":1,"panels":[{"id":1,"widget":"cornerList"}]}])" ) == "This layout has no panels that can be shown" );
}

int wmain( int argc, wchar_t** argv )
{
    setvbuf( stdout, NULL, _IONBF, 0 );  // a crash must not hide the failures before it
    if( argc > 2 && wcscmp( argv[1], L"--ibt" ) == 0 )
        return listIbt( argc, argv );
    if( argc > 2 && wcscmp( argv[1], L"--csv" ) == 0 )
        return listCsv( argc, argv );
    if( argc == 4 && wcscmp( argv[1], L"--side" ) == 0 )
        return measureSides( argv[2], argv[3] );
    test_hmac_vector();
    test_roundtrip();
    test_reject();
    test_replay();
    test_echo_accept();
    test_p95();
    test_precision_and_big_seq();
    test_my_name();
    test_wire_name();
    test_slip_angles();
    test_sample_slip();
    test_smoothed();
    test_gap_areas();
    test_stack_window();
    test_panel_look();
    test_frame_pace();
    test_sample_clock();
    test_add_samples();
    test_duration();
    test_stack_vr();
    test_peer_by_name();
    test_config_remove();
    test_vr_layer_entry();
    test_vr_layer_setup();
    test_vr_layer_write();

    test_panel_state_limits();
    test_people_entries();
    test_graph_values();
    test_packet_of_older_version();
    test_packet_rows();
    const int beforeSidePackets = g_failures;
    test_heading_packets();
    test_largest_packet();
    test_side_packets();
    if( g_failures == beforeSidePackets )
        printf( "suite side-packets: ok\n" );

    const int beforeLineup = g_failures;
    test_lap_trace();
    test_peer_trace();
    test_row_source();
    test_incident_counter();
    test_incident_history();
    test_incident_trace();
    test_peer_incidents();
    if( g_failures == beforeLineup )
        printf( "suite lineup: ok\n" );  // the acceptance check looks for this text

    const int beforeLaps = g_failures;
    test_lap_recorder();
    test_lap_files();
    test_lap_store();
    test_lap_text();
    test_use_lap_command();
    test_ibt_file();
    test_lap_import();
    test_garage61_file();
    test_garage61_names();
    test_garage61_import();
    if( g_failures == beforeLaps )
        printf( "suite laps: ok\n" );  // here too

    const int beforeGear = g_failures;
    test_gear_values();
    test_gear_trace();
    test_gear_files();
    test_gear_packets();
    test_gear_imports();
    if( g_failures == beforeGear )
        printf( "suite gear-data: ok\n" );  // and here

    const int beforeOptimum = g_failures;
    test_corner_borders();
    test_optimum();
    test_optimum_random();
    test_optimum_sources();
    test_optimum_files();
    if( g_failures == beforeOptimum )
        printf( "suite optimum: ok\n" );  // and here

    const int beforeSide = g_failures;
    test_side_offset();
    test_side_turn();
    test_side_unknown();
    test_side_reset();
    test_side_references();
    test_side_optimum();
    if( g_failures == beforeSide )
        printf( "suite side-estimate: ok\n" );

    const int beforeSideLaps = g_failures;
    test_align_path();
    test_side_recorder();
    test_side_heading_mixed();
    test_side_files();
    test_side_presets();
    test_side_joined();
    test_side_ibt();
    if( g_failures == beforeSideLaps )
        printf( "suite side-laps: ok\n" );

    const int beforeSideStrip = g_failures;
    test_side_place();
    test_side_chevrons();
    test_side_sample();
    if( g_failures == beforeSideStrip )
        printf( "suite side-strip: ok\n" );

    const int beforeStripPlace = g_failures;
    test_strip_convert();
    test_strip_rules();
    test_strip_heights();
    test_strip_geometry();
    if( g_failures == beforeStripPlace )
        printf( "suite strip-place: ok\n" );

    const int beforeItems = g_failures;
    test_items_kinds();
    test_items_json();
    test_items_start();
    test_items_float();
    test_items_operations();
    test_items_no_anchor();
    test_items_limits();
    test_items_change_kind();
    test_items_settle();
    test_items_shape();
    test_items_resize();
    test_items_commands();
    if( g_failures == beforeItems )
        printf( "suite stack-items: ok\n" );

    const int beforeWidgetConvert = g_failures;
    test_widget_convert_read();
    test_widget_convert_needed();
    test_widget_convert();
    test_side_convert();
    test_side_convert_size();
    test_widget_convert_only();
    if( g_failures == beforeWidgetConvert )
        printf( "suite widget-convert: ok\n" );

    const int beforeWidgetFile = g_failures;
    test_widget_file();
    if( g_failures == beforeWidgetFile )
        printf( "suite widget-file: ok\n" );

    const int beforeCorners = g_failures;
    test_full_throttle_stretches();
    test_find_corners();
    test_corner_details();
    test_drove_on();
    test_drive_history();
    test_drive_incidents();
    test_drive_pieces();
    test_corner_board();
    test_corner_board_reference();
    test_corner_board_random();
    test_last_lap_time();
    test_garage61_times();
    test_corner_rules();
    if( g_failures == beforeCorners )
        printf( "suite corners: ok\n" );  // and here

    const int beforeCornerDisplay = g_failures;
    test_corner_colors();
    test_corner_texts();
    test_corner_time();
    test_corner_sections();
    test_corner_metric();
    test_corner_list_room();
    test_corner_flashes();
    test_marker_timer();
    test_bell();
    test_marker_commands();
    if( g_failures == beforeCornerDisplay )
        printf( "suite corner-display: ok\n" );  // and here

    const int beforeCornerBars = g_failures;
    test_corner_bars();
    test_corner_list_rows();
    if( g_failures == beforeCornerBars )
        printf( "suite corner-list-bars: ok\n" );  // and here

    const int beforeCornerAverage = g_failures;
    test_corner_average();
    if( g_failures == beforeCornerAverage )
        printf( "suite corner-average: ok\n" );  // and here

    const int beforeMarkerGear = g_failures;
    test_marker_marks();
    test_marker_number();
    test_marker_room();
    test_marker_icons();
    if( g_failures == beforeMarkerGear )
        printf( "suite marker-gear: ok\n" );  // and here

    const int beforeCornerSize = g_failures;
    test_corner_size();
    if( g_failures == beforeCornerSize )
        printf( "suite corner-size: ok\n" );  // and here

    const int beforeCleanLaps = g_failures;
    test_lap_times();
    test_lap_across_line();
    test_lap_on_line();
    test_lap_dropped();
    test_lap_marks();
    test_clean_best();
    test_clean_files();
    if( g_failures == beforeCleanLaps )
        printf( "suite cleanlaps: ok\n" );  // and here

    const int beforePresets = g_failures;
    test_presets();
    test_team_presets();
    test_preset_files();
    test_preset_speed();
    test_reference_command();
    if( g_failures == beforePresets )
        printf( "suite presets: ok\n" );  // and here

    const int beforeTeamLaps = g_failures;
    test_team_lap_packets();
    test_team_laps();
    if( g_failures == beforeTeamLaps )
        printf( "suite teamlaps: ok\n" );  // and here

    const int beforeDrivers = g_failures;
    test_driver_colors();
    test_driver_sections();
    if( g_failures == beforeDrivers )
        printf( "suite drivers: ok\n" );  // and here

    const int beforeStrip = g_failures;
    test_gear_sections();
    test_gear_differences();
    test_gear_looks();
    test_side_box();
    test_side_box_saved();
    test_side_box_vr();
    if( g_failures == beforeStrip )
        printf( "suite gear-strip: ok\n" );  // and here

    const int beforeLayout = g_failures;
    test_layout_json();
    test_layout_damaged();
    test_layout_geometry();
    test_layout_operations();
    test_layout_place();
    test_layout_start();
    test_layout_new_stack();
    test_layout_commands();
    test_config_values();
    inScratchFolder( test_config_file );
    inScratchFolder( test_config_save_replaces );
    inScratchFolder( test_config_save_fails );
    inScratchFolder( test_config_save_waits_for_reader );
    inScratchFolder( test_config_keeps_damaged );
    inScratchFolder( test_config_keeps_old );
    inScratchFolder( test_config_keeps_old_fails );
    inScratchFolder( test_config_keeps_old_without_file );
    inScratchFolder( test_config_locked_at_start );
    inScratchFolder( test_config_wrong_types );
    if( g_failures == beforeLayout )
        printf( "suite layout: ok\n" );

    const int beforeMetrics = g_failures;
    test_metric_drops();
    test_metric_drop_places();
    test_metrics_json();
    test_mates();
    test_metrics_convert();
    test_metric_commands();
    test_metric_names();
    test_panel_command();
    test_panel_state();
    if( g_failures == beforeMetrics )
        printf( "suite metrics: ok\n" );  // here too

    const int beforeLayouts = g_failures;
    test_layouts();
    test_layouts_file();
    test_layouts_names();
    test_layouts_unsaved();
    test_layouts_old_formats();
    test_layouts_commands();
    if( g_failures == beforeLayouts )
        printf( "suite layouts: ok\n" );  // here too

    const int beforeAutosave = g_failures;
    test_autosave_keep();
    test_autosave_keys();
    test_autosave_settle();
    test_autosave_commands();
    if( g_failures == beforeAutosave )
        printf( "suite autosave: ok\n" );  // here too

    const int beforeLayoutFile = g_failures;
    test_layoutfile();
    test_layoutfile_refused();
    test_layoutfile_center();
    test_layoutfile_name();
    test_layoutfile_commands();
    if( g_failures == beforeLayoutFile )
        printf( "suite layoutfile: ok\n" );  // here too

    const int beforeZoom = g_failures;
    test_zoom_setting();
    test_zoom_row();
    test_zoom_stack();
    test_zoom_vr();
    test_zoom_commands();
    if( g_failures == beforeZoom )
        printf( "suite zoom: ok\n" );
    const int beforeTextSize = g_failures;
    test_text_size();
    if( g_failures == beforeTextSize )
        printf( "suite text size: ok\n" );
    const int beforeOpacity = g_failures;
    test_opacity();
    if( g_failures == beforeOpacity )
        printf( "suite opacity: ok\n" );

    const int beforeWindowSize = g_failures;
    test_window_size();
    if( g_failures == beforeWindowSize )
        printf( "suite window-size: ok\n" );  // here too

    const int beforeVrSlots = g_failures;
    test_vr_slot_places();
    test_vr_free_slot();
    test_vr_slot_showing();
    test_vr_quad_room();
    if( g_failures == beforeVrSlots )
        printf( "suite vrslots: ok\n" );

    const int beforeVrNine = g_failures;
    test_vr_nine_slots();
    test_vr_mapping();
    if( g_failures == beforeVrNine )
        printf( "suite vrslots-nine: ok\n" );  // the acceptance check looks for this one too

    const int beforeUpdate = g_failures;
    test_versions();
    test_signed_update();
    test_update_source();
    test_open_package();
    test_update_state();
    if( g_failures == beforeUpdate )
        printf( "suite update: ok\n" );

    const int beforeVersions = g_failures;
    test_packet_version();
    test_old_layout_packets();
    test_outdated_peers();
    if( g_failures == beforeVersions )
        printf( "suite versions: ok\n" );

    const int beforeSessions = g_failures;
    test_session_format();
    test_session_cut();
    test_session_time();
    test_session_which_file();
    test_session_lost_drive();
    test_session_limit();
    test_session_writer_limit();
    test_session_recorder();
    test_session_no_folder();
    inScratchFolder( test_session_settings );
    test_session_commands();
    if( g_failures == beforeSessions )
        printf( "suite sessions: ok\n" );

    const int beforeClock = g_failures;
    test_clock();
    if( g_failures == beforeClock )
        printf( "suite test-clock: ok\n" );

    if( g_failures )
        printf( "%d check(s) failed\n", g_failures );
    else
        printf( "All telemetry tests passed\n" );
    return g_failures ? 1 : 0;
}
