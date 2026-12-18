#pragma once
#include "PortalEntryTrial.h"
#include "PortalTransitionDecision.h"

class CMoveData;
class C_TerrorPlayer;
class Vector;
class QAngle;
struct matrix3x4_t;

namespace PortalTrialCrossing
{
    namespace T=PortalEntryTrial;
    // One session per explicitly armed pair. Neither predictions nor repeated
    // passes publish a second eye change, fall state or server teleport.
    struct Session
    {
        T::Crossing command;
        bool committed=false,eye=false,declined=false;
        // The static scene keeps its original orientation while the player
        // overlaps the pair. Only the direction of the current pass changes.
        bool reversed=false;
        unsigned replays=0,completed=0;
        std::uint64_t commitMicros=0;
        bool CanReturn(int number)const
        {
            return committed&&eye&&!declined&&command.server>0&&command.server==command.client
                &&number>command.server;
        }
        bool Rearm(int serverExit,int clientExit,bool allowImmediate=false)
        {
            if(!committed||!eye||declined||!command.Rearm(serverExit,clientExit,allowImmediate))return false;
            ++completed;
            committed=eye=reversed=false;
            commitMicros=0;
            return true;
        }

        T::Action Apply(bool server,int number,unsigned epoch,C_TerrorPlayer* local,
            const T::Lane& in,const T::Lane& out,CMoveData& move,PortalTransitionSide standingEntry,
            bool returning=false);
        void CancelStep(const T::Lane& in,const float* before,CMoveData& move);
    private:
        // Single boundary for server teleport, fall state, eye and view publication.
        bool Publish(C_TerrorPlayer* local,const matrix3x4_t& matrix,const T::Lane& out,
            const Vector& origin,const QAngle& view,const Vector& velocity,
            unsigned epoch,int number,PortalTransitionSide standingEntry);
    };
    bool Ready();
}
