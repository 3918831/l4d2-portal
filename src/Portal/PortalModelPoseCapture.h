#pragma once
#include "PortalMemoryReader.h"
#include <array>

namespace PortalModelPoseCapture
{
    struct Observation
    {
        bool complete=false;
        const char* reason="not-captured";
        int boneCount=0;
        std::array<float,12> modelToWorld{},boneToWorld{};
    };
    // Frozen engine DrawModelSetup/Execute evidence; borrowed inputs are valid
    // only during the owning main-view draw. This supports the supplied one-bone
    // portal assets, not arbitrary animated models, and certifies no aperture.
    Observation Read(const PortalBsp::IMemoryReader&,std::uintptr_t studioHeader,
        std::uintptr_t modelToWorld,std::uintptr_t boneToWorld);
}
