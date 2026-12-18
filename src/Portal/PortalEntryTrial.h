#pragma once
#include "PortalGroupGeometry.h"
#include "PortalQueryComparisonPolicy.h"
#include "PortalTransitionDecision.h"
#include <cmath>

// Value geometry for opt-in movement trials on ssv1.
namespace PortalEntryTrial
{
    namespace G=PortalGroupGeometry;
    namespace Q=PortalQueryComparisonPolicy;
    constexpr Q::Word kMask=0x2014a0b;
    constexpr double kRadius=16, kStop=4, kSide=12;
    using PortalTransitionDecision::kAxisStep;
    constexpr float kShortStep=34.f;
    constexpr float kWallApproach=float(kRadius)+kAxisStep;
    constexpr float kStandingHalf=35.5f, kDropMargin=2.f;
    constexpr unsigned kCapPasses=34;
    enum class Motion : std::uint8_t { Walk, Full, Extended };
    struct Lane
    {
        G::Frame entry;
        std::uint8_t axis=0;
        std::int8_t sign=1;
        bool allowCrouch=false;
        Motion motion=Motion::Walk;
        float floor=0, stop=float(kStop), sideLimit=float(kSide);
        Q::Ray clearance{},exitCheck{};
        // A jump can start after the walking lane has already been checked.
        // Use only the vertical volume actually submitted to the scene.
        bool FullMotion()const {return motion!=Motion::Walk;}
        float Height()const {return FullMotion()?2.f*clearance.extents[2]:90.f;}
        bool SupportsHeight(float half)const {return half==35.5f||(allowCrouch&&half==27.5f);}
        bool FitsFeet(float z,float half=35.5f)const
        {
            return SupportsHeight(half)&&(FullMotion()?z>=floor-.125f&&z-floor+2*half<=Height():
                std::fabs(z-floor)<.125f);
        }
        // Routing has no stance. Reference and Crosses require the actual box.
        bool CanOccupy(float z)const {return FitsFeet(z,allowCrouch?27.5f:35.5f);}
        bool Drop()const {return axis==2;}
        double ClearanceDepth()const {return (Drop()?kStandingHalf:kRadius)+.125;}
        float DropReach()const {return kStandingHalf+StepLimit()+.5f;}
        // CMoveData positions are feet. The centre is the crossing point.
        double Depth(const float* p)const {return sign*(p[axis]+(Drop()?kStandingHalf:0)-entry.center[axis]);}
        double Side(const float* p)const
        {
            if(Drop())return std::fmax(std::fabs(p[0]-entry.center.x),std::fabs(p[1]-entry.center.y));
            return p[1-axis]-entry.center[1-axis];
        }
        float StepLimit()const {return motion==Motion::Extended?kAxisStep:FullMotion()?kShortStep:12.f;}
        float Reach()const;
        float Shift(const Q::Ray&)const;
    };
    // Both rectangular standing openings must fit the full horizontal hull.
    float PairedSideLimit(double entryHalfWidth,double exitHalfWidth);
    // A jump must approach on the real player BBox. A vertical probe or a
    // raised walk retry cannot open a lane. Measure support independently.
    bool AirApproach(Q::Site,const Q::Ray&,Q::Word mask);
    bool FloorToWall(const G::Frame& floor,const G::Frame& wall);
    G::V MapStandingFeet(const G::Pose& link,G::V feet);
    unsigned DropPasses(const G::Frame& floor,const G::Frame& ceiling);
    bool DropMove(Q::Site,const Q::Ray&,Q::Word mask);
    bool OpenDrop(const G::Frame& floor,const G::Frame& destination,Q::Site,const Q::Ray&,
        const Q::Trace&,Q::Word mask,Lane& in,Lane& out);
    bool AirHull(const Lane&,Q::Site,const Q::Ray&,Q::Word mask);
    bool Open(const G::Frame&,const G::Frame&,double halfWidth,double halfHeight,
        Q::Site,const Q::Ray&,const Q::Trace&,Q::Word mask,Lane&,bool allowCrouch=false,
        float sideLimit=float(kSide),double* blockedOffset=nullptr,const Q::Trace* landing=nullptr,
        bool fullMotion=false);
    void Through(Lane& in,const G::Frame& exit,Lane& out);
    // A temporary standing hull used to test headroom cannot advance a walk.
    bool WalkHull(const Lane&,const Q::Ray&);
    // Clip to the first edge and let the host retry the unblocked motion.
    struct RimHit
    {
        Q::Ray prefix{},wall{};
        float fraction=0;
        bool top=false;
    };
    bool ClipRim(const Lane&,Q::Site,const Q::Ray&,Q::Word mask,RimHit&);
    bool BindRim(const Lane&,const RimHit&,const Q::Trace& face,Q::Word world,Q::Trace& clearPrefix);
    // Optional posture trial only. Keep the inward crouch sweep and its
    // raised retry at the same stop. A standing sweep uses the open lane.
    constexpr float kPostureStop=8.f;
    bool CrouchApproach(const Lane&,Q::Site,const Q::Ray&,Q::Word mask);
    // The interpolated eye can face the entrance or look back at the exit.
    float WallNearClip(const Lane&,const G::Frame& render,G::V eye,G::V forward,
        double halfHeight,float current,float& renderDepth);
    // Refine a blocked wide corridor without reducing the player footprint.
    // The clearance query always runs in the entrance scene, even on egress.
    bool RouteSweep(const Lane& in,const Lane& out,bool leaving,
        const float* before,const float* after,Q::Ray& sweep);
    // Feet in the first position where the entire player box can
    // clear the carrying wall. Keep the actual lateral movement on both ends.
    struct RoomPath { float start[3]{},end[3]{}; };
    enum class Room { Entrance,Exit };
    bool PlayerRoomPath(const Lane& in,const Lane& out,bool leaving,Room target,
        const float* before,const float* after,RoomPath& path);
    enum class Contact { None,Empty,Near,Blocked,Unknown };
    // For diagnostics only. Keep the full, domain-local handles including the
    // serial. A replacement can occupy the same slot and still block the walk.
    struct ContactRecord
    {
        Contact state=Contact::None;
        Q::Word lane=UINT32_MAX,box=UINT32_MAX;
        bool ChangedOwner(const ContactRecord& next)const
        {return state==next.state&&(lane!=next.lane||box!=next.box);}
    };
    Contact ClassifyRoomTrace(const RoomPath& path,const Q::Trace& trace,Q::Word world,Q::Word player);
    // The published scene uses the selected entrance. A vertical, square
    // footprint is invariant under the supported level quarter turns.
    bool FloorRay(const Lane& in,const Lane& out,bool leaving,Q::Site,const Q::Ray& host,Q::Ray& scene);
    // StayOnGround normally runs first. Reserve the first check for the
    // shorter CategorizePosition hull, then allow one full player BBox.
    struct FloorWindow
    {
        bool ground=false,box=false;
        bool Take(Q::Site site);
    };
    // A null reason means the static face supplied the host result. Only
    // borrow a matching live engine surface, never a saved string pointer.
    const char* BindFloor(const Q::Ray& host,const Q::Ray& scene,const Q::Trace& face,
        const Q::Trace& support,Q::Word world,Q::Trace& result);
    bool NearExit(const Lane& out,const float* origin);
    bool Crosses(const Lane& in,const float* before,const float* after,float halfHeight=35.5f);
    // A replay can re-evaluate movement for the same command. Only the first
    // authoritative execution can commit a passage. Leaving the pair fully
    // rearms it. A return while overlapping keeps the existing scene.
    enum class Action { Decline,Commit,Predict,Replay };
    struct Crossing
    {
        int server=0,client=0,finishedThrough=0;
        bool Rearm(int serverExit,int clientExit,bool allowImmediate=false)
        {
            if(!server||(client&&client!=server)||serverExit<server||clientExit<server)return false;
            if((serverExit==server||clientExit==server)&&(!allowImmediate||client!=server))return false;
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
    bool Reference(const Lane&,Q::Site,const Q::Ray&,Q::Word mask,Q::Ray& support,
        float firstContact=0);
    bool Resolve(const Lane&,const Q::Ray&,const Q::Trace& support,Q::Word world,Q::Trace& out);
}
