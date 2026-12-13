#include "PortalDynamicNative.h"
#include "PortalDynamicPhysicalVolume.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
#include <cstring>

namespace PortalDynamicNative
{
    namespace B=PortalGroupNative;namespace G=D::G;
    namespace
    {
        static_assert(sizeof(void*)==4,"Frozen x86 physical caller");
        bool Finite(float f){return std::isfinite(f)&&std::fabs(f)<1e6f;}
        bool Valid(Q::Vec v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        bool Valid(const Q::Ray& r,const G::Pose& p)
        {
            if(r.axis||r.isRay>1||r.swept>1)return false;
            for(unsigned i=0;i<3;++i)if(!Finite(r.start[i])||!Finite(r.delta[i])||!Finite(r.offset[i])
                ||!Finite(r.extents[i])||r.extents[i]<0)return false;
            D::Box input,checked;input.pose=p;return D::CenterBox(input,checked);
        }
        struct Depth {unsigned& v;explicit Depth(unsigned& value):v(value){++v;}~Depth(){--v;}};
        bool Slot(void* object,unsigned index,std::uintptr_t& table,void*& function)
        {
            return B::Copy(object,&table,4)&&table&&table<=UINT32_MAX-(index+1)*4
                &&B::Copy(reinterpret_cast<void*>(table+index*4),&function,4)&&function;
        }
        bool Integer(void* function,void* object,int& out)
        {
            __try{out=reinterpret_cast<int(__thiscall*)(void*)>(function)(object);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Pointer(void* function,void* object,void*& out)
        {
            __try{out=reinterpret_cast<void*(__thiscall*)(void*)>(function)(object);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        bool Reference(void* function,void* object,const Q::Vec*& out)
        {
            __try{out=&reinterpret_cast<const Q::Vec&(__thiscall*)(void*)>(function)(object);return true;}
            __except(EXCEPTION_EXECUTE_HANDLER){return false;}
        }
        enum class Read {Ready,Unavailable,Fault};
        struct Shape
        {
            std::uintptr_t table=0,physicsTable=0;void* slots[19]{};void* collideGetter=nullptr;
            int solid=0,flags=0;void* handle=nullptr;void* model=nullptr;void* physics=nullptr;void* collide=nullptr;
            Q::Vec origin{},angles{};
        };
        bool Same(const Shape& a,const Shape& b)
        {
            return a.table==b.table&&!std::memcmp(a.slots,b.slots,sizeof(a.slots))
                &&a.physicsTable==b.physicsTable&&a.collideGetter==b.collideGetter&&a.solid==b.solid&&a.flags==b.flags
                &&a.handle==b.handle&&a.model==b.model&&a.physics==b.physics&&a.collide==b.collide
                &&!std::memcmp(&a.origin,&b.origin,12)&&!std::memcmp(&a.angles,&b.angles,12);
        }
        Read Capture(void* object,const bool& fault,Shape& s,const char*& reason)
        {
            auto unavailable=[&](const char* why){reason=why;return Read::Unavailable;};
            if(!B::Copy(object,&s.table,4)||!s.table||s.table>UINT32_MAX-sizeof(s.slots)
                ||!B::Copy(reinterpret_cast<void*>(s.table),s.slots,sizeof(s.slots)))return unavailable("remote-physical-table-unavailable");
            for(unsigned slot:{0u,7u,8u,9u,11u,12u,18u})if(!s.slots[slot])return unavailable("remote-physical-slot-unavailable");
            auto integer=[&](unsigned slot,int& out){if(fault)return Read::Unavailable;
                if(!Integer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto pointer=[&](unsigned slot,void*& out){if(fault)return Read::Unavailable;
                if(!Pointer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto reference=[&](unsigned slot,Q::Vec& out){if(fault)return Read::Unavailable;const Q::Vec* value=nullptr;
                if(!Reference(s.slots[slot],object,value))return Read::Fault;
                if(fault)return Read::Unavailable;
                return B::Copy(value,&out,12)?Read::Ready:unavailable("remote-physical-reference-unavailable");};
            auto r=integer(11,s.solid);if(r!=Read::Ready)return r;
            if(s.solid!=6)return unavailable("remote-physical-solid-unsupported");
            r=integer(12,s.flags);if(r!=Read::Ready)return r;
            // Frozen Legacy a9530 / Physics2 a7d30 build support shapes
            // from extents/pose and never consume Ray+40h (root matrix).
            if(s.flags&3)return unavailable("remote-physical-custom-unsupported");
            r=pointer(7,s.model);if(r!=Read::Ready)return r;
            if(s.model)return unavailable("remote-physical-model-cache-unavailable");
            r=pointer(0,s.handle);if(r!=Read::Ready)return r;
            if(!s.handle)return unavailable("remote-physical-handle-unavailable");
            r=reference(8,s.origin);if(r!=Read::Ready)return r;
            r=reference(9,s.angles);if(r!=Read::Ready)return r;
            if(!Valid(s.origin)||!Valid(s.angles))return unavailable("remote-physical-pose-unavailable");
            r=pointer(18,s.physics);if(r!=Read::Ready)return r;
            if(!s.physics||!Slot(s.physics,74,s.physicsTable,s.collideGetter))return unavailable("remote-physical-object-unavailable");
            // Frozen engine178dd7..178de1: ECX PhysicsObject, slot74, no stack
            // arguments, EAX borrowed CPhysCollide. No ownership is transferred.
            if(!Pointer(s.collideGetter,s.physics,s.collide))return Read::Fault;
            if(fault)return Read::Unavailable;
            if(!s.collide)return unavailable("remote-physical-collide-unavailable");
            std::uintptr_t table=0,physicsTable=0;void* slots[19]{},*getter=nullptr;
            if(!B::Copy(object,&table,4)||table!=s.table||!B::Copy(reinterpret_cast<void*>(table),slots,sizeof(slots))
                ||std::memcmp(slots,s.slots,sizeof(slots))||!Slot(s.physics,74,physicsTable,getter)
                ||physicsTable!=s.physicsTable||getter!=s.collideGetter)return unavailable("remote-physical-table-changed");
            return Read::Ready;
        }
        struct PhysicsView
        {
            void** table=slots;void* slots[75]{};void* collide;unsigned reads=0;
            explicit PhysicsView(void* value):collide(value){slots[74]=reinterpret_cast<void*>(&Get);}
            static void* __fastcall Get(void* object,void*)
            {auto& self=*static_cast<PhysicsView*>(object);++self.reads;return self.collide;}
        };
        struct Matrix {float rows[3][4]{};};
        class Physical
        {
        public:
            Physical(const Shape& s,const G::Pose& p):handle_(s.handle),flags_(s.flags&~0x100),physics_(s.collide),
                origin_{float(p.origin.x),float(p.origin.y),float(p.origin.z)},
                angles_{float(p.angles.x),float(p.angles.y),float(p.angles.z)}{}
            // Same frozen collideable slots as the box proxy; only the no-model
            // solid6 branch is admitted. Unexpected branches cannot be a miss.
            virtual void* Handle(){return handle_;}
            virtual const Q::Vec& Mins()const{unexpected_=true;return unused_;}
            virtual const Q::Vec& Maxs()const{unexpected_=true;return unused_;}
            virtual void TriggerBounds(Q::Vec*,Q::Vec*)const{unexpected_=true;}
            virtual bool TestCollision(const Q::Ray&,Q::Word,Q::Trace&){unexpected_=true;return false;}
            virtual bool TestHitboxes(const Q::Ray&,Q::Word,Q::Trace&){unexpected_=true;return false;}
            virtual int ModelIndex(){unexpected_=true;return -1;}
            virtual void* Model(){return nullptr;}
            virtual const Q::Vec& Origin()const{++origins_;return origin_;}
            virtual const Q::Vec& Angles()const{++anglesRead_;return angles_;}
            virtual const Matrix& Transform()const{unexpected_=true;return matrix_;}
            virtual int Solid()const{return 6;}
            virtual int Flags()const{return flags_;}
            virtual void* ClientUnknown(){unexpected_=true;return nullptr;}
            virtual int Group()const{unexpected_=true;return 0;}
            virtual void WorldBounds(Q::Vec*,Q::Vec*){unexpected_=true;}
            virtual bool TouchTrigger(int)const{unexpected_=true;return false;}
            virtual const Matrix* Root()const{unexpected_=true;return nullptr;}
            virtual void* Physics()const{++physicsRead_;return &physics_;}
            bool Consumed()const{return !unexpected_&&origins_==1&&anglesRead_==1&&physicsRead_==1&&physics_.reads==1;}
        private:
            void* handle_;int flags_;mutable PhysicsView physics_;Q::Vec origin_,angles_,unused_{};Matrix matrix_;
            mutable bool unexpected_=false;mutable unsigned origins_=0,anglesRead_=0,physicsRead_=0;
        };
    }
    bool Adapter::ClipTransformedPhysical(const Q::Ray& ray,Q::Word mask,void* object,const G::Pose& pose,D::Hit& output)
    {
        if(!Ready())return false;
        reason_="remote-physical-invalid-input";Q::Ray original;std::memcpy(&original,&ray,sizeof(original));const auto transform=pose;
        if(!object||!Valid(original,transform))return false;
        if(mask&0x40000000){reason_="remote-physical-hitbox-unsupported";return false;}
        if(PhysicalVolumeNeedsValues(original)){reason_="remote-physical-volume-unavailable";return false;}
        Depth depth(depth_);
        auto capture=[&](Shape& s){const auto r=Capture(object,fault_,s,reason_);
            if(r==Read::Fault){fault_=true;reason_="native-physical-getter-fault";}return r==Read::Ready&&!fault_;};
        Shape before;if(!capture(before))return false;
        G::Pose local;local.origin={before.origin.x,before.origin.y,before.origin.z};
        local.angles={before.angles.x,before.angles.y,before.angles.z};local.rotation=G::Rotation(local.angles);
        const auto composed=G::Compose(transform,local);
        if(!Valid(original,composed)){reason_="remote-physical-transform-unavailable";return false;}
        Physical proxy(before,composed);D::Hit candidate;
        if(!Clip(original,mask,&proxy,candidate))return false;
        if(!proxy.Consumed()){reason_="remote-physical-dispatch-unavailable";return false;}
        Shape after;if(!capture(after))return false;
        if(!Same(before,after)){reason_="remote-physical-state-changed";return false;}
        output=std::move(candidate);reason_="complete-transformed-physical";return true;
    }
    bool Adapter::ClipTransformed(const Q::Ray& ray,Q::Word mask,void* object,const G::Pose& pose,D::Hit& output,
        std::uintptr_t engine,const PortalBsp::IMemoryReader* memory,const BrushValues& values,const StudioValues& studio)
    {
        if(!Ready())return false;
        reason_="remote-invalid-input";Q::Ray original;std::memcpy(&original,&ray,sizeof(original));const auto transform=pose;
        if(!object||!Valid(original,transform))return false;
        Depth depth(depth_);std::uintptr_t table=0;void* function=nullptr;int solid=0;
        if(!Slot(object,11,table,function)){reason_="remote-solid-unavailable";return false;}
        if(!Integer(function,object,solid)){fault_=true;reason_="native-collideable-fault";return false;}
        if(fault_)return false;
        std::uintptr_t after=0;void* functionAfter=nullptr;
        if(!Slot(object,11,after,functionAfter)||table!=after||function!=functionAfter){reason_="remote-solid-changed";return false;}
        if(solid==2||solid==3)return ClipTransformedBox(original,mask,object,transform,output);
        if(solid==1||solid==6)
        {
            void* model=nullptr;
            if(!Slot(object,7,table,function)){reason_="remote-model-unavailable";return false;}
            if(!Pointer(function,object,model)){fault_=true;reason_="native-collideable-fault";return false;}
            if(fault_)return false;
            if(!Slot(object,7,after,functionAfter)||table!=after||function!=functionAfter){reason_="remote-model-changed";return false;}
            if(model)
            {
                const auto address=reinterpret_cast<std::uintptr_t>(model);int type=0;
                if(address>UINT32_MAX-0x114||!B::Copy(reinterpret_cast<void*>(address+0x110),&type,4))
                {reason_="remote-model-unavailable";return false;}
                if(type==1)
                {
                    if(!memory||!engine){reason_="remote-brush-map-borrow-unavailable";return false;}
                    return ClipTransformedBrush(original,mask,object,transform,engine,*memory,output,values);
                }
            }
            if(solid!=6){reason_="remote-bsp-model-unsupported";return false;}
            return model?ClipTransformedStudio(original,mask,object,transform,output,studio)
                :ClipTransformedPhysical(original,mask,object,transform,output);
        }
        reason_="remote-solid-unsupported";return false;
    }
}
