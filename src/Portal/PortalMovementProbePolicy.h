#pragma once
#include <array>
#include <cstdint>
namespace PortalMovementProbePolicy
{
using Word=std::uint32_t;
enum class Domain:Word { None,Server,Client };
enum class Kind:Word { Command,ProcessMovement,PlayerMove,WalkMove,FullWalkMove,TryPlayerMove,StepMove,Categorize,PlayerBBox,EngineRay,NativeRay,SetupMove,FinishMove,ListRay,Position,Ground,SolidMask,Count };
struct Context
{
    Word epoch=0,id=0,root=0;
    Domain domain=Domain::None;
    Word player=0,command=0,tick=0,move=0;
};
class ContextGuard
{
    Context& current_; Context previous_;
public:
    explicit ContextGuard(Context& current):current_(current),previous_(current) { current_={}; }
    ~ContextGuard() { current_=previous_; }
    ContextGuard(const ContextGuard&)=delete;
    ContextGuard& operator=(const ContextGuard&)=delete;
    const Context& Parent() const { return previous_; }
    void Bind(const Context& next) { current_=next; }
};
struct Event
{
    Word epoch=0,seq=0,root=0,parent=0,kind=0,domain=0,player=0,command=0,tick=0,actor=0;
    Word thread=0,frame=0,caller=0,valid=0,result=0;
    std::int64_t begin=0,end=0;
    bool complete=false;
    Word data[80]{};
};
// All methods are called under the runtime recorder mutex. Context is thread-local.
template<unsigned Capacity> struct Recorder
{
    std::array<Event,Capacity> events{};
    Word epoch=0,count=0,dropped=0;
    bool active=false,consumers=false;
    Word players[3]{},movements[3]{};
    void Start(Word server,Word client,Word serverMovement,Word clientMovement,bool captureConsumers=false)
    {
        if(!++epoch) ++epoch;
        count=dropped=0; active=true; consumers=captureConsumers;
        players[1]=server; players[2]=client; movements[1]=serverMovement; movements[2]=clientMovement;
    }
    void Stop() { active=false; }
    bool Current(const Context& c) const
    {
        if(!active || !c.id || c.id>count || c.epoch!=epoch) return false;
        const auto& e=events[c.id-1];
        return !e.complete && e.epoch==c.epoch && e.root==c.root && e.player==c.player
            && e.domain==static_cast<Word>(c.domain) && e.command==c.command && e.tick==c.tick;
    }
    Context Begin(Kind kind,Domain domain,Word actor,Word actualPlayer,Word command,Word tick,const Context& parent,Word move=0)
    {
        if(!active || kind>=Kind::Count) return {};
        if(kind>=Kind::Position && !consumers) return {};
        const bool root=kind==Kind::Command;
        if(!root && domain==Domain::None) domain=parent.domain;
        const Word d=static_cast<Word>(domain);
        if(d<1 || d>2 || !players[d]) return {};
        if(root)
        {
            if(!command || actor!=players[d] || actualPlayer!=players[d]) return {};
        }
        else
        {
            if(!Current(parent) || parent.domain!=domain || !parent.root || parent.root>count
                || events[parent.root-1].complete || (actualPlayer && actualPlayer!=parent.player)) return {};
            if(kind>=Kind::ProcessMovement && kind<=Kind::PlayerBBox && actor!=movements[d]) return {};
            if(kind>=Kind::Position && actor!=movements[d]) return {};
            if((kind==Kind::SetupMove || kind==Kind::FinishMove) && actor!=players[d]) return {};
            command=parent.command; tick=parent.tick;
            if(!move) move=parent.move;
        }
        if(count==Capacity) { ++dropped; return {}; }
        Event& e=events[count]; e={};
        e.epoch=epoch; e.seq=++count; e.root=root?e.seq:parent.root; e.parent=root?0:parent.id;
        e.kind=static_cast<Word>(kind); e.domain=d; e.player=players[d]; e.command=command; e.tick=tick; e.actor=actor;
        return {epoch,e.seq,e.root,domain,e.player,command,tick,move};
    }
    bool Finish(const Context& c,const Event& payload)
    {
        if(!Current(c)) return false;
        Event& e=events[c.id-1];
        e.valid=payload.valid; e.result=payload.result; e.end=payload.end;
        for(unsigned i=0;i<80;++i) e.data[i]=payload.data[i];
        e.complete=true; return true;
    }
    Word Incomplete() const
    {
        Word n=0; for(Word i=0;i<count;++i) n+=!events[i].complete; return n;
    }
};
}
