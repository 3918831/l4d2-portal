#include "PortalStaticNative.h"
#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cmath>
namespace PortalStaticNative
{
    namespace G=PortalGroupGeometry;namespace N=PortalGroupNative;
    namespace
    {
        struct Poly
        {
            std::uintptr_t vtable;G::Vertex* vertices;G::Line* lines;G::Ref* refs;G::Polygon* polygons;
            std::uint16_t nv,nl,nr,np;
        };
        static_assert(sizeof(Poly)==28 && offsetof(Poly,nv)==20,"frozen polyhedron output");
        bool Convexes(Extractor& e,void* model,void** out,int capacity,int& count)
        {
            using Call=int(__thiscall*)(void*,void*,void**,int);
            __try{count=reinterpret_cast<Call>(e.base+0x83280)(e.api,model,out,capacity);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Convert(Extractor& e,void* convex)
        {
            using Call=void*(__thiscall*)(void*,void*,bool);
            __try{e.retained=reinterpret_cast<Call>(e.base+0x81de0)(e.api,convex,false);return e.retained!=nullptr;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Release(Extractor& e)
        {
            // AllocByNew scalar deleting destructor (vtable slot 0), flag 1.
            // Same host allocator and verified vtable as the returned object.
            using Call=void*(__thiscall*)(void*,unsigned);
            __try{reinterpret_cast<Call>(e.base+0x12c080)(e.retained,1);e.retained=nullptr;return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool BoundedConvex(void* convex)
        {
            std::int16_t count=0;const auto p=reinterpret_cast<std::uintptr_t>(convex);
            if(!p || p>UINT32_MAX-(16+512*16))return false;
            if(!N::Copy(reinterpret_cast<void*>(p+12),&count,2) || count<4 || count>512)return false;
            // The native converter allocates vertexCount squared scratch bytes
            // on the game stack. Refuse oversized inputs before that call.
            for(int i=0;i<count;++i)for(unsigned j=0;j<3;++j)
            {std::uint16_t index=0;if(!N::Copy(reinterpret_cast<void*>(p+20+i*16+j*4),&index,2) || index>=256)return false;}
            return true;
        }
        template<class T>bool Array(const T* source,unsigned count,std::vector<T>& output)
        {output.resize(count);return count && N::Copy(source,output.data(),unsigned(count*sizeof(T)));}
        bool Finite(G::V v){for(unsigned i=0;i<3;++i)if(!std::isfinite(v[i]) || std::fabs(v[i])>=1e6)return false;return true;}
        bool CopyPoly(const Poly& poly,G::Piece& piece)
        {
            piece.contents=0; // Geometry extraction does not infer studio contents.
            if(poly.nv<4 || poly.nv>256 || poly.np<4 || poly.np>512 || poly.nl>1536 || poly.nr>3072)return false;
            if(!Array(poly.vertices,poly.nv,piece.vertices) || !Array(poly.lines,poly.nl,piece.lines)
                || !Array(poly.refs,poly.nr,piece.refs) || !Array(poly.polygons,poly.np,piece.polygons))return false;
            for(const auto& v:piece.vertices){G::V p{v.x,v.y,v.z};if(!Finite(p))return false;piece.points.push_back(p);}
            for(const auto& line:piece.lines)if(line.ends[0]>=poly.nv || line.ends[1]>=poly.nv)return false;
            for(const auto& ref:piece.refs)if(ref.line>=poly.nl || ref.end>1)return false;
            for(const auto& face:piece.polygons)
            {
                if(face.count<3 || unsigned(face.first)+face.count>poly.nr)return false;
                const auto& ref=piece.refs[face.first];const auto p=piece.points[piece.lines[ref.line].ends[ref.end]];
                G::V n{face.normal.x,face.normal.y,face.normal.z};if(!Finite(n) || std::fabs(G::Dot(n,n)-1)>1e-3)return false;
                const double distance=G::Dot(n,p);
                for(auto point:piece.points)if(G::Dot(n,point)-distance>1e-3)return false;
                piece.planes.push_back({n,distance,{}});
            }
            return true;
        }
    }
    bool Extractor::Bind(void* value,std::uintptr_t address)
    {
        if(poisoned || retained || !address)return false;std::uintptr_t table=0;
        if(!N::Copy(value,&table,4))return false;
        for(const auto& entry:std::array<std::array<unsigned,2>,2>{{{30,0x83280},{55,0x81de0}}})
        {std::uintptr_t function=0;if(!N::Copy(reinterpret_cast<void*>(table+entry[0]*4),&function,4) || function!=address+entry[1])return false;}
        api=value;base=address;reason="ready";return true;
    }
    namespace
    {
        struct ConvexMetadata {std::uint32_t data=0;std::uint8_t flags=0;};
        bool GameDataBoundary(const Extractor& e)
        {
            std::uintptr_t table=0;if(!e.base || !N::Copy(e.api,&table,4))return false;
            for(const auto& entry:std::array<std::array<unsigned,2>,3>{{{5,0x813d0},{30,0x83280},{55,0x81de0}}})
            {std::uintptr_t fn=0;if(!N::Copy(reinterpret_cast<void*>(table+entry[0]*4),&fn,4) || fn!=e.base+entry[1])return false;}
            return true;
        }
        bool Metadata(void* convex,ConvexMetadata& out)
        {
            const auto p=reinterpret_cast<std::uintptr_t>(convex);
            if(!p || p>UINT32_MAX-8)return false;
            // Frozen SetConvexGameData RVA813d0 writes +4 only when (+8 & 3)
            // is zero. Controlled native callbacks independently verify that
            // this copied word belongs to the SAME exported convex geometry.
            return N::Copy(reinterpret_cast<void*>(p+4),&out.data,4)
                && N::Copy(reinterpret_cast<void*>(p+8),&out.flags,1) && !(out.flags&3);
        }
        bool SameMetadata(void* convex,const ConvexMetadata& before)
        {ConvexMetadata after;return Metadata(convex,after) && after.data==before.data && after.flags==before.flags;}
        bool CopyValues(Extractor& e,void* collide,std::vector<G::Piece>& output,
            std::vector<std::uint32_t>* gameData,unsigned maxPieces)
        {
        if(e.poisoned || e.retained || !e.api || !collide){e.reason="extractor-unavailable";return false;}
        if(!maxPieces || maxPieces>1024){e.reason="convex-budget";return false;}
        if(e.created>=e.creationLimit){e.reason="capture-creation-budget";return false;}
        maxPieces=std::min(maxPieces,e.creationLimit-e.created);
        // Never silently truncate. Equal capacity is an ambiguous result.
        std::array<void*,1025> convexes{};int count=0;
        if(!Convexes(e,collide,convexes.data(),int(maxPieces+1),count)){e.poisoned=true;e.reason="convex-enumeration-exception";return false;}
        if(count<=0 || count>int(maxPieces)){e.reason="convex-budget-or-empty";return false;}
        std::vector<ConvexMetadata> metadata;
        if(gameData)
        {
            metadata.resize(count);
            for(int i=0;i<count;++i)if(!Metadata(convexes[i],metadata[i])){e.reason="convex-game-data-format-or-read";return false;}
        }
        std::vector<G::Piece> pending;pending.reserve(count);
        for(int i=0;i<count;++i)
        {
            if(gameData && !SameMetadata(convexes[i],metadata[i])){e.reason="convex-game-data-changed";return false;}
            if(!BoundedConvex(convexes[i])){e.reason="convex-scratch-budget";return false;}
            if(!Convert(e,convexes[i])){e.poisoned=true;e.reason="polyhedron-allocation";return false;}
            ++e.created;Poly poly{};
            if(!N::Copy(e.retained,&poly,sizeof(poly)) || poly.vtable!=e.base+0x1709fc)
            {e.poisoned=true;e.reason="polyhedron-identity";return false;}
            G::Piece piece;bool copied=false;
            try{copied=CopyPoly(poly,piece);}catch(...){copied=false;}
            if(!Release(e)){e.poisoned=true;e.reason="polyhedron-release";return false;}++e.released;
            if(!copied){e.reason="polyhedron-data";return false;}
            if(gameData && !SameMetadata(convexes[i],metadata[i])){e.reason="convex-game-data-changed";return false;}
            pending.push_back(std::move(piece));
        }
        if(gameData)
        {
            std::array<void*,1025> after{};int afterCount=0;
            if(!Convexes(e,collide,after.data(),int(maxPieces+1),afterCount)){e.poisoned=true;e.reason="convex-enumeration-exception";return false;}
            if(afterCount!=count){e.reason="convex-identity-changed";return false;}
            for(int i=0;i<count;++i)if(after[i]!=convexes[i] || !SameMetadata(after[i],metadata[i]))
            {e.reason="convex-identity-or-game-data-changed";return false;}
            std::vector<std::uint32_t> data;data.reserve(count);
            for(const auto& item:metadata)data.push_back(item.data);
            *gameData=std::move(data);
        }
        output=std::move(pending);e.reason="complete";return true;
        }
    }
    bool Extractor::Copy(void* collide,std::vector<G::Piece>& output,unsigned maxPieces)
    {
        try{return CopyValues(*this,collide,output,nullptr,maxPieces);}
        catch(...){reason="copied-input-allocation";return false;}
    }
    bool Extractor::CopyInputs(void* collide,std::vector<ConvexInput>& output,unsigned maxPieces)
    {
        try
        {
            if(!GameDataBoundary(*this)){reason="convex-game-data-boundary";return false;}
            std::vector<G::Piece> geometry;std::vector<std::uint32_t> data;
            if(!CopyValues(*this,collide,geometry,&data,maxPieces))return false;
            if(!GameDataBoundary(*this)){reason="convex-game-data-boundary-changed";return false;}
            std::vector<ConvexInput> pending;pending.reserve(geometry.size());
            for(unsigned i=0;i<geometry.size();++i)pending.push_back({std::move(geometry[i]),data[i]});
            output=std::move(pending);return true;
        }
        catch(...){reason="copied-input-allocation";return false;}
    }
}
