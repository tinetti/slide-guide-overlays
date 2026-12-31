#pragma once

// How high the parts of a stack are: its panels, each a row, and the strips above and below them. In whole pixels.
// StackLayout.h places the window and the VR panel with that. No Overlay or config dependency, so
// tests/telemetry_tests.cpp can exercise it.

#include <algorithm>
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

// One panel with its strips. body: its row
struct ItemShape
{
    int above, body, below;
    int height() const { return above + body + below; }
};

// All panels of a stack with rows this high, top to bottom. drivers: which of them show who was quickest, empty = none.
inline std::vector<ItemShape> stackShape( const Stack& s, int rowH, int cornerSize, const std::vector<bool>& drivers )
{
    std::vector<ItemShape> items;
    for( size_t i = 0; i < s.panels.size(); ++i )
    {
        const auto side = [&]( bool above )
        {
            int height = 0;
            for( const StripShape& strip : stripShapes( s.panels[i], above, rowH, cornerSize, i < drivers.size() && drivers[i] ) )
                height += strip.height;
            return height;
        };
        items.push_back( { side( true ), rowH, side( false ) } );
    }
    return items;
}

// top: as in Stack. The body of panel number -top is the anchor row. Where the stack has no such panel, each missing one
// counts as a row.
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
    return stackWindow( s.row, stackSpan( stackShape( s, s.row.h, DEFAULT_CORNER_SIZE, {} ), s.top, s.row.h ) );
}
