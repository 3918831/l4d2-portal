#pragma once
#include "PortalModelAperture.h"
// Preserved 24-point face; asset/mounted identity and live pose are separate gates.
namespace PortalMeasuredAssets {
inline std::int32_t Checksum(unsigned side){return side?332279197:-2018962044;}
inline PortalModelAperture::Measurement Measurement(unsigned side);
inline PortalApertureQuery::Aperture Outline()
{
    constexpr PortalApertureQuery::Point points[] = {
        {-31.661100, 0.000000}, {-30.582300, -13.962900},
        {-27.419399, -26.974199}, {-22.388000, -38.147301},
        {-15.830900, -46.720600}, {-8.195000, -52.110100},
        {-0.000700, -53.948399}, {8.193500, -52.110100},
        {15.829400, -46.720699}, {22.386499, -38.147301},
        {27.417900, -26.974199}, {30.580799, -13.962900},
        {31.659599, 0.000000}, {30.580799, 13.962900},
        {27.417900, 26.974199}, {22.386499, 38.147301},
        {15.829400, 46.720699}, {8.193500, 52.110100},
        {-0.000700, 53.948399}, {-8.195000, 52.110100},
        {-15.830900, 46.720699}, {-22.388000, 38.147301},
        {-27.419399, 26.974199}, {-30.582300, 13.962900},
    };
    PortalApertureQuery::Aperture aperture;
    aperture.count = sizeof(points) / sizeof(points[0]);
    for (unsigned i = 0; i < aperture.count && i < aperture.vertices.size(); ++i)
        aperture.vertices[i] = points[i];
    return aperture;
}
inline PortalModelAperture::Measurement Measurement(unsigned side)
{
    PortalModelAperture::Measurement m;
    m.asset={side?"models/blackops/portal_og.mdl":"models/blackops/portal.mdl",
        side?"bbc35eaac066e9e41694f3ab98441a9a9c5eb4f4687feceecf2fcf698754bd79":"41e0237ff6d7a4722931090fd0a750403877ecd23bb37ebb9384b87ead43b01f",
        side?"8a0335d64b6daca5490e33c862eaf1d6d4896798e3d7c9912ed715dbe6d10f8a":"a1d34904394c02dd614f9309321066b180ca9b41f6ca9ddc4eb40ff40cf088d4",1};
    m.format=PortalModelAperture::Measurement::Format::SingleBonePoseSpace;m.poseToBone={1,0,0,0,0,1,0,0,0,0,1,0};
    const auto outline=Outline();m.count=outline.count;
    for(unsigned i=0;i<m.count;++i)m.vertices[i]={outline.vertices[i].left,0,outline.vertices[i].up};return m;
}

}
