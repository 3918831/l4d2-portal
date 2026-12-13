#include "../src/Portal/PortalApertureQuery.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include "fixtures/PortalModelOutline.h"

namespace A = PortalApertureQuery;
namespace G = PortalGroupGeometry;

static bool Near(double a, double b)
{
    return std::fabs(a - b) < 1e-8;
}

static void CenterFitsButHullClipsFrame()
{
    const auto aperture = A::Rectangle(2, 3);
    const A::Sweep hull{{4, 1.5, 0}, {-4, 1.5, 0}, {-1, -1, -1}, {1, 1, 1}};
    auto point = hull;
    point.mins = point.maxs = {};
    assert(A::Evaluate({}, aperture, point).state == A::State::Fits);
    const auto blocked = A::Evaluate({}, aperture, hull);
    assert(blocked.state == A::State::Blocked);
    assert(Near(blocked.maxOutside, .5));
    assert(Near(blocked.enter, .375) && Near(blocked.leave, .625));
}

static void StationaryEntryAndBackoutUseFullSection()
{
    const auto aperture = A::Rectangle(2, 3);
    A::Sweep hull{{0, 0, 0}, {0, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    auto result = A::Evaluate({}, aperture, hull);
    assert(result.state == A::State::Fits && Near(result.enter, 0) && Near(result.leave, 1));
    hull.end = {4, 0, 0};
    result = A::Evaluate({}, aperture, hull);
    assert(result.state == A::State::Fits && Near(result.enter, 0) && Near(result.leave, .25));
    hull.start = hull.end;
    result = A::Evaluate({}, aperture, hull);
    assert(result.state == A::State::NoIntersection);
}

static void FastSweepCannotSkipPlaneBetweenEndpoints()
{
    const auto aperture = A::Rectangle(2, 3);
    A::Sweep hull{{100, 0, 0}, {-100, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    auto result = A::Evaluate({}, aperture, hull);
    assert(result.state == A::State::Fits && Near(result.enter, .495) && Near(result.leave, .505));
    hull.start = {-100, 0, 0}; hull.end = {100, 0, 0};
    result = A::Evaluate({}, aperture, hull);
    assert(result.state == A::State::Fits && Near(result.enter, .495) && Near(result.leave, .505));
    // At center crossing t=.5 the y extent is [2,4]. The last corner at
    // t=.625 instead reaches y=4.75: testing only the center time misses it.
    hull = {{4, 0, 0}, {-4, 6, 0}, {-1, -1, -1}, {1, 1, 1}};
    result = A::Evaluate({}, A::Rectangle(4.6, 3), hull);
    assert(result.state == A::State::Blocked && Near(result.maxOutside, .15));
}

static void FeetOriginIsNotHullCenter()
{
    const G::Frame frame{{0, 0, 3}, {}};
    A::Sweep standing{{4, 0, 0}, {-4, 0, 0}, {-1, -1, 0}, {1, 1, 6}};
    assert(A::Evaluate(frame, A::Rectangle(2, 3), standing).state == A::State::Fits);
    assert(A::Evaluate(frame, A::Rectangle(2, 2.9), standing).state == A::State::Blocked);
    auto crouching = standing;
    crouching.maxs.z = 3;
    assert(A::Evaluate({{0, 0, 1.5}, {}}, A::Rectangle(2, 2), crouching).state == A::State::Fits);
    assert(A::Evaluate({{0, 0, 1.5}, {}}, A::Rectangle(2, 2), standing).state == A::State::Blocked);
}

static void SlopedPlaneUsesSectionNotWholeProjectedBox()
{
    // Plane x+y=0 cuts this box only on x in [.2,1], y=-x.
    // Its section has left in [-sqrt(2),-.2*sqrt(2)], which fits 1.5.
    // Projecting the entire box would incorrectly extend to -1.6*sqrt(2).
    const A::Sweep corner{{1.2, 0, 0}, {1.2, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    assert(A::Evaluate({{}, {0, 45, 0}}, A::Rectangle(1.5, 2), corner).state == A::State::Fits);
    assert(A::Evaluate({{}, {0, 45, 0}}, A::Rectangle(1.3, 2), corner).state == A::State::Blocked);
    const A::Sweep cube{{}, {}, {-1, -1, -1}, {1, 1, 1}};
    assert(A::Evaluate({{}, {-45, 0, 0}}, A::Rectangle(2, 1.5), cube).state == A::State::Fits);
    assert(A::Evaluate({{}, {-45, 0, 0}}, A::Rectangle(2, 1.3), cube).state == A::State::Blocked);
}

static void FloorPortalRetainsRollAndTranslatedFrame()
{
    const A::Sweep hull{{10, 20, 34}, {10, 20, 26}, {-1, -2, -3}, {1, 2, 3}};
    const auto aperture = A::Rectangle(1.5, 2.5);
    auto result = A::Evaluate({{10, 20, 30}, {-90, 0, 90}}, aperture, hull);
    assert(result.state == A::State::Fits && Near(result.enter, .125) && Near(result.leave, .875));
    // Without the 90-degree roll, the 2-unit Y extent exceeds half-width.
    assert(A::Evaluate({{10, 20, 30}, {-90, 0, 0}}, aperture, hull).state == A::State::Blocked);
}

static void ActualConvexContourAndBoundaryAreRespected()
{
    A::Aperture diamond{};
    diamond.count = 4;
    diamond.vertices[0] = {-1.5, 0}; diamond.vertices[1] = {0, -1.5};
    diamond.vertices[2] = {1.5, 0}; diamond.vertices[3] = {0, 1.5};
    A::Sweep hull{{}, {}, {-1, -1, -1}, {1, 1, 1}};
    assert(A::Evaluate({}, A::Rectangle(1.5, 1.5), hull).state == A::State::Fits);
    assert(A::Evaluate({}, diamond, hull).state == A::State::Blocked);
    assert(A::Evaluate({}, A::Rectangle(1, 1), hull).state == A::State::Fits);
    hull.start.y = hull.end.y = .0001;
    assert(A::Evaluate({}, A::Rectangle(1, 1), hull).state == A::State::Blocked);
    // A tangent full hull still contributes its face, even without a crossing.
    hull = {{1, 0, 0}, {1, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    assert(A::Evaluate({}, A::Rectangle(.9, 2), hull).state == A::State::Blocked);
}

static void InvalidInputsNeverBecomeClearOrNoIntersection()
{
    const A::Sweep hull{{4, 0, 0}, {4, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    assert(A::Evaluate({}, {}, hull).state == A::State::Unavailable);
    assert(A::Evaluate({}, A::Rectangle(-2, 3), hull).state == A::State::Unavailable);
    auto aperture = A::Rectangle(2, 3);
    aperture.count = static_cast<unsigned>(aperture.vertices.size() + 1);
    assert(A::Evaluate({}, aperture, hull).state == A::State::Unavailable);
    aperture = A::Rectangle(2, 3); aperture.vertices[1] = aperture.vertices[0];
    assert(A::Evaluate({}, aperture, hull).state == A::State::Unavailable);
    aperture = A::Rectangle(2, 3); aperture.vertices[1] = {0, 0};
    assert(A::Evaluate({}, aperture, hull).state == A::State::Unavailable);
    auto bad = hull; bad.mins.z = 2;
    assert(A::Evaluate({}, A::Rectangle(2, 3), bad).state == A::State::Unavailable);
    bad = hull; bad.end.x = std::numeric_limits<double>::infinity();
    assert(A::Evaluate({}, A::Rectangle(2, 3), bad).state == A::State::Unavailable);
    G::Frame frame{}; frame.angles.z = std::numeric_limits<double>::quiet_NaN();
    assert(A::Evaluate(frame, A::Rectangle(2, 3), hull).state == A::State::Unavailable);
}

static void MeasuredTwentyFourPointFaceKeepsItsCurvedCorners()
{
    const auto aperture = PortalModelOutlineFixture();
    const A::Sweep center{{4, 0, 0}, {-4, 0, 0}, {-1, -16, -30}, {1, 16, 30}};
    assert(A::Evaluate({}, aperture, center).state == A::State::Fits);
    // This hull fits the face's AABB but crosses the measured curved corner.
    auto corner = center;
    corner.start.y = corner.end.y = 22;
    corner.start.z = corner.end.z = 35;
    corner.mins = {-1, -2, -2}; corner.maxs = {1, 2, 2};
    assert(A::Evaluate({}, A::Rectangle(31.6611, 53.948399), corner).state == A::State::Fits);
    assert(A::Evaluate({}, aperture, corner).state == A::State::Blocked);
}

int main()
{
    CenterFitsButHullClipsFrame();
    StationaryEntryAndBackoutUseFullSection();
    FastSweepCannotSkipPlaneBetweenEndpoints();
    FeetOriginIsNotHullCenter();
    SlopedPlaneUsesSectionNotWholeProjectedBox();
    FloorPortalRetainsRollAndTranslatedFrame();
    ActualConvexContourAndBoundaryAreRespected();
    InvalidInputsNeverBecomeClearOrNoIntersection();
    MeasuredTwentyFourPointFaceKeepsItsCurvedCorners();
    std::puts("PortalApertureQuery: 9 full-hull behavior groups passed");
}
