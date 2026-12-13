#pragma once
#include "PortalProductionInput.h"
class Vector;class QAngle;

// Live, generation-scoped static VALUE source. Disabled until explicitly
// requested; no player participation, native movement replacement or C04 claim.
namespace PortalProductionSource
{
    enum class Action { Status,ObserveOnce,Stop,Calibrate,Watch };
    void Request(Action);
    void Frame();
    void LevelShutdown();
    void ObserveModel(const char* name,const Vector&,const QAngle&,const void* header,const void* modelToWorld,const void* bones);
    bool Placement(unsigned side,const Vector& surface,const QAngle&,Vector& render);
    bool RenderOutline(unsigned side,const void* header,PortalApertureQuery::Aperture&);
    PortalProductionInput::Lease AcquireInput(PortalGroupNative::Adapter&);
    bool InputCurrent(const PortalProductionInput::Lease&);
    // Called BEFORE any portal mutation, even an equal-pose replacement.
    void InvalidateInput();
    void ReportNativeFailure();
}
