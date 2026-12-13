#include "../src/Portal/PortalBrushModelQuery.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
namespace B=PortalBrushModelQuery;namespace M=B::M;namespace G=B::G;namespace Q=B::Q;namespace C=PortalConvexSweep;
static M::Brush Brush(unsigned id,G::V lo={-5,-7,-11},G::V hi={12,13,17},Q::Word contents=1,bool box=false)
{
    M::Brush b;b.metadata.complete=true;b.metadata.map=7;b.metadata.index=id;b.metadata.contents=contents;
    b.piece=G::Box(lo,hi,int(id));b.piece.contents=contents;
    for(unsigned i=0;i<6;++i){auto p=b.piece.planes[i];if(!box)p.source={int(id),int(6*id+i),int(6*id+i),-1,G::Cut::Original};
        PortalBrushMetadata::Face f;f.plane=p;f.index=std::uint16_t(i);f.surface={true,"face-"+std::to_string(id)+"-"+std::to_string(i),std::uint16_t(10+6*id+i),std::uint16_t(i),0};
        b.metadata.faces.push_back(f);b.piece.planes[i]=p;}return b;
}
static M::Snapshot Scene(bool box=false)
{M::Snapshot s;s.complete=true;s.map=7;s.modelIndex=2;s.headnode=-1;s.leaves={{0,0,{0}}};s.brushes={Brush(0,{-5,-7,-11},{12,13,17},1,box)};return s;}
static Q::Ray Ray(G::V start={-60,3,4},G::V delta={130,0,0},G::V half={},G::V offset={})
{Q::Ray r;double d=0,e=0;for(unsigned i=0;i<3;++i){r.start[i]=float(start[i]);r.delta[i]=float(delta[i]);r.extents[i]=float(half[i]);r.offset[i]=float(offset[i]);d+=double(r.delta[i])*r.delta[i];e+=double(r.extents[i])*r.extents[i];}r.swept=d!=0;r.isRay=e<1e-6;return r;}
static B::Model Prepare(M::Snapshot s)
{B::Model m;assert(B::Prepare(s,m));assert(m.Map()==7&&m.ModelIndex()==2);return m;}
static B::Result Run(const M::Snapshot& s,const Q::Ray& ray=Ray(),Q::Word mask=~0u,G::Pose pose={})
{auto model=Prepare(s);B::Result result;auto original=ray;assert(B::Query(model,pose,ray,mask,result));assert(!std::memcmp(&ray,&original,sizeof ray));return result;}
static bool Near(double a,double b){return std::fabs(a-b)<2e-6;}
static void State(const B::Result& r,double fraction,double left,bool start,bool all,Q::Word contents)
{if(!Near(r.trace.fraction,fraction)||!Near(r.trace.left,left))std::fprintf(stderr,"f=%g/%g left=%g/%g\n",r.trace.fraction,fraction,r.trace.left,left);
 assert(Near(r.trace.fraction,fraction)&&Near(r.trace.left,left)&&bool(r.trace.startsolid)==start&&bool(r.trace.allsolid)==all&&r.trace.contents==contents);}
static M::Snapshot Tree()
{auto s=Scene();s.headnode=0;s.nodes={{0,{{1,0,0},0},{-1,-2}}};s.leaves={{0,1,{}},{1,0,{0}}};return s;}
int main()
{
    unsigned groups=0;
    {auto r=Run(Scene());State(r,54.96875/130,0,false,false,1);assert(r.trace.normal[0]==-1&&r.trace.distance==5&&r.surface.name=="face-0-1"
        &&r.trace.surfaceProps==11&&r.trace.surfaceFlags==1&&!r.trace.surface&&!r.trace.entity&&r.contactBrush==0&&r.contentsBrush==0&&!r.generatedSurface);++groups;}
    {auto r=Run(Scene(),Ray({-60,3,4},{130,0,0},{2,3,4}));State(r,52.96875/130,0,false,false,1);++groups;}
    {State(Run(Scene(),Ray(),0),1,0,false,false,0);State(Run(Scene(),Ray(),0x80000000u),1,0,false,false,0);++groups;}
    {for(bool box:{false,true}){State(Run(Scene(box),Ray({2,3,4},{},{})),0,1,true,true,1);
        State(Run(Scene(box),Ray({100,3,4},{},{})),1,0,false,false,0);}++groups;}
    {State(Run(Scene(),Ray({2,3,4},{48,0,0})),1,9.96875/48,true,false,1);
        State(Run(Scene(true),Ray({2,3,4},{48,0,0})),1,10.03125/48,true,false,1);++groups;}
    {State(Run(Scene(),Ray({2,3,4},{1,0,0})),0,1,true,true,1);
        State(Run(Scene(true),Ray({2,3,4},{1,0,0})),0,0,true,true,1);++groups;}
    {auto r=Run(Scene(),Ray({13.999,2,1},{1,0,0},{2,3,4}));State(r,1,0,true,false,1);++groups;}
    {for(bool box:{false,true})State(Run(Scene(box),Ray({-60,16.001,1},{130,0,0},{2,3,4})),1,0,false,false,0);++groups;}
    {auto ray=Ray({12.00005,2,1},{.1,0,0},{.0001,.0001,.0001});assert(ray.isRay);auto r=Run(Scene(),ray);
        assert(r.trace.startsolid&&!r.trace.allsolid&&r.trace.fraction==1);ray.delta[0]=0;ray.swept=0;
        State(Run(Scene(),ray),0,1,true,true,1);++groups;}
    {auto ray=Ray({2,3,4},{48,0,0},{},{3,-2,5});auto r=Run(Scene(),ray);
        assert(Near(r.trace.start[0],5+48*r.trace.left)&&r.trace.start[1]==1&&r.trace.start[2]==9&&r.trace.end[0]==53);++groups;}
    {G::Pose p;p.angles={0,90,0};p.rotation=G::Rotation(p.angles);auto r=Run(Scene(),Ray({-40,0,0},{90,0,0},{2,3,4}),~0u,p);
        State(r,24.96875/90,0,false,false,1);assert(Near(r.trace.normal[0],-1)&&Near(r.trace.distance,13)&&r.surface.props==12);++groups;}
    {auto s=Scene();s.brushes.push_back(Brush(1));s.leaves[0].brushes={0,1,0};auto r=Run(s);
        assert(r.contactBrush==0&&r.brushTests==2);s.leaves[0].brushes={1,0,1};r=Run(s);assert(r.contactBrush==1&&r.brushTests==2);++groups;}
    {auto s=Scene();s.brushes.push_back(Brush(1,{23,-4,-6},{35,10,8},8));s.leaves[0].brushes={0,1};
        State(Run(s,Ray({2,3,4},{48,0,0}),9),20.96875/48,9.96875/48,true,false,8);
        s.brushes[1]=Brush(1,{10,-4,-6},{35,10,8},8);State(Run(s,Ray({2,3,4},{48,0,0}),9),1,32.96875/48,true,false,8);
        s.leaves[0].brushes={1,0};auto r=Run(s,Ray({2,3,4},{48,0,0}),9);State(r,1,9.96875/48,true,false,1);
        assert(r.surface.name=="**empty**"&&r.contactBrush==-1);s.leaves[0].brushes={0,1};
        State(Run(s,Ray({2,3,4},{48,0,0},{.1,.1,.1}),9),7.86875/48,10.06875/48,true,false,8);++groups;}
    {auto s=Scene();s.brushes[0].metadata.contents=s.brushes[0].piece.contents=0x80;s.brushes[0].metadata.faces[3].surface.flags=0x80;
        State(Run(s,Ray(),0x80),54.96875/130,0,false,false,0x80);State(Run(s,Ray(),0x2080),1,0,false,false,0);
        s.brushes[0].metadata.contents=s.brushes[0].piece.contents=0x81;
        State(Run(s,Ray(),0x2081),54.96875/130,0,false,false,0x81);State(Run(s,Ray(),0x2080),1,0,false,false,0);
        State(Run(s,Ray({2,3,4},{}),0x2080),0,1,true,true,0x81);++groups;}
    {auto s=Scene();s.brushes[0].metadata.contents=s.brushes[0].piece.contents=0x80000000u;
        State(Run(s,Ray(),0x80000000u),54.96875/130,0,false,false,0x80000000u);++groups;}
    {auto s=Scene();s.brushes[0].metadata.contents=s.brushes[0].piece.contents=0;State(Run(s),1,0,false,false,0);++groups;}
    {auto s=Tree();s.brushes.clear();s.leaves[1].brushes.clear();State(Run(s,Ray({40,3,4},{}),0),0,1,true,true,0);
        State(Run(s,Ray({-40,3,4},{}),0),1,0,false,false,0);State(Run(s,Ray({0,3,4},{}),0),1,0,false,false,0);++groups;}
    {auto s=Tree();s.leaves[0].contents=0;s.leaves[0].brushes={0};s.leaves[1].brushes={0};
        auto r=Run(s,Ray({0,40,0},{0,10,0}));State(r,1,0,false,false,0);assert(r.leafVisits==2&&r.brushTests==1);++groups;}
    {auto s=Tree();s.leaves[0].contents=0;s.leaves[0].brushes={0};s.leaves[1].brushes={1};
        s.brushes={Brush(0,{10,-7,-11},{20,13,17},1),Brush(1,{-20,-7,-11},{-10,13,17},8)};
        auto r=Run(s,Ray({-40,3,4},{80,0,0}),9);State(r,19.96875/80,0,false,false,8);assert(r.contactBrush==1&&r.brushTests==1);++groups;}
    {auto s=Scene();s.headnode=0;s.nodes={{0,{{1,0,0},0},{1,2}},{1,{{0,1,0},0},{-1,-2}},{2,{{0,0,1},0},{-3,-4}}};
        s.leaves={{0,0,{}},{1,0,{0}},{2,0,{1}},{3,0,{}}};s.brushes={Brush(0,{-1,-1,-1},{1,1,1},1),Brush(1,{-1,-1,-1},{1,1,1},8)};
        auto r=Run(s,Ray({0,0,0},{},{2,3,4}),9);State(r,0,1,true,true,1);assert(r.leafVisits==2);++groups;}
    {auto s=Scene();s.brushes[0].empty=true;s.brushes[0].metadata.faces.clear();s.brushes[0].piece={};s.brushes[0].piece.brush=0;
        State(Run(s),1,0,false,false,0);++groups;}
    {auto s=Scene();s.brushes[0].metadata.faces[1].surface.props=0xffff;auto r=Run(s);assert(r.trace.surfaceProps==0xffff);++groups;}
    {auto s=Scene();auto model=Prepare(s);s.brushes[0].metadata.faces[1].surface.name="changed";
        B::Result r;assert(B::Query(model,{},Ray(),1,r)&&r.surface.name=="face-0-1");s.complete=false;assert(!B::Prepare(s,model));
        assert(B::Query(model,{},Ray(),1,r)&&r.surface.name=="face-0-1");++groups;}
    {for(unsigned mode=0;mode<11;++mode){auto s=Tree();if(mode==0)s.complete=false;if(mode==1)s.map=0;if(mode==2)s.modelIndex=1;
        if(mode==3)s.headnode=10;if(mode==4)s.nodes[0].children[0]=0;if(mode==5)s.nodes[0].children[0]=INT32_MIN;
        if(mode==6)s.leaves.push_back(s.leaves[0]);if(mode==7)s.brushes.push_back(s.brushes[0]);if(mode==8)s.leaves[1].brushes={99};
        if(mode==9)s.leaves.push_back({9,0,{}});if(mode==10)s.nodes[0].plane.normal={};B::Model m;assert(!B::Prepare(s,m));}++groups;}
    {for(unsigned mode=0;mode<8;++mode){auto s=Scene();auto& b=s.brushes[0];if(mode==0)b.metadata.complete=false;if(mode==1)b.metadata.map=8;
        if(mode==2)b.metadata.faces[0].surface.complete=false;if(mode==3)b.metadata.faces[0].surface.name="";
        if(mode==4)b.metadata.faces[0].surface.props=0x8000;if(mode==5)b.metadata.faces[0].plane.source.brush=99;
        if(mode==6)b.metadata.faces[0].plane.source.boxFace=0;if(mode==7)b.metadata.faces[0].plane.normal={};
        B::Model m;assert(!B::Prepare(s,m));}++groups;}
    {auto s=Scene(true);s.brushes[0].metadata.faces[0].plane.source.boxFace=1;B::Model m;assert(!B::Prepare(s,m));++groups;}
    {auto s=Scene();s.brushes.clear();s.leaves[0].brushes.clear();auto model=Prepare(s);
        for(unsigned mode=0;mode<7;++mode){auto ray=Ray();G::Pose p;if(mode==0)ray.axis=1;if(mode==1)ray.extents[0]=-1;
            if(mode==2)ray.start[0]=std::numeric_limits<float>::quiet_NaN();if(mode==3)ray.swept=0;if(mode==4)ray.isRay=0;
            if(mode==5)p.rotation.row[0].x=2;if(mode==6)p.origin.x=std::numeric_limits<double>::infinity();
            B::Result r;r.trace.contents=123;r.surface.name="old";assert(!B::Query(model,p,ray,1,r)&&r.trace.contents==123&&r.surface.name=="old");}++groups;}
    {auto m=Prepare(Tree());for(unsigned mode=0;mode<4;++mode){B::Limits l;if(mode==0)l.work=1;if(mode==1)l.axes=1;
        if(mode==2)l.brushes=0;if(mode==3)l.work=2000000;B::Result r;r.trace.contents=123;
        assert(!B::Query(m,{},Ray(),1,r,l)&&r.trace.contents==123);}++groups;}
    {auto s=Scene();s.brushes.push_back(Brush(1));s.leaves[0].brushes={0,1};auto m=Prepare(s);B::Limits l;l.brushes=1;B::Result r;
        r.trace.contents=123;assert(!B::Query(m,{},Ray(),1,r,l)&&r.trace.contents==123);++groups;}
    {auto s=Scene();G::Pose p;p.angles={17,31,22};p.rotation=G::Rotation(p.angles);unsigned generated=0;
        auto m=Prepare(s);for(int a=-3;a<=3;++a)for(int b=-3;b<=3;++b){B::Result r;
            assert(B::Query(m,p,Ray({-40,double(7*a),double(7*b)},{90,0,0},{3,5,7}),1,r));
            if(r.generatedSurface){assert(r.contact.kind!=C::Kind::Face&&r.surface.name=="face-0-0"&&r.contactBrush==0);++generated;}}
        assert(generated>0);std::printf("Generated-axis material controls=%u\n",generated);++groups;}
    {G::Pose p;p.angles={17,31,22};p.rotation=G::Rotation(p.angles);
        auto a=G::Apply(p.rotation,{32.001,33.0003,37}),d=G::Apply(p.rotation,{-40,-40,-40});
        auto r=Run(Scene(),Ray(a,d),1,p);const auto n=G::Apply(p.rotation,{1,0,0});
        assert(!r.generatedSurface&&r.contact.kind==C::Kind::Face&&r.surface.props==10);
        assert(Near(r.trace.fraction,19.96975/40)&&Near(r.trace.normal[0],n.x)&&Near(r.trace.normal[1],n.y)&&Near(r.trace.normal[2],n.z));++groups;}
    std::printf("PortalBrushModelQuery: %u behavior groups passed.\n",groups);
}
