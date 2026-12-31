/*
MIT License

Copyright (c) 2021-2022 L. E. Spalt

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#include "StackPart.h"
#include "GraphPart.h"
#include "CornerListPart.h"
#include "CornerMarkerPart.h"
#include "CornerTimePart.h"
#include "ReferenceSidePart.h"
#include "PanelMessages.h"
#include "ControlPanel.h"
#include <algorithm>
#include <map>
#include <memory>

// One stack of the layout (Layout.h): its window, where it is there and in VR, and the mouse. What it shows is drawn by its parts:
// panels as equally large rows, with their strips above and below them, and live widgets. main.cpp creates and deletes one instance
// for each stack. They share the config section for everything but position, size and VR placement.
class OverlaySlipAngleFrontRear : public Overlay, public StackSettings
{
public:

    // vrSlot: below MAX_STACKS for a stack with panels, else widgetSlot(). A stack that changes its slot or clickThrough gets a new instance.
    OverlaySlipAngleFrontRear( int stackId, int vrSlot, bool clickThrough )
        : Overlay(PANELS_SECTION), m_stackId( stackId ), m_vrSlot( vrSlot ), m_clickThrough( clickThrough )
    {
    }

    int stackId() const { return m_stackId; }

    // Panels need clicks for their menu, but a corner marker is empty most of the time
    static bool letsClicksThrough( const Stack& s )
    {
        return std::all_of( s.panels.begin(), s.panels.end(), []( const Panel& p ) { return isCornerMarker( p.widget ); } );
    }

    virtual bool isClickThrough() const { return m_clickThrough; }

    // Whether one side of the corner marker is in it
    bool hasMarker() const
    {
        return std::any_of( m_shown.panels.begin(), m_shown.panels.end(), []( const Panel& p ) { return isCornerMarker( p.widget ); } );
    }

    virtual int getVrSlot() const { return m_vrSlot; }

    // To watch teammates. Reads the config, because this is asked before onConfigChanged() and while the overlay is disabled.
    virtual bool canEnableWhileNotDriving() const
    {
        const Layout layout = readLayout();
        const Stack* stack = findStack( layout, m_stackId );
        const auto isPerson = [&]( const Metric& m ) { return mateSlot( m.who ) >= 0 && !layout.mates[mateSlot( m.who )].empty(); };
        return stack && std::any_of( stack->panels.begin(), stack->panels.end(), [&]( const Panel& p )
        {
            const std::vector<Metric> all = metricsOf( p );
            return std::any_of( all.begin(), all.end(), isPerson );
        } );
    }

    // Each panel has its own
    virtual bool hasCustomBackground() { return true; }

    virtual bool isButton( int x, int y ) const { return buttonAt( x, y ) != 0; }

    // The menu of a panel: everything the window can change about it, and the reference lap
    virtual void onButton( int x, int y, bool down )
    {
        const int id = buttonAt( x, y );
        if( down )
        {
            m_pressedPanel = panel_closedMenuWithClick() ? 0 : id;  // a click on a button also closes an open menu
            return;
        }
        const bool same = id != 0 && id == m_pressedPanel;
        m_pressedPanel = 0;
        if( same )
            showMenu( id );
    }

protected:

    // A panel's row without its strips, from the top of the window or of what is drawn now
    struct RowPlace { int top, height; };

    // One for each panel or widget. rowW, rowH and zoom: as stackShape() takes them, scale: from its pixels to those of the result
    std::vector<RowPlace> rowPlaces( int rowW, int rowH, int zoom, float scale ) const
    {
        std::vector<RowPlace> places;
        int top = 0;
        for( const ItemShape& item : stackShape( m_shown, rowW, rowH, zoom, m_cornerSize, m_drivers ) )
        {
            const int from = (int)lround( ( top + item.above ) * scale );
            places.push_back( { from, (int)lround( ( top + item.above + item.body ) * scale ) - from } );
            top += item.height();
        }
        return places;
    }

    // Lower left corner of a panel, inside its border and never outside it. left: where the rows start.
    static RECT buttonRect( const RowPlace& row, int left )
    {
        const RowRect in = insidePanel( 1000, row.height );
        const LONG top = row.top + in.y, bottom = top + in.h - 5;
        left += in.x;
        return { left + 5, std::max( top, bottom - 28 ), left + 33, bottom };
    }

    // The id of the panel whose button is there, 0 = none
    int buttonAt( int x, int y ) const
    {
        const POINT p = { x, y };
        const std::vector<RowPlace> rows = rowPlaces( m_width - m_box.width, windowRowHeight(), m_zoomScreen, 1 );
        for( size_t i = 0; i < rows.size(); ++i )
        {
            if( m_shown.panels[i].isWidget() )
                continue;
            const RECT r = buttonRect( rows[i], m_box.left ? m_box.width : 0 );
            if( PtInRect( &r, p ) )
                return m_shown.panels[i].id;
        }
        return 0;
    }

    // Without a command it can't be chosen
    static MenuEntry entry( const std::string& label, const std::string& command )
    {
        MenuEntry e;
        e.label = label;
        e.command = command;
        return e;
    }

    // "Me", "Reference", "Teammate 1 (Austin)" or "Teammate 2", as in the window
    static std::string driverLabel( const Layout& layout, const std::string& who )
    {
        const int slot = mateSlot( who );
        if( slot < 0 )
            return who == "me" ? "Me" : "Reference";
        return "Teammate " + std::to_string( slot + 1 ) + ( layout.mates[slot].empty() ? "" : " (" + layout.mates[slot] + ")" );
    }

    // Without a command if it isn't possible, which trying it on a copy tells. In the foreground a clash counts too: that
    // the metric goes to the background instead would be a surprise in a menu.
    static MenuEntry dropEntry( const std::string& label, Layout layout, const Metric& m, int from, const std::string& at, int panelId )
    {
        DropAt dropAt = DropAt::Remove;
        getDropAt( at, dropAt );
        const DropResult r = dropMetric( layout, m, from, dropAt, panelId, 0, 0 );
        return entry( label, r == DropResult::Done || r == DropResult::Promoted ? dropMetricJson( m, from, at, panelId ) : "" );
    }

    // One of the panel's own metrics. at: where it is, as in the command
    static MenuEntry metricMenu( const Layout& layout, const Metric& m, const std::string& at, int panelId )
    {
        struct Place { const char* at; const char* note; const char* moveTo; const char* moveLabel; };
        static const Place PLACES[] =
        {
            { "front", "", "back", "Move to background" }, { "back", ", background", "front", "Move to foreground" },
            { "stripAbove", ", above", "stripBelow", "Move below the graph" }, { "stripBelow", ", below", "stripAbove", "Move above the graph" }
        };
        const Place& place = *std::find_if( std::begin( PLACES ), std::end( PLACES ), [&]( const Place& p ) { return at == p.at; } );
        MenuEntry menu = entry( metricName( m, layout.mates ) + place.note, "" );
        menu.children.push_back( dropEntry( place.moveLabel, layout, m, panelId, place.moveTo, panelId ) );
        menu.children.push_back( dropEntry( "Remove", layout, m, panelId, "remove", panelId ) );
        return menu;
    }

    // Every graph that can go there, for every driver who can have it
    static MenuEntry addMenu( const std::string& label, const Layout& layout, const std::string& at, int panelId )
    {
        const bool strips = at == "stripAbove" || at == "stripBelow";
        MenuEntry menu = entry( label, "" );
        for( const char* who : { "me", "reference", "mate1", "mate2" } )
        {
            MenuEntry driver = entry( driverLabel( layout, who ), "" );
            for( const Graph& g : GRAPHS )
                if( validMetric( { g.id, who } ) && isStrip( g.id ) == strips )
                    driver.children.push_back( dropEntry( g.label, layout, { g.id, who }, 0, at, panelId ) );
            menu.children.push_back( driver );
        }
        return menu;
    }

    // Who a teammate is, in all panels
    static MenuEntry mateMenu( const Layout& layout, int slot )
    {
        const std::vector<std::string> names = team_names();
        MenuEntry menu = entry( driverLabel( layout, slot == 0 ? "mate1" : "mate2" ), "" );
        const auto add = [&]( const std::string& label, const std::string& name )
        {
            Layout copy = layout;
            MenuEntry e = entry( label, setMate( copy, slot, name ) ? setMateJson( slot, name ) : "" );  // not who the other one is
            e.checked = name == layout.mates[slot];
            e.radio = true;
            menu.children.push_back( e );
        };
        add( "Nobody yet", "" );
        for( const PersonEntry& p : peopleEntries( names, layout, team_myName() ) )
            add( p.label, p.name );
        if( !team_isSetUp() )
            menu.children.push_back( entry( "Team sharing isn't set up on this PC", "" ) );
        else if( !heardFromMate( names, team_myName() ) )
            menu.children.push_back( entry( "No teammates heard from yet", "" ) );
        return menu;
    }

    // One of the live widgets: where it can go, as seen from this panel. What is checked is where it is.
    static MenuEntry widgetMenu( const Layout& layout, const WidgetKind& kind, int panelId )
    {
        const Stack* stack = nullptr;
        const Panel* const there = findWidget( layout, kind.id, &stack );
        const auto isNext = [&]( bool above )
        {
            for( size_t i = 0; there && i + 1 < stack->panels.size(); ++i )
                if( stack->panels[i].id == ( above ? there->id : panelId ) && stack->panels[i + 1].id == ( above ? panelId : there->id ) )
                    return true;
            return false;
        };
        MenuEntry menu = entry( kind.name, "" );
        const auto add = [&]( const std::string& label, bool checked, const std::string& command )
        {
            MenuEntry e = entry( label, command );
            e.checked = checked;
            e.radio = true;
            menu.children.push_back( e );
        };
        const auto place = [&]( const std::string& label, bool checked, const std::string& at, int next )
        {
            Layout copy = layout;
            DropAt dropAt = DropAt::NewStack;
            getDropAt( at, dropAt );
            add( label, checked, placeWidget( copy, kind.id, dropAt, next, 0, 0 ) ? placeWidgetJson( kind.id, at, next ) : "" );
        };
        place( "Above this panel", isNext( true ), "above", panelId );
        place( "Below this panel", isNext( false ), "below", panelId );
        place( "Floating", there && panelCount( *stack ) == 0, "new", 0 );
        add( "Off", !there, there ? removePanelJson( there->id ) : "" );
        return menu;
    }

    static void showMenu( int panelId )
    {
        const Layout layout = readLayout();
        const Stack* stack = nullptr;
        const Panel* panel = findPanel( layout, panelId, &stack );
        if( !panel )
            return;
        const bool canAdd = canAddPanel( layout, *stack );
        const bool first = stack->panels.front().id == panelId;
        const bool last = stack->panels.back().id == panelId;
        Layout copy = layout;
        const bool only = !removePanel( copy, panelId );

        std::vector<MenuEntry> menu;
        for( const Metric& m : panel->front )
            menu.push_back( metricMenu( layout, m, "front", panelId ) );
        for( const Metric& m : panel->back )
            menu.push_back( metricMenu( layout, m, "back", panelId ) );
        for( const Metric& m : panel->above )
            menu.push_back( metricMenu( layout, m, "stripAbove", panelId ) );
        for( const Metric& m : panel->below )
            menu.push_back( metricMenu( layout, m, "stripBelow", panelId ) );
        menu.push_back( addMenu( "Add to foreground", layout, "front", panelId ) );
        menu.push_back( addMenu( "Add to background", layout, "back", panelId ) );
        menu.push_back( addMenu( "Above the graph", layout, "stripAbove", panelId ) );
        menu.push_back( addMenu( "Below the graph", layout, "stripBelow", panelId ) );
        menu.push_back( mateMenu( layout, 0 ) );
        menu.back().separatorBefore = true;
        menu.push_back( mateMenu( layout, 1 ) );
        menu.push_back( entry( "Add above", canAdd ? addPanelJson( "above", panelId ) : "" ) );
        menu.back().separatorBefore = true;
        menu.push_back( entry( "Add below", canAdd ? addPanelJson( "below", panelId ) : "" ) );
        menu.push_back( entry( "Move up", first ? "" : movePanelJson( panelId, true ) ) );
        menu.push_back( entry( "Move down", last ? "" : movePanelJson( panelId, false ) ) );
        menu.push_back( entry( "New panel somewhere else", canAddStack( layout ) ? addPanelJson( "new" ) : "" ) );
        MenuEntry widgets = entry( "Live widgets", "" );
        widgets.separatorBefore = true;
        for( const WidgetKind& kind : WIDGETS )
            widgets.children.push_back( widgetMenu( layout, kind, panelId ) );
        menu.push_back( widgets );
        menu.push_back( referenceMenu() );
        menu.push_back( entry( "Remove", only ? "" : removePanelJson( panelId ) ) );
        menu.back().separatorBefore = true;
        panel_showStackMenu( menu );
    }

    // Which lap is the reference
    static MenuEntry referenceMenu()
    {
        MenuEntry menu;
        menu.label = "Reference lap";
        menu.separatorBefore = true;
        const std::string chosen = laps_chosen(), mate = laps_chosenMate();
        for( const PresetEntry& p : laps_presets() )
        {
            MenuEntry e = entry( p.label + " (" + ( p.time.empty() ? "none yet" : p.time ) + ")", referenceCommandJson( p.id, p.name ) );
            e.checked = p.id == chosen && p.name == mate;
            e.radio = true;
            menu.children.push_back( e );
        }

        const size_t presets = menu.children.size();
        const auto addLast = [&]( const std::string& label, const Lap& lap, const std::string& command )
        {
            MenuEntry e = entry( label + " (" + lapTimeText( lap.time ) + ")", command );
            e.separatorBefore = menu.children.size() == presets;
            menu.children.push_back( e );
        };
        if( laps_last() )
            addLast( "Use my last lap", *laps_last(), useLapCommandJson( "mine" ) );
        for( const auto& kv : team_lastLaps( ir_session.trackName ) )
            addLast( "Use " + kv.first + "'s last lap", *kv.second, useLapCommandJson( "teammate", kv.first ) );
        return menu;
    }

    // Widgets without a panel aren't zoomed. They can be resized themselves.
    bool hasOnlyWidgets() const { return m_vrSlot >= (int)MAX_STACKS; }

    virtual int getZoom( bool vr ) const { return hasOnlyWidgets() ? 100 : readZoom( vr ); }

    virtual int getTextSize( bool vr ) const { return hasOnlyWidgets() ? 100 : readTextSize( vr ); }

    virtual int getLeastRow() const
    {
        const Layout layout = readLayout();
        const Stack* found = findStack( layout, m_stackId );
        return leastRowHeight( found ? *found : m_shown );
    }

    virtual std::function<StackSpan( int, int, int )> getStack() const
    {
        const Layout layout = readLayout();
        const Stack* found = findStack( layout, m_stackId );
        if( !found )
            return m_stack;     // the stack is gone and this overlay will be too: it stays as it was
        return [stack = *found, cornerSize = readCornerSize(), drivers = driversIn( *found )]( int rowW, int rowH, int zoom )
        {
            return stackSpan( stackShape( stack, rowW, rowH, zoom, cornerSize, drivers ), stack.top, rowH );
        };
    }

    virtual int getPartCount() const
    {
        int count = 0;
        for( const Panel& p : m_shown.panels )
            count += 1 + (int)( p.above.size() + p.below.size() );
        return count + (int)std::count( m_drivers.begin(), m_drivers.end(), true );
    }

    // For stackShape()
    static std::vector<bool> driversIn( const Stack& s )
    {
        std::vector<bool> drivers;
        for( const Panel& p : s.panels )
            drivers.push_back( GraphPart::hasDrivers( p ) );
        return drivers;
    }

    // For the numbers of the gears and the drivers' names, if any panel has one
    virtual int getSideBox() const
    {
        const Layout layout = readLayout();
        const Stack* stack = findStack( layout, m_stackId );
        if( !stack )
            return m_box.width;     // as in getStack()
        return std::any_of( stack->panels.begin(), stack->panels.end(), []( const Panel& p ) { return GraphPart::hasGear( p ) || GraphPart::hasDrivers( p ); } ) ? zoomLength( GEAR_BOX_WIDTH, getZoom( false ) ) : 0;
    }

    virtual OverlayPlacement readPlacement()
    {
        const Layout layout = readLayout();
        if( const Stack* stack = findStack( layout, m_stackId ) )
            m_placement = { stack->row, stack->vr };
        return m_placement;
    }

    virtual void writePlacement( const OverlayPlacement& p )
    {
        Layout layout = readLayout();
        for( Stack& stack : layout.stacks )
        {
            if( stack.id != m_stackId )
                continue;
            // Without panels the window's size is that of the widgets. Always from what it was before the drag, so nothing adds up.
            if( hasOnlyWidgets() && ( p.row.w != stack.row.w || p.row.h != stack.row.h ) )
                resizeWidgets( stack, m_shown, p.row );
            stack.row = p.row;
            stack.vr = p.vr;
            writeLayout( layout );
        }
    }

    // For a panel or a widget, without anything of its own yet
    static std::unique_ptr<StackPart> newPart( const std::string& widget )
    {
        if( widget == "cornerList" )
            return std::unique_ptr<StackPart>( new CornerListPart() );
        if( isCornerMarker( widget ) )
            return std::unique_ptr<StackPart>( new CornerMarkerPart() );
        if( widget == "referenceSide" )
            return std::unique_ptr<StackPart>( new ReferenceSidePart() );
        if( widget == "cornerTime" )
            return std::unique_ptr<StackPart>( new CornerTimePart() );
        return std::unique_ptr<StackPart>( new GraphPart() );
    }

    virtual void onConfigChanged()
    {
        m_opacity = readOpacity() / 100.0f;
        m_cornerSize = readCornerSize();

        // What stays in the stack keeps its part, and with that its curves
        const Layout layout = readLayout();
        const Stack* stack = findStack( layout, m_stackId );
        const Stack shown = stack ? *stack : Stack();
        std::map<int, Part> parts;
        for( const Panel& p : shown.panels )
        {
            Part& part = parts[p.id];
            const auto old = m_parts.find( p.id );
            if( old != m_parts.end() && old->second.widget == p.widget )    // Undo can bring something else back with the same id
                part = std::move( old->second );
            else
                part = { p.widget, newPart( p.widget ) };
            part.part->configChanged( p, layout );
        }
        m_parts.swap( parts );
        m_shown = shown;
        m_drivers = driversIn( shown );
    }

    virtual void onDisable()
    {
        for( auto& kv : m_parts )
            kv.second.part->deviceLost();
    }

    virtual void onSample()
    {
        const StackClock clock = { m_sampleClock.due( clock_sec() * 1000 ) };
        for( const Panel& p : m_shown.panels )
            m_parts[p.id].part->sample( clock, m_uiEditEnabled );
    }

    virtual void onUpdate()
    {
        m_renderTarget->BeginDraw();
        m_renderTarget->Clear( float4( 0, 0, 0, 0 ) );

        // From the items read in onConfigChanged(), which also places the window for them
        if( !m_shown.panels.empty() )
        {
            // As one picture, so what is behind something else in a panel doesn't start to show through it
            if( m_opacity < 1 )
                m_renderTarget->PushLayer( D2D1::LayerParameters( D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), m_opacity ), nullptr );
            const int rowW = m_drawVr ? m_savedRow.w : m_width - m_box.width;
            const int rowH = m_drawVr ? m_savedRow.h : windowRowHeight();
            const int zoom = m_drawVr ? 100 : m_zoomScreen;
            const float scale = m_drawVr ? (float)m_drawHeight / m_stack( rowW, rowH, zoom ).height : 1.0f;

            Canvas canvas = { m_renderTarget.Get(), m_d2dFactory.Get(), m_dwriteFactory.Get(), m_brush.Get(), m_textPx, m_drawVr, m_uiEditEnabled };
            // The text size is for panels. In VR m_textPx has no zoom, because the picture has it.
            const float widgetPx = m_textPx * 100 / ( m_drawVr ? m_textVr : m_textScreen ) * ( m_drawVr ? m_zoomVr : m_zoomScreen ) / 100;
            const std::vector<ItemShape> items = stackShape( m_shown, rowW, rowH, zoom, m_cornerSize, m_drivers );
            int top = 0;
            for( size_t i = 0; i < items.size(); ++i )
            {
                const Panel& p = m_shown.panels[i];
                const int width = (int)lround( (double)items[i].width * rowWidth() / rowW );
                canvas.textPx = p.isWidget() ? widgetPx : m_textPx;
                m_parts[p.id].part->draw( canvas, { rowLeft() + ( rowWidth() - width ) / 2, width, top, items[i], rowH, scale, m_drawBox } );
                top += items[i].height();
            }
            drawButtons( rowPlaces( rowW, rowH, zoom, scale ) );
            if( m_opacity < 1 )
                m_renderTarget->PopLayer();
        }

        m_renderTarget->EndDraw();
    }

    // Three lines on each panel, faint until the mouse is over them
    void drawButtons( const std::vector<RowPlace>& rows )
    {
        POINT mouse = {};
        const int hovered = GetCursorPos(&mouse) && ScreenToClient(m_hwnd, &mouse) ? buttonAt(mouse.x, mouse.y) : 0;
        for (size_t row = 0; row < rows.size(); ++row)
        {
            if (m_shown.panels[row].isWidget())
                continue;
            m_brush->SetColor(float4(1, 1, 1, m_shown.panels[row].id == hovered ? 0.9f : 0.35f));
            const RECT r = buttonRect(rows[row], rowLeft());
            for (int i = 0; i < 3; ++i)
            {
                const float y = r.top + 8.0f + i * 6.0f;
                m_renderTarget->DrawLine(float2(r.left + 6.0f, y), float2(r.right - 6.0f, y), m_brush.Get(), 2.0f);
            }
        }
    }

    struct Part { std::string widget; std::unique_ptr<StackPart> part; };     // widget: as in Panel

    const int m_stackId; // Stack::id
    const int m_vrSlot;
    const bool m_clickThrough;
    OverlayPlacement m_placement; // The last known
    Stack m_shown; // As of onConfigChanged()
    std::vector<bool> m_drivers; // The same: which of its panels show who was quickest
    std::map<int, Part> m_parts; // By Panel::id, one for each item of m_shown
    int m_pressedPanel = 0; // Panel::id whose button the mouse was pressed on, 0 = none
    SampleClock m_sampleClock;
    float m_opacity = 1; // Of everything but the marks of Move & resize
    int m_cornerSize = DEFAULT_CORNER_SIZE;
};
