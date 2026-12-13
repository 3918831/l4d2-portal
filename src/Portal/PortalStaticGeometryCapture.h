#pragma once
#include "PortalStaticGeometry.h"
#include "PortalMemoryReader.h"

// Bounded copies of verified runtime layouts, not an on-disk BSP reader.
// Caller verifies the frozen engine image and a live map on its owning thread.
namespace PortalStaticGeometryCapture
{
    struct Displacements
    {
        bool complete = false;
        const char* reason = "not-captured";
        unsigned available = 0, visited = 0;
        std::vector<PortalStaticGeometry::Triangle> triangles;
    };
    Displacements CaptureDisplacements(const PortalBsp::IMemoryReader&,
        std::uintptr_t engineBase,const PortalStaticGeometry::Box&,std::size_t limit);
    struct Prop
    {
        unsigned index=0,solid=0;
        std::uint32_t model=0,handleObject=0;
        PortalStaticGeometry::Box bounds;
        PortalGroupGeometry::M rotation;
        PortalGroupGeometry::V origin;
    };
    struct Props
    {
        bool complete=false;const char* reason="not-captured";unsigned available=0;
        std::vector<Prop> values;
    };
    Props CaptureProps(const PortalBsp::IMemoryReader&,std::uintptr_t engineBase,
        const PortalStaticGeometry::Box&,std::size_t limit);
    struct SingleProp
    {
        bool complete=false;const char* reason="not-read";
        Prop value;
    };
    // Reacquire one current native prop; does not enumerate/copy the inventory.
    // Caller owns the current map/thread scope and must repeat after callbacks.
    // handleObject/model are synchronous borrows, not persistent identities.
    SingleProp CaptureProp(const PortalBsp::IMemoryReader&,std::uintptr_t engineBase,unsigned index);
}
