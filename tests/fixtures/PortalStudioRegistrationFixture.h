#pragma once
#include "../../src/Portal/PortalStudioLifetime.h"
#include <array>

// The controlled test host owns every writer. No game coverage is inferred.
namespace StudioTest
{
    namespace SL=PortalStudioLifetime;
    struct Registrations
    {
        std::array<SL::Subscription,SL::kBoundaryCount> slots{};
        explicit Registrations(SL::Lifetime& l)
        {
            for(unsigned i=0;i<slots.size();++i)slots[i]=l.Register(SL::Boundary(i));
        }
        template<class Environment> explicit Registrations(Environment& e)
        {
            for(unsigned i=0;i<slots.size();++i)slots[i]=e.RegisterStudioWriter(SL::Boundary(i));
        }
        SL::Subscription& operator[](SL::Boundary b){return slots[unsigned(b)];}
    };
}
