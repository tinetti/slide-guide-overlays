#pragma once

#include <algorithm>
#include <string>
#include <vector>
#include "StackPart.h"
#include "Clock.h"
#include "SideDisplay.h"
#include "SidePosition.h"

// Where the user is and how they turn compared with the reference lap, as it is now: chevrons beside its line, or a dash.
// What shows where is in SideDisplay.h.
class ReferenceSidePart : public StackPart
{
public:

    virtual void configChanged( const Panel& item, const Layout& layout ) {}

    virtual void sample( const StackClock& clock, bool edit )
    {
        RowData d;
        const bool driving = localRowData( d );
        m_side = driving ? side_now() : edit ? sampleSide( clock_sec() ) : Side();
        m_note.clear();
        if( !driving )
            return;
        m_note = lapNote();
        const LapPos spot = team_myLapPos();
        const std::string why = !m_note.empty() ? m_note : !m_side.known && spot.valid && !spot.onPit ? "finding the position" : "";
        if( why != m_logged )
            printf( "reference side: %s\n", why.empty() ? "ok" : why.c_str() );    // the smoke tests read it
        m_logged = why;
    }

    virtual void draw( const Canvas& c, const PartRect& r )
    {
        const int top = r.edge( 0 );
        const float w = (float)r.width, h = (float)( r.edge( r.item.body ) - top ), radius = std::min( (float)PANEL_RADIUS, h / 2 );
        const float4 background = panelBackground();
        c.target->SetTransform( D2D1::Matrix3x2F::Translation( (float)r.left, (float)top ) );
        c.brush->SetColor( background );
        c.target->FillRoundedRectangle( D2D1::RoundedRect( D2D1::RectF( 0, 0, w, h ), radius, radius ), c.brush );
        if( m_note.empty() )
            drawSide( c, background, floorf( w / 2 ), h );
        else
            drawNote( c, m_note, w, h, 0xaab2bd );
        c.target->SetTransform( D2D1::Matrix3x2F::Identity() );
    }

protected:

    // Why the reference can't show anything. That the position isn't known yet is no such reason: the chevrons are in the middle then.
    static std::string lapNote()
    {
        const Lap* const lap = laps_reference();
        const std::string shown = laps_shown();
        const bool team = shown == PRESETS[PRESET_TEAM_BEST] || shown == PRESETS[PRESET_TEAM_OPTIMUM] || shown == PRESETS[PRESET_MATE_OPTIMUM];
        return !lap              ? "no reference lap"
             : lap->path.empty() ? team ? "needs the new version" : "save or import a newer lap"
             : "";
    }

    void drawSide( const Canvas& c, const float4& background, float middle, float height )
    {
        // Dimmed while it isn't known on which side of it the user is
        c.brush->SetColor( D2D1::ColorF( SIDE_MIDDLE, m_side.known ? 1.0f : 0.4f ) );
        c.target->FillRectangle( D2D1::RectF( middle - 1, 0, middle + 1, height ), c.brush );
        if( !m_side.headingKnown )
            return;

        const std::vector<std::vector<IconPoint>> chevrons = sideChevrons( m_side, middle, height );
        if( chevrons.empty() )
        {
            const float x = roundf( middle + sidePlace( m_side, middle ) ), y = roundf( height / 2 );
            const float w = std::max( 3.0f, roundf( 0.4f * height ) ), h = std::max( 1.0f, roundf( 0.08f * height ) );
            c.brush->SetColor( background );
            c.target->FillRectangle( D2D1::RectF( x - w - 1, y - h - 1, x + w + 1, y + h + 1 ), c.brush );
            c.brush->SetColor( float4( 1, 1, 1, 1 ) );
            c.target->FillRectangle( D2D1::RectF( x - w, y - h, x + w, y + h ), c.brush );
            return;
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK( c.d2d->CreatePathGeometry( &path ) );
        HRCHECK( path->Open( &sink ) );
        for( const std::vector<IconPoint>& points : chevrons )
        {
            sink->BeginFigure( float2( middle + points[0].x, points[0].y ), D2D1_FIGURE_BEGIN_FILLED );
            for( size_t i = 1; i < points.size(); ++i )
                sink->AddLine( float2( middle + points[i].x, points[i].y ) );
            sink->EndFigure( D2D1_FIGURE_END_CLOSED );
        }
        HRCHECK( sink->Close() );
        c.brush->SetColor( background );
        c.target->DrawGeometry( path.Get(), c.brush, 2 * sideOutline( height ) );
        c.brush->SetColor( float4( 1, 1, 1, 1 ) );
        c.target->FillGeometry( path.Get(), c.brush );
    }

    Side        m_side;     // to draw, as of sample()
    std::string m_note;     // shows instead, empty = none
    std::string m_logged;   // the last reason in the log
};
