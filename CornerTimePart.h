#pragma once

#include <algorithm>
#include <string>
#include "StackPart.h"
#include "Corners.h"

// The corner that the user is in and its difference to the reference, live, on the color for it. A corner includes the straight
// after it, so its result can be read until the next one starts. What shows is in CornerDisplay.h.
class CornerTimePart : public StackPart
{
public:

    virtual void configChanged( const Panel& item, const Layout& layout ) {}

    virtual void sample( const StackClock& clock, bool edit )
    {
        RowData d;
        m_view = edit && !localRowData( d ) ? sampleCornerTimeView() : cornerTimeView( corners_board(), laps_reference() != NULL );
    }

    virtual void draw( const Canvas& c, const PartRect& r )
    {
        const int top = r.edge( 0 );
        const float w = (float)r.width, h = (float)( r.edge( r.item.body ) - top );
        c.target->SetTransform( D2D1::Matrix3x2F::Translation( (float)r.left, (float)top ) );
        c.brush->SetColor( D2D1::ColorF( m_view.color ) );
        c.target->FillRoundedRectangle( D2D1::RoundedRect( D2D1::RectF( 0, 0, w, h ), (float)PANEL_RADIUS, (float)PANEL_RADIUS ), c.brush );
        drawNote( c, m_view.note, w, h, m_view.textColor );
        const std::string text = cornerTimeText( m_view );
        if( !text.empty() )
            drawTime( c, text, w, h );
        c.target->SetTransform( D2D1::Matrix3x2F::Identity() );
    }

protected:

    // At the left of the room for as many eights, in which every number has the same size
    void drawTime( const Canvas& c, const std::string& text, float w, float h )
    {
        const std::wstring eights( std::max( text.size(), CORNER_TIME_CHARS ), L'8' );
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        D2D1_RECT_F ink = layoutInk( c, eights, 100, layout );
        const float px = markerTextPx( w, h, ink.right - ink.left, ink.bottom - ink.top, (float)PANEL_RADIUS );
        ink = layoutInk( c, eights, px, layout );
        const float2 pos( ( w - ink.left - ink.right ) / 2, ( h - ink.top - ink.bottom ) / 2 );
        layoutInk( c, std::wstring( text.begin(), text.end() ), px, layout );   // only ASCII
        c.brush->SetColor( D2D1::ColorF( m_view.textColor ) );
        c.target->DrawTextLayout( pos, layout.Get(), c.brush );
    }

    CornerTimeView m_view = sampleCornerTimeView();     // to draw, as of sample()
};
