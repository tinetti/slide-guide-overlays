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
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class OverlaySlipAngleFrontRear : public Overlay
{
    public:

        OverlaySlipAngleFrontRear()
            : Overlay("OverlaySlipAngleFrontRear")
        {}

    protected:

        // Color constants
        float4 COLOR_FRONT_SLIP = float4(1.0f, 0.3f, 0.3f, 0.9f);    // Red
        float4 COLOR_REAR_SLIP = float4(0.0f, 1.0f, 0.0f, 0.9f);     // Green
        float4 COLOR_CENTERLINE = float4(0.5f, 0.5f, 0.5f, 0.4f);    // Gray
        float4 COLOR_WARNING_ZONE = float4(0.8f, 0.2f, 0.1f, 0.15f); // Red tint
        float4 COLOR_TARGET_ZONE = float4(0.0f, 1.0f, 0.0f, 0.1f);   // Faint green
        float4 COLOR_TEXT_BACKGROUND = float4(0.0f, 0.0f, 0.0f, 0.75f); // Semi-transparent black
        float4 COLOR_NEUTRAL = float4(0.3f, 0.3f, 1.0f, 0.9f);       // Blue
        float4 COLOR_UNDERSTEER = float4(1.0f, 0.3f, 0.3f, 0.9f);    // Red
        float4 COLOR_OVERSTEER = float4(0.3f, 1.0f, 0.3f, 0.9f);     // Green

        virtual float2 getDefaultSize()
        {
            return float2(200,800);  // Much taller for more history
        }

        virtual void onConfigChanged()
        {
            // Only reset if height actually changed
            if( m_frontSlipVtx.size() != (size_t)m_height )
            {
                // Height represents time (vertical scroll), reset tracker values
                m_frontSlipVtx.resize( m_height );
                m_rearSlipVtx.resize( m_height );
                for( int i=0; i<m_height; ++i )
                {
                    m_frontSlipVtx[i].y = float(i);
                    m_frontSlipVtx[i].x = 0.5f; // Start at center (0 degrees)
                    m_rearSlipVtx[i].y = float(i);
                    m_rearSlipVtx[i].x = 0.5f;
                }
            }
        }

        virtual void onUpdate()
        {
            const float w = (float)m_width;
            const float h = (float)m_height;

            // Make code below safe against indexing
            if( m_frontSlipVtx.empty() )
                m_frontSlipVtx.resize( 1 );
            if( m_rearSlipVtx.empty() )
                m_rearSlipVtx.resize( 1 );

            // Get telemetry data
            float vx = ir_VelocityX.getFloat();        // Forward velocity at CG (m/s)
            float vy = ir_VelocityY.getFloat();        // Lateral velocity at CG (m/s)
            float yawRate = ir_YawRate.getFloat();     // Yaw rate (rad/s)
            float steerWheelAngle = ir_SteeringWheelAngle.getFloat(); // Steering wheel angle (rad)

            // Car geometry parameters (configurable, with reasonable defaults)
            // These can be tuned per car for accuracy, or left as estimates
            float cgToFrontAxle = g_cfg.getFloat( m_name, "cg_to_front_axle_m", 1.3f );    // meters
            float cgToRearAxle = g_cfg.getFloat( m_name, "cg_to_rear_axle_m", 1.4f );      // meters
            float steeringRatio = g_cfg.getFloat( m_name, "steering_ratio", 14.0f );       // wheel turns to road wheel turns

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
            float velocityMagnitude = sqrtf(vx*vx + vy*vy);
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

            // Get configurable range
            float maxAngle = g_cfg.getFloat( m_name, "max_angle_deg", 15.0f );

            // Normalize to 0-1 range (0.5 = zero slip)
            float normFront = 0.5f - (frontSlipAngleDeg / (2.0f * maxAngle));
            float normRear = 0.5f - (rearSlipAngleDeg / (2.0f * maxAngle));
            normFront = std::min( 1.0f, std::max( 0.0f, normFront ) );
            normRear = std::min( 1.0f, std::max( 0.0f, normRear ) );

            // Advance vertices (shift downward, new values at top)
            for( int i=(int)m_frontSlipVtx.size()-1; i>0; --i )
                m_frontSlipVtx[i].x = m_frontSlipVtx[i-1].x;
            m_frontSlipVtx[0].x = normFront;

            for( int i=(int)m_rearSlipVtx.size()-1; i>0; --i )
                m_rearSlipVtx[i].x = m_rearSlipVtx[i-1].x;
            m_rearSlipVtx[0].x = normRear;

            const float thickness = g_cfg.getFloat( m_name, "line_thickness", 2.0f );
            // Transform vertices: x = horizontal position (slip angle), y = time (vertical scroll)
            auto vtx2coord = [&]( const float2& v )->float2 {
                return float2( 0.5f*thickness + v.x*(w-thickness), v.y+0.5f );
            };

            // Helper function to convert slip angle in degrees to screen X coordinate
            auto angleToScreenX = [&]( float angleDeg ) -> float {
                float normalized = 0.5f - (angleDeg / (2.0f * maxAngle));
                return 0.5f*thickness + normalized*(w-thickness);
            };

            // Create paths
            Microsoft::WRL::ComPtr<ID2D1PathGeometry1> frontPath;
            Microsoft::WRL::ComPtr<ID2D1GeometrySink>  frontSink;
            m_d2dFactory->CreatePathGeometry( &frontPath );
            frontPath->Open( &frontSink );
            frontSink->BeginFigure( vtx2coord(m_frontSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW );
            for( int i=1; i<(int)m_frontSlipVtx.size(); ++i )
                frontSink->AddLine( vtx2coord(m_frontSlipVtx[i]) );
            frontSink->EndFigure( D2D1_FIGURE_END_OPEN );
            frontSink->Close();

            Microsoft::WRL::ComPtr<ID2D1PathGeometry1> rearPath;
            Microsoft::WRL::ComPtr<ID2D1GeometrySink>  rearSink;
            m_d2dFactory->CreatePathGeometry( &rearPath );
            rearPath->Open( &rearSink );
            rearSink->BeginFigure( vtx2coord(m_rearSlipVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW );
            for( int i=1; i<(int)m_rearSlipVtx.size(); ++i )
                rearSink->AddLine( vtx2coord(m_rearSlipVtx[i]) );
            rearSink->EndFigure( D2D1_FIGURE_END_OPEN );
            rearSink->Close();

            // Begin rendering
            m_renderTarget->BeginDraw();

            // Draw target zones (optimal slip angle ranges)
            bool showTargetZones = g_cfg.getBool( m_name, "show_target_zones", true );
            if( showTargetZones )
            {
                // Configurable target zone range (default 5-10 degrees)
                float targetMin = g_cfg.getFloat( m_name, "target_zone_min_deg", 5.0f );
                float targetMax = g_cfg.getFloat( m_name, "target_zone_max_deg", 10.0f );
                
                // Right side (positive slip angle)
                float targetX1_right = angleToScreenX( targetMax );  // Inner edge (closer to center)
                float targetX2_right = angleToScreenX( targetMin );  // Outer edge
                
                // Left side (negative slip angle)
                float targetX1_left = angleToScreenX( -targetMin );  // Outer edge
                float targetX2_left = angleToScreenX( -targetMax );  // Inner edge (closer to center)
                
                m_brush->SetColor( g_cfg.getFloat4( m_name, "target_zone_col", COLOR_TARGET_ZONE ) );
                m_renderTarget->FillRectangle( D2D1::RectF(targetX1_right, 0, targetX2_right, h), m_brush.Get() );
                m_renderTarget->FillRectangle( D2D1::RectF(targetX1_left, 0, targetX2_left, h), m_brush.Get() );
            }

            // Draw center line (0 degrees) - now vertical
            float centerX = w * 0.5f;
            m_brush->SetColor( g_cfg.getFloat4( m_name, "centerline_col", COLOR_CENTERLINE ) );
            m_renderTarget->DrawLine( float2(centerX, 0), float2(centerX, h), m_brush.Get(), 1.0f );

            // Draw warning zones (left and right of center)
            bool showWarningZones = g_cfg.getBool( m_name, "show_warning_zones", true );
            if( showWarningZones )
            {
                float warningThreshold = g_cfg.getFloat( m_name, "warning_threshold", 0.7f );
                float warningX1 = w * (0.5f - warningThreshold * 0.5f);
                float warningX2 = w * (0.5f + warningThreshold * 0.5f);

                m_brush->SetColor( g_cfg.getFloat4( m_name, "warning_zone_col", COLOR_WARNING_ZONE ) );
                m_renderTarget->FillRectangle( D2D1::RectF(0, 0, warningX1, h), m_brush.Get() );
                m_renderTarget->FillRectangle( D2D1::RectF(warningX2, 0, w, h), m_brush.Get() );
            }

            // Draw slip angle lines
            m_brush->SetColor( g_cfg.getFloat4( m_name, "front_slip_col", COLOR_FRONT_SLIP ) );
            m_renderTarget->DrawGeometry( frontPath.Get(), m_brush.Get(), thickness );

            m_brush->SetColor( g_cfg.getFloat4( m_name, "rear_slip_col", COLOR_REAR_SLIP ) );
            m_renderTarget->DrawGeometry( rearPath.Get(), m_brush.Get(), thickness );

            // Draw labels and values (at top since newest data is at top)
            bool showValues = g_cfg.getBool( m_name, "show_current_values", true );
            if( showValues )
            {
                Microsoft::WRL::ComPtr<IDWriteTextFormat> textFormat;
                m_dwriteFactory->CreateTextFormat(
                    L"Consolas", NULL,
                    DWRITE_FONT_WEIGHT_BOLD,
                    DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL,
                    16.0f, L"en-us", &textFormat
                );

                // Background (at bottom of display)
                m_brush->SetColor( COLOR_TEXT_BACKGROUND );
                m_renderTarget->FillRectangle( D2D1::RectF(5, h-65, w-5, h-5), m_brush.Get() );

                // Front slip (red)
                char buf[64];
                sprintf( buf, "F: %+.1f°", m_lastFrontSlip );
                m_brush->SetColor( g_cfg.getFloat4( m_name, "front_slip_col", COLOR_FRONT_SLIP ) );
                drawText( buf, textFormat.Get(), float2(10, h-60), float2(w-20, 20) );

                // Rear slip (green)
                sprintf( buf, "R: %+.1f°", m_lastRearSlip );
                m_brush->SetColor( g_cfg.getFloat4( m_name, "rear_slip_col", COLOR_REAR_SLIP ) );
                drawText( buf, textFormat.Get(), float2(10, h-35), float2(w-20, 20) );

                // Show oversteer/understeer indicator (at top)
                bool showBalance = g_cfg.getBool( m_name, "show_balance_indicator", true );
                if( showBalance && fabs(vx) > 5.0f ) // Only show when moving
                {
                    float balance = fabs(m_lastFrontSlip) - fabs(m_lastRearSlip);
                    const char* balanceStr = "Neutral";
                    float4 balanceCol = COLOR_NEUTRAL;

                    if( balance > 1.5f ) {
                        balanceStr = "Understeer";
                        balanceCol = COLOR_UNDERSTEER;
                    } else if( balance < -1.5f ) {
                        balanceStr = "Oversteer";
                        balanceCol = COLOR_OVERSTEER;
                    }

                    // Background for balance indicator
                    m_brush->SetColor( COLOR_TEXT_BACKGROUND );
                    m_renderTarget->FillRectangle( D2D1::RectF(5, 5, w-5, 30), m_brush.Get() );

                    m_brush->SetColor( balanceCol );
                    drawText( balanceStr, textFormat.Get(), float2(10, 8), float2(w-20, 20) );
                }
            }

            m_renderTarget->EndDraw();
        }

    protected:

        std::vector<float2> m_frontSlipVtx;
        std::vector<float2> m_rearSlipVtx;
        float m_lastFrontSlip = 0.0f;
        float m_lastRearSlip = 0.0f;

        void drawText( const char* str, IDWriteTextFormat* fmt, float2 pos, float2 size )
        {
            wchar_t wbuf[256];
            MultiByteToWideChar( CP_UTF8, 0, str, -1, wbuf, 256 );
            m_renderTarget->DrawText(
                wbuf, (UINT32)wcslen(wbuf), fmt,
                D2D1::RectF(pos.x, pos.y, pos.x+size.x, pos.y+size.y),
                m_brush.Get()
            );
        }
};
