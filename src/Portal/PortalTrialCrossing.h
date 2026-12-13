#pragma once
#include "PortalEntryTrial.h"

class CMoveData;
class C_TerrorPlayer;

namespace PortalTrialCrossing
{
    namespace T=PortalEntryTrial;
    // One session per explicitly armed pair. Neither predictions nor repeated
    // passes publish a second eye change, fall state or server teleport.
    struct Session
    {
        T::Crossing command;
        bool committed=false,eye=false,declined=false;
        unsigned replays=0,completed=0;
        std::uint64_t commitMicros=0;
        bool Rearm(int serverExit,int clientExit)
        {
            if(!committed||!eye||declined||!command.Rearm(serverExit,clientExit))return false;
            ++completed;
            committed=eye=false;
            commitMicros=0;
            return true;
        }

        T::Action Apply(bool server,int number,unsigned epoch,C_TerrorPlayer* local,
            const T::Lane& in,const T::Lane& out,CMoveData& move,bool smoothExit);
        void CancelStep(const T::Lane& in,const float* before,CMoveData& move);
    };
    bool Ready();
}
