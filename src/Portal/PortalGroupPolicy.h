#pragma once
#include "PortalGroupGeometry.h"
#include "PortalQueryComparisonPolicy.h"
#include <array>
namespace PortalGroupPolicy
{
namespace Q=PortalQueryComparisonPolicy;namespace G=PortalGroupGeometry;
struct Metadata
{
    bool valid=false,nameValid=false;int brush=-1;Q::Trace trace{};char name[128]{};
};
struct Selected { Q::Trace trace; int group=-1; bool inHole=false,metadataAvailable=false; };
Selected Select(const Q::Ray&,const std::array<Q::Trace,G::Count>&,const std::array<bool,G::Count>&,const Metadata&);
bool Hit(const Q::Trace&);
struct Attribution { unsigned count=0; bool overflow=false; std::array<unsigned,16> pieces{},planes{}; };
Attribution Locate(const std::vector<G::Piece>&,const Q::Ray&,const Q::Trace&);
// Conservative finite collection coverage, independent of hit/miss and geometry-type limits.
// Bits 1/2/4 identify entry world / entry wall / linked world coverage not guaranteed.
unsigned CoverageGaps(const Q::Ray&,const G::Frame& entry,const G::Frame& exit,bool remoteRelevant);
enum class Stage { Idle,Prepared,Active,Pending };
enum class PreparationBlock { None,Active,Pending,Poisoned,NonIdle,InvalidSide };
inline PreparationBlock CheckPreparation(bool active,bool pending,bool poisoned,Stage stage,unsigned side)
{
    if(poisoned)return PreparationBlock::Poisoned;
    if(active)return PreparationBlock::Active;
    if(pending)return PreparationBlock::Pending;
    if(stage!=Stage::Idle)return PreparationBlock::NonIdle;
    return side>1?PreparationBlock::InvalidSide:PreparationBlock::None;
}
inline const char* PreparationReason(PreparationBlock block)
{
    switch(block)
    {
    case PreparationBlock::Active:return "capture-active";
    case PreparationBlock::Pending:return "save-pending";
    case PreparationBlock::Poisoned:return "native-poisoned; restart game before retry";
    case PreparationBlock::NonIdle:return "lifecycle-not-idle";
    case PreparationBlock::InvalidSide:return "invalid-side";
    default:return "ready";
    }
}
enum class Gate { Allowed,Inactive,WrongEpoch,WrongThread,Invalidated,Poisoned };
struct Lifecycle
{
    Stage stage=Stage::Idle;bool poisoned=false;unsigned epoch=0,generation=0,thread=0;
    bool Prepare();bool Begin(unsigned epoch,unsigned generation,unsigned thread);
    Gate Query(unsigned epoch,unsigned generation,unsigned thread,bool pairMatches)const;
    bool Stop();void Saved(bool success);
};
}
