#pragma once
namespace PortalPhysicsProbe
{
    // Explicit console start only; these never change collision results.
    void Command(const char* action);
    void Frame();
    void LevelShutdown();
    bool Busy();
    bool PrepareReadOnlyHooks();
    bool ValidateModule(const char* name, const char* sha, unsigned timestamp, unsigned size);
}
