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
#include "StackLayout.h"
#include "TeamTelemetry.h"
#include "PanelMessages.h"
#include "ControlPanel.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <map>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// The user's own graph (the main row), with an equally large row for each stacked teammate above and below
// it. The saved position and size are the main row's (StackLayout.h).
class OverlaySlipAngleFrontRear : public Overlay
{
public:

    OverlaySlipAngleFrontRear()
        : Overlay("OverlaySlipAngleFrontRear")
    {
    }

    // Reads the config, because this is asked before onConfigChanged() and while the overlay is disabled
    virtual bool canEnableWhileNotDriving() const
    {
        int above, below;
        getStack(above, below);
        return above + below > 0;
    }

    virtual bool isButton( int x, int y ) const
    {
        const POINT p = { x, y };
        const RECT r = buttonRect();
        return PtInRect( &r, p ) != FALSE;
    }

    // The menu to stack teammates
    virtual void onButton( bool down )
    {
        if( down )
            m_buttonPressed = !panel_closedMenuWithClick();  // a click on the button also closes its menu
        if( down || !m_buttonPressed )
            return;
        m_buttonPressed = false;

        std::vector<StackMenuItem> items;
        for( const StackEntry& e : stackEntries( team_names(), g_cfg.getStringMap( "StackedTeammates" ), team_myName() ) )
            items.push_back( { e.name, e.me ? "Stack my relayed data" : "Stack " + e.name, e.pos } );
        if( items.empty() )
            items.push_back( { "", team_isSetUp() ? "No teammates heard from yet" : "Team sharing isn't set up on this PC", "" } );
        panel_showStackMenu( items );
    }

protected:

    // Lower left corner of the main row. From the same names as onUpdate().
    RECT buttonRect() const
    {
        const RowRect row = stackRow( { 0, 0, m_width, m_height }, (int)m_aboveNames.size(), (int)m_belowNames.size() );
        const LONG bottom = row.y + row.h - 5;
        return { 5, bottom - 28, 33, bottom };
    }

    // Inputs for the next sample. Returns false when there are none (a neutral sample is drawn, or
    // made-up driving while the overlay is being placed).
    bool readInputs( SlipInputs& in, SlipGeom& geom )
    {
        if( !ir_IsOnTrack.getBool() || !ir_IsOnTrackCar.getBool() )  // both, like ir_tick()
            return false;

        in.vx = ir_VelocityX.getFloat();        // Forward velocity at CG (m/s)
        in.vy = ir_VelocityY.getFloat();        // Lateral velocity at CG (m/s)
        in.yawRate = ir_YawRate.getFloat();     // Yaw rate (rad/s)
        in.steer = ir_SteeringWheelAngle.getFloat(); // Steering wheel angle (rad)

        // Car geometry (configurable, with reasonable defaults); can be tuned per car for accuracy
        geom = readSlipGeom( m_name );
        return true;
    }

    // Teammates saved as "above" or "below", in name order
    std::vector<std::string> stackedNames( const char* side ) const
    {
        std::vector<std::string> names;
        for( const auto& kv : g_cfg.getStringMap( "StackedTeammates" ) )
            if( kv.second == side )
                names.push_back( kv.first );
        return names;
    }

    virtual void getStack( int& above, int& below ) const
    {
        above = (int)stackedNames( "above" ).size();
        below = (int)stackedNames( "below" ).size();
    }

    // Network icon (three linked nodes) and whose data this is, so it can't be mistaken for the user's own.
    // Returns the height used.
    float drawNetworkHeader( IDWriteTextFormat* fmt, const std::string& label, float opacity )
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

        m_brush->SetColor( COLOR_TEXT_BACKGROUND );
        m_renderTarget->FillRectangle( D2D1::RectF( 5, 5, std::max( 255.0f, 45 + metrics.width ), 33 ), m_brush.Get() );

        m_brush->SetColor( float4(1, 1, 1, opacity) );
        const float2 top(19, 12), left(12, 26), right(26, 26);
        m_renderTarget->DrawLine( top, left, m_brush.Get(), 1.5f );
        m_renderTarget->DrawLine( top, right, m_brush.Get(), 1.5f );
        for( const float2& node : { top, left, right } )
            m_renderTarget->FillEllipse( D2D1::Ellipse( node, 3.5f, 3.5f ), m_brush.Get() );

        if( layout )
            m_renderTarget->DrawTextLayout( float2(40, 9), layout.Get(), m_brush.Get() );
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

    virtual float2 getDefaultSize()
    {
        return float2(800, 400);  // Wide and tall for clear visibility
    }

    virtual bool canShowInVr() const
    {
        return true;
    }

    virtual void onConfigChanged()
    {
        // Scroll speed in pixels per frame: one sample is added per frame, spaced this far apart
        m_scrollSpeed = std::min(MAX_SCROLL_SPEED, std::max(MIN_SCROLL_SPEED, g_cfg.getFloat(m_name, "scroll_speed", DEFAULT_SCROLL_SPEED)));

        // Enough samples to span the window width at the current spacing
        const int n = std::max(2, (int)ceilf(float(m_width - 1) / m_scrollSpeed) + 1);
        resizeHistory(m_trace, n);

        m_aboveNames = stackedNames("above");
        m_belowNames = stackedNames("below");
        std::map<std::string, Trace> traces;  // without the names that are no longer stacked
        for (const std::vector<std::string>* names : { &m_aboveNames, &m_belowNames })
        {
            for (const std::string& name : *names)
            {
                traces[name] = m_mateTraces[name];
                resizeHistory(traces[name], n);
            }
        }
        m_mateTraces.swap(traces);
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
        float lastFrontSlip = 0.0f;
        float lastRearSlip = 0.0f;
        bool showingSample = false; // The history holds made-up driving
    };

    // Resize the sample history, keeping the newest samples (right side) and padding older ones with neutral values
    void resizeHistory(Trace& t, int n)
    {
        if (t.frontSlipVtx.size() == (size_t)n)
            return;

        std::vector<float2> front(n), rear(n);
        std::vector<float> balance(n);
        const int oldN = (int)t.frontSlipVtx.size();
        for (int i = 0; i < n; ++i)
        {
            const int src = oldN - n + i;
            const bool have = src >= 0;
            front[i] = float2(float(i), have ? t.frontSlipVtx[src].y : 1.0f); // 1.0 = bottom (0 degrees absolute)
            rear[i] = float2(float(i), have ? t.rearSlipVtx[src].y : 1.0f);
            balance[i] = have ? t.balanceHistory[src] : 0.0f;                // Neutral
        }
        t.frontSlipVtx.swap(front);
        t.rearSlipVtx.swap(rear);
        t.balanceHistory.swap(balance);
    }

    virtual void onUpdate()
    {
        // From the names read in onConfigChanged(): a frame drawn while the window is being resized for a
        // new stack still shows the old rows, squeezed or stretched
        const int above = (int)m_aboveNames.size();
        const int below = (int)m_belowNames.size();
        const int rowH = stackRow({ 0, 0, m_width, m_height }, above, below).h;

        m_renderTarget->BeginDraw();

        SlipInputs in;
        SlipGeom geom;
        const bool live = readInputs(in, geom);
        drawRow(m_trace, live, in, geom, above * rowH, rowH, "");

        for (int i = 0; i < above; ++i)
            drawTeammateRow(m_aboveNames[i], i * rowH, rowH);
        for (int i = 0; i < below; ++i)
            drawTeammateRow(m_belowNames[i], (above + 1 + i) * rowH, rowH);

        m_brush->SetColor(g_cfg.getFloat4(m_name, "centerline_col", COLOR_CENTERLINE));
        for (int i = 1; i <= above + below; ++i)
            m_renderTarget->DrawLine(float2(0, i * rowH + 0.5f), float2((float)m_width, i * rowH + 0.5f), m_brush.Get(), 1.0f);

        drawButton();

        m_renderTarget->EndDraw();
    }

    // Three lines, faint until the mouse is over them
    void drawButton()
    {
        POINT mouse = {};
        const bool hover = GetCursorPos(&mouse) && ScreenToClient(m_hwnd, &mouse) && isButton(mouse.x, mouse.y);
        m_brush->SetColor(float4(1, 1, 1, hover ? 0.9f : 0.35f));
        const RECT r = buttonRect();
        for (int i = 0; i < 3; ++i)
        {
            const float y = r.top + 8.0f + i * 6.0f;
            m_renderTarget->DrawLine(float2(r.left + 6.0f, y), float2(r.right - 6.0f, y), m_brush.Get(), 2.0f);
        }
    }

    void drawTeammateRow(const std::string& name, int top, int height)
    {
        SlipInputs in;
        SlipGeom geom;
        const bool live = team_driver(name, in, geom);
        drawRow(m_mateTraces[name], live, in, geom, top, height, name == team_myName() ? name + " (relay)" : name);
    }

    // Adds a sample to the trace and draws the row. Without live data that is a neutral (0 degree) sample,
    // or made-up driving while the overlay is being placed. An empty label means the main row.
    void drawRow(Trace& t, bool live, SlipInputs in, SlipGeom geom, int top, int height, const std::string& label)
    {
        const float w = (float)m_width;
        const float h = (float)height;

        // Make code below safe against indexing
        if (t.frontSlipVtx.empty())
            t.frontSlipVtx.resize(1);
        if (t.rearSlipVtx.empty())
            t.rearSlipVtx.resize(1);
        if (t.balanceHistory.empty())
            t.balanceHistory.resize(1);

        const bool showSample = !live && m_uiEditEnabled;
        if (!live)
        {
            in = showSample ? sampleSlipInputs(GetTickCount64() / 1000.0) : SlipInputs();
            geom = SlipGeom();
        }

        // Never leave sample curves beside real data
        if (showSample != t.showingSample)
        {
            const int n = (int)t.frontSlipVtx.size();
            t = Trace();
            t.showingSample = showSample;
            resizeHistory(t, n);
        }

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

        Microsoft::WRL::ComPtr<IDWriteTextFormat> textFormat;
        m_dwriteFactory->CreateTextFormat(
            L"Consolas", NULL,
            DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            16.0f, L"en-us", &textFormat
        );
        const float headerHeight = label.empty() ? 0.0f
            : drawNetworkHeader(textFormat.Get(), label, live ? 0.9f : 0.4f);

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
            drawText(buf, textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            textY += lineHeight;

            // Rear slip (green) - show with sign and absolute value
            sprintf(buf, "R: %+.1f° |%.1f°|", t.lastRearSlip, fabs(t.lastRearSlip));
            m_brush->SetColor(g_cfg.getFloat4(m_name, "rear_slip_col", COLOR_REAR_SLIP));
            drawText(buf, textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            textY += lineHeight;

            // Balance indicator
            if (showBalance && fabs(vx) > 5.0f)
            {
                textY += 5; // Small gap
                m_brush->SetColor(balanceCol);
                drawText(balanceStr, textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));

                // Show balance value
                textY += lineHeight;
                sprintf(buf, "Δ: %.1f°", balance);
                drawText(buf, textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            }
        }

        m_renderTarget->PopAxisAlignedClip();
        m_renderTarget->SetTransform(D2D1::Matrix3x2F::Identity());
    }

protected:

    Trace m_trace; // The main row's
    std::map<std::string, Trace> m_mateTraces;
    std::vector<std::string> m_aboveNames; // Stacked teammates, top to bottom
    std::vector<std::string> m_belowNames;
    float m_scrollSpeed = DEFAULT_SCROLL_SPEED; // Pixels per frame
    bool m_buttonPressed = false;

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