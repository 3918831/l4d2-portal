#include "../src/Portal/PortalBrushMetadata.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
namespace M=PortalBrushMetadata;
namespace H=M::G;
namespace Q=M::Q;
namespace S=M::S;
struct Memory:PortalBsp::IMemoryReader
{
    std::vector<unsigned char> bytes=std::vector<unsigned char>(0x9000);
    mutable unsigned reads=0,changedReads=0;
    unsigned change=0,deny=0,readDeny=0;
    bool IsReadableRange(std::uintptr_t a,std::size_t n)const override
    {return a>=0x1000&&a-0x1000<=bytes.size()&&n<=bytes.size()-(a-0x1000)&&(!deny||a+n<=deny||a>deny);}
    bool Read(std::uintptr_t a,void* p,std::size_t n)const override
    {++reads;if(a==readDeny||!IsReadableRange(a,n))return false;std::memcpy(p,bytes.data()+a-0x1000,n);
        if(a==change&&++changedReads==2)static_cast<unsigned char*>(p)[0]^=1;return true;}
    template<class T>void Put(unsigned a,T v){std::memcpy(bytes.data()+a-0x1000,&v,sizeof v);}
    void Text(unsigned a,const char* s){std::memcpy(bytes.data()+a-0x1000,s,std::strlen(s)+1);}
    Memory()
    {
        for(auto h:{0x1064u,0x1070u,0x107cu,0x10c0u}){Put(h,6u);Put(h+8,6u);}
        Put(0x1068,0x4000u);Put(0x1074,0x3000u);Put(0x1080,0x5000u);Put(0x10c4,0x2000u);
        Put(0x123c,6u);Put(0x1240,0x7000u);Put(0x1244,0x6000u);Put(0x1248,7u);
        Put(0x2000,1u);Put<std::uint16_t>(0x2004,0xffff);Put<std::uint16_t>(0x2006,0);
        for(unsigned i=0;i<3;++i){Put(0x3000+4*i,-10.f);Put(0x3010+4*i,10.f);}
        for(unsigned i=0;i<6;++i)
        {
            Put<std::uint16_t>(0x3020+2*i,std::uint16_t(i));
            Put(0x4000+8*i,0x5000+20*i);Put<std::uint16_t>(0x4004+8*i,std::uint16_t(i));
            Put<std::uint16_t>(0x4006+8*i,i==1?1:0);
            for(unsigned a=0;a<3;++a)Put(0x5000+20*i+4*a,a==i/2?(i%2?-1.f:1.f):0.f);
            Put(0x500c+20*i,10.f);
        }
        for(unsigned i=0;i<7;++i){Put(0x6000+8*i,0x7000+32*i);
            Put<std::uint16_t>(0x6004+8*i,std::uint16_t(10+i));Put<std::uint16_t>(0x6006+8*i,std::uint16_t(0x100+i));
            Text(0x7000+32*i,i==6?"noclimb":"face");}
    }
};
struct Fixture
{
    Memory memory;
    M::Map snapshot;
    Q::GeometrySnapshot geometry;
    H::Piece piece=H::Box({-10,-10,-10},{10,10,10},0);
    Fixture(bool box=true)
    {
        snapshot.ready=true;snapshot.base=0x1000;snapshot.generation=5;
        geometry.brush=0;geometry.contents=1;geometry.firstSide=0;geometry.box=box;
        if(!box)memory.Put<std::uint16_t>(0x2004,6);
        for(unsigned i=0;i<6;++i){const auto& p=piece.planes[i];
            geometry.planes.push_back({{float(p.normal.x),float(p.normal.y),float(p.normal.z)},float(p.distance)});
            geometry.planeIndices.push_back(box?-1:int(i));geometry.sideIndices.push_back(box?-1:int(i));
            if(!box)piece.planes[i].source={0,int(i),int(i),-1,H::Cut::Original};}
    }
    M::Brush Read(){return M::Read(memory,snapshot,geometry,[]{return true;});}
};
int main()
{
    unsigned groups=0;
    {Fixture f;const auto b=f.Read();assert(b.complete&&b.map==5&&b.contents==1&&b.faces.size()==6);
     const unsigned indices[]={3,0,4,1,5,2};for(unsigned i=0;i<6;++i){assert(b.faces[i].index==indices[i]);
        assert(b.faces[i].surface.props==10+indices[i]&&b.faces[i].surface.flags==0x100+indices[i]);
        assert(b.faces[i].plane.source.boxFace==int(i)&&!b.faces[i].bevel);}++groups;}
    {Fixture f(false);auto b=f.Read();assert(b.complete&&b.faces[1].bevel&&b.faces[5].plane.source.side==5);
     for(unsigned i=0;i<6;++i)assert(b.faces[i].index==i&&b.faces[i].surface.props==10+i);++groups;}
    {Fixture f;f.memory.Put<std::uint16_t>(0x3026,6);auto b=f.Read();assert(b.complete&&b.faces[0].surface.name=="noclimb");
     f.memory.Put<std::uint16_t>(0x3026,0xffff);b=f.Read();assert(b.complete&&b.faces[0].surface.name=="**empty**"&&b.faces[0].surface.props==0);++groups;}
    {for(auto a:{0x123cu,0x1248u}){Fixture f;f.memory.Put(a,0u);assert(!f.Read().complete);}
     Fixture f;f.memory.Put<std::uint16_t>(0x3020,7);assert(!f.Read().complete);
     f=Fixture{};f.memory.Put<std::uint16_t>(0x6004,0xfffe);assert(!f.Read().complete);
     f=Fixture{};f.memory.Put(0x123c,2049u);f.memory.Put(0x1248,2050u);assert(!f.Read().complete);++groups;}
    {Fixture f;f.memory.Put(0x6000,0xfffffffeu);assert(!f.Read().complete);
     f=Fixture{};for(unsigned i=0;i<129;++i)f.memory.Put<unsigned char>(0x7000+i,'x');assert(!f.Read().complete);
     f=Fixture{};f.memory.deny=0x6002;assert(!f.Read().complete);++groups;}
    {for(unsigned address:{0x123cu,0x10c0u,0x2000u,0x3000u,0x6000u,0x7000u})
     {Fixture f;f.memory.change=address;assert(!f.Read().complete);}
     Fixture f(false);f.memory.change=0x4000;assert(!f.Read().complete);
     f=Fixture(false);f.memory.change=0x5000;assert(!f.Read().complete);++groups;}
    {Fixture f;f.snapshot.ready=false;assert(!f.Read().complete&&f.memory.reads==0);
     f=Fixture{};unsigned checks=0;assert(!M::Read(f.memory,f.snapshot,f.geometry,[&]{return ++checks<2;}).complete);
     assert(!M::Read(f.memory,f.snapshot,f.geometry,{}).complete);++groups;}
    {Fixture f;f.geometry.contents=2;assert(!f.Read().complete);
     f=Fixture{};f.geometry.planes[0].distance+=1;assert(!f.Read().complete);
     f=Fixture(false);f.geometry.planeIndices[0]=1;assert(!f.Read().complete);
     f=Fixture(false);f.memory.Put(0x4000,0x5001u);assert(!f.Read().complete);++groups;}
    Fixture f;const auto brush=f.Read();S::Item item;item.kind=S::Kind::Brush;
    assert(M::Bind(brush,{f.piece},nullptr,item));
    {Fixture bad;bad.memory.Put<std::uint16_t>(0x601c,0xfffe);M::ReadDiagnostics d;
     const auto r=M::Read(bad.memory,bad.snapshot,bad.geometry,[]{return true;},&d);
     assert(!r.complete&&r.faces.empty()&&d.face==0&&d.index==3&&d.address==0x6018);
     assert(d.surfaceRead&&d.nameRead&&d.props==0xfffe&&d.flags==0x103&&d.name=="face"&&d.nameAddress==0x7060);
     assert(!std::strcmp(r.reason,"surface-props-invalid"));++groups;}
    {Fixture bad;M::ReadDiagnostics d;bad.memory.Put<std::uint16_t>(0x3026,7);
     auto r=M::Read(bad.memory,bad.snapshot,bad.geometry,[]{return true;},&d);
     assert(!r.complete&&d.index==7&&!d.surfaceRead&&!std::strcmp(r.reason,"surface-index-out-of-range"));
     bad=Fixture{};bad.memory.readDeny=0x6018;r=M::Read(bad.memory,bad.snapshot,bad.geometry,[]{return true;},&d);
     assert(!r.complete&&!d.surfaceRead&&!std::strcmp(r.reason,"surface-unreadable"));
     bad=Fixture{};bad.memory.Put(0x6018,0xfffffffeu);r=M::Read(bad.memory,bad.snapshot,bad.geometry,[]{return true;},&d);
     assert(!r.complete&&d.surfaceRead&&!d.nameRead&&!std::strcmp(r.reason,"surface-name-unavailable"));
     r=M::Read(bad.memory,bad.snapshot,bad.geometry,[]{return false;},&d);
     assert(!r.complete&&d.face==UINT32_MAX&&!d.surfaceRead&&d.name.empty());++groups;}
    // Retail CMod_LoadTextures preserves GetSurfaceIndex's -1 for an unknown
    // material property. Keep its bits through source and generated faces.
    {for(bool box:{true,false}){Fixture missing(box);const unsigned surface=box?3:0;
        missing.memory.Put<std::uint16_t>(0x6004+8*surface,0xffff);
        missing.memory.Text(0x7000+32*surface,"STONE/STONE_EXT_04");
        const auto read=missing.Read();assert(read.complete&&read.faces[0].surface.props==0xffff);
        S::Item bound;bound.kind=S::Kind::Brush;assert(M::Bind(read,{missing.piece},nullptr,bound));
        assert(M::ValidBinding({missing.piece},bound,5));
        H::Piece cut;assert(H::Clip(missing.piece,{{{1,0,0},0,{-1,-1,-1,-1,H::Cut::WorldFront}}},cut)==H::Result::Ok);
        assert(M::Bind(read,{cut},&read.faces[0].surface,bound));
        assert(M::ValidBinding({cut},bound,5));}++groups;}
    {assert(item.contentsKnown&&item.contents==1&&item.surfaceMap==5&&item.faces.size()==1);
     assert(M::ValidBinding({f.piece},item,5)&&!M::ValidBinding({f.piece},item,6));
     auto bad=item;bad.faces[0].pop_back();assert(!M::ValidBinding({f.piece},bad,5));++groups;}
    {H::Piece cut;assert(H::Clip(f.piece,{{{1,0,0},0,{-1,-1,-1,-1,H::Cut::WorldFront}}},cut)==H::Result::Ok);
     auto bound=item;assert(!M::Bind(brush,{cut},nullptr,bound)&&bound.faces[0].size()==6);
     const S::Surface generated{true,"cut",42,7,0};assert(M::Bind(brush,{cut},&generated,bound));
     bool found=false;for(unsigned i=0;i<cut.planes.size();++i)if(cut.planes[i].source.cut!=H::Cut::Original)
        {found=true;assert(bound.surfaces[bound.faces[0][i].surface].props==42);}assert(found);++groups;}
    {auto p=f.piece;p.planes[0].source.brush=9;assert(!M::Bind(brush,{p},nullptr,item));
     p=f.piece;p.planes[0].distance+=1;assert(!M::Bind(brush,{p},nullptr,item));
     auto b=brush;b.complete=false;assert(!M::Bind(b,{f.piece},nullptr,item));++groups;}
    Q::Ray ray;ray.start[0]=30;ray.delta[0]=-40;ray.extents[0]=2;ray.extents[1]=3;ray.extents[2]=4;ray.offset[0]=-3;ray.swept=1;
    Q::Trace hit;hit.fraction=.45f;hit.normal[0]=1;hit.distance=10;
    {auto t=hit;t.distance=12.03125f;t.planeMeta=0xdeadbeef;const auto before=t;
     assert(M::ResolveTrace({f.piece},item,ray,{},t)!=UINT32_MAX);
     assert(t.distance==10&&t.planeMeta==0&&t.fraction==before.fraction&&t.end[0]==before.end[0]);++groups;}
    {for(unsigned axis=0;axis<3;++axis)for(int sign:{-1,1})
     {auto r=ray;r.start[0]=r.delta[0]=0;r.start[axis]=float(sign*30);r.delta[axis]=float(-sign*40);
      auto t=hit;t.normal[0]=0;t.normal[axis]=float(sign);t.fraction=(30.f-10-r.extents[axis]) / 40.f;
      assert(M::ResolveTrace({f.piece},item,r,{},t)!=UINT32_MAX);
      assert(t.distance==10&&t.planeMeta==(axis|(sign<0?(1u<<axis)<<8:0)));}++groups;}
    {H::Pose pose;pose.origin={100,200,10};pose.rotation.row[0]={0,-1,0};pose.rotation.row[1]={1,0,0};pose.rotation.row[2]={0,0,1};
     auto r=ray;r.start[0]=100;r.start[1]=230;r.start[2]=10;r.delta[0]=0;r.delta[1]=-40;
     auto t=hit;t.fraction=.425f;t.normal[0]=0;t.normal[1]=1;t.distance=213.03125f;
     assert(M::ResolveTrace({f.piece},item,r,pose,t)!=UINT32_MAX&&t.distance==210&&t.planeMeta==1);++groups;}
    {auto pair=item;pair.faces.push_back(pair.faces[0]);auto other=f.piece;other.planes[0].distance+=.05;
     auto t=hit;const auto before=t;
     assert(M::Resolve({f.piece,other},pair,ray,{},t)!=UINT32_MAX);
     assert(M::ResolveTrace({f.piece,other},pair,ray,{},t)==UINT32_MAX&&!std::memcmp(&t,&before,sizeof t));
     assert(M::ResolveTrace({f.piece,f.piece},pair,ray,{},t)!=UINT32_MAX);
     t=hit;t.startsolid=1;const auto overlap=t;
     assert(M::ResolveTrace({f.piece},item,ray,{},t)==UINT32_MAX&&!std::memcmp(&t,&overlap,sizeof t));++groups;}
    {H::Pose pose;pose.angles={0,45,0};pose.rotation=H::Rotation(pose.angles);
     auto r=ray;const auto n=H::Apply(pose.rotation,{1,0,0});const double support=std::fabs(n.x)*r.extents[0]+std::fabs(n.y)*r.extents[1];
     r.start[0]=float(30*n.x);r.start[1]=float(30*n.y);r.delta[0]=float(-40*n.x);r.delta[1]=float(-40*n.y);
     auto t=hit;t.normal[0]=float(n.x);t.normal[1]=float(n.y);t.fraction=float((30-10-support)/40);
     assert(M::ResolveTrace({f.piece},item,r,pose,t)!=UINT32_MAX&&t.distance==10&&t.planeMeta==3);++groups;}
    {const auto surface=M::Resolve({f.piece},item,ray,{},hit);assert(surface<item.surfaces.size()&&item.surfaces[surface].props==13);
     auto overlap=hit;overlap.startsolid=1;assert(M::Resolve({f.piece},item,ray,{},overlap)==UINT32_MAX);
     auto edge=hit;edge.normal[0]=.70710678f;edge.normal[1]=.70710678f;assert(M::Resolve({f.piece},item,ray,{},edge)==UINT32_MAX);++groups;}
    {H::Pose pose;pose.angles={0,90,0};pose.rotation=H::Rotation(pose.angles);pose.origin={100,200,10};
     auto rotated=ray;rotated.start[0]=100;rotated.start[1]=230;rotated.start[2]=10;rotated.delta[0]=0;rotated.delta[1]=-40;
     auto t=hit;t.fraction=.425f;t.normal[0]=0;t.normal[1]=1;t.distance=210;
     auto index=M::Resolve({f.piece},item,rotated,pose,t);assert(index<item.surfaces.size()&&item.surfaces[index].props==13);++groups;}
    {auto pair=item;pair.faces.push_back(pair.faces[0]);assert(M::Resolve({f.piece,f.piece},pair,ray,{},hit)!=UINT32_MAX);
     pair.faces[1][0].surface=pair.faces[0][1].surface;assert(M::Resolve({f.piece,f.piece},pair,ray,{},hit)==UINT32_MAX);++groups;}
    {Fixture ordinary(false);auto b=ordinary.Read();S::Item bound;assert(M::Bind(b,{ordinary.piece},nullptr,bound));
     ray.start[0]=-30;ray.delta[0]=40;ray.extents[0]=ray.extents[1]=ray.extents[2]=0;ray.isRay=1;
     hit.fraction=.5f;hit.normal[0]=-1;assert(M::Resolve({ordinary.piece},bound,ray,{},hit)==UINT32_MAX);
     ray.isRay=0;ray.extents[0]=2;hit.fraction=.45f;assert(M::Resolve({ordinary.piece},bound,ray,{},hit)!=UINT32_MAX);++groups;}
    {assert(M::CenterSegmentMayIntersect({f.piece},ray,{}));auto clear=ray;clear.start[1]=100;
     assert(!M::CenterSegmentMayIntersect({f.piece},clear,{}));clear=ray;clear.delta[0]=-40;assert(!M::CenterSegmentMayIntersect({f.piece},clear,{}));
     clear={};assert(M::CenterSegmentMayIntersect({f.piece},clear,{}));++groups;}
    std::printf("PortalBrushMetadata: %u behavior groups passed\n",groups);
}
