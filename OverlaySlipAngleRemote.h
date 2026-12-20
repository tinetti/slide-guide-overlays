#pragma once

#include "OverlaySlipAngleFrontRear.h"
#include "TeamTelemetry.h"

// The slip overlay fed by the teammate currently driving (via the team relay), computed with
// their car geometry. Never mirrored into VR: only one overlay may publish there.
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

    virtual bool readInputs( SlipInputs& in, SlipGeom& geom ) { return team_drivingTeammate( in, geom, m_teammate ); }
    virtual bool canShowInVr() const { return false; }
};
