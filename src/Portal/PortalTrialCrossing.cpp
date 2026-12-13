#include "PortalTrialCrossing.h"
#include "PortalPhysicsMode.h"
#include "PortalPlayerTeleport.h"
#include "PortalTransitionDecision.h"
#include "PortalTransform.h"
#include "../SDK/L4D2/Interfaces/GameMovement.h"
#include "../SDK/L4D2/Interfaces/EngineClient.h"
#pragma warning(push)
#pragma warning(disable: 4819)
#include "L4D2_Portal.h"
#pragma warning(pop)
#include <cmath>
#include <chrono>

namespace PortalTrialCrossing
{
    bool Ready()
    {
        return I::EngineClient&&PortalPhysicsMode::ShouldCommitTeleport()
            &&PortalTransitionDecision::GetPortalEyeContinuityEnabled()
            &&G::G_L4D2Portal.m_PortalTransition.CanPublishEyeTeleport();
    }

    void Session::CancelStep(const T::Lane& in,const float* before,CMoveData& move)
    {
        // Keep the last supported origin and allow a normal retreat. A
        // rejected prediction must not cancel an authoritative exit.
        declined=true;
        move.SetAbsOrigin(Vector(before[0],before[1],before[2]));
        if(move.m_vecVelocity[in.axis]*in.sign<0)move.m_vecVelocity[in.axis]=0;
    }

    T::Action Session::Apply(bool server,int number,unsigned epoch,C_TerrorPlayer* local,
        const T::Lane& in,const T::Lane& out,CMoveData& move,bool smoothExit)
    {
        using A=T::Action;
        const auto pose=T::G::Link(out.entry,in.entry);
        matrix3x4_t matrix{};
        for(unsigned i=0;i<3;++i)
        {
            for(unsigned j=0;j<3;++j)matrix[i][j]=float(pose.rotation.row[i][j]);
            matrix[i][3]=float(pose.origin[i]);
        }
        const Vector origin=PortalTransform::TransformPoint(matrix,move.GetAbsOrigin());
        const Vector velocity=PortalTransform::TransformVector(matrix,move.m_vecVelocity);
        const float point[]={origin.x,origin.y,origin.z};
        if(!T::NearExit(out,point)||!local||!epoch||(!committed&&command.server))return A::Decline;
        for(int i=0;i<3;++i)
            if(!std::isfinite(velocity[i])||!std::isfinite(move.m_vecViewAngles[i])
                ||!std::isfinite(move.m_vecAbsViewAngles[i])||!std::isfinite(move.m_vecAngles[i]))return A::Decline;
        const auto view=PortalTransform::TransformAngles(matrix,move.m_vecViewAngles);
        const auto absView=PortalTransform::TransformAngles(matrix,move.m_vecAbsViewAngles);
        const auto body=PortalTransform::TransformAngles(matrix,move.m_vecAngles);

        const auto action=command.Reserve(server,number);
        if(action==A::Decline)return action;
        if(action==A::Commit)
        {
            const auto start=std::chrono::steady_clock::now();
            if(!Ready()||!PortalPlayerTeleport::Commit(local,origin,view,velocity,matrix,epoch,number,
                PortalPlayerTeleport::Snapshot::ToolsOnly))
                return A::Decline;
            commitMicros=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-start).count();
            committed=true;
            const auto& center=out.entry.center;
            const Vector plane(float(center.x),float(center.y),float(center.z));
            Vector normal(0,0,0);normal[out.axis]=out.sign;
            eye=G::G_L4D2Portal.m_PortalTransition.PublishPortalEyeTeleport(
                matrix,plane,normal,epoch,number,epoch,false,Vector(0,0,0),smoothExit);
            Vector angles(view.x,view.y,view.z);
            I::EngineClient->SetViewAngles(angles);
        }
        if(action==A::Replay)++replays;
        // FinishMove on each side consumes its own work buffer. Leave the
        // original command, prediction history and ordinary correction intact.
        move.SetAbsOrigin(origin);
        move.m_vecVelocity=velocity;
        move.m_vecViewAngles=view;
        move.m_vecAbsViewAngles=absView;
        move.m_vecAngles=body;
        return action;
    }
}
