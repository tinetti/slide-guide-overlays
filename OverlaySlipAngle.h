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

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class OverlaySlipAngle : public Overlay
{
    public:

        OverlaySlipAngle()
            : Overlay("OverlaySlipAngle")
        {}

    protected:

        virtual float2 getDefaultSize()
        {
            return float2(400,150);
        }

        virtual void onConfigChanged()
        {
            // Width might have changed, reset tracker values
            m_slipAngleVtx.resize( m_width );
            for( int i=0; i<m_width; ++i )
            {
                m_slipAngleVtx[i].x = float(i);
                m_slipAngleVtx[i].y = 0.5f; // Start at center (0 degrees)
            }
        }

        virtual void onUpdate()
        {
            const float w = (float)m_width;
            const float h = (float)m_height;

            // Make code below safe against indexing into size-1 when sizes are zero
            if( m_slipAngleVtx.empty() )
                m_slipAngleVtx.resize( 1 );

            // Calculate slip angle from velocity components
            float vx = ir_VelocityX.getFloat();  // Forward velocity (m/s)
            float vy = ir_VelocityY.getFloat();  // Lateral velocity (m/s)

            // Velocity threshold to avoid noise when stationary (m/s)
            const float minVelocity = 1.0f; // ~3.6 km/h or ~2.2 mph
            float velocityMagnitude = sqrtf(vx*vx + vy*vy);

            float slipAngleDeg = 0.0f;

            // Only calculate slip angle if car is moving above threshold
            if (velocityMagnitude > minVelocity)
            {
                float slipAngleRad = atan2(vy, vx);
                slipAngleDeg = slipAngleRad * 180.0f / (float)M_PI;
            }
            // else: slipAngleDeg remains 0.0f when stationary

            // Get configurable range (default ±20 degrees)
            float maxAngle = g_cfg.getFloat( m_name, "max_angle_deg", 20.0f );

            // Normalize to 0-1 range for visualization (0.5 = zero slip angle)
            // Clamp to keep it within bounds
            float normalizedSlip = 0.5f - (slipAngleDeg / (2.0f * maxAngle));
            normalizedSlip = std::min( 1.0f, std::max( 0.0f, normalizedSlip ) );

            // Advance slip angle vertices (shift left, add new value on right)
            for( int i=0; i<(int)m_slipAngleVtx.size()-1; ++i )
                m_slipAngleVtx[i].y = m_slipAngleVtx[i+1].y;
            m_slipAngleVtx[(int)m_slipAngleVtx.size()-1].y = normalizedSlip;

            const float thickness = g_cfg.getFloat( m_name, "line_thickness", 2.0f );
            auto vtx2coord = [&]( const float2& v )->float2 {
                return float2( v.x+0.5f, h-0.5f*thickness - v.y*(h-thickness) );
            };

            // Create path for slip angle line
            Microsoft::WRL::ComPtr<ID2D1PathGeometry1> slipAnglePath;
            Microsoft::WRL::ComPtr<ID2D1GeometrySink>  slipAngleSink;
            m_d2dFactory->CreatePathGeometry( &slipAnglePath );
            slipAnglePath->Open( &slipAngleSink );
            slipAngleSink->BeginFigure( vtx2coord(m_slipAngleVtx[0]), D2D1_FIGURE_BEGIN_HOLLOW );
            for( int i=1; i<(int)m_slipAngleVtx.size(); ++i )
                slipAngleSink->AddLine( vtx2coord(m_slipAngleVtx[i]) );
            slipAngleSink->EndFigure( D2D1_FIGURE_END_OPEN );
            slipAngleSink->Close();

            // Begin rendering
            m_renderTarget->BeginDraw();

            // Draw center line (0 degrees)
            float centerY = h * 0.5f;
            m_brush->SetColor( g_cfg.getFloat4( m_name, "centerline_col", float4(0.5f,0.5f,0.5f,0.4f) ) );
            m_renderTarget->DrawLine(
                float2(0, centerY),
                float2(w, centerY),
                m_brush.Get(),
                1.0f
            );

            // Draw warning zones if slip angle is high
            bool showWarningZones = g_cfg.getBool( m_name, "show_warning_zones", true );
            if( showWarningZones )
            {
                float warningThreshold = g_cfg.getFloat( m_name, "warning_threshold", 0.7f ); // 70% of max range
                float warningY1 = h * (0.5f - warningThreshold * 0.5f);
                float warningY2 = h * (0.5f + warningThreshold * 0.5f);

                m_brush->SetColor( g_cfg.getFloat4( m_name, "warning_zone_col", float4(0.8f,0.2f,0.1f,0.15f) ) );
                m_renderTarget->FillRectangle(
                    D2D1::RectF(0, 0, w, warningY1),
                    m_brush.Get()
                );
                m_renderTarget->FillRectangle(
                    D2D1::RectF(0, warningY2, w, h),
                    m_brush.Get()
                );
            }

            // Draw slip angle line
            m_brush->SetColor( g_cfg.getFloat4( m_name, "slip_angle_col", float4(0.2f,0.8f,1.0f,0.9f) ) );
            m_renderTarget->DrawGeometry( slipAnglePath.Get(), m_brush.Get(), thickness );

            // Draw current value text
            bool showValue = g_cfg.getBool( m_name, "show_current_value", true );
            if( showValue )
            {
                char buf[32];
                sprintf( buf, "%.1f°", slipAngleDeg );

                Microsoft::WRL::ComPtr<IDWriteTextFormat> textFormat;
                m_dwriteFactory->CreateTextFormat(
                    L"Consolas",
                    NULL,
                    DWRITE_FONT_WEIGHT_BOLD,
                    DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL,
                    18.0f,
                    L"en-us",
                    &textFormat
                );

                // Position text in top-right corner
                float textX = w - 60;
                float textY = 5;

                // Background for text
                m_brush->SetColor( float4(0,0,0,0.7f) );
                m_renderTarget->FillRectangle(
                    D2D1::RectF(textX - 5, textY, w, textY + 25),
                    m_brush.Get()
                );

                // Draw text
                m_brush->SetColor( g_cfg.getFloat4( m_name, "text_col", float4(1,1,1,1) ) );
                drawText( buf, textFormat.Get(), float2(textX, textY), float2(55, 25) );
            }

            m_renderTarget->EndDraw();
        }

    protected:

        std::vector<float2> m_slipAngleVtx;

        // Helper to draw text
        void drawText( const char* str, IDWriteTextFormat* fmt, float2 pos, float2 size )
        {
            wchar_t wbuf[256];
            MultiByteToWideChar( CP_UTF8, 0, str, -1, wbuf, 256 );
            m_renderTarget->DrawText(
                wbuf,
                (UINT32)wcslen(wbuf),
                fmt,
                D2D1::RectF(pos.x, pos.y, pos.x+size.x, pos.y+size.y),
                m_brush.Get()
            );
        }
};
