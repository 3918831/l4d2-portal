#pragma once
#include "PortalCollisionBrushFixture.h"

namespace BspTest
{
    namespace Q=PortalDynamicNative::Q;namespace G=PortalGroupGeometry;
    struct Plane {float normal[3]{},distance=0;unsigned char type=3,signs=0,padding[2]{};};
    struct Side {Plane* plane=nullptr;unsigned short surface=0,bevel=0;};
    struct Brush {unsigned contents=0;unsigned short count=0,first=0;};
    struct Leaf {unsigned contents=0;short cluster=0,area=0;unsigned short first=0,count=0,dispFirst=0,dispCount=0;};
    struct Node {Plane* plane=nullptr;int children[2]{};};
    struct Surface {const char* name=nullptr;short props=0;unsigned short flags=0;};
    static_assert(sizeof(Plane)==20&&sizeof(Side)==8&&sizeof(Brush)==8&&sizeof(Leaf)==16&&sizeof(Node)==12&&sizeof(Surface)==8,"frozen BSP");
    struct Map:BrushTest::Map
    {
        std::array<Plane,24> planes{};std::array<Side,24> sides{};std::array<Brush,4> bspBrushes{};
        std::array<Leaf,4> leaves{};std::array<Node,7> nodes{};std::array<unsigned short,4> leafBrushes{0,1,2,3};
        std::array<unsigned char,48> box{};
        std::array<Surface,3> surfaces{{{"bsp-first",17,0x41},{"bsp-second",23,0x82},{"**empty**",0,0}}};
        void Table(unsigned offset,unsigned count,void* pointer,unsigned validated)
        {const auto p=base+0x6883b0+offset;Put(p,count);Put(p+4,pointer);Put(p+8,validated);}
        void Set(unsigned brush,G::V low,G::V high)
        {
            for(unsigned i=0;i<6;++i){const unsigned axis=i/2;const bool positive=i%2==0;auto& p=planes[brush*6+i];p={};
                p.normal[axis]=positive?1.f:-1.f;p.distance=float(positive?high[axis]:-low[axis]);
                p.signs=positive?0:static_cast<unsigned char>(1u<<axis);sides[brush*6+i]={&p,static_cast<unsigned short>(brush%2),0};}
            bspBrushes[brush]={brush%2?8u:1u,6,static_cast<unsigned short>(brush*6)};
        }
        Map()
        {
            Set(0,{-5,-7,-11},{12,13,17});Set(1,{23,-4,-6},{35,10,8});
            Set(2,{-5,-7,-11},{12,13,17});Set(3,{23,-4,-6},{35,10,8});
            nodes[0]={planes.data(),{-2,-3}};leaves[0].contents=1;leaves[1].count=2;leaves[2].first=2;leaves[2].count=2;
            Table(0x64,unsigned(sides.size()),sides.data(),unsigned(sides.size()));Table(0x70,1,box.data(),1);
            Table(0x7c,unsigned(planes.size()),planes.data(),unsigned(planes.size()));Table(0x88,1,nodes.data(),7);
            Table(0x94,unsigned(leaves.size()),leaves.data(),unsigned(leaves.size()));Table(0xa8,4,leafBrushes.data(),4);
            Table(0xc0,4,bspBrushes.data(),4);Put(base+0x6883b0,nodes.data());Put(base+0x688450,3u);
            Put(Model(1)+0x24,-2);Put(Model(2)+0x24,-3);
            for(unsigned i=0;i<3;++i){Put(Model(i)+0x28,std::uint16_t(0));Put(Model(i)+0x2c,0u);}
            const auto s=base+0x6883b0+0x23c;Put(s,2u);Put(s+8,surfaces.data());Put(s+12,3u);
        }
    };
    inline Q::Ray Ray(){Q::Ray r;r.start[0]=-40;r.start[1]=2;r.start[2]=1;r.delta[0]=90;r.isRay=1;r.swept=1;return r;}
}
