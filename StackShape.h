#pragma once

// How large the parts of a stack are: its panels, each a row, the strips above and below them, and its widgets. In whole pixels.
// StackLayout.h places the window and the VR panel with that. No Overlay or config dependency, so
// tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
#include <math.h>
#include <vector>
#include "CornerDisplay.h"
#include "Gear.h"
#include "Layout.h"
#include "StackLayout.h"

struct StripShape
{
    const Metric* metric;   // in the given panel; null for the one that says who was quickest
    int           height;
    bool          thin;     // a gear after the panel's first one
};

// The strips on one side of a panel, top to bottom. rowH: of its row. cornerSize: percent. drivers: who was quickest
// shows too, always as the lowest one.
inline std::vector<StripShape> stripShapes( const Panel& p, bool above, int rowH, int cornerSize, bool drivers )
{
    const float h = (float)insidePanel( 1, rowH ).h;
    const auto isGear = []( const Metric& m ) { return m.graph == "gear"; };
    bool thin = !above && std::any_of( p.above.begin(), p.above.end(), isGear );
    std::vector<StripShape> strips;
    for( const Metric& m : above ? p.above : p.below )
    {
        const bool gear = isGear( m );
        strips.push_back( { &m, (int)( gear ? gearStripHeight( h, thin ) : cornerStripHeight( h, cornerSize ) ), gear && thin } );
        thin = thin || gear;
    }
    if( drivers && !above )
        strips.push_back( { nullptr, (int)gearStripHeight( h, false ), false } );
    return strips;
}

// One panel with its strips, or a widget. body: the panel's row, or all of the widget
struct ItemShape
{
    int above, body, below;
    int width;                  // of the body. A widget is in the middle of the stack.
    int height() const { return above + body + below; }
};

// Beside panels a widget has its own size times the zoom, but it gets smaller, in its own shape, if it would be wider than they are.
// Without panels all widgets grow with the row, from the size that they have when it is as saved.
inline ItemShape widgetShape( const Stack& s, const Panel& widget, int rowW, int rowH, int zoom )
{
    double byW = (double)rowW / s.row.w, byH = (double)rowH / s.row.h;
    if( panelCount( s ) > 0 )
        byW = byH = std::min( zoom / 100.0, (double)rowW / widget.w );
    return { 0, std::max( 1, (int)lround( widget.h * byH ) ), 0, std::max( 1, (int)lround( widget.w * byW ) ) };
}

// All of a stack with rows this large, top to bottom. zoom: percent, that the row's size has already. drivers: which of the
// panels show who was quickest, by their place among all items, empty = none.
inline std::vector<ItemShape> stackShape( const Stack& s, int rowW, int rowH, int zoom, int cornerSize, const std::vector<bool>& drivers )
{
    std::vector<ItemShape> items;
    for( size_t i = 0; i < s.panels.size(); ++i )
    {
        if( s.panels[i].isWidget() )
        {
            items.push_back( widgetShape( s, s.panels[i], rowW, rowH, zoom ) );
            continue;
        }
        const auto side = [&]( bool above )
        {
            int height = 0;
            for( const StripShape& strip : stripShapes( s.panels[i], above, rowH, cornerSize, i < drivers.size() && drivers[i] ) )
                height += strip.height;
            return height;
        };
        items.push_back( { side( true ), rowH, side( false ), rowW } );
    }
    return items;
}

// top: as in Stack. The body of item number -top begins where the anchor row does. Where the stack has no such item, each
// missing one counts as a row.
inline StackSpan stackSpan( const std::vector<ItemShape>& items, int top, int rowH )
{
    const int anchor = -top, count = (int)items.size();
    StackSpan s = { 0, 0 };
    for( int i = 0; i < count; ++i )
    {
        if( i < anchor )
            s.before += items[i].height();
        s.height += items[i].height();
    }
    if( anchor >= 0 && anchor < count )
        s.before += items[anchor].above;
    else
        s.before += ( anchor < 0 ? anchor : anchor - count ) * rowH;
    return s;
}

// The window as saved, for finding an empty place: without zoom, and with the usual heights
inline RowRect stackWindow( const Stack& s )
{
    return stackWindow( s.row, stackSpan( stackShape( s, s.row.w, s.row.h, 100, DEFAULT_CORNER_SIZE, {} ), s.top, s.row.h ) );
}
