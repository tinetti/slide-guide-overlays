#pragma once

#include <algorithm>
#include <string>
#include <vector>
#include "Overlay.h"
#include "Config.h"
#include "CornerDisplay.h"
#include "Corners.h"
#include "OverlaySlipAngleFrontRear.h"
#include "ReferenceLap.h"

// The corners of the reference lap as a table: the reference's time, then the user's best, average and last. Bars behind them
// show how each corner compares to the reference and to the other corners in its column. It has its own place and switch, and
// everything else in common with the panels. The rows are in CornerDisplay.h.
class OverlayCornerList : public Overlay
{
public:

    OverlayCornerList() : Overlay( "CornerList" ) {}

    // The user's own switch for it. Off, without a word in the settings, until it is switched on.
    static bool isOn()
    {
        const picojson::value v = g_cfg.getValue( "CornerList", "enabled" );
        return v.is<bool>() && v.get<bool>();
    }

    virtual bool isSwitchedOn() const { return isOn() && g_cfg.getBool( PANELS_SECTION, "enabled", true ); }

protected:

    virtual int  getVrSlot() const { return VR_SLOT_CORNER_LIST; }
    virtual bool hasCustomBackground() { return true; }

    // At the left edge of the main screen, and in VR to the left of where the first stack is
    virtual OverlayPlacement getDefaultPlacement()
    {
        OverlayPlacement p;
        // Above the left corner marker, which is 220 high and in the middle
        p.row = { 0, std::max( 0, ( GetSystemMetrics( SM_CYSCREEN ) - 220 ) / 2 - 270 ), 320, 260 };
        const float width = 0.25f;
        p.vr.posX -= ( p.vr.widthM + width ) / 2 + 0.025f;
        p.vr.widthM = width;
        return p;
    }

    virtual void onConfigChanged()
    {
        m_opacity = OverlaySlipAngleFrontRear::readOpacity() / 100.0f;
        m_border = OverlaySlipAngleFrontRear::readBorder() / 100.0f;
    }

    virtual void onDisable() { m_logged.clear(); }

    // The board and the laps are read only here, so that all that is drawn belongs together
    virtual void onSample()
    {
        RowData d;
        if( m_uiEditEnabled && !localRowData( d ) )
        {
            m_rows = sampleCornerListRows();
            m_note.clear();
            return;
        }
        const CornerBoard& board = corners_board();
        const Lap* const reference = laps_reference();
        const Lap* const best = laps_sessionBest();
        m_note = cornerListNote( reference != NULL, (int)board.corners().size(), board.hasTimes() );
        m_rows = cornerListRows( board, reference ? reference->time : 0, best ? best->time : 0, laps_lastTime() );
        if( !m_note.empty() )
            m_rows.erase( m_rows.begin(), m_rows.end() - 1 );   // it is there instead of the corners
        logRows();
    }

    virtual void onUpdate()
    {
        const float w = (float)m_drawWidth, h = (float)m_drawHeight, radius = (float)PANEL_RADIUS, edge = PANEL_BORDER / 2.0f;
        m_renderTarget->BeginDraw();
        m_renderTarget->Clear( float4( 0, 0, 0, 0 ) );
        if( m_opacity < 1 )
            m_renderTarget->PushLayer( D2D1::LayerParameters( D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), m_opacity ), nullptr );

        // As the panels have it
        const float4 background = g_cfg.getFloat4( PANELS_SECTION, "background_col", float4( 0, 0, 0, 1 ) );
        m_brush->SetColor( float4( background.r, background.g, background.b, 1 ) );
        m_renderTarget->FillRoundedRectangle( D2D1::RoundedRect( D2D1::RectF( 0, 0, w, h ), radius, radius ), m_brush.Get() );
        drawTable( insidePanel( m_drawWidth, m_drawHeight ) );
        m_brush->SetColor( D2D1::ColorF( 0xebf0f5, m_border ) );
        m_renderTarget->DrawRoundedRectangle( D2D1::RoundedRect( D2D1::RectF( edge, edge, w - edge, h - edge ), radius - edge, radius - edge ), m_brush.Get(), (float)PANEL_BORDER );

        if( m_opacity < 1 )
            m_renderTarget->PopLayer();
        m_renderTarget->EndDraw();
    }

    // The header, the corners that there is room for, or why there are none, and the lap
    void drawTable( const RowRect& in )
    {
        const int corners = (int)m_rows.size() - 1;
        // 12 pixels on screen, and as large in the headset as text of 75% there
        const CornerListFit fit = cornerListFit( (float)in.w, (float)in.h, m_note.empty() ? corners : 1, m_textPx * 12 / TEXT_PX );
        IDWriteTextFormat* const format = textFormat( fit.px );
        const float unit = in.w / CORNER_LIST_CHARS;
        const auto cell = [&]( const std::string& text, int row, float from, float to, DWRITE_TEXT_ALIGNMENT align )
        {
            const std::wstring wide( text.begin(), text.end() );    // only ASCII
            format->SetTextAlignment( align );
            m_renderTarget->DrawText( wide.data(), (UINT32)wide.size(), format, D2D1::RectF( in.x + from * unit, in.y + row * fit.rowH, in.x + to * unit, in.y + ( row + 1 ) * fit.rowH ), m_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP );
        };
        const auto left = []( int column ) { return CORNER_LIST_FIRST + column * CORNER_LIST_COLUMN; };
        const auto number = [&]( int row, const std::string& text, const std::string& ref )
        {
            cell( text, row, 0.5f, 3.5f, DWRITE_TEXT_ALIGNMENT_TRAILING );
            cell( ref, row, 3.5f, CORNER_LIST_FIRST - 0.5f, DWRITE_TEXT_ALIGNMENT_TRAILING );
        };
        const auto time = [&]( int row, int column, const std::string& text )
        {
            cell( text, row, left( column ) - 0.5f, left( column + 1 ) - 0.5f, DWRITE_TEXT_ALIGNMENT_TRAILING );
        };
        const auto draw = [&]( int row, const CornerListRow& r, bool corner )
        {
            const float top = in.y + row * fit.rowH, bottom = top + fit.rowH;
            if( r.current )
            {
                m_brush->SetColor( float4( 1, 1, 1, 0.16f ) );
                m_renderTarget->FillRectangle( D2D1::RectF( (float)in.x, top, in.x + CORNER_LIST_FIRST * unit, bottom ), m_brush.Get() );
                m_brush->SetColor( float4( 1, 1, 1, 1 ) );
                m_renderTarget->FillRectangle( D2D1::RectF( (float)in.x, top, in.x + 0.4f * unit, bottom ), m_brush.Get() );
            }
            m_brush->SetColor( D2D1::ColorF( 0xffffff ) );
            number( row, r.number, r.ref );
            for( int i = 0; i < CORNER_LIST_COLUMN_COUNT; ++i )
            {
                const CornerListCell& c = r.cells[i];
                const float x = in.x + left( i ) * unit + 1, width = CORNER_LIST_COLUMN * unit - 2;
                if( corner )
                {
                    m_brush->SetColor( D2D1::ColorF( CORNER_CELL ) );
                    m_renderTarget->FillRectangle( D2D1::RectF( x, top + 1, x + width, bottom - 1 ), m_brush.Get() );
                }
                if( c.bar.length > 0 )
                {
                    m_brush->SetColor( D2D1::ColorF( c.bar.color ) );
                    m_renderTarget->FillRectangle( D2D1::RectF( x, top + 1, x + width * c.bar.length, bottom - 1 ), m_brush.Get() );
                }
                m_brush->SetColor( D2D1::ColorF( c.color ) );
                time( row, i, c.text );
            }
        };

        m_brush->SetColor( D2D1::ColorF( 0xaab2bd ) );
        number( 0, "", "REF" );
        for( int i = 0; i < CORNER_LIST_COLUMN_COUNT; ++i )
            time( 0, i, CORNER_LIST_COLUMNS[i] );
        if( !m_note.empty() && fit.corners > 0 )
            cell( m_note, 1, 0, CORNER_LIST_CHARS, DWRITE_TEXT_ALIGNMENT_CENTER );
        if( m_note.empty() )
        {
            const auto current = std::find_if( m_rows.begin(), m_rows.end(), []( const CornerListRow& r ) { return r.current; } );
            const int first = firstShownCorner( corners, fit.corners, current == m_rows.end() ? -1 : (int)( current - m_rows.begin() ) );
            for( int i = 0; i < fit.corners; ++i )
                draw( i + 1, m_rows[first + i], true );
        }
        draw( fit.corners + 1, m_rows.back(), false );
        m_brush->SetColor( D2D1::ColorF( 0xaab2bd ) );
        const float line = in.y + ( fit.corners + 1 ) * fit.rowH;
        m_renderTarget->DrawLine( float2( (float)in.x, line ), float2( (float)( in.x + in.w ), line ), m_brush.Get(), 1 );
    }

    // Kept from frame to frame: the window and VR have different sizes
    IDWriteTextFormat* textFormat( float px )
    {
        Font& f = m_fonts[m_drawVr ? 1 : 0];
        if( f.px != px )
        {
            HRCHECK( m_dwriteFactory->CreateTextFormat( L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", f.format.ReleaseAndGetAddressOf() ) );
            HRCHECK( f.format->SetWordWrapping( DWRITE_WORD_WRAPPING_NO_WRAP ) );
            HRCHECK( f.format->SetParagraphAlignment( DWRITE_PARAGRAPH_ALIGNMENT_CENTER ) );
            f.px = px;
        }
        return f.format.Get();
    }

    // Each row when it changes, but not while it runs live, and each reason. Also what the smoke tests read.
    void logRows()
    {
        if( m_logged.size() != m_rows.size() + 1 )
        {
            m_logged.assign( m_rows.size() + 1, "" );
            printf( "corner list: %d rows\n", (int)m_rows.size() );
        }
        const auto log = [&]( size_t i, const std::string& text )
        {
            if( text != m_logged[i] && !text.empty() )
                printf( "corner list: %s\n", text.c_str() );
            m_logged[i] = text;
        };
        for( size_t i = 0; i < m_rows.size(); ++i )
        {
            const CornerListRow& r = m_rows[i];
            std::string text = r.number + ": " + r.ref;
            for( const CornerListCell& c : r.cells )
                text += " " + c.text;
            if( !r.current )
                log( i, text );
        }
        log( m_rows.size(), m_note );
    }

    struct Font { float px = 0; Microsoft::WRL::ComPtr<IDWriteTextFormat> format; };

    std::vector<CornerListRow> m_rows = sampleCornerListRows();     // never without the one for the lap
    std::string m_note;                 // cornerListNote()
    std::vector<std::string> m_logged;  // as last logged: the rows and the note
    Font        m_fonts[2];
    float       m_opacity = 1;
    float       m_border = 1;
};
