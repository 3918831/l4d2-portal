#pragma once
#include "../../src/Portal/PortalDynamicNative.h"
#include <Windows.h>
#include <array>
#include <functional>
namespace BoxTest
{
    namespace N=PortalDynamicNative;namespace D=N::D;namespace Q=N::Q;namespace G=D::G;
    struct Matrix {float rows[3][4]{};};
    // Controlled source-shaped ICollideable. This is not a game object or a
    // substitute for the separate frozen engine caller ABI evidence.
    struct Collider
    {
        Q::Vec low{-16,-16,0},high{16,16,72},origin{10,20,30},angles{45,90,23};
        int solid=2,flags=0;void* handle=reinterpret_cast<void*>(0x12340000);void* model=nullptr;
        unsigned getters=0,angleReads=0;bool exception=false,badReference=false,angleException=false,badAnglesReference=false;
        Matrix matrix;std::function<void()> during;
        void Touch(){++getters;if(exception)RaiseException(0xe0424250,0,0,nullptr);if(during)during();}
        virtual void* Handle(){Touch();return handle;}
        virtual const Q::Vec& Mins()const
        {auto& self=const_cast<Collider&>(*this);self.Touch();return badReference?*reinterpret_cast<const Q::Vec*>(1):low;}
        virtual const Q::Vec& Maxs()const{const_cast<Collider*>(this)->Touch();return high;}
        virtual void TriggerBounds(Q::Vec*,Q::Vec*)const{}
        virtual bool TestCollision(const Q::Ray&,Q::Word,Q::Trace&){return false;}
        virtual bool TestHitboxes(const Q::Ray&,Q::Word,Q::Trace&){return false;}
        virtual int ModelIndex(){return -1;}
        virtual void* Model(){Touch();return model;}
        virtual const Q::Vec& Origin()const{const_cast<Collider*>(this)->Touch();return origin;}
        virtual const Q::Vec& Angles()const
        {auto& self=const_cast<Collider&>(*this);self.Touch();++self.angleReads;
         if(angleException)RaiseException(0xe0424251,0,0,nullptr);
         return badAnglesReference?*reinterpret_cast<const Q::Vec*>(1):angles;}
        virtual const Matrix& Transform()const{return matrix;}
        virtual int Solid()const{const_cast<Collider*>(this)->Touch();return solid;}
        virtual int Flags()const{const_cast<Collider*>(this)->Touch();return flags;}
        virtual void* ClientUnknown(){return nullptr;}
        virtual int Group()const{return 0;}
        virtual void WorldBounds(Q::Vec*,Q::Vec*){}
        virtual bool TouchTrigger(int)const{return false;}
        virtual const Matrix* Root()const{return nullptr;}
        virtual void* Physics()const{return nullptr;}
    };
    inline Q::Ray Ray()
    {
        Q::Ray ray;ray.start[0]=8;ray.start[1]=5;ray.start[2]=40;
        ray.delta[0]=-16;ray.delta[1]=1;ray.delta[2]=2;
        ray.extents[0]=16;ray.extents[1]=13;ray.extents[2]=36;ray.offset[2]=-36;ray.swept=1;
        return ray;
    }
    inline G::Pose Pose(G::V angles={0,90,0}){G::Pose p;p.origin={100,-200,300};p.angles=angles;p.rotation=G::Rotation(angles);return p;}
    inline void __fastcall Enumerate(void*,void*,const Q::Vec&,const Q::Vec&,void*){}
}
