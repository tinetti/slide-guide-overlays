#pragma once

#include "OverlaySlipAngleFrontRear.h"
#include "TeamTelemetry.h"

// The slip overlay fed by the teammate currently driving, or by my own telemetry echoed back when
// none is (both via the team relay), computed with the sender's car geometry. Never mirrored into VR: only one overlay may publish there.
class OverlaySlipAngleRemote : public OverlaySlipAngleFrontRear
{
public:

    OverlaySlipAngleRemote()
        : OverlaySlipAngleFrontRear("OverlaySlipAngleRemote")
    {
    }

    virtual bool enabledByDefault() const { return false; }
    virtual bool canEnableWhileNotDriving() const { return true; }

protected:

    virtual bool readInputs( SlipInputs& in, SlipGeom& geom ) { return team_viewedDriver( in, geom, m_driver ); }
    virtual bool canShowInVr() const { return false; }

    // Network icon (three linked nodes) and whose data this is, so it can't be mistaken for the local overlay
    virtual float drawHeader( IDWriteTextFormat* fmt )
    {
        const std::string label = m_driver.empty() && m_uiEditEnabled ? "Sample" : m_driver;
        m_brush->SetColor( COLOR_TEXT_BACKGROUND );
        m_renderTarget->FillRectangle( D2D1::RectF( 5, 5, label.empty() ? 33.0f : 255.0f, 33 ), m_brush.Get() );

        m_brush->SetColor( float4(1, 1, 1, 0.9f) );
        const float2 top(19, 12), left(12, 26), right(26, 26);
        m_renderTarget->DrawLine( top, left, m_brush.Get(), 1.5f );
        m_renderTarget->DrawLine( top, right, m_brush.Get(), 1.5f );
        for( const float2& node : { top, left, right } )
            m_renderTarget->FillEllipse( D2D1::Ellipse( node, 3.5f, 3.5f ), m_brush.Get() );

        drawText( label.c_str(), fmt, float2(40, 9), float2(210, 20) );
        return 28.0f;
    }

    std::string m_driver;   // empty while nobody is driving
};
