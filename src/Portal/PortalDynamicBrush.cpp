#include "PortalDynamicNative.h"
#include "PortalBrushResource.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
#include <cstring>

namespace PortalDynamicNative
{
    namespace B=PortalGroupNative;namespace R=PortalBrushResource;namespace G=D::G;
    namespace
    {
        static_assert(sizeof(void*)==4,"Frozen x86 brush boundary");
        bool Finite(float f){return std::isfinite(f)&&std::fabs(f)<1e6f;}
        bool Valid(Q::Vec v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        bool Valid(const Q::Ray& r,const G::Pose& p)
        {
            if(r.axis||r.isRay>1||r.swept>1)return false;
            double extent=0,delta=0;
            for(unsigned i=0;i<3;++i)if(!Finite(r.start[i])||!Finite(r.delta[i])||!Finite(r.offset[i])
                ||!Finite(r.extents[i])||r.extents[i]<0)return false;
            for(unsigned i=0;i<3;++i){extent+=double(r.extents[i])*r.extents[i];delta+=double(r.delta[i])*r.delta[i];}
            if(bool(r.isRay)!=(extent<1e-6)||bool(r.swept)!=(delta!=0))return false;
            D::Box input,checked;input.pose=p;return D::CenterBox(input,checked);
        }
        struct Depth {unsigned& value;explicit Depth(unsigned& v):value(v){++value;}~Depth(){--value;}};
        bool Integer(void* fn,void* object,int& out)
        {__try{out=reinterpret_cast<int(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        bool Pointer(void* fn,void* object,void*& out)
        {__try{out=reinterpret_cast<void*(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        bool Reference(void* fn,void* object,const Q::Vec*& out)
        {__try{out=&reinterpret_cast<const Q::Vec&(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        bool Level(void* fn,void* object,int& out)
        {__try{out=reinterpret_cast<int(__thiscall*)(void*,int)>(fn)(object,0);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        // Frozen178d70: ECX engine, five stack arguments, bool AL, RET14h.
        // This call runs INSIDE ClipCall's existing SEH boundary. An exception
        // must leave the whole outer engine call, not return with a partial hit
        // that would cause SetTraceEntity to execute after the native fault.
        bool Physical(Endpoints calls,const Q::Ray& ray,Q::Word mask,void* object,Q::Trace& out)
        {return reinterpret_cast<bool(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,void*,Q::Trace*)>(calls.clipVPhysics)
            (calls.engine,ray,mask,object,nullptr,&out);}
        // Frozen1777c0: ECX engine, four stack arguments, bool AL, RET10h.
        // As above, exceptions must unwind the entire outer Clip call.
        bool Bsp(Endpoints calls,const Q::Ray& ray,Q::Word mask,void* object,Q::Trace& out)
        {return reinterpret_cast<bool(__thiscall*)(void*,const Q::Ray&,Q::Word,void*,Q::Trace*)>(calls.clipBsp)
            (calls.engine,ray,mask,object,&out);}
        enum class Read {Ready,Unavailable,Fault};
        struct Shape
        {
            std::uintptr_t table=0;void* slots[19]{};void* model=nullptr;void* handle=nullptr;
            int solid=0,flags=0,type=0,index=0;Q::Vec origin{},angles{};
        };
        bool Same(const Shape& a,const Shape& b)
        {return a.table==b.table&&!std::memcmp(a.slots,b.slots,sizeof(a.slots))&&a.model==b.model&&a.handle==b.handle
            &&a.solid==b.solid&&a.flags==b.flags&&a.type==b.type&&a.index==b.index
            &&!std::memcmp(&a.origin,&b.origin,12)&&!std::memcmp(&a.angles,&b.angles,12);}
        Read Capture(void* object,const bool& fault,Shape& s,const char*& reason)
        {
            auto unavailable=[&](const char* why){reason=why;return Read::Unavailable;};
            if(!B::Copy(object,&s.table,4)||!s.table||s.table>UINT32_MAX-sizeof(s.slots)
                ||!B::Copy(reinterpret_cast<void*>(s.table),s.slots,sizeof(s.slots)))return unavailable("remote-brush-table-unavailable");
            for(unsigned slot:{0u,6u,7u,8u,9u,11u,12u})if(!s.slots[slot])return unavailable("remote-brush-slot-unavailable");
            auto integer=[&](unsigned slot,int& out){if(fault)return Read::Unavailable;
                if(!Integer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto pointer=[&](unsigned slot,void*& out){if(fault)return Read::Unavailable;
                if(!Pointer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto reference=[&](unsigned slot,Q::Vec& out){if(fault)return Read::Unavailable;const Q::Vec* value=nullptr;
                if(!Reference(s.slots[slot],object,value))return Read::Fault;if(fault)return Read::Unavailable;
                return B::Copy(value,&out,12)?Read::Ready:unavailable("remote-brush-reference-unavailable");};
            auto r=integer(11,s.solid);if(r!=Read::Ready)return r;
            if(s.solid!=6&&s.solid!=1)return unavailable("remote-brush-solid-unsupported");
            r=integer(12,s.flags);if(r!=Read::Ready)return r;
            // BSP150690 and frozen VPhysics a9530/a7d30 do not consume
            // Ray+40h. The existing proxy keeps only the collision pose.
            if(s.flags&3)return unavailable("remote-brush-custom-unsupported");
            r=pointer(7,s.model);if(r!=Read::Ready)return r;const auto model=reinterpret_cast<std::uintptr_t>(s.model);
            if(!model||model>UINT32_MAX-0x114||!B::Copy(reinterpret_cast<void*>(model+0x110),&s.type,4)||s.type!=1)
                return unavailable("remote-brush-model-unsupported");
            r=integer(6,s.index);if(r!=Read::Ready)return r;
            r=pointer(0,s.handle);if(r!=Read::Ready)return r;if(!s.handle)return unavailable("remote-brush-handle-unavailable");
            r=reference(8,s.origin);if(r!=Read::Ready)return r;r=reference(9,s.angles);if(r!=Read::Ready)return r;
            if(!Valid(s.origin)||!Valid(s.angles))return unavailable("remote-brush-pose-unavailable");
            std::uintptr_t table=0;void* slots[19]{};
            if(!B::Copy(object,&table,4)||table!=s.table||!B::Copy(reinterpret_cast<void*>(table),slots,sizeof(slots))
                ||std::memcmp(slots,s.slots,sizeof(slots)))return unavailable("remote-brush-table-changed");
            return Read::Ready;
        }
        struct Binding
        {std::uintptr_t collision=0,collisionTable=0,trace=0,support=0,supportTable=0,levelCall=0;int level=-1;};
        bool Same(const Binding& a,const Binding& b)
        {return a.collision==b.collision&&a.collisionTable==b.collisionTable&&a.trace==b.trace&&a.support==b.support
            &&a.supportTable==b.supportTable&&a.levelCall==b.levelCall&&a.level==b.level;}
        bool BindingMemoryCurrent(std::uintptr_t engine,const Binding& s)
        {
            auto same=[](std::uintptr_t p,std::uintptr_t expected){std::uintptr_t value=0;
                return p&&p<=UINT32_MAX-4&&B::Copy(reinterpret_cast<void*>(p),&value,4)&&value==expected;};
            return same(engine+0x6886b4,s.collision)&&same(s.collision,s.collisionTable)
                &&same(s.collisionTable+(s.level>=4?32:36)*4,s.trace)&&same(engine+0x6e098c,s.support)
                &&(!s.support||(same(s.support,s.supportTable)&&same(s.supportTable+23*4,s.levelCall)));
        }
        Read Bindings(std::uintptr_t engine,const bool& fault,Binding& s)
        {
            auto read=[](std::uintptr_t p,std::uintptr_t& out){return p&&p<=UINT32_MAX-4&&B::Copy(reinterpret_cast<void*>(p),&out,4);};
            if(fault||!read(engine+0x6e098c,s.support)||!read(engine+0x6886b4,s.collision)||!s.collision)return Read::Unavailable;
            if(s.support)
            {
                if(!read(s.support,s.supportTable)||!s.supportTable||s.supportTable>UINT32_MAX-96
                    ||!read(s.supportTable+23*4,s.levelCall)||!s.levelCall)return Read::Unavailable;
                if(!Level(reinterpret_cast<void*>(s.levelCall),reinterpret_cast<void*>(s.support),s.level))return Read::Fault;
                if(fault)return Read::Unavailable;
                std::uintptr_t object=0,table=0,fn=0;
                if(!read(engine+0x6e098c,object)||object!=s.support||!read(s.support,table)||table!=s.supportTable
                    ||!read(table+23*4,fn)||fn!=s.levelCall)return Read::Unavailable;
            }
            const unsigned slot=s.level>=4?32:36;
            if(!read(s.collision,s.collisionTable)||!s.collisionTable||s.collisionTable>UINT32_MAX-(slot+1)*4
                ||!read(s.collisionTable+slot*4,s.trace)||!s.trace)return Read::Unavailable;
            std::uintptr_t current=0;if(!read(engine+0x6886b4,current)||current!=s.collision)return Read::Unavailable;
            return Read::Ready;
        }
        struct Matrix {float rows[3][4]{};};
        class Brush
        {
        public:
            Brush(const Shape& s,const G::Pose& p,bool point,const std::function<bool(void*,const Q::Ray&,Q::Word,Q::Trace&)>& query)
                :shape_(s),origin_{float(p.origin.x),float(p.origin.y),float(p.origin.z)},
                 angles_{float(p.angles.x),float(p.angles.y),float(p.angles.z)},query_(query),point_(point){}
            virtual void* Handle(){return shape_.handle;}
            virtual const Q::Vec& Mins()const{unexpected_=true;return unused_;}
            virtual const Q::Vec& Maxs()const{unexpected_=true;return unused_;}
            virtual void TriggerBounds(Q::Vec*,Q::Vec*)const{unexpected_=true;}
            virtual bool TestCollision(const Q::Ray& ray,Q::Word mask,Q::Trace& trace)
            {++queries_;if(queries_!=1){unexpected_=true;return false;}executed_=query_(this,ray,mask,trace);return executed_;}
            virtual bool TestHitboxes(const Q::Ray&,Q::Word,Q::Trace&){unexpected_=true;return false;}
            virtual int ModelIndex(){++indices_;return shape_.index;}
            virtual void* Model(){++models_;return shape_.model;}
            virtual const Q::Vec& Origin()const{++origins_;return origin_;}
            virtual const Q::Vec& Angles()const{++anglesRead_;return angles_;}
            virtual const Matrix& Transform()const{unexpected_=true;return matrix_;}
            virtual int Solid()const{return shape_.solid;}
            virtual int Flags()const{return (shape_.flags&~0x100)|(point_?1:2);}
            virtual void* ClientUnknown(){unexpected_=true;return nullptr;}
            virtual int Group()const{unexpected_=true;return 0;}
            virtual void WorldBounds(Q::Vec*,Q::Vec*){unexpected_=true;}
            virtual bool TouchTrigger(int)const{unexpected_=true;return false;}
            virtual const Matrix* Root()const{unexpected_=true;return nullptr;}
            virtual void* Physics()const{unexpected_=true;return nullptr;}
            bool Consumed(bool values=false)const{return !unexpected_&&executed_&&queries_==1&&
                (values?(models_==1&&indices_==0&&origins_==0&&anglesRead_==0)
                       :(models_>=(point_?1u:2u)&&indices_==1&&origins_==1&&anglesRead_==1));}
        private:
            Shape shape_;Q::Vec origin_,angles_,unused_{};Matrix matrix_;
            std::function<bool(void*,const Q::Ray&,Q::Word,Q::Trace&)> query_;
            bool point_=false,executed_=false;mutable bool unexpected_=false;mutable unsigned queries_=0,models_=0,indices_=0,origins_=0,anglesRead_=0;
        };
    }
    bool Adapter::ClipTransformedBrush(const Q::Ray& ray,Q::Word mask,void* object,const G::Pose& pose,
        std::uintptr_t engine,const PortalBsp::IMemoryReader& memory,D::Hit& output,const BrushValues& values)
    {
        if(!Ready())return false;
        reason_="remote-brush-invalid-input";Q::Ray original;std::memcpy(&original,&ray,sizeof(original));const auto transform=pose;
        const bool rayFlag=original.isRay!=0;
        const bool point=original.extents[0]==0&&original.extents[1]==0&&original.extents[2]==0;
        if(!object||!engine||engine>UINT32_MAX-0x6e0990||(boundModule_&&boundModule_!=engine)
            ||!Valid(original,transform))return false;
        Depth depth(depth_);
        auto capture=[&](Shape& s){const auto r=Capture(object,fault_,s,reason_);
            if(r==Read::Fault){fault_=true;reason_="native-brush-getter-fault";}return r==Read::Ready&&!fault_;};
        auto bindings=[&](Binding& s){const auto r=Bindings(engine,fault_,s);
            if(r==Read::Fault){fault_=true;reason_="native-brush-support-fault";}
            else if(r!=Read::Ready)reason_="brush-physics-binding-unavailable";return r==Read::Ready&&!fault_;};
        Shape before;if(!capture(before))return false;
        const bool cached=!point&&(before.solid==1||rayFlag);
        if(cached&&(!values.query||!values.current))
        {reason_=rayFlag?"remote-brush-point-extents-unsupported":"brush-value-cache-unavailable";return false;}
        if(!cached&&!(point?calls_.clipBsp:calls_.clipVPhysics))return false;
        Binding bound;if(!point&&!cached&&!bindings(bound))return false;
        const auto backend=(point||cached)?R::Backend::Bsp:bound.level>=4?R::Backend::Physics2:R::Backend::Legacy;
        const auto resource=R::Capture(memory,engine,before.index,backend);
        if(!resource.complete){reason_=resource.reason;return false;}
        G::Pose local;local.origin={before.origin.x,before.origin.y,before.origin.z};local.angles={before.angles.x,before.angles.y,before.angles.z};
        local.rotation=G::Rotation(local.angles);auto composed=G::Compose(transform,local);
        if(point)
        {
            // CM_TransformedBoxTrace uses R^-1(start + offset - origin) -
            // offset, although start already denotes the geometric center.
            // Adjust only our proxy origin so this equals R^-1(start - t).
            // Full ray bytes and native original-origin endpoints stay intact.
            const G::V offset{original.offset[0],original.offset[1],original.offset[2]};
            composed.origin=G::Add(composed.origin,G::Add(offset,G::Scale(G::Apply(composed.rotation,offset),-1)));
        }
        if(!Valid(original,composed)){reason_="remote-brush-transform-unavailable";return false;}
        auto current=[&]{Binding now;
            if(cached&&!values.current()){reason_="brush-value-source-changed";return false;}
            if(!point&&!cached){if(!bindings(now))return false;if(!Same(bound,now)){reason_="brush-physics-binding-changed";return false;}}
            Shape shape;if(!capture(shape))return false;
            if(!Same(before,shape)){reason_="remote-brush-state-changed";return false;}
            if(!R::Same(resource,R::Capture(memory,engine,before.index,backend))){reason_="brush-resource-changed";return false;}
            if(!point&&!cached&&!BindingMemoryCurrent(engine,bound)){reason_="brush-physics-binding-changed";return false;}
            if(cached&&!values.current()){reason_="brush-value-source-changed";return false;}
            return true;};
        if(!current())return false;
        const char* queryFailure=nullptr;PortalBrushModelQuery::Result value;
        Brush proxy(before,composed,rayFlag,[&](void* self,const Q::Ray& input,Q::Word contents,Q::Trace& trace)
        {
            if(!current()){queryFailure=reason_;return false;}
            if(std::memcmp(&input,&original,sizeof(input))||contents!=mask)
            {fault_=true;queryFailure=reason_="native-brush-input-fault";return false;}
            if(cached)
            {
                if(!values.query(unsigned(before.index),composed,input,contents,value))
                {queryFailure="brush-value-unavailable";return false;}
                if(!current()){queryFailure=reason_;return false;}
                if(value.trace.entity||value.trace.surface||!value.surface.complete||value.surface.name.empty()
                    ||value.surface.name.size()>128||value.surface.name.find('\0')!=std::string::npos)
                {queryFailure="brush-value-metadata-unavailable";return false;}
                trace=value.trace;trace.surface=reinterpret_cast<Q::Word>(value.surface.name.c_str());return true;
            }
            const bool executed=point?Bsp(calls_,input,contents,self,trace):Physical(calls_,input,contents,self,trace);
            if(fault_)return false;
            if(!executed)queryFailure=point?"brush-bsp-not-executed":"brush-physical-not-executed";
            return executed;
        });
        D::Hit candidate;if(!Clip(original,mask,&proxy,candidate))return false;
        if(queryFailure){reason_=queryFailure;return false;}
        if(!proxy.Consumed(cached)){reason_=cached?"brush-value-dispatch-unavailable":point?"brush-bsp-dispatch-unavailable":"brush-physical-dispatch-unavailable";return false;}
        if(!current())return false;
        if(cached)candidate.bsp={true,value.generatedSurface,value.contentsBrush,value.contactBrush,unsigned(value.contact.kind)};
        output=std::move(candidate);reason_=cached?"complete-transformed-brush-value":point?"complete-transformed-brush-point":"complete-transformed-brush-hull";return true;
    }
}
