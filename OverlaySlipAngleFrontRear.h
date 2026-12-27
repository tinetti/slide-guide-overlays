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

#include "Overlay.h"
#include "Config.h"
#include "iracing.h"
#include "ReferenceLap.h"
#include "Layout.h"
#include "TeamTelemetry.h"
#include "PanelMessages.h"
#include "ControlPanel.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <functional>
#include <map>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// One stack of the layout (Layout.h): its panels as equally large rows. main.cpp creates and deletes one
// instance for each stack. They share the config section for everything but position, size and VR placement.
class OverlaySlipAngleFrontRear : public Overlay
{
public:

    OverlaySlipAngleFrontRear( int stackId, int vrSlot )
        : Overlay("OverlaySlipAngleFrontRear"), m_stackId( stackId ), m_vrSlot( vrSlot )
    {
    }

    int stackId() const { return m_stackId; }

    virtual int getVrSlot() const { return m_vrSlot; }

    virtual void onSelect() { pressedStack() = m_stackId; }

    // The stack that the mouse was pressed on in Move & resize, for the main loop. 0 = none since the last call.
    static int takePressedStack()
    {
        const int id = pressedStack();
        pressedStack() = 0;
        return id;
    }

    static Layout readLayout()
    {
        return layoutFromJson( g_cfg.getValue( "Layout", "stacks" ) );
    }

    // In memory only: callers save
    static void writeLayout( const Layout& l )
    {
        g_cfg.setValue( "Layout", "stacks", layoutToJson( l ) );
    }

    // To watch teammates. Reads the config, because this is asked before onConfigChanged() and while the overlay is disabled.
    virtual bool canEnableWhileNotDriving() const
    {
        const Layout layout = readLayout();
        const Stack* stack = findStack( layout, m_stackId );
        return stack && std::any_of( stack->panels.begin(), stack->panels.end(), []( const Panel& p ) { return p.show.who == "mate"; } );
    }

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

    // Lower left corner of a panel, from the same rows as onUpdate(). Never over the panel above.
    RECT buttonRect( int row ) const
    {
        const RowRect r = stackRow( { 0, 0, m_width, m_height }, 0, (int)m_panels.size() - 1 );
        const LONG top = row * r.h, bottom = top + r.h - 5;
        return { 5, std::max( top, bottom - 28 ), 33, bottom };
    }

    // The id of the panel whose button is there, 0 = none
    int buttonAt( int x, int y ) const
    {
        const POINT p = { x, y };
        for( size_t i = 0; i < m_panels.size(); ++i )
        {
            const RECT r = buttonRect( (int)i );
            if( PtInRect( &r, p ) )
                return m_panels[i].id;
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

    static MenuEntry choice( const std::string& label, int panelId, const Place& p, bool checked )
    {
        MenuEntry e = entry( label, setPanelJson( panelId, p ) );
        e.checked = checked;
        e.radio = true;
        return e;
    }

    static MenuEntry driverMenu( const Layout& layout, const Panel& panel, const std::string& myName )
    {
        const Place& show = panel.show;
        const std::vector<std::string> names = team_names();
        MenuEntry menu = entry( "Driver", "" );
        for( const DriverEntry& d : driverEntries( names, shownPlaces( layout ), myName ) )
            menu.children.push_back( choice( d.label, panel.id, { show.graph, d.who, d.name }, d.who == show.who && d.name == show.name ) );
        if( !team_isSetUp() )
            menu.children.push_back( entry( "Team sharing isn't set up on this PC", "" ) );
        else if( !heardFromMate( names, myName ) )
            menu.children.push_back( entry( "No teammates heard from yet", "" ) );
        return menu;
    }

    static MenuEntry graphMenu( const Panel& panel )
    {
        const Place& show = panel.show;
        MenuEntry menu = entry( "Graph", "" );
        for( const Graph& g : GRAPHS )
            menu.children.push_back( choice( g.label, panel.id, { g.id, show.who, show.name }, show.graph == g.id ) );
        return menu;
    }

    static void showMenu( int panelId )
    {
        const Layout layout = readLayout();
        const Stack* stack = nullptr;
        const Panel* panel = findPanel( layout, panelId, &stack );
        if( !panel )
            return;
        const std::string myName = team_myName();
        const bool canAdd = stack->panels.size() < MAX_PANELS;
        const bool first = stack->panels.front().id == panelId;
        const bool last = stack->panels.back().id == panelId;

        std::vector<MenuEntry> menu = { driverMenu( layout, *panel, myName ), graphMenu( *panel ) };
        if( canLineUp( panel->show, myName ) )
        {
            menu.push_back( entry( "Lined up", lineUpPanelJson( panelId, !panel->show.linedUp ) ) );
            menu.back().checked = panel->show.linedUp;
        }
        menu.push_back( entry( "Add above", canAdd ? addPanelJson( "above", panelId ) : "" ) );
        menu.back().separatorBefore = true;
        menu.push_back( entry( "Add below", canAdd ? addPanelJson( "below", panelId ) : "" ) );
        menu.push_back( entry( "Move up", first ? "" : movePanelJson( panelId, true ) ) );
        menu.push_back( entry( "Move down", last ? "" : movePanelJson( panelId, false ) ) );
        menu.push_back( entry( "New panel somewhere else", layout.stacks.size() < MAX_STACKS ? addPanelJson( "new" ) : "" ) );
        menu.push_back( referenceMenu() );
        menu.push_back( entry( "Remove", removePanelJson( panelId ) ) );
        menu.back().separatorBefore = true;
        panel_showStackMenu( menu );
    }

    // Which lap is the reference
    static MenuEntry referenceMenu()
    {
        MenuEntry menu;
        menu.label = "Reference lap";
        menu.separatorBefore = true;
        const auto add = [&]( const std::string& label, const Lap* lap, const std::string& command ) -> MenuEntry&
        {
            MenuEntry e;
            e.label = label + " (" + ( lap ? lapTimeText( lap->time ) : "none yet" ) + ")";
            e.command = command;
            menu.children.push_back( e );
            return menu.children.back();
        };

        if( laps_isSaved() )
        {
            MenuEntry saved;
            saved.label = laps_referenceLabel();
            saved.checked = true;
            menu.children.push_back( saved );
        }
        MenuEntry& best = add( "My best lap", laps_best(), useLapCommandJson( "best" ) );
        best.checked = !laps_isSaved();
        best.radio = true;
        if( laps_last() )
            add( "Use my last lap", laps_last(), useLapCommandJson( "mine" ) );
        for( const auto& kv : team_lastLaps( ir_session.trackName ) )
            add( "Use " + kv.first + "'s last lap", kv.second, useLapCommandJson( "teammate", kv.first ) );
        return menu;
    }

    virtual void getStack( int& above, int& below ) const
    {
        const Layout layout = readLayout();
        if( const Stack* stack = findStack( layout, m_stackId ) )
        {
            above = stack->above();
            below = stack->below();
        }
        // else the stack is gone and this overlay will be too: it stays as it was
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
            stack.row = p.row;
            stack.vr = p.vr;
            writeLayout( layout );
        }
    }

    // What this row shows, for teammates after a network icon (three linked nodes), so it can't be mistaken
    // for the user's own. Returns the height used.
    float drawRowHeader( IDWriteTextFormat* fmt, const std::string& label, float opacity, bool network )
    {
        // On one line, with the background as wide as the name needs
        wchar_t text[256];
        const int len = MultiByteToWideChar( CP_UTF8, 0, label.c_str(), -1, text, 256 );
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics = {};
        if( len > 1 && SUCCEEDED( m_dwriteFactory->CreateTextLayout( text, len - 1, fmt, 210, 20, &layout ) ) )
        {
            layout->SetWordWrapping( DWRITE_WORD_WRAPPING_NO_WRAP );
            layout->GetMetrics( &metrics );
        }

        const float textX = network ? 40.0f : 15.0f;
        m_brush->SetColor( COLOR_TEXT_BACKGROUND );
        m_renderTarget->FillRectangle( D2D1::RectF( 5, 5, std::max( 255.0f, textX + 5 + metrics.width ), 33 ), m_brush.Get() );

        m_brush->SetColor( float4(1, 1, 1, opacity) );
        if( network )
        {
            const float2 top(19, 12), left(12, 26), right(26, 26);
            m_renderTarget->DrawLine( top, left, m_brush.Get(), 1.5f );
            m_renderTarget->DrawLine( top, right, m_brush.Get(), 1.5f );
            for( const float2& node : { top, left, right } )
                m_renderTarget->FillEllipse( D2D1::Ellipse( node, 3.5f, 3.5f ), m_brush.Get() );
        }

        if( layout )
            m_renderTarget->DrawTextLayout( float2(textX, 9), layout.Get(), m_brush.Get() );
        return 28.0f;
    }

    // Color constants
    float4 COLOR_FRONT_SLIP = float4(1.0f, 0.5f, 0.0f, 0.9f);    // Orange
    float4 COLOR_REAR_SLIP = float4(0.2f, 0.5f, 1.0f, 0.9f);     // Blue
    float4 COLOR_CENTERLINE = float4(0.5f, 0.5f, 0.5f, 0.4f);    // Gray
    float4 COLOR_WARNING_ZONE = float4(0.8f, 0.2f, 0.1f, 0.15f); // Red tint
    float4 COLOR_TARGET_ZONE = float4(0.0f, 1.0f, 0.0f, 0.1f);   // Faint green
    float4 COLOR_TEXT_BACKGROUND = float4(0.0f, 0.0f, 0.0f, 0.75f); // Semi-transparent black
    float4 COLOR_NEUTRAL = float4(0.3f, 0.3f, 1.0f, 0.9f);       // Blue
    float4 COLOR_UNDERSTEER = float4(1.0f, 0.5f, 0.0f, 0.9f);    // Orange
    float4 COLOR_OVERSTEER = float4(0.2f, 0.5f, 1.0f, 0.9f);     // Blue
    float4 COLOR_UNDERSTEER_FILL = float4(1.0f, 0.5f, 0.0f, 0.4f); // Orange fill
    float4 COLOR_OVERSTEER_FILL = float4(0.2f, 0.5f, 1.0f, 0.4f);  // Blue fill
    float4 COLOR_THROTTLE = float4(0.38f, 0.91f, 0.31f, 0.9f);   // Green
    float4 COLOR_BRAKE = float4(0.93f, 0.03f, 0.13f, 0.9f);      // Red
    float4 COLOR_BRAKE_FILL = float4(0.93f, 0.03f, 0.13f, 0.3f); // Red fill
    float4 COLOR_STEERING = float4(1.0f, 1.0f, 1.0f, 0.6f);      // White

    virtual void onConfigChanged()
    {
        // Scroll speed in pixels per frame: one sample is added per frame, spaced this far apart
        m_scrollSpeed = std::min(MAX_SCROLL_SPEED, std::max(MIN_SCROLL_SPEED, g_cfg.getFloat(m_name, "scroll_speed", DEFAULT_SCROLL_SPEED)));

        // Enough samples to span the window width at the current spacing
        const int n = std::max(2, (int)ceilf(float(m_width - 1) / m_scrollSpeed) + 1);

        // Panels that stay keep their curves, wherever they are in the stack now
        const Layout layout = readLayout();
        const Stack* stack = findStack(layout, m_stackId);
        const std::vector<Panel> panels = stack ? stack->panels : std::vector<Panel>();
        std::map<int, Trace> traces;
        for (const Panel& p : panels)
        {
            const bool same = std::any_of(m_panels.begin(), m_panels.end(), [&](const Panel& old) { return old.id == p.id && old.show == p.show; });
            Trace& t = traces[p.id];
            if (same)  // never an old curve under a new label
                t = std::move(m_traces[p.id]);
            resizeHistory(t, n);
        }
        m_traces.swap(traces);
        m_panels = panels;
    }

public:

    static constexpr float DEFAULT_SCROLL_SPEED = 0.35f; // Tuned by eye to match iRacing's own graph scroll rate
    static constexpr float MIN_SCROLL_SPEED = 0.1f;
    static constexpr float MAX_SCROLL_SPEED = 8.0f;

protected:

    // One row's sample history and latest values
    struct Trace
    {
        std::vector<float2> frontSlipVtx;
        std::vector<float2> rearSlipVtx;
        std::vector<float> balanceHistory; // Positive = understeer, negative = oversteer
        std::array<std::vector<float>, 3> values; // The lines of the other graphs, like y above; NAN = no value
        float lastFrontSlip = 0.0f;
        float lastRearSlip = 0.0f;
        bool showingSample = false; // The history holds made-up driving
        unsigned lapVersion = 0; // laps_version() of the reference lap in the history
        bool linedUp = false; // The history is a teammate's at the user's spots, not what they did at the time
    };

    // Resize the sample history, keeping the newest samples (right side) and padding older ones with neutral values
    void resizeHistory(Trace& t, int n)
    {
        if (t.frontSlipVtx.size() == (size_t)n)
            return;

        std::vector<float2> front(n), rear(n);
        std::vector<float> balance(n);
        std::array<std::vector<float>, 3> values;
        values.fill(std::vector<float>(n, NAN));
        const int oldN = (int)t.frontSlipVtx.size();
        for (int i = 0; i < n; ++i)
        {
            const int src = oldN - n + i;
            const bool have = src >= 0;
            front[i] = float2(float(i), have ? t.frontSlipVtx[src].y : 1.0f); // 1.0 = bottom (0 degrees absolute)
            rear[i] = float2(float(i), have ? t.rearSlipVtx[src].y : 1.0f);
            balance[i] = have ? t.balanceHistory[src] : 0.0f;                // Neutral
            for (size_t k = 0; have && k < values.size(); ++k)
                values[k][i] = t.values[k][src];
        }
        t.frontSlipVtx.swap(front);
        t.rearSlipVtx.swap(rear);
        t.balanceHistory.swap(balance);
        t.values.swap(values);
    }

    virtual void onUpdate()
    {
        // From the panels read in onConfigChanged(): a frame drawn while the window is being resized for a
        // new number of rows still shows the old ones, squeezed or stretched
        if (m_panels.empty())
            return;
        const int rows = (int)m_panels.size();
        const int rowH = stackRow({ 0, 0, m_width, m_height }, 0, rows - 1).h;

        if (!m_textFormat)
            HRCHECK(m_dwriteFactory->CreateTextFormat(L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"en-us", &m_textFormat));

        m_renderTarget->BeginDraw();

        RowData mine;
        const bool onTrack = localRowData(mine);
        const LapPos spot = onTrack ? team_myLapPos() : LapPos();
        const SlipGeom geom = readSlipGeom(m_name);  // can be tuned per car for accuracy
        for (int i = 0; i < rows; ++i)
            drawPanel(m_panels[i].show, m_traces[m_panels[i].id], onTrack, mine, geom, spot, i * rowH, rowH);

        m_brush->SetColor(g_cfg.getFloat4(m_name, "centerline_col", COLOR_CENTERLINE));
        for (int i = 1; i < rows; ++i)
            m_renderTarget->DrawLine(float2(0, i * rowH + 0.5f), float2((float)m_width, i * rowH + 0.5f), m_brush.Get(), 1.0f);

        drawButtons();

        m_renderTarget->EndDraw();
    }

    // Three lines on each panel, faint until the mouse is over them
    void drawButtons()
    {
        POINT mouse = {};
        const int hovered = GetCursorPos(&mouse) && ScreenToClient(m_hwnd, &mouse) ? buttonAt(mouse.x, mouse.y) : 0;
        for (size_t row = 0; row < m_panels.size(); ++row)
        {
            m_brush->SetColor(float4(1, 1, 1, m_panels[row].id == hovered ? 0.9f : 0.35f));
            const RECT r = buttonRect((int)row);
            for (int i = 0; i < 3; ++i)
            {
                const float y = r.top + 8.0f + i * 6.0f;
                m_renderTarget->DrawLine(float2(r.left + 6.0f, y), float2(r.right - 6.0f, y), m_brush.Get(), 2.0f);
            }
        }
    }

    // Why a row doesn't show what its driver did at the user's spot
    static const char* sourceNote(RowSource source)
    {
        return source == RowSource::NotHereYet     ? " (not here yet)"
             : source == RowSource::LiveNoSpot     ? " (live)"
             : source == RowSource::LiveOtherTrack ? " (live, other track)"
             : source == RowSource::LiveOldVersion ? " (live, needs the new version)"
             : "";
    }

    // `data`, `geom` and `spot` are the user's own
    void drawPanel(const Place& p, Trace& t, bool live, RowData data, SlipGeom geom, const LapPos& spot, int top, int height)
    {
        const bool mate = p.who == "mate";
        RowSource source = RowSource::Live;
        if (mate)
        {
            source = team_row(p.name, spot, p.linedUp, data, geom);
            live = source != RowSource::None;

            // Never lined-up curves beside live ones. A short dropout keeps the history.
            const bool linedUp = source == RowSource::LinedUp || source == RowSource::NotHereYet;
            if (live && linedUp != t.linedUp)
            {
                restartHistory(t);
                t.linedUp = linedUp;
            }
        }

        // The reference lap at the user's spot, also on pit road. A resting car where it has no data.
        const bool reference = p.who == "reference";
        const Lap* lap = reference ? laps_reference() : NULL;
        bool known = true;
        if (reference)
        {
            known = lap && spot.valid && lap->trace.at(spot.pct, data);
            if (!known)
                data = RowData();
            if (lap)
                geom = lap->geom;
            live = live && lap;
            if (live && t.lapVersion != laps_version())  // never two laps in one curve
            {
                restartHistory(t);
                t.lapVersion = laps_version();
            }
        }

        std::string label = reference ? laps_referenceLabel() : !mate ? "Me" : p.name == team_myName() ? p.name + " (relay)" : p.name;
        label += " - ";
        if (reference && !lap)
            label = "Reference lap: none yet";
        else if (p.graph == "speed")
            label += ir_DisplayUnits.getInt() == 0 ? "Speed 0-200 mph" : "Speed 0-320 km/h";
        else if (p.graph == "g")
            label += "G +/-3, side orange, forward blue";
        else
            label += graphLabel(p.graph);

        if (source == RowSource::NotHereYet)
            label += sourceNote(source);  // the sample is neutral, which says nothing about the teammate's version
        else if (live && known && !data.extra && graphNeedsExtra(p.graph))
        {
            label += " (needs the new version)";
            data = RowData();
        }
        else
        {
            label += sourceNote(source);
            if (live && known && p.graph == "delta" && std::isnan(data.delta))
                label += " (no best lap yet)";
        }

        if (p.graph == "slip")
            drawRow(t, live, data.slip, geom, top, height, label, mate);
        else
            drawGraphRow(t, p.graph, live, data, top, height, label, mate);
    }

    // Empties the history, but keeps its length
    void restartHistory(Trace& t)
    {
        const int n = std::max(1, (int)t.frontSlipVtx.size());
        t = Trace();
        resizeHistory(t, n);
    }

    // Never leave sample curves beside real data, and always leave room for a sample
    void separateSamples(Trace& t, bool showSample)
    {
        if (showSample == t.showingSample && !t.frontSlipVtx.empty())
            return;
        restartHistory(t);
        t.showingSample = showSample;
    }

    // Adds a sample to the trace and draws a row with any graph but slip angles. Without live data that is a
    // resting car, or made-up driving while the overlay is being placed.
    void drawGraphRow(Trace& t, const std::string& graph, bool live, RowData data, int top, int height, const std::string& label, bool network)
    {
        const float w = (float)m_width;
        const float h = (float)height;

        const bool showSample = !live && m_uiEditEnabled;
        if (!live)
            data = showSample ? sampleRowData(GetTickCount64() / 1000.0) : RowData();
        separateSamples(t, showSample);

        float sample[3];
        const int lines = graphValues(graph, data, sample);
        for (int k = 0; k < lines; ++k)
        {
            std::vector<float>& v = t.values[k];
            v.erase(v.begin());
            v.push_back(1.0f - sample[k]);  // 0 = top
        }

        const float thickness = g_cfg.getFloat(m_name, "line_thickness", 2.0f);

        // Everything below draws in row coordinates and can't leave the row
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Translation(0, (float)top));
        m_renderTarget->PushAxisAlignedClip(D2D1::RectF(0, 0, w, h), D2D1_ANTIALIAS_MODE_ALIASED);

        if (graphHasCenter(graph))
        {
            m_brush->SetColor(g_cfg.getFloat4(m_name, "centerline_col", COLOR_CENTERLINE));
            m_renderTarget->DrawLine(float2(0, 0.5f * h), float2(w, 0.5f * h), m_brush.Get(), 1.5f);
        }

        if (graph == "inputs")
        {
            m_brush->SetColor(COLOR_BRAKE_FILL);  // tells brake and throttle apart by more than color
            m_renderTarget->FillGeometry(createValuePath(t.values[1], h, thickness, true).Get(), m_brush.Get());
        }

        const float4 colors[3] = {
            graph == "inputs" || graph == "throttle" ? COLOR_THROTTLE : graph == "brake" ? COLOR_BRAKE : graph == "steering" ? COLOR_STEERING : COLOR_FRONT_SLIP,
            graph == "inputs" ? COLOR_BRAKE : COLOR_REAR_SLIP,
            COLOR_STEERING
        };
        for (int k = 0; k < lines; ++k)
        {
            m_brush->SetColor(colors[k]);
            m_renderTarget->DrawGeometry(createValuePath(t.values[k], h, thickness, false).Get(), m_brush.Get(), thickness);
        }

        drawRowHeader(m_textFormat.Get(), label, live ? 0.9f : 0.4f, network);

        m_renderTarget->PopAxisAlignedClip();
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    // The line through the values, newest at the right edge and with a gap where there are none, or the area under it
    Microsoft::WRL::ComPtr<ID2D1PathGeometry1> createValuePath(const std::vector<float>& values, float h, float thickness, bool fill)
    {
        const int newest = (int)values.size() - 1;
        const auto coord = [&](int i, float y) {
            return float2((float)m_width - 0.5f - (newest - i) * m_scrollSpeed, 0.5f * thickness + y * (h - thickness));
        };

        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK(m_d2dFactory->CreatePathGeometry(&path));
        HRCHECK(path->Open(&sink));
        bool open = false;
        for (int i = 0; i <= newest + 1; ++i)
        {
            if (i > newest || std::isnan(values[i]))
            {
                if (open && fill)
                    sink->AddLine(coord(i - 1, 1.0f));
                if (open)
                    sink->EndFigure(fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
                open = false;
                continue;
            }
            if (!open)
                sink->BeginFigure(coord(i, fill ? 1.0f : values[i]), fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            if (open || fill)
                sink->AddLine(coord(i, values[i]));
            open = true;
        }
        HRCHECK(sink->Close());
        return path;
    }

    // Adds a sample to the trace and draws the row. Without live data that is a neutral (0 degree) sample,
    // or made-up driving while the overlay is being placed.
    void drawRow(Trace& t, bool live, SlipInputs in, SlipGeom geom, int top, int height, const std::string& label, bool network)
    {
        const float w = (float)m_width;
        const float h = (float)height;

        const bool showSample = !live && m_uiEditEnabled;
        if (!live)
        {
            in = showSample ? sampleSlipInputs(GetTickCount64() / 1000.0) : SlipInputs();
            geom = SlipGeom();
        }

        separateSamples(t, showSample);

        float vx = in.vx;
        float vy = in.vy;
        float yawRate = in.yawRate;
        float steerWheelAngle = in.steer;
        float cgToFrontAxle = geom.cgToFront;     // meters
        float cgToRearAxle = geom.cgToRear;       // meters
        float steeringRatio = geom.steeringRatio; // wheel turns to road wheel turns

        // Calculate actual road wheel angle from steering wheel angle
        float roadWheelAngle = steerWheelAngle / steeringRatio;

        // Calculate lateral velocity at front and rear axles
        // When car is rotating, different parts have different velocities
        // v_lateral_at_point = v_lateral_at_cg + yawRate * distance_forward_of_cg
        float vy_front = vy + yawRate * cgToFrontAxle;
        float vy_rear = vy - yawRate * cgToRearAxle;

        // Forward velocity is approximately the same at all points for small angles
        float vx_front = vx;
        float vx_rear = vx;

        // Velocity threshold to avoid noise when stationary
        const float minVelocity = 1.0f; // m/s

        float frontSlipAngleDeg = 0.0f;
        float rearSlipAngleDeg = 0.0f;

        // Calculate slip angles only if moving
        float velocityMagnitude = sqrtf(vx * vx + vy * vy);
        if (velocityMagnitude > minVelocity)
        {
            // Calculate slip angles
            float rearSlipAngleRad = atan2(vy_rear, vx_rear);
            float frontSlipAngleRad = atan2(vy_front, vx_front) - roadWheelAngle;

            frontSlipAngleDeg = frontSlipAngleRad * 180.0f / (float)M_PI;
            rearSlipAngleDeg = rearSlipAngleRad * 180.0f / (float)M_PI;
        }

        // Store raw values for display
        t.lastFrontSlip = frontSlipAngleDeg;
        t.lastRearSlip = rearSlipAngleDeg;

        // Calculate balance (positive = understeer, negative = oversteer)
        float balance = fabs(frontSlipAngleDeg) - fabs(rearSlipAngleDeg);

        // Get configurable range
        float maxAngle = g_cfg.getFloat(m_name, "max_angle_deg", 15.0f);

        // Normalize to 0-1 range using absolute values
        // 1.0 = zero slip (bottom), 0.0 = max slip (top)
        float normFront = 1.0f - (fabs(frontSlipAngleDeg) / maxAngle);
        float normRear = 1.0f - (fabs(rearSlipAngleDeg) / maxAngle);
        normFront = std::min(1.0f, std::max(0.0f, normFront));
        normRear = std::min(1.0f, std::max(0.0f, normRear));

        // Advance vertices (shift leftward, new values at right)
        for (int i = 0; i < (int)t.frontSlipVtx.size() - 1; ++i)
        {
            t.frontSlipVtx[i].y = t.frontSlipVtx[i + 1].y;
            t.rearSlipVtx[i].y = t.rearSlipVtx[i + 1].y;
            t.balanceHistory[i] = t.balanceHistory[i + 1];
        }
        int lastIdx = (int)t.frontSlipVtx.size() - 1;
        t.frontSlipVtx[lastIdx].y = normFront;
        t.rearSlipVtx[lastIdx].y = normRear;
        t.balanceHistory[lastIdx] = balance;

        const float thickness = g_cfg.getFloat(m_name, "line_thickness", 2.0f);
        // Transform vertices: x = time (horizontal scroll, newest sample at the right edge), y = absolute slip angle (vertical position)
        const float newestIdx = float(lastIdx);
        auto vtx2coord = [&](const float2& v)->float2 {
            return float2(w - 0.5f - (newestIdx - v.x) * m_scrollSpeed, 0.5f * thickness + v.y * (h - thickness));
            };

        // Helper function to convert absolute slip angle in degrees to screen Y coordinate
        auto angleToScreenY = [&](float absAngleDeg) -> float {
            float normalized = 1.0f - (absAngleDeg / maxAngle);
            normalized = std::min(1.0f, std::max(0.0f, normalized));
            return 0.5f * thickness + normalized * (h - thickness);
            };

        // Create paths
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> frontPath;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink>  frontSink;
        m_d2dFactory->CreatePathGeometry(&frontPath);
        frontPath->Open(&frontSink);
        frontSink->BeginFigure(vtx2coord(t.frontSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < (int)t.frontSlipVtx.size(); ++i)
            frontSink->AddLine(vtx2coord(t.frontSlipVtx[i]));
        frontSink->EndFigure(D2D1_FIGURE_END_OPEN);
        frontSink->Close();

        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> rearPath;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink>  rearSink;
        m_d2dFactory->CreatePathGeometry(&rearPath);
        rearPath->Open(&rearSink);
        rearSink->BeginFigure(vtx2coord(t.rearSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < (int)t.rearSlipVtx.size(); ++i)
            rearSink->AddLine(vtx2coord(t.rearSlipVtx[i]));
        rearSink->EndFigure(D2D1_FIGURE_END_OPEN);
        rearSink->Close();

        // Create filled path for understeer (red, above rear line when front > rear)
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> understeerFillPath;
        createBalanceFillPath(t, understeerFillPath, true, vtx2coord, h);

        // Create filled path for oversteer (green, above front line when rear > front)
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> oversteerFillPath;
        createBalanceFillPath(t, oversteerFillPath, false, vtx2coord, h);

        // Everything below draws in row coordinates and can't leave the row
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Translation(0, (float)top));
        m_renderTarget->PushAxisAlignedClip(D2D1::RectF(0, 0, w, h), D2D1_ANTIALIAS_MODE_ALIASED);

        // Draw target zones (optimal slip angle ranges) - horizontal bands
        bool showTargetZones = g_cfg.getBool(m_name, "show_target_zones", true);
        if (showTargetZones)
        {
            // Configurable target zone range (default 5-10 degrees absolute)
            float targetMin = g_cfg.getFloat(m_name, "target_zone_min_deg", 5.0f);
            float targetMax = g_cfg.getFloat(m_name, "target_zone_max_deg", 10.0f);

            float targetY1 = angleToScreenY(targetMin);  // Bottom edge of zone
            float targetY2 = angleToScreenY(targetMax);  // Top edge of zone

            m_brush->SetColor(g_cfg.getFloat4(m_name, "target_zone_col", COLOR_TARGET_ZONE));
            m_renderTarget->FillRectangle(D2D1::RectF(0, targetY2, w, targetY1), m_brush.Get());
        }

        // Draw zero line (0 degrees) - at bottom
        float zeroY = angleToScreenY(0.0f);
        m_brush->SetColor(g_cfg.getFloat4(m_name, "centerline_col", COLOR_CENTERLINE));
        m_renderTarget->DrawLine(float2(0, zeroY), float2(w, zeroY), m_brush.Get(), 1.5f);

        // Draw warning zone (excessive slip angle at top)
        bool showWarningZones = g_cfg.getBool(m_name, "show_warning_zones", true);
        if (showWarningZones)
        {
            float warningThreshold = g_cfg.getFloat(m_name, "warning_threshold_deg", 12.0f);
            float warningY = angleToScreenY(warningThreshold);

            m_brush->SetColor(g_cfg.getFloat4(m_name, "warning_zone_col", COLOR_WARNING_ZONE));
            m_renderTarget->FillRectangle(D2D1::RectF(0, 0, w, warningY), m_brush.Get());
        }

        // Draw balance fills (before lines)
        bool showBalanceFill = g_cfg.getBool(m_name, "show_balance_fill", true);
        if (showBalanceFill)
        {
            if (understeerFillPath)
            {
                m_brush->SetColor(g_cfg.getFloat4(m_name, "understeer_fill_col", COLOR_UNDERSTEER_FILL));
                m_renderTarget->FillGeometry(understeerFillPath.Get(), m_brush.Get());
            }

            if (oversteerFillPath)
            {
                m_brush->SetColor(g_cfg.getFloat4(m_name, "oversteer_fill_col", COLOR_OVERSTEER_FILL));
                m_renderTarget->FillGeometry(oversteerFillPath.Get(), m_brush.Get());
            }
        }

        // Draw slip angle lines
        m_brush->SetColor(g_cfg.getFloat4(m_name, "front_slip_col", COLOR_FRONT_SLIP));
        m_renderTarget->DrawGeometry(frontPath.Get(), m_brush.Get(), thickness);

        m_brush->SetColor(g_cfg.getFloat4(m_name, "rear_slip_col", COLOR_REAR_SLIP));
        m_renderTarget->DrawGeometry(rearPath.Get(), m_brush.Get(), thickness);

        const float headerHeight = drawRowHeader(m_textFormat.Get(), label, live ? 0.9f : 0.4f, network);

        // Draw labels and values (compact upper left corner).
        // Not the old "show_current_values" key: existing config.json files have its former default (true) saved.
        bool showValues = g_cfg.getBool(m_name, "show_readout", false);
        if (showValues)
        {
            // Calculate balance for display
            float balance = fabs(t.lastFrontSlip) - fabs(t.lastRearSlip);
            const char* balanceStr = "Neutral";
            float4 balanceCol = COLOR_NEUTRAL;
            bool showBalance = g_cfg.getBool(m_name, "show_balance_indicator", true);

            if (showBalance && fabs(vx) > 5.0f) // Only show when moving
            {
                if (balance > 1.5f) {
                    balanceStr = "Understeer";
                    balanceCol = COLOR_UNDERSTEER;
                }
                else if (balance < -1.5f) {
                    balanceStr = "Oversteer";
                    balanceCol = COLOR_OVERSTEER;
                }
            }

            // Compact background in upper left corner (wider and shorter)
            float bgWidth = 250.0f;
            float lineHeight = 22.0f;
            m_brush->SetColor(COLOR_TEXT_BACKGROUND);
            m_renderTarget->FillRectangle(D2D1::RectF(5, 5 + headerHeight, 5 + bgWidth, 55 + headerHeight), m_brush.Get());

            float textX = 15.0f;
            float textY = 10.0f + headerHeight;

            // Front slip (red) - show with sign and absolute value
            char buf[64];
            sprintf(buf, "F: %+.1f° |%.1f°|", t.lastFrontSlip, fabs(t.lastFrontSlip));
            m_brush->SetColor(g_cfg.getFloat4(m_name, "front_slip_col", COLOR_FRONT_SLIP));
            drawText(buf, m_textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            textY += lineHeight;

            // Rear slip (green) - show with sign and absolute value
            sprintf(buf, "R: %+.1f° |%.1f°|", t.lastRearSlip, fabs(t.lastRearSlip));
            m_brush->SetColor(g_cfg.getFloat4(m_name, "rear_slip_col", COLOR_REAR_SLIP));
            drawText(buf, m_textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            textY += lineHeight;

            // Balance indicator
            if (showBalance && fabs(vx) > 5.0f)
            {
                textY += 5; // Small gap
                m_brush->SetColor(balanceCol);
                drawText(balanceStr, m_textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));

                // Show balance value
                textY += lineHeight;
                sprintf(buf, "Δ: %.1f°", balance);
                drawText(buf, m_textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            }
        }

        m_renderTarget->PopAxisAlignedClip();
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Identity());
    }

protected:

    static int& pressedStack() { static int id = 0; return id; }

    const int m_stackId; // Stack::id
    const int m_vrSlot;
    OverlayPlacement m_placement; // The last known
    std::vector<Panel> m_panels; // As of onConfigChanged()
    std::map<int, Trace> m_traces; // By Panel::id
    int m_pressedPanel = 0; // Panel::id whose button the mouse was pressed on, 0 = none
    Microsoft::WRL::ComPtr<IDWriteTextFormat> m_textFormat;
    float m_scrollSpeed = DEFAULT_SCROLL_SPEED; // Pixels per frame

    // Create filled geometry for understeer (red) or oversteer (green)
    void createBalanceFillPath(const Trace& t,
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1>& path,
        bool isUndersteer,
        std::function<float2(const float2&)> vtx2coord,
        float h)
    {
        float balanceThreshold = g_cfg.getFloat(m_name, "balance_fill_threshold_deg", 1.0f);

        // Build filled segments
        std::vector<std::pair<int, int>> segments; // start, end pairs

        for (int i = 0; i < (int)t.balanceHistory.size(); ++i)
        {
            bool shouldFill = isUndersteer ? (t.balanceHistory[i] > balanceThreshold)
                : (t.balanceHistory[i] < -balanceThreshold);

            if (shouldFill)
            {
                // Find or extend segment
                if (segments.empty() || segments.back().second != i - 1)
                {
                    // Start new segment
                    segments.push_back(std::make_pair(i, i));
                }
                else
                {
                    // Extend current segment
                    segments.back().second = i;
                }
            }
        }

        if (segments.empty())
            return;

        // Create path geometry with all segments
        m_d2dFactory->CreatePathGeometry(&path);
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);

        for (const auto& seg : segments)
        {
            int start = seg.first;
            int end = seg.second;

            // For understeer: fill between front line (higher) and rear line (lower)
            // For oversteer: fill between rear line (higher) and front line (lower)
            const std::vector<float2>& upperLineVtx = isUndersteer ? t.frontSlipVtx : t.rearSlipVtx;
            const std::vector<float2>& lowerLineVtx = isUndersteer ? t.rearSlipVtx : t.frontSlipVtx;

            // Start from lower line
            sink->BeginFigure(vtx2coord(lowerLineVtx[start]), D2D1_FIGURE_BEGIN_FILLED);

            // Trace along lower line to end
            for (int i = start + 1; i <= end; ++i)
            {
                sink->AddLine(vtx2coord(lowerLineVtx[i]));
            }

            // Trace back along upper line
            for (int i = end; i >= start; --i)
            {
                sink->AddLine(vtx2coord(upperLineVtx[i]));
            }

            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }

        sink->Close();
    }

    void drawText(const char* str, IDWriteTextFormat* fmt, float2 pos, float2 size)
    {
        wchar_t wbuf[256];
        const int len = MultiByteToWideChar(CP_UTF8, 0, str, -1, wbuf, 256);  // with the terminator; 0 if it doesn't fit
        if (len <= 1)
            return;
        m_renderTarget->DrawText(
            wbuf, (UINT32)(len - 1), fmt,
            D2D1::RectF(pos.x, pos.y, pos.x + size.x, pos.y + size.y),
            m_brush.Get()
        );
    }
};