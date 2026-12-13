#pragma once
class Vector;class QAngle;
namespace PortalStaticGeometryProbe
{
    void Command(const char* action);
    void Frame();
    void LevelShutdown();
    bool Busy();
    // Called with an existing DrawModelExecute model; never retains that pointer.
    void ObserveModel(const void*,const char*,const Vector&,const QAngle&,
        const void* studioHeader,const void* modelToWorld,const void* boneToWorld);
}
