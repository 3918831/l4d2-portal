#pragma once
#include "PortalMovementProbePolicy.h"
#include "PortalParticipantProbe.h"
class CUserCmd;
class CMoveData;
namespace PortalMovementProbe
{
using Domain=PortalMovementProbePolicy::Domain;
using Kind=PortalMovementProbePolicy::Kind;
using Word=PortalMovementProbePolicy::Word;
class Scope
{
    PortalParticipantProbe::Scope participant_;
    PortalMovementProbePolicy::ContextGuard guard_;
    PortalMovementProbePolicy::Context context_;
    PortalMovementProbePolicy::Event event_;
    void MoveSnapshot(unsigned offset,unsigned bit);
public:
    Scope(Domain domain,Kind kind,void* actor,void* caller,const CUserCmd* command=nullptr,void* participant=nullptr,CMoveData* move=nullptr);
    ~Scope();
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
    void Read(unsigned index,const void* source,unsigned bytes,unsigned bit);
    void Value(unsigned index,Word value);
    void Result(Word value);
    void Ray(const void* ray,Word mask,const void* filter);
    void Trace(const void* trace,const void* originalRay=nullptr);
    void EntryResult(void* trace){participant_.EntryResult(trace);}
    void GroundHandle(unsigned index,unsigned bit);
    void Compare(const void* ray,const void* trace,void* engine);
};
void Command(const char* action,bool compare=false,int groupSide=-1,bool consumers=false);
bool ConsumersActive();
// Reuses the validated original trace trampoline and consumer hooks. No capture starts.
bool PrepareParticipant(void*& original,void*& serverEngine,void*& clientEngine);
void Frame();
void LevelShutdown();
bool Busy();
}
