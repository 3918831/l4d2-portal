#include "PortalDynamicNative.h"
#include "PortalDynamicPhysicalVolume.h"
#include "PortalStudioGeometry.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
#include <cstring>

namespace PortalDynamicNative
{
    namespace B=PortalGroupNative;namespace G=D::G;namespace C=PortalStudioCache;
    namespace
    {
        static_assert(sizeof(void*)==4,"Frozen studio collideable x86 boundary");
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
        bool Integer(void* fn,void* object,int& out)
        {__try{out=reinterpret_cast<int(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        bool Pointer(void* fn,void* object,void*& out)
        {__try{out=reinterpret_cast<void*(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        bool Reference(void* fn,void* object,const Q::Vec*& out)
        {__try{out=&reinterpret_cast<const Q::Vec&(__thiscall*)(void*)>(fn)(object);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
        struct Shape
        {
            std::uintptr_t table=0;void* slots[19]{};void* model=nullptr;void* handle=nullptr;
            int solid=0,flags=0,type=0;std::uint16_t studio=0xffff;Q::Vec origin{},angles{};
        };
        bool Same(const Shape& a,const Shape& b)
        {
            return a.table==b.table&&!std::memcmp(a.slots,b.slots,sizeof(a.slots))&&a.model==b.model&&a.handle==b.handle
                &&a.solid==b.solid&&a.flags==b.flags&&a.type==b.type&&a.studio==b.studio
                &&!std::memcmp(&a.origin,&b.origin,12)&&!std::memcmp(&a.angles,&b.angles,12);
        }
        enum class Read {Ready,Unavailable,Fault};
        Read Capture(void* object,const bool& fault,Shape& s,const char*& reason)
        {
            auto unavailable=[&](const char* why){reason=why;return Read::Unavailable;};
            if(!B::Copy(object,&s.table,4)||!s.table||s.table>UINT32_MAX-sizeof(s.slots)
                ||!B::Copy(reinterpret_cast<void*>(s.table),s.slots,sizeof(s.slots)))return unavailable("remote-studio-table-unavailable");
            for(unsigned slot:{0u,7u,8u,9u,11u,12u})if(!s.slots[slot])return unavailable("remote-studio-slot-unavailable");
            auto integer=[&](unsigned slot,int& out){if(fault)return Read::Unavailable;
                if(!Integer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto pointer=[&](unsigned slot,void*& out){if(fault)return Read::Unavailable;
                if(!Pointer(s.slots[slot],object,out))return Read::Fault;return fault?Read::Unavailable:Read::Ready;};
            auto reference=[&](unsigned slot,Q::Vec& out){if(fault)return Read::Unavailable;const Q::Vec* value=nullptr;
                if(!Reference(s.slots[slot],object,value))return Read::Fault;if(fault)return Read::Unavailable;
                return B::Copy(value,&out,12)?Read::Ready:unavailable("remote-studio-reference-unavailable");};
            auto r=integer(11,s.solid);if(r!=Read::Ready)return r;
            if(s.solid!=6)return unavailable("remote-studio-solid-unsupported");
            r=integer(12,s.flags);if(r!=Read::Ready)return r;
            // Frozen Legacy a9530 / Physics2 a7d30 build support shapes
            // from extents/pose and never consume Ray+40h (root matrix).
            if(s.flags&3)return unavailable("remote-studio-custom-unsupported");
            r=pointer(7,s.model);if(r!=Read::Ready)return r;
            const auto model=reinterpret_cast<std::uintptr_t>(s.model);
            if(!model||model>UINT32_MAX-0x136||!B::Copy(reinterpret_cast<void*>(model+0x110),&s.type,4)
                ||!B::Copy(reinterpret_cast<void*>(model+0x134),&s.studio,2))return unavailable("remote-studio-model-unavailable");
            if(s.type!=3||s.studio==0xffff)return unavailable("remote-studio-model-unsupported");
            r=pointer(0,s.handle);if(r!=Read::Ready)return r;
            if(!s.handle)return unavailable("remote-studio-handle-unavailable");
            r=reference(8,s.origin);if(r!=Read::Ready)return r;r=reference(9,s.angles);if(r!=Read::Ready)return r;
            if(!Valid(s.origin)||!Valid(s.angles))return unavailable("remote-studio-pose-unavailable");
            std::uintptr_t table=0;void* slots[19]{};
            if(!B::Copy(object,&table,4)||table!=s.table||!B::Copy(reinterpret_cast<void*>(table),slots,sizeof(slots))
                ||std::memcmp(slots,s.slots,sizeof(slots)))return unavailable("remote-studio-table-changed");
            return Read::Ready;
        }
        struct Matrix {float rows[3][4]{};};
        class Studio
        {
        public:
            Studio(const Shape& s,const G::Pose& p):handle_(s.handle),model_(s.model),flags_(s.flags&~0x100),
                origin_{float(p.origin.x),float(p.origin.y),float(p.origin.z)},angles_{float(p.angles.x),float(p.angles.y),float(p.angles.z)}{}
            void UseGeometry(const Q::Ray& ray,Q::Word mask,const Q::Trace& trace)
            {
                source_=&ray;mask_=mask;value_=&trace;flags_|=3;
            }
            virtual void* Handle(){return handle_;}
            virtual const Q::Vec& Mins()const{unexpected_=true;return unused_;}
            virtual const Q::Vec& Maxs()const{unexpected_=true;return unused_;}
            virtual void TriggerBounds(Q::Vec*,Q::Vec*)const{unexpected_=true;}
            virtual bool TestCollision(const Q::Ray& ray,Q::Word mask,Q::Trace& trace)
            {
                if(!value_||++callbacks_!=1||mask_!=mask||std::memcmp(source_,&ray,sizeof(ray)))
                {unexpected_=true;return false;}
                // Only geometry crosses this boundary. The host fills the
                // studio surface and resolves the original entity handle.
                std::memcpy(&trace,value_,offsetof(Q::Trace,surface));
                return trace.fraction<1||trace.startsolid||trace.allsolid;
            }
            virtual bool TestHitboxes(const Q::Ray&,Q::Word,Q::Trace&){unexpected_=true;return false;}
            virtual int ModelIndex(){unexpected_=true;return -1;}
            virtual void* Model(){++models_;return model_;}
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
            virtual void* Physics()const{unexpected_=true;return nullptr;}
            bool Consumed(bool excluded)const
            {
                if(unexpected_||!models_||origins_!=anglesRead_)return false;
                if(value_)return !origins_&&callbacks_==unsigned(!excluded);
                return excluded?origins_==0:(origins_>=1&&origins_<=2);
            }
        private:
            const Q::Ray* source_=nullptr;const Q::Trace* value_=nullptr;
            Q::Word mask_=0;unsigned callbacks_=0;
            void* handle_;void* model_;int flags_;Q::Vec origin_,angles_,unused_{};Matrix matrix_;
            mutable unsigned models_=0,origins_=0,anglesRead_=0;mutable bool unexpected_=false;
        };
        bool Hit(const Q::Trace& t){return t.fraction<1||t.startsolid||t.allsolid;}
    }
    bool Adapter::StudioModelCurrent(void* object,void* entity,std::uint16_t studio,const StudioObservation* expected)
    {
        if(!Ready()||depth_||!object||!entity||studio==0xffff||!StudioBindingCurrent())return false;
        Depth depth(depth_);Shape shape;
        const auto result=Capture(object,fault_,shape,reason_);
        if(result==Read::Fault){fault_=true;reason_="native-studio-getter-fault";return false;}
        // Geometry is model-local. The current pose can differ from the
        // previous command, but the owning entity and studio must match.
        if(result!=Read::Ready||fault_||shape.handle!=entity||shape.studio!=studio||!StudioBindingCurrent())return false;
        // Within a single query even a previously missed entity moving can
        // change the winner. The preparation path intentionally omits expected.
        return !expected||(expected->studio==studio&&shape.table==expected->table&&shape.flags==expected->flags
            &&reinterpret_cast<std::uintptr_t>(shape.model)==expected->model
            &&!std::memcmp(shape.slots,expected->slots,sizeof(shape.slots))
            &&!std::memcmp(&shape.origin,&expected->origin,12)&&!std::memcmp(&shape.angles,&expected->angles,12));
    }
    bool Adapter::ClipTransformedStudio(const Q::Ray& ray,Q::Word mask,void* object,const G::Pose& pose,D::Hit& output,const StudioValues& values)
    {
        if(!Ready())return false;
        reason_="remote-studio-invalid-input";Q::Ray original;std::memcpy(&original,&ray,sizeof(original));const auto transform=pose;
        if(!object||!Valid(original,transform))return false;
        if(mask&0x40000000){reason_="remote-studio-hitbox-unsupported";return false;}
        const bool tiny=PhysicalVolumeNeedsValues(original);
        auto live=[&]{
            if(!tiny)return true;
            try{return values.query&&values.legacyCurrent&&values.legacyCurrent()&&!fault_;}
            catch(...){return false;}
        };
        if(!live()){reason_="remote-studio-volume-unavailable";return false;}
        Depth depth(depth_);
        auto capture=[&](Shape& s){const auto r=Capture(object,fault_,s,reason_);
            if(r==Read::Fault){fault_=true;reason_="native-studio-getter-fault";}return r==Read::Ready&&!fault_;};
        Shape before;if(!capture(before)||!live())return false;
        G::Pose local;local.origin={before.origin.x,before.origin.y,before.origin.z};local.angles={before.angles.x,before.angles.y,before.angles.z};
        local.rotation=G::Rotation(local.angles);const auto composed=G::Compose(transform,local);
        if(!Valid(original,composed)){reason_="remote-studio-transform-unavailable";return false;}
        D::Hit candidate;
        const bool complete=WithStudioModel(before.studio,mask,[&](const C::Header& h,D::Hit& hit)
        {
            // GetStudioHdr may synchronously load/cache resources. Revalidate
            // the original shape before using it after that native boundary.
            Shape ready;if(!capture(ready))return fault_?C::Use::Fault:C::Use::Unavailable;
            if(!Same(before,ready)){reason_="remote-studio-state-changed";return C::Use::Unavailable;}
            if(!StudioBindingCurrent()){reason_="studio-cache-engine-binding-changed";return C::Use::Unavailable;}
            const bool excluded=(mask&h.contents)==0;
            Studio proxy(before,composed);PortalStudioGeometry::Hit value;
            if(tiny)
            {
                if(!live()){reason_="remote-studio-resource-stale";return C::Use::Unavailable;}
                if(!excluded)
                {
                    if(!values.query(before.studio,composed,original,mask,value)||!live()
                        ||value.header.contents!=h.contents||value.header.surface!=h.surface
                        ||(Hit(value.raw.trace)&&(!(value.raw.trace.contents&mask)||value.raw.piece==UINT32_MAX)))
                    {reason_="remote-studio-values-unavailable";return C::Use::Unavailable;}
                    Shape again;if(!capture(again))return fault_?C::Use::Fault:C::Use::Unavailable;
                    if(!Same(before,again)||!StudioBindingCurrent()||!live())
                    {reason_="remote-studio-state-changed";return C::Use::Unavailable;}
                }
                proxy.UseGeometry(original,mask,value.raw.trace);
            }
            if(!Clip(original,mask,&proxy,hit))return fault_?C::Use::Fault:C::Use::Unavailable;
            if(!proxy.Consumed(excluded)||(excluded&&Hit(hit.trace))||!live())
            {reason_="remote-studio-dispatch-unavailable";return C::Use::Unavailable;}
            if(tiny&&!excluded)
            {
                if(std::memcmp(&hit.trace,&value.raw.trace,offsetof(Q::Trace,contents))
                    ||hit.trace.startsolid!=value.raw.trace.startsolid||hit.trace.allsolid!=value.raw.trace.allsolid
                    ||hit.trace.left!=value.raw.trace.left)
                {reason_="remote-studio-geometry-changed";return C::Use::Unavailable;}
                hit.studio={true,value.raw.piece,value.raw.trace.contents,before.studio,value.resource,composed};
            }
            return C::Use::Complete;
        },candidate,tiny?std::function<bool()>(live):std::function<bool()>{});
        if(!complete)return false;
        // EndLock/Release are native boundaries too. The enclosing provider
        // still owns the entity borrow; do not publish a pre-cleanup shape.
        if(!live()){reason_="remote-studio-resource-stale";return false;}
        Shape after;if(!capture(after))return false;
        if(!Same(before,after)){reason_="remote-studio-state-changed";return false;}
        if(!StudioBindingCurrent()||!live()){reason_="studio-cache-engine-binding-changed";return false;}
        if(tiny&&values.observation)
        {
            auto& observed=*values.observation;
            static_assert(sizeof(observed.slots)==sizeof(before.slots));
            observed.table=before.table;std::memcpy(observed.slots,before.slots,sizeof(before.slots));
            observed.model=reinterpret_cast<std::uintptr_t>(before.model);observed.flags=before.flags;
            observed.studio=before.studio;observed.origin=before.origin;observed.angles=before.angles;
        }
        output=std::move(candidate);reason_="complete-transformed-studio";return true;
    }
}
