#pragma once
#include "PortalGeometryCalibration.h"
#include "PortalModelPoseCapture.h"

namespace PortalModelAperture
{
    namespace G = PortalGroupGeometry;
    namespace C = PortalGeometryCalibration;
    using Matrix = std::array<float,12>;
    struct Asset
    {
        std::string modelName, mdlSha256, vvdSha256;
        std::uint64_t revision = 0;
    };
    struct Measurement
    {
        Asset asset;
        // Explicit contract: pose-space vertices, all weighted 1 to bone 0.
        // Bounds, static-prop-swizzled SMD and multi-bone skins are not this format.
        enum class Format { Unknown, SingleBonePoseSpace } format = Format::Unknown;
        std::array<G::V,PortalApertureQuery::kMaxApertureVertices> vertices{};
        unsigned count = 0;
        Matrix poseToBone{};
    };
    struct Context
    {
        std::uint64_t map = 0, pair = 0;
        unsigned side = 0;
        G::Frame renderFrame{};
    };
    struct Sample
    {
        Asset asset;
        Context context;
        PortalModelPoseCapture::Observation pose;
    };
    enum class Status { Unmeasured, Invalid, Stale, Mapped };
    struct Result
    {
        Status status = Status::Unmeasured;
        const char* reason = "unmeasured";
        C::Observation observation;
        double maximumPlaneError = 0;
    };
    // Value-only producer. The caller must establish mounted asset identity and
    // capture context; a model name or a successful read does not establish them.
    // Source rendering: world = boneToWorld * poseToBone * pose-space vertex.
    // Returns the same ordered contour in render-frame left/up coordinates.
    // Does not publish an environment, change placement, or certify game consumers.
    Result Map(const Measurement&, const Sample&, const Context& current);
}
