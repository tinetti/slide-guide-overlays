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
#include "TeamTelemetry.h"
#include <cmath>
#include <algorithm>
#include <functional>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class OverlaySlipAngleFrontRear : public Overlay
{
public:

    OverlaySlipAngleFrontRear()
        : Overlay("OverlaySlipAngleFrontRear")
    {
    }

protected:

    OverlaySlipAngleFrontRear( const char* name )
        : Overlay(name)
    {
    }

    // Inputs for the next sample. Returns false when there are none (a neutral sample is drawn, or
    // made-up driving while the overlay is being placed).
    virtual bool readInputs( SlipInputs& in, SlipGeom& geom )
    {
        if( m_uiEditEnabled && !ir_IsOnTrackCar.getBool() )
            return false;

        in.vx = ir_VelocityX.getFloat();        // Forward velocity at CG (m/s)
        in.vy = ir_VelocityY.getFloat();        // Lateral velocity at CG (m/s)
        in.yawRate = ir_YawRate.getFloat();     // Yaw rate (rad/s)
        in.steer = ir_SteeringWheelAngle.getFloat(); // Steering wheel angle (rad)

        // Car geometry (configurable, with reasonable defaults); can be tuned per car for accuracy
        geom = readSlipGeom( m_name );
        return true;
    }

    // Drawn in the upper left corner above the readout; returns the height used.
    virtual float drawHeader( IDWriteTextFormat* fmt ) { return 0.0f; }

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
        resizeHistory(n);
    }

public:

    static constexpr float DEFAULT_SCROLL_SPEED = 0.35f; // Tuned by eye to match iRacing's own graph scroll rate
    static constexpr float MIN_SCROLL_SPEED = 0.1f;
    static constexpr float MAX_SCROLL_SPEED = 8.0f;

protected:

    // Resize the sample history, keeping the newest samples (right side) and padding older ones with neutral values
    void resizeHistory(int n)
    {
        if (m_frontSlipVtx.size() == (size_t)n)
            return;

        std::vector<float2> front(n), rear(n);
        std::vector<float> balance(n);
        const int oldN = (int)m_frontSlipVtx.size();
        for (int i = 0; i < n; ++i)
        {
            const int src = oldN - n + i;
            const bool have = src >= 0;
            front[i] = float2(float(i), have ? m_frontSlipVtx[src].y : 1.0f); // 1.0 = bottom (0 degrees absolute)
            rear[i] = float2(float(i), have ? m_rearSlipVtx[src].y : 1.0f);
            balance[i] = have ? m_balanceHistory[src] : 0.0f;                // Neutral
        }
        m_frontSlipVtx.swap(front);
        m_rearSlipVtx.swap(rear);
        m_balanceHistory.swap(balance);
    }

    virtual void onUpdate()
    {
        const float w = (float)m_width;
        const float h = (float)m_height;

        // Make code below safe against indexing
        if (m_frontSlipVtx.empty())
            m_frontSlipVtx.resize(1);
        if (m_rearSlipVtx.empty())
            m_rearSlipVtx.resize(1);
        if (m_balanceHistory.empty())
            m_balanceHistory.resize(1);

        // Get telemetry data; with none, zero velocity below yields a neutral (0 degree) sample
        SlipInputs in;
        SlipGeom geom;
        const bool live = readInputs(in, geom);
        const bool showSample = !live && m_uiEditEnabled;
        if (!live)
        {
            in = showSample ? sampleSlipInputs(GetTickCount64() / 1000.0) : SlipInputs();
            geom = SlipGeom();
        }

        // Never leave sample curves beside real data
        if (showSample != m_showingSample)
        {
            m_showingSample = showSample;
            const int n = (int)m_frontSlipVtx.size();
            m_frontSlipVtx.clear();
            m_rearSlipVtx.clear();
            m_balanceHistory.clear();
            resizeHistory(n);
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
        m_lastFrontSlip = frontSlipAngleDeg;
        m_lastRearSlip = rearSlipAngleDeg;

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
        for (int i = 0; i < (int)m_frontSlipVtx.size() - 1; ++i)
        {
            m_frontSlipVtx[i].y = m_frontSlipVtx[i + 1].y;
            m_rearSlipVtx[i].y = m_rearSlipVtx[i + 1].y;
            m_balanceHistory[i] = m_balanceHistory[i + 1];
        }
        int lastIdx = (int)m_frontSlipVtx.size() - 1;
        m_frontSlipVtx[lastIdx].y = normFront;
        m_rearSlipVtx[lastIdx].y = normRear;
        m_balanceHistory[lastIdx] = balance;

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
        frontSink->BeginFigure(vtx2coord(m_frontSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < (int)m_frontSlipVtx.size(); ++i)
            frontSink->AddLine(vtx2coord(m_frontSlipVtx[i]));
        frontSink->EndFigure(D2D1_FIGURE_END_OPEN);
        frontSink->Close();

        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> rearPath;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink>  rearSink;
        m_d2dFactory->CreatePathGeometry(&rearPath);
        rearPath->Open(&rearSink);
        rearSink->BeginFigure(vtx2coord(m_rearSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < (int)m_rearSlipVtx.size(); ++i)
            rearSink->AddLine(vtx2coord(m_rearSlipVtx[i]));
        rearSink->EndFigure(D2D1_FIGURE_END_OPEN);
        rearSink->Close();

        // Create filled path for understeer (red, above rear line when front > rear)
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> understeerFillPath;
        createBalanceFillPath(understeerFillPath, true, vtx2coord, h);

        // Create filled path for oversteer (green, above front line when rear > front)
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> oversteerFillPath;
        createBalanceFillPath(oversteerFillPath, false, vtx2coord, h);

        // Begin rendering
        m_renderTarget->BeginDraw();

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
        const float headerHeight = drawHeader(textFormat.Get());

        // Draw labels and values (compact upper left corner).
        // Not the old "show_current_values" key: existing config.json files have its former default (true) saved.
        bool showValues = g_cfg.getBool(m_name, "show_readout", false);
        if (showValues)
        {
            // Calculate balance for display
            float balance = fabs(m_lastFrontSlip) - fabs(m_lastRearSlip);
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
            sprintf(buf, "F: %+.1f° |%.1f°|", m_lastFrontSlip, fabs(m_lastFrontSlip));
            m_brush->SetColor(g_cfg.getFloat4(m_name, "front_slip_col", COLOR_FRONT_SLIP));
            drawText(buf, textFormat.Get(), float2(textX, textY), float2(bgWidth - 15, 20));
            textY += lineHeight;

            // Rear slip (green) - show with sign and absolute value
            sprintf(buf, "R: %+.1f° |%.1f°|", m_lastRearSlip, fabs(m_lastRearSlip));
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

        m_renderTarget->EndDraw();
    }

protected:

    std::vector<float2> m_frontSlipVtx;
    std::vector<float2> m_rearSlipVtx;
    std::vector<float> m_balanceHistory; // Positive = understeer, negative = oversteer
    float m_lastFrontSlip = 0.0f;
    float m_lastRearSlip = 0.0f;
    float m_scrollSpeed = DEFAULT_SCROLL_SPEED; // Pixels per frame
    bool m_showingSample = false; // The history holds made-up driving

    // Create filled geometry for understeer (red) or oversteer (green)
    void createBalanceFillPath(Microsoft::WRL::ComPtr<ID2D1PathGeometry1>& path,
        bool isUndersteer,
        std::function<float2(const float2&)> vtx2coord,
        float h)
    {
        float balanceThreshold = g_cfg.getFloat(m_name, "balance_fill_threshold_deg", 1.0f);

        // Build filled segments
        std::vector<std::pair<int, int>> segments; // start, end pairs

        for (int i = 0; i < (int)m_balanceHistory.size(); ++i)
        {
            bool shouldFill = isUndersteer ? (m_balanceHistory[i] > balanceThreshold)
                : (m_balanceHistory[i] < -balanceThreshold);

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
            const std::vector<float2>& upperLineVtx = isUndersteer ? m_frontSlipVtx : m_rearSlipVtx;
            const std::vector<float2>& lowerLineVtx = isUndersteer ? m_rearSlipVtx : m_frontSlipVtx;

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
        MultiByteToWideChar(CP_UTF8, 0, str, -1, wbuf, 256);
        m_renderTarget->DrawText(
            wbuf, (UINT32)wcslen(wbuf), fmt,
            D2D1::RectF(pos.x, pos.y, pos.x + size.x, pos.y + size.y),
            m_brush.Get()
        );
    }
};