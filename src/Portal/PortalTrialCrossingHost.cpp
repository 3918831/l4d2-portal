#include "PortalTrialCrossing.h"
#include "PortalPhysicsMode.h"
#include "PortalPlayerTeleport.h"
#include "PortalTransitionDecision.h"
#include "../SDK/L4D2/Interfaces/EngineClient.h"
#pragma warning(push)
#pragma warning(disable: 4819)
#include "L4D2_Portal.h"
#pragma warning(pop)
#include <chrono>

namespace PortalTrialCrossing
{
    bool Ready()
    {
        return I::EngineClient&&PortalPhysicsMode::ShouldCommitTeleport()
            &&PortalTransitionDecision::GetPortalEyeContinuityEnabled()
            &&G::G_L4D2Portal.m_PortalTransition.CanPublishEyeTeleport();
    }

    bool Session::Publish(C_TerrorPlayer* local,const matrix3x4_t& matrix,const T::Lane& out,
        const Vector& origin,const QAngle& view,const Vector& velocity,
        unsigned epoch,int number,PortalTransitionSide standingEntry)
    {
        const auto start=std::chrono::steady_clock::now();
        if(!Ready()||!PortalPlayerTeleport::Commit(local,origin,view,velocity,matrix,epoch,number,
            PortalPlayerTeleport::Snapshot::ToolsOnly))return false;
        commitMicros=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now()-start).count();
        const auto& center=out.entry.center;
        const Vector plane(float(center.x),float(center.y),float(center.z));
        Vector normal(0,0,0);normal[out.axis]=out.sign;
        eye=G::G_L4D2Portal.m_PortalTransition.PublishPortalEyeTeleport(
            matrix,plane,normal,epoch,number,epoch,false,Vector(0,0,0),standingEntry);
        Vector angles(view.x,view.y,view.z);
        I::EngineClient->SetViewAngles(angles);
        return true;
    }
}
