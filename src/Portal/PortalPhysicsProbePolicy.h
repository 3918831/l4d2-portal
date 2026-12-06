#pragma once
#include <array>
#include <cstdint>
namespace PortalPhysicsProbePolicy
{
    constexpr unsigned kHookKinds = 9, kBaselineKind = 9, kKinds = 10, kPerKind = 2048;
    inline bool MatchesEntry(const unsigned char* actual, const unsigned char* expected, const unsigned char* mask)
    {
        for(unsigned i=0;i<16;++i) if((actual[i]&mask[i])!=(expected[i]&mask[i])) return false;
        return true;
    }
    // Owned under the recorder mutex. Epoch is also published atomically by
    // the runtime; an in-flight callback must present the epoch it entered in.
    struct Capture
    {
        std::uint32_t epoch = 0;
        std::uint32_t player = 0, controller = 0;
        bool active = false;
        unsigned total = 0;
        std::array<unsigned, kKinds> kept{}, dropped{};
        std::uint32_t Start(std::uint32_t newPlayer=0, std::uint32_t newController=0)
        {
            if (++epoch == 0) ++epoch;
            player=newPlayer; controller=newController;
            total = 0; kept = {}; dropped = {}; active = true; return epoch;
        }
        void Stop() { active = false; }
        bool BindController(std::uint32_t token, std::uint32_t owner, std::uint32_t value)
        {
            if(!active || !token || token!=epoch || !owner || owner!=player) return false;
            controller=value; return true;
        }
        bool Relevant(std::uint32_t token, unsigned kind, std::uint32_t actor, std::uint32_t dataA=0, std::uint32_t dataB=0) const
        {
            if(!active || !token || token!=epoch || kind>=kKinds) return false;
            if(kind<=2 || kind==kBaselineKind) return player && actor==player;
            if(kind==3) return player && (dataA==player || dataB==player);
            if(kind<=6) return controller && actor==controller;
            return true;
        }
        bool Accept(std::uint32_t token, unsigned kind)
        {
            if (!active || !token || token != epoch || kind >= kKinds) return false;
            if (kept[kind] == kPerKind) { ++dropped[kind]; return false; }
            ++kept[kind]; ++total; return true;
        }
    };
}
