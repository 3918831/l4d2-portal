#include "PortalApertureQuery.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace PortalApertureQuery
{
    namespace
    {
        namespace G = PortalGroupGeometry;
        // Roundoff allowance in double precision, not gameplay clearance or
        // the renderer's deliberately expanded near-plane aperture.
        constexpr double kBoundaryEpsilon = 1e-7;

        bool Finite(double value)
        {
            return std::isfinite(value) && std::fabs(value) < 1e6;
        }

        bool Finite(G::V value)
        {
            return Finite(value.x) && Finite(value.y) && Finite(value.z);
        }

        struct Edge
        {
            Point start;
            double left, up, length;
        };

        bool Edges(const Aperture& aperture, std::array<Edge, kMaxApertureVertices>& edges)
        {
            if (aperture.count < 3 || aperture.count > aperture.vertices.size())
                return false;
            for (unsigned i = 0; i < aperture.count; ++i)
                if (!Finite(aperture.vertices[i].left) || !Finite(aperture.vertices[i].up))
                    return false;
            for (unsigned i = 0; i < aperture.count; ++i)
            {
                const auto a = aperture.vertices[i];
                const auto b = aperture.vertices[(i + 1) % aperture.count];
                auto& edge = edges[i];
                edge = {a, b.left - a.left, b.up - a.up, std::hypot(b.left - a.left, b.up - a.up)};
                if (edge.length <= 1e-9)
                    return false;
                // Every other vertex must lie strictly inside each directed
                // edge: reject concavity, reversed winding and self-intersection.
                for (unsigned j = 0; j < aperture.count; ++j)
                {
                    if (j == i || j == (i + 1) % aperture.count)
                        continue;
                    const auto p = aperture.vertices[j];
                    if (edge.left * (p.up - a.up) - edge.up * (p.left - a.left) <= 0)
                        return false;
                }
            }
            return true;
        }

        G::V LocalVector(const G::M& rotation, G::V v)
        {
            // Inverse of the orthonormal Source forward/left/up rotation.
            return {
                rotation.row[0].x * v.x + rotation.row[1].x * v.y + rotation.row[2].x * v.z,
                rotation.row[0].y * v.x + rotation.row[1].y * v.y + rotation.row[2].y * v.z,
                rotation.row[0].z * v.x + rotation.row[1].z * v.y + rotation.row[2].z * v.z};
        }
    }

    Aperture Rectangle(double halfWidth, double halfHeight)
    {
        Aperture result{};
        if (!Finite(halfWidth) || !Finite(halfHeight) || halfWidth <= 0 || halfHeight <= 0)
            return result;
        result.count = 4;
        result.vertices[0] = {-halfWidth, -halfHeight};
        result.vertices[1] = {halfWidth, -halfHeight};
        result.vertices[2] = {halfWidth, halfHeight};
        result.vertices[3] = {-halfWidth, halfHeight};
        return result;
    }

    Result Evaluate(const G::Frame& frame, const Aperture& aperture, const Sweep& sweep)
    {
        Result result;
        std::array<Edge, kMaxApertureVertices> edges{};
        if (!Finite(frame.center) || !Finite(frame.angles) || !Finite(sweep.start)
            || !Finite(sweep.end) || !Finite(sweep.mins) || !Finite(sweep.maxs)
            || !Edges(aperture, edges))
            return result;
        for (unsigned axis = 0; axis < 3; ++axis)
            if (sweep.mins[axis] > sweep.maxs[axis])
                return result;

        const auto rotation = G::Rotation(frame.angles);
        const auto displacement = LocalVector(rotation, G::Add(sweep.end, G::Scale(sweep.start, -1)));
        std::array<G::V, 16> vertices{};
        double minimum = std::numeric_limits<double>::infinity();
        double maximum = -minimum;
        for (unsigned bits = 0; bits < 8; ++bits)
        {
            G::V corner;
            for (unsigned axis = 0; axis < 3; ++axis)
                corner[axis] = sweep.start[axis] - frame.center[axis]
                    + ((bits & (1u << axis)) ? sweep.maxs[axis] : sweep.mins[axis]);
            vertices[bits] = LocalVector(rotation, corner);
            vertices[bits + 8] = G::Add(vertices[bits], displacement);
            minimum = std::min(minimum, vertices[bits].x);
            maximum = std::max(maximum, vertices[bits].x);
        }

        // Solve the moving hull's signed-distance interval against plane x=0.
        double enter = 0, leave = 1;
        if (displacement.x == 0)
        {
            if (minimum > 0 || maximum < 0)
            {
                result.state = State::NoIntersection;
                return result;
            }
        }
        else
        {
            const double a = -maximum / displacement.x;
            const double b = -minimum / displacement.x;
            enter = std::max(0.0, std::min(a, b));
            leave = std::min(1.0, std::max(a, b));
            if (enter > leave)
            {
                result.state = State::NoIntersection;
                return result;
            }
        }

        double outside = -std::numeric_limits<double>::infinity();
        bool sectionFound = false;
        const auto observe = [&](G::V point)
        {
            sectionFound = true;
            for (unsigned i = 0; i < aperture.count; ++i)
            {
                const auto& edge = edges[i];
                const double distance = ((point.y - edge.start.left) * edge.up
                    - (point.z - edge.start.up) * edge.left) / edge.length;
                outside = std::max(outside, distance);
            }
        };

        // A translating box sweeps the convex hull of its 16 endpoint corners.
        // Every extreme point of its plane section is a vertex on the plane or
        // an edge-plane intersection. All vertex pairs include every true edge;
        // extra pairs lie inside the swept convex hull and cannot enlarge it.
        // This retains the complete rotated section without an AABB approximation.
        for (unsigned i = 0; i < vertices.size(); ++i)
        {
            const auto a = vertices[i];
            if (a.x == 0)
                observe(a);
            for (unsigned j = i + 1; j < vertices.size(); ++j)
            {
                const auto b = vertices[j];
                if ((a.x < 0 && b.x > 0) || (a.x > 0 && b.x < 0))
                {
                    const double t = a.x / (a.x - b.x);
                    observe(G::Add(a, G::Scale(G::Add(b, G::Scale(a, -1)), t)));
                }
            }
        }
        if (!sectionFound || !std::isfinite(outside))
            return result;
        result.enter = enter;
        result.leave = leave;
        result.maxOutside = outside;
        result.state = outside > kBoundaryEpsilon ? State::Blocked : State::Fits;
        return result;
    }
}
