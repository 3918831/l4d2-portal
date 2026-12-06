#pragma once
#include <cstdint>

namespace PortalPhysicsProbeBindings
{
    using Word = std::uint32_t;
    // Schema 2 baseline d[0..15]; valid bit N describes the read of field N.
    enum Field : unsigned { PlayerTable, Controller, ControllerTable, Environment, EnvironmentTable,
        Helper, Solver, SolverTable, SolverFunction, Stand, Crouch, ActiveObject,
        TurboParent, TurboValue, ShadowParent, ShadowValue, FieldCount };
    enum class ControllerState : Word { ReadFailed, Absent, Present, IdentityMismatch };
    struct Snapshot
    {
        Word words[FieldCount]{}, valid=0;
        bool Has(unsigned field) const { return (valid & (1u<<field))!=0; }
        ControllerState State(Word physics) const
        {
            if(!Has(Controller)) return ControllerState::ReadFailed;
            if(!words[Controller]) return ControllerState::Absent;
            if(!Has(ControllerTable)) return ControllerState::ReadFailed;
            return words[ControllerTable]==physics+0x1607d0 ? ControllerState::Present : ControllerState::IdentityMismatch;
        }
        bool Admissible(Word server, Word physics) const
        {
            constexpr Word required=0x1fb; // player/controller + env/helper/solver reads; optional controller table
            if(!server || !physics || (valid&required)!=required) return false;
            if(words[PlayerTable]!=server+0x6973b4 || !words[Environment] || words[EnvironmentTable]!=physics+0x15fa30
                || !words[Helper] || words[Solver]!=server+0x7fcfec || words[SolverTable]!=server+0x6249b8
                || words[SolverFunction]!=server+0x137130) return false;
            const auto state=State(physics);
            return state==ControllerState::Absent || state==ControllerState::Present;
        }
    };
    inline const char* StateName(ControllerState state)
    {
        switch(state)
        {
        case ControllerState::Absent: return "absent";
        case ControllerState::Present: return "present";
        case ControllerState::IdentityMismatch: return "identity-mismatch";
        default: return "read-failed";
        }
    }
    // Reader only copies one word. Never invoke game getters or write any target memory.
    template<class Reader> Snapshot Observe(Word player, Word server, Reader read)
    {
        Snapshot s;
        const auto field=[&](unsigned index, Word base, Word offset)
        {
            Word value=0;
            if(base && base<=UINT32_MAX-offset-3 && read(base+offset,value))
            { s.words[index]=value; s.valid|=1u<<index; }
        };
        field(PlayerTable,player,0);
        field(Controller,player,0x1dd8);
        field(ControllerTable,s.words[Controller],0);
        field(Environment,server,0x7fe19c);
        field(EnvironmentTable,s.words[Environment],0);
        field(Helper,s.words[Environment],0x68);
        field(Solver,s.words[Helper],0xc);
        field(SolverTable,s.words[Solver],0);
        field(SolverFunction,s.words[SolverTable],0);
        field(Stand,player,0x1ddc); field(Crouch,player,0x1de0); field(ActiveObject,player,0x224);
        // Exact researched server hash: registration + parent/GetInt access proven by native instructions.
        field(TurboParent,server,0x802c6c); field(TurboValue,s.words[TurboParent],0x30);
        field(ShadowParent,server,0x84de6c); field(ShadowValue,s.words[ShadowParent],0x30);
        return s;
    }
}
