#include <cmath>
#include <cstdlib>
#include <iostream>

#include "../src/Portal/PortalRenderFixGeometry.h"

namespace
{
    void Expect(bool condition, const char* message)
    {
        if (condition)
            return;

        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }

    void ExpectNear(float actual, float expected, const char* message)
    {
        Expect(std::fabs(actual - expected) < 0.001f, message);
    }

    PortalRenderFixGeometry::BuildInput MakeHeadOnInput(float portalDistance)
    {
        PortalRenderFixGeometry::BuildInput input;
        input.cameraOrigin = Vector(0.0f, 0.0f, 0.0f);
        input.cameraForward = Vector(1.0f, 0.0f, 0.0f);
        input.cameraRight = Vector(0.0f, 1.0f, 0.0f);
        input.cameraUp = Vector(0.0f, 0.0f, 1.0f);
        input.zNear = 1.0f;
        input.portalOrigin = Vector(portalDistance, 0.0f, 0.0f);
        input.portalForward = Vector(-1.0f, 0.0f, 0.0f);
        input.portalRight = Vector(0.0f, 1.0f, 0.0f);
        input.portalUp = Vector(0.0f, 0.0f, 1.0f);
        input.halfWidth = 32.0f;
        input.halfHeight = 54.0f;
        return input;
    }
}

int main()
{
    using namespace PortalRenderFixGeometry;

    {
        const BuildInput input = MakeHeadOnInput(0.634f);
        PortalRenderFixGeometry::Polygon polygon;
        Expect(BuildNearPlaneAperturePolygon(input, polygon),
            "a portal model closer than zNear must receive a render-fix polygon");
        Expect(polygon.count >= 3,
            "the render-fix polygon must remain drawable after portal clipping");

        for (std::size_t i = 0; i < polygon.count; ++i)
        {
            const Vector& point = polygon.vertices[i];
            ExpectNear(point.x, 1.05f,
                "every proxy vertex must lie on camera zNear plus the official bias");

            const Vector local = point - input.portalOrigin;
            const float right = local.Dot(input.portalRight);
            const float up = local.Dot(input.portalUp);
            const float forward = local.Dot(input.portalForward);
            Expect(forward <= input.frontClipDistance + 0.011f,
                "proxy vertices must not extend beyond the official front clip plane");

            for (int plane = 0; plane < kAperturePlaneCount; ++plane)
            {
                const float angle =
                    static_cast<float>(plane) * (2.0f * kPi / static_cast<float>(kAperturePlaneCount));
                const float rightBlend = std::sin(angle);
                const float upBlend = std::cos(angle);
                const float tangent = rightBlend * right + upBlend * up;
                const float officialBoundary =
                    input.apertureScale
                    * (rightBlend * rightBlend * input.halfWidth
                        + upBlend * upBlend * input.halfHeight);
                Expect(tangent <= officialBoundary + 0.011f,
                    "proxy vertices must stay inside every expanded aperture tangent plane");
            }
        }
    }

    {
        BuildInput input = MakeHeadOnInput(0.0768f);
        PortalRenderFixGeometry::Polygon polygon;
        Expect(BuildNearPlaneAperturePolygon(input, polygon),
            "the official extreme-near path must clamp and retain its render-fix proxy");
        Expect(polygon.count >= 3,
            "the official extreme-near proxy must remain drawable");

        input.rejectCameraInsideFrontClip = true;
        Expect(!BuildNearPlaneAperturePolygon(input, polygon),
            "the deprecated guard must remain available only for an explicit in-game A/B");
        Expect(polygon.count == 0,
            "the deprecated guard A/B must report zero vertices");
    }

    {
        const BuildInput input = MakeHeadOnInput(2.0f);
        PortalRenderFixGeometry::Polygon polygon;
        Expect(!BuildNearPlaneAperturePolygon(input, polygon),
            "a portal beyond the camera near plane must not create an occluding proxy");
        Expect(polygon.count == 0,
            "an eliminated proxy must report zero vertices");
    }

    {
        BuildInput input = MakeHeadOnInput(0.634f);
        input.cameraForward = Vector();
        PortalRenderFixGeometry::Polygon polygon;
        Expect(!BuildNearPlaneAperturePolygon(input, polygon),
            "invalid camera basis vectors must fail closed");
    }

    {
        BuildInput input=MakeHeadOnInput(.634f);input.outline.count=4;
        input.outline.vertices[0]={-8,0};input.outline.vertices[1]={0,-12};
        input.outline.vertices[2]={8,0};input.outline.vertices[3]={0,12};
        PortalRenderFixGeometry::Polygon polygon;Expect(BuildNearPlaneAperturePolygon(input,polygon),"measured contour clips the near plane");
        for(unsigned i=0;i<polygon.count;++i)
        {
            const auto local=polygon.vertices[i]-input.portalOrigin;
            Expect(std::fabs(local.Dot(input.portalRight))/8+std::fabs(local.Dot(input.portalUp))/12<=1.101f,
                "measured corners must not expand to legacy ellipse");
        }
        input.outline.vertices[1]=input.outline.vertices[0];
        Expect(!BuildNearPlaneAperturePolygon(input,polygon)&&polygon.count==0,"duplicate contour edge fails closed");
    }
    {
        auto input=MakeHeadOnInput(.634f);input.outline.count=24;
        for(unsigned i=0;i<24;++i){const double angle=double(i)*2*kPi/24;input.outline.vertices[i]={20*std::cos(angle),30*std::sin(angle)};}
        input.portalRight={0,.70710678f,.70710678f};input.portalUp={0,-.70710678f,.70710678f};
        PortalRenderFixGeometry::Polygon polygon;Expect(BuildNearPlaneAperturePolygon(input,polygon),"24-edge rolled contour retains orientation");
        for(unsigned i=0;i<polygon.count;++i)
        {
            const auto local=polygon.vertices[i]-input.portalOrigin;
            const double left=-local.Dot(input.portalRight),up=local.Dot(input.portalUp);
            for(unsigned j=0;j<24;++j){const auto a=input.outline.vertices[j],b=input.outline.vertices[(j+1)%24];
                const double cross=(b.left-a.left)*(up-a.up*input.apertureScale)-(b.up-a.up)*(left-a.left*input.apertureScale);
                Expect(cross>=-.1,"every proxy vertex remains in the expanded measured halfspaces");}
        }
        input.outline.count=33;Expect(!BuildNearPlaneAperturePolygon(input,polygon),"oversized contour fails closed");
    }

    std::cout << "Portal render-fix geometry tests passed\n";
    return 0;
}
