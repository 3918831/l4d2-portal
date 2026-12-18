#include "PortalTrialCrossing.h"
#include "PortalTransform.h"
#include "../SDK/L4D2/Interfaces/GameMovement.h"
#include <cmath>

namespace PortalTrialCrossing
{
    void Session::CancelStep(const T::Lane& in,const float* before,CMoveData& move)
    {
        // Keep the last supported origin and allow a normal retreat. A
        // rejected prediction must not cancel an authoritative exit.
        if(!committed)declined=true;
        move.SetAbsOrigin(Vector(before[0],before[1],before[2]));
        if(move.m_vecVelocity[in.axis]*in.sign<0)move.m_vecVelocity[in.axis]=0;
    }

    T::Action Session::Apply(bool server,int number,unsigned epoch,C_TerrorPlayer* local,
        const T::Lane& in,const T::Lane& out,CMoveData& move,PortalTransitionSide standingEntry,bool returning)
    {
        using A=T::Action;
        const auto pose=T::G::Link(out.entry,in.entry);
        matrix3x4_t matrix{};
        for(unsigned i=0;i<3;++i)
        {
            for(unsigned j=0;j<3;++j)matrix[i][j]=float(pose.rotation.row[i][j]);
            matrix[i][3]=float(pose.origin[i]);
        }
        const auto& feet=move.GetAbsOrigin();
        Vector origin;
        if(in.Drop()!=out.Drop())
        {
            if(!T::FloorToWall(in.entry,out.entry))return A::Decline;
            const auto mapped=T::MapStandingFeet(pose,{feet.x,feet.y,feet.z});
            origin=Vector(float(mapped.x),float(mapped.y),float(mapped.z));
        }
        else origin=PortalTransform::TransformPoint(matrix,feet);
        const Vector velocity=PortalTransform::TransformVector(matrix,move.m_vecVelocity);
        const float point[]={origin.x,origin.y,origin.z};
        if(!T::NearExit(out,point)||!local||!epoch||(!committed&&command.server))return A::Decline;
        for(int i=0;i<3;++i)
            if(!std::isfinite(velocity[i])||!std::isfinite(move.m_vecViewAngles[i])
                ||!std::isfinite(move.m_vecAbsViewAngles[i])||!std::isfinite(move.m_vecAngles[i]))return A::Decline;
        const auto view=PortalTransform::TransformAngles(matrix,move.m_vecViewAngles);
        const auto absView=PortalTransform::TransformAngles(matrix,move.m_vecAbsViewAngles);
        const auto body=PortalTransform::TransformAngles(matrix,move.m_vecAngles);

        // Retain the last accepted passage on a blocked return. Until this
        // command really crosses, a stop or a reversal has no side effects.
        T::Crossing next;
        if(returning)
        {
            if(!CanReturn(number))return A::Decline;
            next.finishedThrough=number-1;
        }
        const auto action=(returning?next:command).Reserve(server,number);
        if(action==A::Decline)return action;
        if(action==A::Commit)
        {
            if(!Publish(local,matrix,out,origin,view,velocity,epoch,number,standingEntry))return A::Decline;
            committed=true;
        }
        if(returning)
        {
            ++completed;
            reversed=!reversed;
            command=next;
            if(!server){committed=eye=false;commitMicros=0;}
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
