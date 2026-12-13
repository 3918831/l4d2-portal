#pragma once
#include <cstdint>
#include <string>
namespace PortalMountedAssets
{
    // Frozen VBaseFileSystem012 secondary interface. Read-only bounded file
    // handles; a failed native boundary poisons this instance until restart.
    struct Reader
    {
        void* api=nullptr;void* read=nullptr;void* open=nullptr;void* close=nullptr;void* size=nullptr;
        bool poisoned=false;void* retained=nullptr;
        bool Bind(void*,std::uintptr_t moduleBase);
        bool Hash(const char* gamePath,std::string& sha256);
    };
}
