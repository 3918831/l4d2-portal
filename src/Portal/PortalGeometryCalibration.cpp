#include "PortalGeometryCalibration.h"
#include <cmath>
#include <limits>

namespace PortalGeometryCalibration
{
    namespace
    {
        bool Finite(double v) { return std::isfinite(v) && std::fabs(v) < 1e6; }
        bool Finite(G::V v) { return Finite(v.x) && Finite(v.y) && Finite(v.z); }
        bool Normalize(G::V input, G::V& output)
        {
            if (!Finite(input)) return false;
            const double length = std::sqrt(G::Dot(input,input));
            if (length < 1e-9) return false;
            output = G::Scale(input,1/length);
            return true;
        }
    }

    Result Resolve(const Input& input)
    {
        Result result;
        if (input.observation.evidence != Evidence::ApertureOutline
            || input.observation.identity.empty() || !input.observation.revision) return result;
        result.status = Status::Invalid;
        const A::Sweep point{input.surface.center,input.surface.center,{},{}};
        if (!Finite(input.renderNormalOffset)
            || A::Evaluate(input.surface,input.observation.outline,point).state == A::State::Unavailable) return result;
        G::V floorNormal;
        if (input.floor.hit && (!Finite(input.floor.point) || !Normalize(input.floor.normal,floorNormal)
            || !Finite(input.floor.maximumDistance) || input.floor.maximumDistance <= 0)) return result;

        result.status = Status::Ready;
        result.observation = input.observation;
        result.collision = input.surface;
        const auto rotation = G::Rotation(input.surface.angles);
        const auto forward = G::Apply(rotation,{1,0,0});
        // Move only within the carrying plane. Portal-local up is not gravity
        // up after roll; the lowest part can instead be a side or a corner.
        G::V direction;
        if (input.floor.hit && floorNormal.z > .7
            && Normalize(G::Add({0,0,1},G::Scale(forward,-forward.z)),direction))
        {
            const double advance = G::Dot(floorNormal,direction);
            if (advance > 1e-7)
            {
                result.floorEligible = true;
                result.gapBefore = std::numeric_limits<double>::infinity();
                for (unsigned i=0;i<input.observation.outline.count;++i)
                {
                    const auto p = input.observation.outline.vertices[i];
                    const auto world = input.surface.Point({0,p.left,p.up});
                    result.gapBefore = std::fmin(result.gapBefore,
                        G::Dot(floorNormal,G::Add(world,G::Scale(input.floor.point,-1))));
                }
                result.gapAfter = result.gapBefore;
                const double distance = -result.gapBefore/advance;
                if (std::fabs(distance) <= input.floor.maximumDistance && std::fabs(distance)>1e-9)
                {
                    result.translation = G::Scale(direction,distance);
                    result.collision.center = G::Add(input.surface.center,result.translation);
                    result.gapAfter += G::Dot(floorNormal,result.translation);
                    result.snapped = true;
                }
            }
        }
        result.render = result.collision;
        result.render.center = G::Add(result.collision.center,G::Scale(forward,input.renderNormalOffset));
        if (!Finite(result.collision.center) || !Finite(result.render.center) || !Finite(result.translation)
            || !Finite(result.gapBefore) || !Finite(result.gapAfter)) result.status = Status::Invalid;
        return result;
    }
}
