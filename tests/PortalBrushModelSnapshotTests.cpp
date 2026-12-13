#include "../src/Portal/PortalBrushModelSnapshot.h"
#include "fixtures/PortalBrushModelMemory.h"
#include <cstdio>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace M=PortalBrushModelSnapshot;
using namespace BrushModelTest;
static M::Snapshot Run(const Memory& m,M::Limits limits={})
{return M::Capture(m,engine,2,7,[]{return true;},limits);}
static void Refused(const M::Snapshot& s)
{assert(!s.complete&&s.nodes.empty()&&s.leaves.empty()&&s.brushes.empty()&&!s.map);}
int main()
{
    unsigned groups=0;
    {Memory m;auto s=Run(m);assert(s.complete&&s.map==7&&s.modelIndex==2&&s.headnode==0&&s.nodes.size()==1
        &&s.leaves.size()==2&&s.brushes.size()==2&&s.nodes[0].index==0&&s.nodes[0].children[0]==-2
        &&s.leaves[0].index==1&&s.leaves[0].contents==1&&s.leaves[1].contents==0);
        assert((s.leaves[0].brushes==std::vector<unsigned>{0,1})&&(s.leaves[1].brushes==std::vector<unsigned>{1,0}));
        assert(s.brushes[0].metadata.contents==0x10000&&s.brushes[1].metadata.contents==0x80000000
            &&s.brushes[0].piece.vertices.size()==8&&!s.brushes[0].metadata.faces[5].bevel);
        assert(s.brushes[1].metadata.faces[0].index==3&&s.brushes[1].metadata.faces[0].surface.props==13);
        m.Text(names,"changed");assert(s.brushes[0].metadata.faces[0].surface.name=="model-face");++groups;}
    {Memory m;m.Set(models+0x38+0x24,-3);auto s=Run(m);assert(s.complete&&s.nodes.empty()&&s.leaves.size()==1&&s.brushes.size()==2);++groups;}
    {Memory m;m.Set(nodes+8,-2);auto s=Run(m);assert(s.complete&&s.leaves.size()==1&&s.brushes.size()==2);++groups;}
    {Memory m;m.Set<std::uint16_t>(leaves+26,0);m.Set<std::uint16_t>(leaves+42,0);auto s=Run(m);
        assert(s.complete&&s.brushes.empty()&&s.leaves.size()==2&&s.leaves[0].contents==1);++groups;}
    {Memory m;for(unsigned i=0;i<4;++i)m.Set<std::uint16_t>(leafBrushes+2*i,2);auto s=Run(m);
        assert(s.complete&&s.brushes.size()==1&&s.brushes[0].metadata.contents==0&&s.brushes[0].empty
            &&s.brushes[0].piece.vertices.empty());++groups;}
    {Memory m;m.Set(brushes,0u);auto s=Run(m);if(!s.complete)std::fprintf(stderr,"zero contents: %s\n",s.reason);
        assert(s.complete&&s.brushes[0].metadata.contents==0&&s.brushes[0].piece.contents==0);++groups;}
    {for(int child:{0,1,2,-4,INT32_MIN}){Memory m;m.Set(nodes+4,child);Refused(Run(m));}++groups;}
    {for(unsigned p:{0u,planes+1,planes+120}){Memory m;m.Set(nodes,p);Refused(Run(m));}++groups;}
    {for(unsigned mode=0;mode<3;++mode){Memory m;if(mode==0)m.Set<std::uint16_t>(leaves+24,4);
        if(mode==1)m.Set<std::uint16_t>(leaves+26,5);if(mode==2)m.Set<std::uint16_t>(leafBrushes,3);Refused(Run(m));}++groups;}
    {Memory m;m.Set<std::uint16_t>(leaves+30,1);auto s=Run(m);Refused(s);assert(std::string(s.reason)=="model-bsp-displacement-unsupported");++groups;}
    {for(unsigned mode=0;mode<4;++mode){Memory m;if(mode==0)m.Set(sides,planes+1);if(mode==1)m.Set(sides,planes+120);
        if(mode==2)m.Set<std::uint16_t>(brushes+4,65);if(mode==3)m.Set<std::uint16_t>(brushes+6,1);Refused(Run(m));}++groups;}
    {Memory m;m.Set<std::uint16_t>(brushes+14,1);Refused(Run(m));++groups;}
    {for(float value:{0.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()})
        {Memory m;m.Set(planes,value);Refused(Run(m));}++groups;}
    {Memory m;m.Set(boxes,31.f);Refused(Run(m));++groups;}
    {Memory m;m.Set<std::uint16_t>(sides+4,7);Refused(Run(m));++groups;}
    {Memory m;m.Set<std::uint16_t>(sides+4,0xffff);auto s=Run(m);assert(s.complete&&s.brushes[0].metadata.faces[0].surface.name=="**empty**");++groups;}
    {for(unsigned p:{nodes,leaves+16,leafBrushes,sides,planes,brushes,boxes,surfaces,names})
        {Memory m;m.readDeny=p;Refused(Run(m));}++groups;}
    {for(unsigned mode=0;mode<4;++mode){Memory m;M::Limits l;if(mode==0)l.leaves=1;if(mode==1)l.brushes=1;
        if(mode==2)l.faces=11;if(mode==3)l.bytes=32;Refused(Run(m,l));}++groups;}
    {Memory m;M::Limits l;l.nodes=0;Refused(Run(m,l));l={};l.brushes=100000;Refused(Run(m,l));++groups;}
    {Memory m;Refused(M::Capture(m,engine,2,0,[]{return true;}));Refused(M::Capture(m,engine,2,7,{}));
        Refused(M::Capture(m,engine,2,7,[]{return false;}));++groups;}
    {Memory m;unsigned calls=0;Refused(M::Capture(m,engine,2,7,[&]{return ++calls<3;}));++groups;}
    {Memory m;Refused(M::Capture(m,engine,2,7,[]()->bool{throw std::runtime_error("current");}));++groups;}
    {for(unsigned p:{nodes,leaves+16,leafBrushes,sides,planes,brushes,boxes,surfaces,names})
        {Memory m;unsigned count=0;m.onRead=[&](std::uintptr_t a){if(a==p&&++count==2)m.Set(p,std::uint8_t(0xff));};Refused(Run(m));}++groups;}
    {Memory m;bool once=false;m.onRead=[&](std::uintptr_t a){if(a==names&&!once){once=true;m.Set(models+0x38+0x24,-3);}};
        Refused(Run(m));++groups;}
    {Memory m;auto before=m.blocks;assert(Run(m).complete&&m.blocks==before);++groups;}
    {Memory m;m.Set(nodes+4,1);m.Set(nodes+16,-3);m.Set(nodes+20,-2);auto s=Run(m);
        assert(s.complete&&s.nodes.size()==2&&s.leaves.size()==2&&s.brushes.size()==2);
        M::Limits limits;limits.nodes=1;Refused(Run(m,limits));++groups;}
    {Memory m;M::Limits limits;limits.references=3;Refused(Run(m,limits));++groups;}
    {Memory m;for(unsigned i=0;i<6;++i)m.Set(sides+8*i,planes);Refused(Run(m));++groups;}
    {Memory m;unsigned rootReads=0;
        // A final resource check can observe a map with the same tables but
        // changed payload. Body validation must follow that resource read.
        m.onRead=[&](std::uintptr_t a){if(a==bsp&&++rootReads==3)m.Set(planes+12,11.f);};
        const auto s=Run(m);if(s.complete)std::fprintf(stderr,"final resource payload change accepted\n");Refused(s);++groups;}
    {Memory m;m.Set(planes,.6f);m.Set(planes+4,.8f);auto s=Run(m);assert(s.complete);
        M::G::V low,high;M::G::Bounds(s.brushes[0].piece,low,high);
        assert(std::fabs(high.x-30)<1e-5&&low.x==-10&&high.y==10&&low.y==-10
            &&s.brushes[0].metadata.faces[0].plane.normal.y==double(.8f));++groups;}
    {Memory m;m.blocks[sides].resize(7*8);m.blocks[planes].resize(7*20);
        m.Set(bsp+0x64,7u);m.Set(bsp+0x6c,7u);m.Set(bsp+0x7c,7u);m.Set(bsp+0x84,7u);
        m.Set<std::uint16_t>(brushes+4,7);m.Set<std::uint16_t>(sides+46,0);
        m.Set(sides+48,planes+120);m.Set<std::uint16_t>(sides+52,2);m.Set<std::uint16_t>(sides+54,1);
        m.Set(planes+120,.6f);m.Set(planes+124,.8f);m.Set(planes+132,14.f);
        auto s=Run(m);std::fprintf(stderr,"bevel fixture: %s faces=%zu planes=%zu vertices=%zu\n",s.reason,
            s.complete?s.brushes[0].metadata.faces.size():0,s.complete?s.brushes[0].piece.planes.size():0,
            s.complete?s.brushes[0].piece.vertices.size():0);assert(s.complete&&s.brushes[0].metadata.faces.size()==7
            &&s.brushes[0].metadata.faces[6].bevel&&s.brushes[0].piece.planes.size()==6
            &&s.brushes[0].piece.vertices.size()==8);++groups;}
    {Memory m;for(unsigned offset:{0x64u,0x70u,0xa8u,0xc0u})
        {m.Set(bsp+offset,0u);m.Set(bsp+offset+4,0u);m.Set(bsp+offset+8,0u);}
        m.Set<std::uint16_t>(leaves+26,0);m.Set<std::uint16_t>(leaves+40,0);m.Set<std::uint16_t>(leaves+42,0);
        m.Set(bsp+0x23c,0u);m.Set(bsp+0x248,1u);auto s=Run(m);
        assert(s.complete&&s.brushes.empty()&&s.leaves.size()==2);++groups;}
    {Memory m;m.Set<std::uint16_t>(sides+6,1);Refused(Run(m));++groups;}
    std::printf("PortalBrushModelSnapshot: %u behavior groups passed.\n",groups);
}
