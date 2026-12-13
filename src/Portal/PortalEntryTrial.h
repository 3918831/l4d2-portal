#pragma once
#include "PortalGroupGeometry.h"
#include "PortalQueryComparisonPolicy.h"

// Value geometry for the two opt-in standing movement trials on ssv1.
namespace PortalEntryTrial
{
    namespace G=PortalGroupGeometry;
    namespace Q=PortalQueryComparisonPolicy;
    constexpr Q::Word kMask=0x2014a0b;
    constexpr double kRadius=16, kStop=4, kSide=12;
    struct Lane
    {
        G::Frame entry;
        unsigned axis=0;
        float sign=1, floor=0, stop=float(kStop);
        Q::Ray clearance{},exitCheck{};
        double Depth(const float* p)const {return sign*(p[axis]-entry.center[axis]);}
        double Side(const float* p)const {return p[1-axis]-entry.center[1-axis];}
        float Shift()const {return float(kRadius)-stop;}
    };
    // The first observed full standing approach supplies the actual floor.
    bool Open(const G::Frame&,const G::Frame&,double halfWidth,double halfHeight,
        Q::Site,const Q::Ray&,const Q::Trace&,Q::Word mask,Lane&);
    void Through(Lane& in,const G::Frame& exit,Lane& out);
    bool NearExit(const Lane& out,const float* origin);
    bool Crosses(const Lane& in,const float* before,const float* after);
    // A replay can re-evaluate movement for the same command. Only the first
    // authoritative execution can commit a passage. Both sides must walk
    // clear before another approach can start on the same pair.
    enum class Action { Decline,Commit,Predict,Replay };
    struct Crossing
    {
        int server=0,client=0,finishedThrough=0;
        bool Rearm(int serverExit,int clientExit)
        {
            if(!server||(client&&client!=server)||serverExit<=server||clientExit<=server)return false;
            finishedThrough=serverExit>clientExit?serverExit:clientExit;
            server=client=0;
            return true;
        }
        Action Reserve(bool authority,int cmd)
        {
            if(cmd<=finishedThrough||(server&&server!=cmd))return Action::Decline;
            // Prediction never grants or consumes server authority.
            int& prior=authority?server:client;
            if(prior==cmd)return Action::Replay;
            if(prior&&!server)return Action::Decline;
            prior=cmd;
            return authority?Action::Commit:Action::Predict;
        }
    };
    // Called only for a local participant, a current static clearance result,
    // and an original world collision. Keep the complete host ray and mask.
    bool Reference(const Lane&,Q::Site,const Q::Ray&,Q::Word mask,Q::Ray& support);
    bool Resolve(const Lane&,const Q::Ray&,const Q::Trace& support,Q::Word world,Q::Trace& out);
}
