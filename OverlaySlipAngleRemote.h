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

    virtual std::vector<std::string> stackedNames( const char* side ) const { return {}; }  // rows belong to the user's own overlay

    virtual float drawHeader( IDWriteTextFormat* fmt )
    {
        return drawNetworkHeader( fmt, m_driver.empty() && m_uiEditEnabled ? "Sample" : m_driver, 0.9f );
    }

    std::string m_driver;   // empty while nobody is driving
};
