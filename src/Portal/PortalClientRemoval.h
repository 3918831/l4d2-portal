#pragma once
#include "PortalMemoryReader.h"
#include <algorithm>
#include <cstring>
#include <vector>

// Short, protected client-list borrow only. Queued addresses are equality
// values, never sources for an entity read. Neither polling nor an unchanged
// queue can replace host notification before immediate release or reuse.
namespace PortalClientRemoval
{
    using W=std::uint32_t;
    using Memory=PortalBsp::IMemoryReader;

    inline bool Unmarked(const Memory& m,std::uintptr_t module,std::uintptr_t entity,W table)
    {
        // Only the verified primary whose base accessor returns this.
        W method,flags;
        return module&&module<=UINT32_MAX-0x19510&&entity&&entity<=UINT32_MAX-0xdc
            &&table&&table<=UINT32_MAX-32
            &&m.Read(table+28,&method,4)&&method==module+0x19510
            &&m.Read(entity+0xd8,&flags,4)&&!(flags&1u);
    }

    class Window final
    {
        struct Queue {W data,capacity,grow,count,mirror,depth;};
        static_assert(sizeof(Queue)==24);
        W list_=0,callbacks_=0;
        Queue state_{};
        std::vector<W> pending_;
        static bool Header(const Memory& m,W list,W client,W& callbacks,Queue& q)
        {
            // VClientEntityList003 is the secondary base at +10014h.
            W methods[2];
            return m.Read(list-0x10014,&callbacks,4)&&callbacks&&callbacks<=UINT32_MAX-8
                &&m.Read(callbacks,methods,sizeof(methods))
                &&methods[0]==client+0xbb8c0&&methods[1]==client+0xbb9e0
                &&m.Read(list+0x8044,&q,sizeof(q));
        }
        static bool Copy(const Memory& m,const Queue& q,std::vector<W>& values)
        {
            if(q.depth>INT32_MAX||q.count>4096||q.count>q.capacity)return false;
            if(!q.count)return true;
            // During drain earlier entries may already have been freed and
            // the current entry can have its mark cleared before Release.
            if(!q.depth||!q.data||q.data>UINT32_MAX-4*q.count)return false;
            values.resize(q.count);
            if(!m.Read(q.data,values.data(),4*q.count))return false;
            std::sort(values.begin(),values.end());
            return values.front()&&std::adjacent_find(values.begin(),values.end())==values.end();
        }
    public:
        bool Open(const Memory& m,std::uintptr_t client,std::uintptr_t list)
        {
            if(list_||!client||client>UINT32_MAX-0x7525d0||list!=client+0x74a574
                ||!Header(m,W(list),W(client),callbacks_,state_)||!Copy(m,state_,pending_))return false;
            list_=W(list);
            return Unchanged(m);
        }
        bool Active()const{return list_!=0;}
        bool Matches(std::uintptr_t client,std::uintptr_t list)const
        {return Active()&&list==list_&&client==list_-0x74a574;}
        bool Includes(W entity)const
        {
            return std::binary_search(pending_.begin(),pending_.end(),entity);
        }
        bool Stable(const Memory& m)const
        {
            Queue q;
            return list_&&m.Read(list_+0x8044,&q,sizeof(q))&&!std::memcmp(&q,&state_,sizeof(q));
        }
        bool Unchanged(const Memory& m)const
        {
            W callbacks;
            Queue q;
            std::vector<W> values;
            return list_&&Header(m,list_,list_-0x74a574,callbacks,q)&&callbacks==callbacks_
                &&!std::memcmp(&q,&state_,sizeof(q))&&Copy(m,q,values)&&values==pending_
                &&(!q.count||Stable(m));
        }
    };
}
