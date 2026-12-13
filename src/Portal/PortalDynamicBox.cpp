#include "PortalDynamicNative.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <cmath>
#include <cstring>

namespace PortalDynamicNative
{
    namespace G=D::G;namespace B=PortalGroupNative;namespace C=PortalStudioCache;
    namespace
    {
        static_assert(sizeof(void*)==4&&sizeof(Q::Vec)==12,"Frozen x86 collideable ABI");
        bool Finite(float f){return std::isfinite(f)&&std::fabs(f)<1e6f;}
        bool Valid(const Q::Ray& ray)
        {
            if(ray.axis||ray.isRay>1||ray.swept>1)return false;
            for(unsigned i=0;i<3;++i)if(!Finite(ray.start[i])||!Finite(ray.delta[i])||!Finite(ray.offset[i])
                ||!Finite(ray.extents[i])||ray.extents[i]<0)return false;
            return true;
        }
        bool Valid(Q::Vec v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
        G::V Value(Q::Vec v){return {v.x,v.y,v.z};}
        Q::Vec Native(G::V v){return {float(v.x),float(v.y),float(v.z)};}
        struct Matrix {float rows[3][4]{};};
        struct Table {std::uintptr_t address=0;void* slots[18]{};};
        bool ReadTable(void* object,Table& t)
        {
            if(!B::Copy(object,&t.address,4)||!t.address||t.address>UINT32_MAX-sizeof(t.slots)
                ||!B::Copy(reinterpret_cast<void*>(t.address),t.slots,sizeof(t.slots)))return false;
            for(unsigned i:{0u,1u,2u,7u,8u,11u,12u})if(!t.slots[i])return false;
            return true;
        }
        bool Same(const Table& a,const Table& b)
        {return a.address==b.address&&!std::memcmp(a.slots,b.slots,sizeof(a.slots));}
        // Exact caller ABI: engine10177810 (slots1/2/8/9),10179ff0
        // (7/11/12),10177880 and10177910 (0). No hidden result or stack args.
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
        struct Shape
        {
            Table table;int solid=0,flags=0,modelType=-1;
            std::uint16_t studio=0xffff;
            void* handle=nullptr;void* model=nullptr;Q::Vec low{},high{},origin{},angles{};
            void* root=nullptr;Matrix rootValue;G::Pose rootPose;
        };
        enum class Read {Ready,Unavailable,Fault};
        Read Capture(void* object,const bool& poisoned,bool rayFlag,Shape& shape,const char*& reason)
        {
            auto fail=[&](const char* why){reason=why;return Read::Unavailable;};
            if(!ReadTable(object,shape.table))return fail("remote-box-table-unavailable");
            auto integer=[&](unsigned slot,int& out){
                if(poisoned)return Read::Unavailable;
                if(!Integer(shape.table.slots[slot],object,out))return Read::Fault;
                return poisoned?Read::Unavailable:Read::Ready;};
            auto pointer=[&](unsigned slot,void*& out){
                if(poisoned)return Read::Unavailable;
                if(!Pointer(shape.table.slots[slot],object,out))return Read::Fault;
                return poisoned?Read::Unavailable:Read::Ready;};
            auto reference=[&](unsigned slot,Q::Vec& out){
                if(poisoned)return Read::Unavailable;const Q::Vec* address=nullptr;
                if(!Reference(shape.table.slots[slot],object,address))return Read::Fault;
                if(poisoned)return Read::Unavailable;
                return B::Copy(address,&out,12)?Read::Ready:fail("remote-box-reference-unavailable");};
            auto status=integer(11,shape.solid);if(status!=Read::Ready)return status;
            if(shape.solid!=2&&shape.solid!=3)return fail("remote-box-solid-unsupported");
            status=integer(12,shape.flags);if(status!=Read::Ready)return status;
            if(shape.flags&3)return fail("remote-box-custom-unsupported");
            status=pointer(7,shape.model);if(status!=Read::Ready)return status;
            if(shape.model)
            {
                const auto address=reinterpret_cast<std::uintptr_t>(shape.model);
                if(address>UINT32_MAX-0x114||!B::Copy(reinterpret_cast<void*>(address+0x110),&shape.modelType,4))
                    return fail("remote-box-model-unavailable");
                if(shape.modelType!=3)return fail(shape.modelType==1?"remote-box-brush-unsupported":"remote-box-model-unsupported");
                if(address>UINT32_MAX-0x136||!B::Copy(reinterpret_cast<void*>(address+0x134),&shape.studio,2)
                    ||shape.studio==0xffff)return fail("remote-box-studio-handle-unavailable");
            }
            status=pointer(0,shape.handle);if(status!=Read::Ready)return status;
            if(!shape.handle)return fail("remote-box-handle-unavailable");
            status=reference(1,shape.low);if(status!=Read::Ready)return status;
            status=reference(2,shape.high);if(status!=Read::Ready)return status;
            status=reference(8,shape.origin);if(status!=Read::Ready)return status;
            if(shape.solid==3)
            {
                if(!shape.table.slots[9])return fail("remote-box-angles-unavailable");
                status=reference(9,shape.angles);if(status!=Read::Ready)return status;
            }
            // Frozen outer Clip1017a0cf/d4: slot17, ECX collider, no stack
            // arguments, EAX matrix pointer. BBox178090 consumes it only for
            // !isRay; OBB and point paths do not use the root basis.
            if(shape.solid==2&&!rayFlag&&(shape.flags&0x100))
            {
                if(!shape.table.slots[17])return fail("remote-box-root-slot-unavailable");
                status=pointer(17,shape.root);if(status!=Read::Ready)return status;
                if(shape.root)
                {
                    if(!B::Copy(shape.root,&shape.rootValue,sizeof(shape.rootValue)))return fail("remote-box-root-unavailable");
                    G::Pose root;
                    for(unsigned i=0;i<3;++i)
                    {
                        for(unsigned j=0;j<4;++j)if(!Finite(shape.rootValue.rows[i][j]))return fail("remote-box-root-invalid");
                        for(unsigned j=0;j<3;++j)root.rotation.row[i][j]=shape.rootValue.rows[i][j];
                        root.origin[i]=shape.rootValue.rows[i][3];
                    }
                    // Compose extracts Euler angles without changing the raw
                    // basis; CenterBox rejects reflection, scale and shear.
                    shape.rootPose=G::Compose({},root);D::Box raw,checked;raw.pose=shape.rootPose;
                    if(!D::CenterBox(raw,checked))return fail("remote-box-root-invalid");
                }
            }
            if(!Valid(shape.low)||!Valid(shape.high)||!Valid(shape.origin)||!Valid(shape.angles)
                ||shape.low.x>shape.high.x||shape.low.y>shape.high.y||shape.low.z>shape.high.z)
                return fail("remote-box-values-unavailable");
            Table after;if(!ReadTable(object,after)||!Same(shape.table,after))return fail("remote-box-table-changed");
            return Read::Ready;
        }
        bool Same(const Shape& a,const Shape& b)
        {
            return Same(a.table,b.table)&&a.solid==b.solid&&a.flags==b.flags&&a.modelType==b.modelType
                &&a.handle==b.handle&&a.model==b.model&&a.studio==b.studio&&!std::memcmp(&a.low,&b.low,12)
                &&!std::memcmp(&a.high,&b.high,12)&&!std::memcmp(&a.origin,&b.origin,12)&&!std::memcmp(&a.angles,&b.angles,12)
                &&a.root==b.root&&!std::memcmp(&a.rootValue,&b.rootValue,sizeof(a.rootValue));
        }
        class Box
        {
        public:
            Box(const Shape& source,const D::Box& geometry):geometry_(geometry),handle_(source.handle),model_(source.model),flags_((source.flags&~0x100)|3),
                low_(Native(geometry.bounds.mins)),high_(Native(geometry.bounds.maxs)),
                origin_(Native(geometry.pose.origin)),angles_(Native(geometry.pose.angles)){}
            // No virtual destructor. The proxy owns its custom query callback;
            // original entity callbacks are never forwarded with a changed ray.
            // Unexpected native branches refuse the result.
            virtual void* GetEntityHandle(){return handle_;}
            virtual const Q::Vec& OBBMins()const{return low_;}
            virtual const Q::Vec& OBBMaxs()const{return high_;}
            virtual void TriggerBounds(Q::Vec*,Q::Vec*)const{unexpected_=true;}
            virtual bool TestCollision(const Q::Ray& ray,Q::Word,Q::Trace& trace)
            {
                ++geometryCalls_;
                Q::Trace value;if(!D::TraceBoxGeometry(geometry_,ray,value)){unexpected_=true;return false;}
                // Keep engine-initialized surface/entity fields. The native
                // caller subsequently supplies studio metadata and attribution.
                std::memcpy(&trace,&value,offsetof(Q::Trace,surface));
                return value.fraction<1||value.startsolid||value.allsolid;
            }
            virtual bool TestHitboxes(const Q::Ray&,Q::Word,Q::Trace&){unexpected_=true;return false;}
            virtual int ModelIndex(){unexpected_=true;return -1;}
            virtual void* Model(){++modelReads_;return model_;}
            virtual const Q::Vec& Origin()const{return origin_;}
            virtual const Q::Vec& Angles()const{return angles_;}
            virtual const Matrix& Transform()const{unexpected_=true;return unusedMatrix_;}
            virtual int Solid()const{return 3;}
            virtual int Flags()const{return flags_;}
            virtual void* ClientUnknown(){unexpected_=true;return nullptr;}
            virtual int Group()const{unexpected_=true;return 0;}
            virtual void WorldBounds(Q::Vec*,Q::Vec*){unexpected_=true;}
            virtual bool TouchTrigger(int)const{unexpected_=true;return false;}
            virtual const Matrix* Root()const{unexpected_=true;return nullptr;}
            virtual void* Physics()const{unexpected_=true;return nullptr;}
            bool Unexpected()const{return unexpected_;}
            bool Consumed(bool excluded)const{return !unexpected_&&modelReads_&&geometryCalls_==unsigned(!excluded);}
        private:
            D::Box geometry_;void* handle_;void* model_;int flags_;Q::Vec low_,high_,origin_,angles_;
            Matrix unusedMatrix_;mutable bool unexpected_=false;
            unsigned modelReads_=0,geometryCalls_=0;
        };
    }
    bool Adapter::ClipTransformedBox(const Q::Ray& ray,Q::Word mask,void* object,const G::Pose& sourceToQuery,D::Hit& output)
    {
        if(!Ready())return false;
        reason_="remote-box-invalid-input";
        Q::Ray original;std::memcpy(&original,&ray,sizeof(original));const auto transform=sourceToQuery;
        D::Box validation;validation.pose=transform;D::Box checked;
        if(!object||!Valid(original)||!D::CenterBox(validation,checked))return false;
        if(mask&0x40000000){reason_="remote-box-hitbox-unsupported";return false;}
        struct Depth {unsigned& value;explicit Depth(unsigned& v):value(v){++value;}~Depth(){--value;}} depth(depth_);
        auto capture=[&](Shape& shape){
            const auto result=Capture(object,fault_,original.isRay!=0,shape,reason_);
            if(result==Read::Fault){fault_=true;reason_="native-collideable-fault";}
            return result==Read::Ready&&!fault_;};
        Shape before;if(!capture(before))return false;
        D::Box input,centered;input.bounds={Value(before.low),Value(before.high)};input.pose=transform;
        // BBox is world-aligned at its source. The entity's visual angles must
        // NOT rotate its original bounds before applying the portal transform.
        input.pose.origin=G::Add(G::Apply(transform.rotation,Value(before.origin)),transform.origin);
        if(before.solid==3)
        {
            G::Pose local;local.origin=Value(before.origin);local.angles=Value(before.angles);local.rotation=G::Rotation(local.angles);
            input.pose=G::Compose(transform,local);
        }
        else if(before.root)
        {
            // root * (inverse(root) * CollisionOrigin + localCorner) =
            // CollisionOrigin + root.rotation * localCorner. Parent translation
            // cancels; do not add it again or rotate the absolute entity origin.
            // Keep the original query hull in common space. Native root BBox
            // co-rotates its extents; that behavior is not a full-hull portal
            // transform, so this uses the existing complete SAT adaptation.
            auto local=before.rootPose;local.origin=Value(before.origin);
            input.pose=G::Compose(transform,local);
        }
        if(!D::CenterBox(input,centered)){reason_="remote-box-transform-unavailable";return false;}
        D::Hit candidate;
        if(before.model)
        {
            if(!WithStudioModel(before.studio,mask,[&](const C::Header& header,D::Hit& hit)
            {
                // Loading the header can change source state. Preserve the
                // already-captured geometry only when the borrow still agrees.
                Shape ready;if(!capture(ready))return fault_?C::Use::Fault:C::Use::Unavailable;
                if(!Same(before,ready)){reason_="remote-box-state-changed";return C::Use::Unavailable;}
                if(!StudioBindingCurrent()){reason_="studio-cache-engine-binding-changed";return C::Use::Unavailable;}
                Box proxy(before,centered);
                if(!Clip(original,mask,&proxy,hit))return fault_?C::Use::Fault:C::Use::Unavailable;
                if(!proxy.Consumed((mask&header.contents)==0)){reason_="remote-box-dispatch-unavailable";return C::Use::Unavailable;}
                return C::Use::Complete;
            },candidate))return false;
        }
        else
        {
            Box proxy(before,centered);if(!Clip(original,mask,&proxy,candidate))return false;
            if(proxy.Unexpected()){reason_="remote-box-unexpected-branch";return false;}
            if((before.flags&0x100)&&!proxy.Consumed(false)){reason_="remote-box-dispatch-unavailable";return false;}
        }
        Shape after;if(!capture(after))return false;
        if(!Same(before,after)){reason_="remote-box-state-changed";return false;}
        if(before.model&&!StudioBindingCurrent()){reason_="studio-cache-engine-binding-changed";return false;}
        candidate.rootBox=before.root!=nullptr;
        output=std::move(candidate);reason_=before.solid==2?"complete-transformed-bbox":"complete-transformed-obb";return true;
    }
}
