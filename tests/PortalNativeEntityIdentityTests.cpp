#include "../src/Portal/PortalNativeEntityIdentity.h"
#include "../src/Portal/PortalClientRemoval.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <functional>
namespace I=PortalNativeEntityIdentity;
using Domain=PortalStaticMetadata::Domain;
#define CHECK(v) do{if(!(v)){std::fprintf(stderr,"identity:%d: %s\n",__LINE__,#v);std::exit(1);}}while(0)
struct Memory final:PortalBsp::IMemoryReader
{
    mutable std::map<std::uintptr_t,unsigned char> data;
    mutable unsigned handleReads=0;
    bool change=false;
    mutable std::function<void(std::uintptr_t)> during;
    void Put(std::uintptr_t p,std::uint32_t word) {for(unsigned i=0;i<4;++i)data[p+i]=static_cast<unsigned char>(word>>(8*i));}
    bool IsReadableRange(std::uintptr_t p,std::size_t n)const override
    {for(std::size_t i=0;i<n;++i)if(!data.count(p+i))return false;return true;}
    bool Read(std::uintptr_t p,void* out,std::size_t n)const override
    {
        if(!IsReadableRange(p,n))return false;
        if(during)during(p);
        if(p==0x203a0&&change&&++handleReads==2)data[p+2]=0x22;
        auto* b=static_cast<unsigned char*>(out);for(std::size_t i=0;i<n;++i)b[i]=data.at(p+i);return true;
    }
};
static Memory Server()
{Memory m;m.Put(0x20000,0x30000);m.Put(0x30008,0x1002c070);m.Put(0x203a0,0x00120001);return m;}
static constexpr std::uintptr_t clientList=0x90014,clientTable=0xa0000,clientInfo=0x80014;
static constexpr std::uint32_t clientHandle=0xf1234001;
static Memory ClientList(std::uint32_t handle=clientHandle)
{
    auto m=Server();m.Put(0x30008,0x10042110);m.Put(0x20178,handle);
    m.Put(clientList,clientTable);m.Put(clientTable+8,0x100bb4c0);
    const auto info=clientList-0x10010+(handle&0xfff)*16;
    m.Put(info,0x20000);m.Put(info+4,handle>>12);return m;
}
static constexpr std::uintptr_t serverList=0x107e0760,serverGlobal=0x1075e9b8;
static constexpr std::uint32_t serverHandle=0xf2345ffe;
static Memory ServerList(std::uint32_t handle=serverHandle)
{
    auto m=Server();m.Put(0x203a0,handle);m.Put(serverGlobal,serverList);
    m.Put(serverList,0x105f3a78);
    const auto info=serverList+4+(handle&0xfff)*16;
    m.Put(info,0x20000);m.Put(info+4,handle>>12);return m;
}
static unsigned ClientBindingTests()
{
    using W=std::uint32_t;
    using Status=I::ClientStatus;
    constexpr W module=0x10000000,list=module+0x74a574,methods=0x60000,table=0x60040,queue=list+0x8044;
    const I::ClientBinding bindings[]={{0x82345001,0x20000},{0,0x21000},{0xffec9800,0x22000}};
    auto slot=[=](W h){return list-0x10010+(h&0xfff)*16;};
    unsigned cases=0;
    for(unsigned count=1;count<=3;++count)for(unsigned mode=0;mode<=18;++mode)
    {
        Memory m;
        m.Put(list-0x10014,methods);m.Put(methods,module+0xbb8c0);m.Put(methods+4,module+0xbb9e0);
        m.Put(list,table);m.Put(table+8,module+0xbb4c0);
        // Individually valid replacements isolate pointer equality from
        // unreadable memory and from a different implementation.
        m.Put(table+16+8,module+0xbb4c0);m.Put(0x44008,module+0x42110);m.Put(0x4401c,module+0x19510);
        for(unsigned j=0;j<24;j+=4)m.Put(queue+j,0);
        for(auto b:bindings)
        {
            const W primary=0x40000+W(b.entity-0x20000);
            m.Put(slot(b.handle),W(b.entity));m.Put(slot(b.handle)+4,b.handle>>12);
            m.Put(b.entity,primary);m.Put(primary+8,module+0x42110);m.Put(primary+28,module+0x19510);
            m.Put(b.entity+0x178,b.handle);m.Put(b.entity+0xd8,0);
        }
        const auto& last=bindings[count-1];
        if(mode==1)
        {
            m.Put(queue,0x61000);m.Put(queue+4,1);m.Put(queue+12,1);m.Put(queue+16,0x61000);
            m.Put(queue+20,1);m.Put(0x61000,W(last.entity));
        }
        PortalClientRemoval::Window removals;
        CHECK(removals.Open(m,module,list));
        unsigned listReads=0,methodReads=0,reads=0;bool touched=false;
        m.during=[&](std::uintptr_t p){
            ++reads;if(p==list)++listReads;if(p==table+8)++methodReads;
            if(touched||p!=last.entity+0xd8)return;
            touched=true;
            switch(mode)
            {
            case 2:m.Put(0x20000,0x44000);break;
            case 3:m.Put(0x40008,0);break;
            case 4:m.Put(0x20178,bindings[0].handle^(1u<<30));break;
            case 5:m.Put(slot(bindings[0].handle),0x23000);break;
            case 6:m.Put(slot(bindings[0].handle)+4,(bindings[0].handle>>12)^(1u<<18));break;
            case 7:m.Put(list,table+16);break;
            case 8:m.Put(table+8,0);break;
            case 9:m.Put(queue+20,1);break;
            case 10:m.Put(p,1);break;
            case 11:m.Put(p,0xfffffffe);break;
            }
        };
        if(mode==12)m.Put(last.entity+0x178,last.handle^(1u<<31));
        if(mode==13)m.Put(0x4001c,0);
        if(mode==14)m.Put(slot(last.handle),0);
        if(mode==15)m.Put(queue+20,2);
        const auto check=I::CheckClients(m,mode==16?list-4:list,module,removals,
            mode==17?nullptr:bindings,mode==18?4:count);
        if(mode==0||mode==11)
        {
            CHECK(check.status==Status::Current&&touched);
            CHECK(listReads==2&&methodReads==2&&reads<=6+10*count);
        }
        else if(mode==1||mode==10||mode==13)
            CHECK(check.status==Status::LifetimeUnavailable&&check.index==(mode==13?0:count-1));
        else if(mode==9||mode==15)CHECK(check.status==Status::QueueChanged);
        else CHECK(check.status==Status::Changed);
        if(mode>=2&&mode<=10)CHECK(touched);
        if(mode>=16)CHECK(reads==0);
        ++cases;
    }
    return cases;
}
int main()
{
    std::printf("Client bindings: %u groups passed.\n",ClientBindingTests());
    for(bool client:{false,true})
    {
        auto m=client?ClientList():ServerList();
        auto lookup=[&]{return client?I::ResolveClient(m,clientList,0x10000000,clientHandle)
            :I::ResolveServer(m,0x10000000,serverHandle);};
        const auto current=lookup();CHECK(current.primary==0x30000);
        const auto info=client?clientInfo:serverList+4+(serverHandle&0xfff)*16;
        unsigned reads=0;
        m.during=[&](auto p){if(p==info&&++reads==2)m.Put(info,0);};
        auto changed=lookup();
        CHECK(changed.status==I::LookupStatus::Unavailable&&!changed.primary&&!changed.entity);
        const auto absent=lookup();
        CHECK(absent.status==I::LookupStatus::Missing&&!absent.primary&&!absent.entity);
    }
    std::puts("Primary stamps: 2 groups passed.");
    {auto m=Server();auto r=I::Read(m,0x20000,0x10000000,Domain::Server);
     CHECK(r.complete&&r.handle==0x00120001);m.Put(0x203a0,0x00220001);r=I::Read(m,0x20000,0x10000000,Domain::Server);
     CHECK(r.complete&&r.handle==0x00220001);m.Put(0x203a0,0);CHECK(I::Read(m,0x20000,0x10000000,Domain::Server).complete);}
    {auto m=Server();m.Put(0x30008,0x1002c071);CHECK(!I::Read(m,0x20000,0x10000000,Domain::Server).complete);
     CHECK(!I::Read(m,0,0x10000000,Domain::Server).complete);CHECK(!I::Read(m,0x20000,0xfffffff0,Domain::Server).complete);}
    {auto m=Server();m.change=true;CHECK(!I::Read(m,0x20000,0x10000000,Domain::Server).complete);}
    {auto m=Server();m.data.erase(0x203a1);CHECK(!I::Read(m,0x20000,0x10000000,Domain::Server).complete);
     m=Server();m.Put(0x203a0,UINT32_MAX);CHECK(!I::Read(m,0x20000,0x10000000,Domain::Server).complete);}
    {auto m=Server();m.Put(0x30008,0x10042110);m.Put(0x20178,0x13370001);
     auto r=I::Read(m,0x20000,0x10000000,Domain::Client);CHECK(r.complete&&r.handle==0x13370001);
     CHECK(!I::Read(m,0x20000,0x10000000,Domain::Server).complete);
     CHECK(!I::Read(m,0x20000,0x10000000,static_cast<Domain>(99)).complete);}
    {auto m=ClientList();auto r=I::ResolveClient(m,clientList,0x10000000,clientHandle);
     CHECK(r.status==I::LookupStatus::Found&&r.entity==0x20000&&r.handle==clientHandle);
     // Same low twelve bits and network-sized serial fragments are insufficient.
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle^0x10000000).status==I::LookupStatus::Missing);
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle&0xfff).status==I::LookupStatus::Missing);}
    {auto m=ClientList(0);auto r=I::ResolveClient(m,clientList,0x10000000,0);
     CHECK(r.status==I::LookupStatus::Found&&r.handle==0);
     CHECK(I::ResolveClient(m,clientList,0x10000000,UINT32_MAX).status==I::LookupStatus::Missing);}
    {auto m=ClientList();m.Put(clientInfo,0);auto r=I::ResolveClient(m,clientList,0x10000000,clientHandle);
     CHECK(r.status==I::LookupStatus::Missing&&r.entity==0);
     m=ClientList();m.data.erase(clientInfo+4);
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ClientList();m.Put(clientTable+8,0x100bb4c1);
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);
     m=ClientList();m.Put(0x30008,0x1002c070);
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ClientList();m.Put(0x20178,clientHandle^0x10000);
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ClientList();unsigned reads=0;m.during=[&](auto p){if(p==clientInfo&&++reads==2)m.Put(clientInfo,0);};
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);
     m=ClientList();m.during=[&](auto p){if(p==0x20178)m.Put(clientTable+8,0x100bb4c1);};
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ClientList();CHECK(I::ResolveClient(m,0x10,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);
     CHECK(I::ResolveClient(m,clientList,0xfffffff0,clientHandle).status==I::LookupStatus::Unavailable);
     m.Put(clientList,0xfffffffc);CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ClientList();unsigned reads=0;m.Put(clientInfo+4,0);m.during=[&](auto p){if(p==clientInfo&&++reads==2)m.Put(clientInfo+4,clientHandle>>12);};
     CHECK(I::ResolveClient(m,clientList,0x10000000,clientHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();auto r=I::ResolveServer(m,0x10000000,serverHandle);
     CHECK(r.status==I::LookupStatus::Found&&r.entity==0x20000&&r.handle==serverHandle);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle^0x400000).status==I::LookupStatus::Missing);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle&0xfff).status==I::LookupStatus::Missing);}
    {auto m=ServerList(0);auto r=I::ResolveServer(m,0x10000000,0);
     CHECK(r.status==I::LookupStatus::Found&&r.handle==0);
     m=ServerList(0xabcdefff);r=I::ResolveServer(m,0x10000000,0xabcdefff);
     CHECK(r.status==I::LookupStatus::Found&&r.handle==0xabcdefff);
     CHECK(I::ResolveServer(m,0x10000000,UINT32_MAX).status==I::LookupStatus::Missing);}
    {auto m=ServerList();const auto info=serverList+4+(serverHandle&0xfff)*16;m.Put(info,0);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Missing);
     m=ServerList();m.data.erase(info+4);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();m.Put(serverGlobal,serverList+4);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);
     m=ServerList();m.Put(serverList,0x105f3ba8); // base constructor/destructor is not a ready list
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();m.Put(0x203a0,serverHandle^0x1000);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);
     m=ServerList();m.Put(0x30008,0x10042110);
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();const auto info=serverList+4+(serverHandle&0xfff)*16;unsigned reads=0;
     m.during=[&](auto p){if(p==info&&++reads==2)m.Put(info+4,(serverHandle>>12)+1);};
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);
     m=ServerList();m.during=[&](auto p){if(p==0x203a0)m.Put(serverGlobal,0);};
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);
     m=ServerList();m.during=[&](auto p){if(p==0x203a0)m.Put(serverList,0x105f3ba8);};
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();CHECK(I::ResolveServer(m,0,serverHandle).status==I::LookupStatus::Unavailable);
     CHECK(I::ResolveServer(m,0xfffffff0,serverHandle).status==I::LookupStatus::Unavailable);
     m.data.erase(serverGlobal);CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList();const auto info=serverList+4+(serverHandle&0xfff)*16;unsigned reads=0;
     m.Put(info+4,0);m.during=[&](auto p){if(p==info&&++reads==2)m.Put(info+4,serverHandle>>12);};
     CHECK(I::ResolveServer(m,0x10000000,serverHandle).status==I::LookupStatus::Unavailable);}
    {const auto full=0xf23457ffu;auto m=ServerList(full);
     auto found=I::ResolveServerNetworkSlot(m,0x10000000,2047);
     CHECK(found.status==I::LookupStatus::Found&&found.entity==0x20000&&found.handle==full);
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,full).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList(0);auto r=I::ResolveServerNetworkSlot(m,0x10000000,0);
     CHECK(r.status==I::LookupStatus::Found&&!r.handle);
     m.Put(serverList+4,0);
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,0).status==I::LookupStatus::Missing);}
    {auto m=ServerList(0x10000800);
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,2048).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList(0xabcde001);m.Put(serverList+4+16+4,0x1abcde);
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,1).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList(0xabcde001);m.Put(0x203a0,0xabcde001^(1u<<22));
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,1).status==I::LookupStatus::Unavailable);}
    {auto m=ServerList(0xf1234002);unsigned hits=0;
     m.during=[&](auto p){if(p==serverList+4+32&&++hits==2)m.Put(p+4,0x1234);};
     CHECK(I::ResolveServerNetworkSlot(m,0x10000000,2).status==I::LookupStatus::Unavailable);}
    std::puts("PortalNativeEntityIdentity: 27 full-handle/readiness/lookup/reread groups passed.");
}
