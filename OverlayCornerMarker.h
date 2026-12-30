#pragma once

#include <algorithm>
#include <string>
#include <vector>
#include "Overlay.h"
#include "Bell.h"
#include "Clock.h"
#include "Config.h"
#include "CornerDisplay.h"
#include "Corners.h"
#include "Gear.h"
#include "OverlaySlipAngleFrontRear.h"
#include "TeamTelemetry.h"
#include "Version.h"
#include "iracing.h"

// One side of the corner marker: the lowest gear that the reference uses in the next corner, in a cog, and below it a small
// number that says which corner it is, beside an arrow. The gear flashes three times, the last time where the reference lifts
// or brakes, only on the side the corner turns to. The number comes a little earlier and goes with the last flash. Each side
// has a place of its own, and both have one switch. What shows when is in CornerDisplay.h.
class OverlayCornerMarker : public Overlay
{
public:

    explicit OverlayCornerMarker( bool left ) : Overlay( left ? "CornerMarkerLeft" : "CornerMarkerRight" ), m_left( left ) {}

    // The user's own switch for both sides. Off, without a word in the settings, until it is switched on.
    static bool isOn()
    {
        const picojson::value v = g_cfg.getValue( "CornerMarker", "enabled" );
        return v.is<bool>() && v.get<bool>();
    }

    // The third flash is where the reference brakes, not where it lifts
    static bool readAtBrake()
    {
        const picojson::value v = g_cfg.getValue( "General", "corner_marker_at" );
        return v.is<std::string>() && v.get<std::string>() == "brake";
    }

    // A bell rings with each flash
    static bool readBell()
    {
        const picojson::value v = g_cfg.getValue( "General", "corner_bell" );
        return !v.is<bool>() || v.get<bool>();
    }

    static int readBellVolume()
    {
        const picojson::value v = g_cfg.getValue( "General", "corner_bell_volume" );
        return v.is<double>() ? limitBellVolume( v.get<double>() ) : DEFAULT_BELL_VOLUME;
    }

    // From one flash to the next
    static int readFlashMs()
    {
        const picojson::value v = g_cfg.getValue( "General", "corner_flash_ms" );   // can be anything
        return v.is<double>() ? (int)lround( std::min( (double)MAX_FLASH_MS, std::max( (double)MIN_FLASH_MS, v.get<double>() ) ) ) : DEFAULT_FLASH_MS;
    }

    virtual bool isSwitchedOn() const { return isOn() && g_cfg.getBool( PANELS_SECTION, "enabled", true ); }

protected:

    virtual int  getVrSlot() const { return m_left ? VR_SLOT_CORNER_MARKER_LEFT : VR_SLOT_CORNER_MARKER_RIGHT; }
    virtual bool hasCustomBackground() { return true; }
    virtual bool isClickThrough() const { return true; }

    // At the edges of the main screen, and in VR on both sides of straight ahead
    virtual OverlayPlacement getDefaultPlacement()
    {
        const int size = 220;
        OverlayPlacement p;
        p.row = { m_left ? 0 : GetSystemMetrics( SM_CXSCREEN ) - size, ( GetSystemMetrics( SM_CYSCREEN ) - size ) / 2, size, size };
        p.vr.posX = m_left ? -0.45f : 0.45f;
        p.vr.posY = 0;
        p.vr.pitchDeg = 0;
        p.vr.widthM = 0.15f;
        return p;
    }

    virtual void onConfigChanged()
    {
        m_opacity = OverlaySlipAngleFrontRear::readOpacity() / 100.0f;
        m_interval = readFlashMs() / 1000.0;
        m_atBrake = readAtBrake();
        m_bell = readBell();
        m_bellVolume = readBellVolume();
    }

    virtual void onDisable()
    {
        m_timer = MarkerTimer();
        m_number = 0;
        m_gear.clear();
    }

    virtual void onSample()
    {
        RowData d;
        const bool driving = localRowData( d );
        const LapPos pos = driving ? team_myLapPos() : LapPos();
        const float pct = pos.valid && !pos.onPit ? pos.pct : -1;
        const std::vector<Corner>& corners = corners_board().corners();
        const std::vector<CornerMark>& marks = corners_board().marks();
        const std::vector<Flash> flashes = cornerFlashes( corners, corners_board().refTimes(), m_interval, m_atBrake );
        int flashing = m_timer.update( flashes, m_interval, pct, ir_SessionTime.getDouble(), clock_sec() );
        if( flashing >= (int)corners.size() )   // they can change during a flash
            flashing = -1;
        // The third flash can last until after the place of the next number, which waits: number and gear are always of one corner
        const int corner = flashing >= 0 ? flashing : pct >= 0 ? numberAt( numberPlaces( marks, flashes ), flashes, pct ) : -1;
        const int before = m_number;
        m_number = 0;
        m_gear.clear();
        if( corner >= 0 )
            show( corner, corners[corner].turn, marks[corner].gear, flashing >= 0 );
        else if( m_uiEditEnabled && !driving )
            show( 0, 1, 3, true );

        // One side logs and rings for both, also for a gear that shows on the other. The log is for the smoke tests, which skip time.
        static const bool dev = std::string( appVersion() ) == "dev";
        const Flash* const f = m_left ? m_timer.started() : NULL;
        if( f && dev )
            printf( "marker: corner %d, flash %d at %.1f%%, gear %s\n", f->corner + 1, f->count, 100.0 * f->bin / LAP_BINS, gearText( marks[f->corner].gear ).c_str() );
        if( m_left && dev && m_number != before )
        {
            if( corner >= 0 )
                printf( "marker: number %d at %.1f%%\n", m_number, 100.0 * pct );
            else if( m_number == 0 )
                printf( "marker: no number\n" );
        }
        if( f && m_bell )
            bell_ring( f->count == 3, m_bellVolume );
    }

    virtual void onUpdate()
    {
        m_renderTarget->BeginDraw();
        m_renderTarget->Clear( float4( 0, 0, 0, 0 ) );
        if( m_number > 0 )
        {
            if( m_opacity < 1 )
                m_renderTarget->PushLayer( D2D1::LayerParameters( D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), m_opacity ), nullptr );
            const float h = (float)m_drawHeight, bottom = h * NUMBER_SHARE;
            if( !m_gear.empty() )
                drawGear( h - bottom );
            drawNumber( h - bottom, bottom );
            if( m_opacity < 1 )
                m_renderTarget->PopLayer();
        }
        m_renderTarget->EndDraw();
    }

    // corner: from 0
    void show( int corner, int turn, int gear, bool flashes )
    {
        m_number = corner + 1;
        m_turn = turn;
        if( flashes && gearFlashesOn( turn, m_left ) )
            m_gear = gearText( gear );
    }

    // The arrow and the number, together in the middle of the area from y on, as large as as many eights fit with their outline
    void drawNumber( float y, float h )
    {
        const std::string text = std::to_string( m_number );
        const float w = (float)m_drawWidth;
        const D2D1_RECT_F ink = eights( text, 100 );
        const float inkW = ink.right - ink.left, inkH = ink.bottom - ink.top, icon = inkH * ( 1 + ICON_GAP );
        const float px = markerTextPx( w, h, icon + inkW, inkH, MAX_OUTLINE ), scale = px / 100;
        const float left = ( w - ( icon + inkW ) * scale ) / 2, size = inkH * scale;
        const unsigned color = numberColor( m_turn, m_left );
        drawIcon( { cornerIcon( m_turn ) }, float2( left, y + ( h - size ) / 2 ), size, px, color );
        drawText( text, float2( left + ( icon + inkW / 2 ) * scale, y + h / 2 ), px, color );
    }

    // The gear in a cog, in the upper h pixels
    void drawGear( float h )
    {
        const float2 middle( m_drawWidth / 2.0f, h / 2 );
        const float radius = cogRadius( (float)m_drawWidth, h, MAX_OUTLINE );
        const D2D1_RECT_F ink = eights( m_gear, 100 );
        const float px = cogTextPx( radius, ink.right - ink.left, ink.bottom - ink.top );
        std::vector<IconPoint> hole;
        for( int i = 0; i < 64; ++i )
            hole.push_back( { COG_HOLE * cosf( i * 3.14159265f / 32 ), COG_HOLE * sinf( i * 3.14159265f / 32 ) } );
        drawIcon( { cogOutline(), hole }, middle, radius, px, 0xffffff );
        drawText( m_gear, middle, px, 0xffffff );
    }

    // The second figure is a hole in the first. px: of the text beside it, for the same outline as in drawOutline()
    void drawIcon( const std::vector<std::vector<IconPoint>>& figures, float2 pos, float scale, float px, unsigned color )
    {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK( m_d2dFactory->CreatePathGeometry( &path ) );
        HRCHECK( path->Open( &sink ) );
        for( const std::vector<IconPoint>& points : figures )
        {
            for( size_t i = 0; i < points.size(); ++i )
            {
                const float2 p( pos.x + points[i].x * scale, pos.y + points[i].y * scale );
                if( i == 0 )
                    sink->BeginFigure( p, D2D1_FIGURE_BEGIN_FILLED );
                else
                    sink->AddLine( p );
            }
            sink->EndFigure( D2D1_FIGURE_END_CLOSED );
        }
        HRCHECK( sink->Close() );
        m_brush->SetColor( float4( 0, 0, 0, 0.9f ) );
        m_renderTarget->DrawGeometry( path.Get(), m_brush.Get(), 2 * std::min( MAX_OUTLINE, std::max( 1.0f, px / 16 ) ) );
        m_brush->SetColor( D2D1::ColorF( color ) );
        m_renderTarget->FillGeometry( path.Get(), m_brush.Get() );
    }

    void drawText( const std::string& text, float2 middle, float px, unsigned color )
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        const D2D1_RECT_F ink = digits( std::wstring( text.begin(), text.end() ), px, layout );     // only ASCII
        const float2 pos( middle.x - ( ink.left + ink.right ) / 2, middle.y - ( ink.top + ink.bottom ) / 2 );
        drawOutline( layout.Get(), pos, px );
        m_brush->SetColor( D2D1::ColorF( color ) );
        m_renderTarget->DrawTextLayout( pos, layout.Get(), m_brush.Get() );
    }

    // The room for as many eights, so that every number has the same size. A "-" of its own would be huge.
    D2D1_RECT_F eights( const std::string& text, float px )
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        return digits( std::wstring( text.size(), L'8' ), px, layout );
    }

    // Returns where the digits themselves are in the layout: a line has room above and below them
    D2D1_RECT_F digits( const std::wstring& text, float px, Microsoft::WRL::ComPtr<IDWriteTextLayout>& layout )
    {
        const float size = 10000;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        HRCHECK( m_dwriteFactory->CreateTextFormat( L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &format ) );
        HRCHECK( m_dwriteFactory->CreateTextLayout( text.data(), (UINT32)text.size(), format.Get(), size, size, layout.ReleaseAndGetAddressOf() ) );
        DWRITE_OVERHANG_METRICS out;
        HRCHECK( layout->GetOverhangMetrics( &out ) );
        return { -out.left, -out.top, size + out.right, size + out.bottom };
    }

    const bool  m_left;
    MarkerTimer m_timer;
    int         m_number = 0;       // that shows, 0 = none
    int         m_turn = 0;         // of that corner, as in Corner
    std::string m_gear;             // that shows, empty = none
    float       m_opacity = 1;
    double      m_interval = DEFAULT_FLASH_MS / 1000.0;
    bool        m_atBrake = false;
    bool        m_bell = true;
    int         m_bellVolume = DEFAULT_BELL_VOLUME;
};
