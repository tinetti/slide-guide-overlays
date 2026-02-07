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

        virtual float2 getDefaultSize()
        {
            return float2(400,200);
        }

        virtual void onConfigChanged()
        {
            // Width might have changed, reset tracker values
            m_frontSlipVtx.resize( m_width );
            m_rearSlipVtx.resize( m_width );
            for( int i=0; i<m_width; ++i )
            {
                m_frontSlipVtx[i].x = float(i);
                m_frontSlipVtx[i].y = 0.5f; // Start at center (0 degrees)
                m_rearSlipVtx[i].x = float(i);
                m_rearSlipVtx[i].y = 0.5f;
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

            // Advance vertices
            for( int i=0; i<(int)m_frontSlipVtx.size()-1; ++i )
                m_frontSlipVtx[i].y = m_frontSlipVtx[i+1].y;
            m_frontSlipVtx[(int)m_frontSlipVtx.size()-1].y = normFront;

            for( int i=0; i<(int)m_rearSlipVtx.size()-1; ++i )
                m_rearSlipVtx[i].y = m_rearSlipVtx[i+1].y;
            m_rearSlipVtx[(int)m_rearSlipVtx.size()-1].y = normRear;

            const float thickness = g_cfg.getFloat( m_name, "line_thickness", 2.0f );
            auto vtx2coord = [&]( const float2& v )->float2 {
                return float2( v.x+0.5f, h-0.5f*thickness - v.y*(h-thickness) );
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

            // Draw center line (0 degrees)
            float centerY = h * 0.5f;
            m_brush->SetColor( g_cfg.getFloat4( m_name, "centerline_col", float4(0.5f,0.5f,0.5f,0.4f) ) );
            m_renderTarget->DrawLine( float2(0, centerY), float2(w, centerY), m_brush.Get(), 1.0f );

            // Draw warning zones
            bool showWarningZones = g_cfg.getBool( m_name, "show_warning_zones", true );
            if( showWarningZones )
            {
                float warningThreshold = g_cfg.getFloat( m_name, "warning_threshold", 0.7f );
                float warningY1 = h * (0.5f - warningThreshold * 0.5f);
                float warningY2 = h * (0.5f + warningThreshold * 0.5f);

                m_brush->SetColor( g_cfg.getFloat4( m_name, "warning_zone_col", float4(0.8f,0.2f,0.1f,0.15f) ) );
                m_renderTarget->FillRectangle( D2D1::RectF(0, 0, w, warningY1), m_brush.Get() );
                m_renderTarget->FillRectangle( D2D1::RectF(0, warningY2, w, h), m_brush.Get() );
            }

            // Draw slip angle lines
            m_brush->SetColor( g_cfg.getFloat4( m_name, "front_slip_col", float4(1.0f,0.3f,0.3f,0.9f) ) ); // Red
            m_renderTarget->DrawGeometry( frontPath.Get(), m_brush.Get(), thickness );

            m_brush->SetColor( g_cfg.getFloat4( m_name, "rear_slip_col", float4(0.3f,0.8f,1.0f,0.9f) ) ); // Cyan
            m_renderTarget->DrawGeometry( rearPath.Get(), m_brush.Get(), thickness );

            // Draw labels and values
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

                // Background
                m_brush->SetColor( float4(0,0,0,0.75f) );
                m_renderTarget->FillRectangle( D2D1::RectF(5, 5, 155, 60), m_brush.Get() );

                // Front slip (red)
                char buf[64];
                sprintf( buf, "F: %+.1f°", m_lastFrontSlip );
                m_brush->SetColor( g_cfg.getFloat4( m_name, "front_slip_col", float4(1.0f,0.3f,0.3f,0.9f) ) );
                drawText( buf, textFormat.Get(), float2(10, 10), float2(140, 20) );

                // Rear slip (cyan)
                sprintf( buf, "R: %+.1f°", m_lastRearSlip );
                m_brush->SetColor( g_cfg.getFloat4( m_name, "rear_slip_col", float4(0.3f,0.8f,1.0f,0.9f) ) );
                drawText( buf, textFormat.Get(), float2(10, 32), float2(140, 20) );

                // Show oversteer/understeer indicator
                bool showBalance = g_cfg.getBool( m_name, "show_balance_indicator", true );
                if( showBalance && fabs(vx) > 5.0f ) // Only show when moving
                {
                    float balance = fabs(m_lastFrontSlip) - fabs(m_lastRearSlip);
                    const char* balanceStr = "Neutral";
                    float4 balanceCol = float4(0.5f,0.8f,0.5f,0.9f); // Green

                    if( balance > 1.5f ) {
                        balanceStr = "Understeer";
                        balanceCol = float4(1.0f,0.8f,0.3f,0.9f); // Orange
                    } else if( balance < -1.5f ) {
                        balanceStr = "Oversteer";
                        balanceCol = float4(1.0f,0.3f,0.3f,0.9f); // Red
                    }

                    m_brush->SetColor( balanceCol );
                    drawText( balanceStr, textFormat.Get(), float2(w - 100, 10), float2(90, 20) );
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
