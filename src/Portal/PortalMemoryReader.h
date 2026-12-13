#pragma once
#include <cstdint>
#include <cstddef>
namespace PortalBsp
{
    class IMemoryReader
    {
    public:
        virtual ~IMemoryReader() = default;
        virtual bool Read(std::uintptr_t address, void* destination, std::size_t size) const = 0;
        virtual bool IsReadableRange(std::uintptr_t address, std::size_t size) const = 0;
    };
}
