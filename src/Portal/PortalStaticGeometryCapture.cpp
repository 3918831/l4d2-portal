#include "PortalStaticGeometryCapture.h"
#include <cmath>
#include <cstring>
#include <limits>
namespace PortalStaticGeometryCapture
{
    namespace S=PortalStaticGeometry;
    namespace G=PortalGroupGeometry;
    namespace
    {
        // engine-boundaries.json / engine-boundaries-2.json: frozen PE32 engine.
        struct Tree
        {
            std::uint32_t vtable;float mins[3];std::uint32_t counter;float maxs[3];
            std::uint32_t contents,cache;int power;std::uint32_t flags;
            unsigned char opaque[0x3c];std::int16_t surface,surfaceBack;
            std::uint32_t vertices,capacity;int vertexCount;std::uint32_t grow,triangles;
        };
        struct Tri { std::uint16_t indices[3],flags;unsigned char opaque[16]; };
        struct Point { float x,y,z; };
        static_assert(sizeof(Tree)==0x84 && offsetof(Tree,vertices)==0x70
            && offsetof(Tree,triangles)==0x80 && sizeof(Tri)==24,"verified displacement fields");
        bool Valid(const S::Box& b)
        {
            for(unsigned i=0;i<3;++i)if(!std::isfinite(b.mins[i]) || !std::isfinite(b.maxs[i])
                || std::fabs(b.mins[i])>=1e6 || std::fabs(b.maxs[i])>=1e6 || b.mins[i]>b.maxs[i])return false;
            return true;
        }
        template<class T>bool Read(const PortalBsp::IMemoryReader& memory,std::uintptr_t address,T& out)
        {return memory.IsReadableRange(address,sizeof(out)) && memory.Read(address,&out,sizeof(out));}
        bool Span(const PortalBsp::IMemoryReader& memory,std::uintptr_t address,void* out,std::size_t bytes)
        {return address && bytes && address<=UINT32_MAX-bytes && memory.IsReadableRange(address,bytes) && memory.Read(address,out,bytes);}
    }
    Displacements CaptureDisplacements(const PortalBsp::IMemoryReader& memory,
        std::uintptr_t engine,const S::Box& box,std::size_t limit)
    {
        Displacements result;
        auto fail=[&](const char* reason){result.complete=false;result.reason=reason;result.triangles.clear();return result;};
        if(!engine || engine>UINT32_MAX-0x73f000 || !Valid(box))return fail("invalid-input");
        int count=0;std::uint32_t base=0;
        if(!Read(memory,engine+0x688768,count) || !Read(memory,engine+0x68876c,base)
            || count<0 || count>65536 || (count && (!base || base>UINT32_MAX-std::size_t(count)*0xf4)))return fail("displacement-inventory");
        result.available=unsigned(count);
        for(int index=0;index<count;++index)
        {
            const auto at=base+index*0xf4;Tree tree{};
            if(!Read(memory,at,tree) || tree.vtable!=engine+0x384ab8)return fail("displacement-header");
            const S::Box bounds{{tree.mins[0],tree.mins[1],tree.mins[2]},{tree.maxs[0],tree.maxs[1],tree.maxs[2]}};
            if(!Valid(bounds))return fail("displacement-bounds");
            bool outside=false;for(unsigned axis=0;axis<3;++axis)outside|=bounds.mins[axis]>box.maxs[axis] || bounds.maxs[axis]<box.mins[axis];
            if(outside)continue;
            ++result.visited;
            if(tree.power<2 || tree.power>4 || tree.vertexCount!=((1<<tree.power)+1)*((1<<tree.power)+1))return fail("displacement-shape");
            const unsigned triangles=2*(1<<(tree.power*2));
            std::vector<Point> points(tree.vertexCount);std::vector<Tri> mesh(triangles);
            if(!Span(memory,tree.vertices,points.data(),points.size()*sizeof(Point))
                || !Span(memory,tree.triangles,mesh.data(),mesh.size()*sizeof(Tri)))return fail("displacement-mesh-read");
            for(unsigned i=0;i<triangles;++i)
            {
                S::Triangle triangle;triangle.source=unsigned(index);triangle.primitive=i;
                triangle.contents=tree.contents;triangle.surface=tree.surface;triangle.surfaceBack=tree.surfaceBack;
                triangle.flags=tree.flags;triangle.triangleFlags=mesh[i].flags;
                for(unsigned j=0;j<3;++j)
                {
                    const unsigned vertex=mesh[i].indices[j]&0x1ff;
                    if(vertex>=points.size())return fail("displacement-index");
                    const auto& p=points[vertex];triangle.points[j]={p.x,p.y,p.z};
                }
                const auto intersection=S::Intersects(triangle,box);
                if(intersection==S::Intersection::Unavailable)return fail("displacement-triangle");
                if(intersection==S::Intersection::Overlaps)
                {
                    if(result.triangles.size()>=limit)return fail("triangle-budget");
                    result.triangles.push_back(triangle);
                }
            }
            Tree after{};
            if(!Read(memory,at,after) || std::memcmp(&tree,&after,sizeof(tree)))return fail("displacement-source-changed");
        }
        int afterCount=0;std::uint32_t afterBase=0;
        if(!Read(memory,engine+0x688768,afterCount) || !Read(memory,engine+0x68876c,afterBase)
            || afterCount!=count || afterBase!=base)return fail("displacement-generation-changed");
        result.complete=true;result.reason="complete";return result;
    }
    SingleProp CaptureProp(const PortalBsp::IMemoryReader& memory,std::uintptr_t engine,unsigned index)
    {
        SingleProp result;
        auto fail=[&](const char* why){result.reason=why;return result;};
        if(!engine||engine>UINT32_MAX-0x73f000)return fail("invalid-input");
        const auto manager=engine+0x4333bc;
        std::uint32_t table=0,base=0;int count=0;
        if(!Read(memory,manager,table)||table!=engine+0x396f4c
            ||!Read(memory,manager+0x1c,base)||!Read(memory,manager+0x28,count)
            ||count<=0||count>65536||index>=unsigned(count)||!base
            ||base>UINT32_MAX-std::size_t(count)*0xd8)return fail("prop-inventory-or-index");
        const auto handle=base+std::uintptr_t(index)*0xd8,object=handle+8;
        struct Fields
        {
            std::uint32_t table=0,model=0;std::uint8_t solid=0;
            float mins[3]{},maxs[3]{},transform[12]{};
        } before,after;
        auto read=[&](Fields& f){return Read(memory,object,f.table)&&f.table==engine+0x396b44
            &&Read(memory,object+0x31,f.solid)&&f.solid
            &&Read(memory,object+0x20,f.model)&&f.model
            &&Read(memory,object+0x98,f.mins)&&Read(memory,object+0xa4,f.maxs)
            &&Read(memory,object+0x64,f.transform);};
        if(!read(before))return fail("prop-fields");
        Prop value;value.index=index;value.solid=before.solid;value.model=before.model;
        value.handleObject=std::uint32_t(handle);
        value.bounds={{before.mins[0],before.mins[1],before.mins[2]},{before.maxs[0],before.maxs[1],before.maxs[2]}};
        if(!Valid(value.bounds))return fail("prop-bounds");
        for(unsigned row=0;row<3;++row)
        {
            for(unsigned col=0;col<4;++col)if(!std::isfinite(before.transform[row*4+col])
                ||std::fabs(before.transform[row*4+col])>=1e6)return fail("prop-transform-value");
            value.rotation.row[row]={before.transform[row*4],before.transform[row*4+1],before.transform[row*4+2]};
            value.origin[row]=before.transform[row*4+3];
        }
        std::uint32_t tableAfter=0,baseAfter=0;int countAfter=0;
        if(!read(after)||before.table!=after.table||before.solid!=after.solid||before.model!=after.model
            ||std::memcmp(before.mins,after.mins,sizeof(before.mins))
            ||std::memcmp(before.maxs,after.maxs,sizeof(before.maxs))
            ||std::memcmp(before.transform,after.transform,sizeof(before.transform))
            ||!Read(memory,manager,tableAfter)||tableAfter!=table
            ||!Read(memory,manager+0x1c,baseAfter)||baseAfter!=base
            ||!Read(memory,manager+0x28,countAfter)||countAfter!=count)return fail("prop-read-changed");
        result.complete=true;result.reason="complete";result.value=value;return result;
    }
    Props CaptureProps(const PortalBsp::IMemoryReader& memory,std::uintptr_t engine,const S::Box& box,std::size_t limit)
    {
        Props result;auto fail=[&](const char* reason){result.complete=false;result.reason=reason;result.values.clear();return result;};
        if(!engine || engine>UINT32_MAX-0x73f000 || !Valid(box))return fail("invalid-input");
        const auto manager=engine+0x4333bc;std::uint32_t vtable=0,base=0;int count=0;
        if(!Read(memory,manager,vtable) || vtable!=engine+0x396f4c || !Read(memory,manager+0x1c,base)
            || !Read(memory,manager+0x28,count) || count<0 || count>65536
            || (count && (!base || base>UINT32_MAX-std::size_t(count)*0xd8)))return fail("prop-inventory");
        result.available=unsigned(count);
        for(int index=0;index<count;++index)
        {
            const auto handle=base+index*0xd8,object=handle+8;std::uint8_t solid=0;float mins[3]{},maxs[3]{},transform[12]{};
            if(!Read(memory,object,vtable) || vtable!=engine+0x396b44 || !Read(memory,object+0x31,solid))return fail("prop-header");
            if(solid==0)continue;
            if(!Read(memory,object+0x98,mins) || !Read(memory,object+0xa4,maxs))return fail("prop-bounds-read");
            Prop p;p.index=unsigned(index);p.solid=solid;p.handleObject=handle;p.bounds={{mins[0],mins[1],mins[2]},{maxs[0],maxs[1],maxs[2]}};
            if(!Valid(p.bounds))return fail("prop-bounds");
            bool outside=false;for(unsigned axis=0;axis<3;++axis)outside|=p.bounds.mins[axis]>box.maxs[axis] || p.bounds.maxs[axis]<box.mins[axis];
            if(outside)continue;
            if(result.values.size()>=limit)return fail("prop-budget");
            if(!Read(memory,object+0x20,p.model) || !p.model || !Read(memory,object+0x64,transform))return fail("prop-model-transform");
            for(unsigned row=0;row<3;++row)
            {
                for(unsigned col=0;col<4;++col)if(!std::isfinite(transform[row*4+col]) || std::fabs(transform[row*4+col])>=1e6)return fail("prop-transform-value");
                p.rotation.row[row]={transform[row*4],transform[row*4+1],transform[row*4+2]};p.origin[row]=transform[row*4+3];
            }
            result.values.push_back(p);
        }
        std::uint32_t afterBase=0;int afterCount=0;
        if(!Read(memory,manager+0x1c,afterBase) || !Read(memory,manager+0x28,afterCount)
            || afterBase!=base || afterCount!=count)return fail("prop-generation-changed");
        result.complete=true;result.reason="complete";return result;
    }
}
