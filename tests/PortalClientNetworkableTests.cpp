#include "../src/SDK/L4D2/Entities/IClientNetworkable.h"
#include "../src/SDK/L4D2/Interfaces/ClientEntityList.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <type_traits>

static_assert(sizeof(void*)==4);
static_assert(sizeof(EntityCacheInfo_t)==8);
static_assert(offsetof(EntityCacheInfo_t,m_pNetworkable)==0);
static_assert(offsetof(EntityCacheInfo_t,m_BaseEntitiesIndex)==4);
static_assert(offsetof(EntityCacheInfo_t,m_bDormant)==6);
static_assert(std::is_same_v<decltype(&IClientNetworkable::GetIClientUnknown),
    IClientUnknown* (IClientNetworkable::*)()>);
static_assert(std::is_same_v<decltype(&IClientEntityList::GetClientNetworkableArray),
    EntityCacheInfo_t* (IClientEntityList::*)()>);

struct Controlled final:IClientNetworkable
{
    unsigned calls=0;
    IClientUnknown* GetIClientUnknown() override
    {calls=calls*10+1;return reinterpret_cast<IClientUnknown*>(&calls);}
    ClientClass* GetClientClass() override
    {calls=calls*10+2;return reinterpret_cast<ClientClass*>(this);}
    void NotifyShouldTransmit(ShouldTransmitState_t state) override
    {calls=calls*10+3+static_cast<unsigned>(state);}
    void OnPreDataChanged(DataUpdateType_t) override {}
    void OnDataChanged(DataUpdateType_t) override {}
    void PreDataUpdate(DataUpdateType_t) override {}
    void PostDataUpdate(DataUpdateType_t) override {}
    bool IsDormant()const override{return false;}
    int entindex()const override{return 0;}
    void ReceiveMessage(int,void*) override{}
    void* GetDataTableBasePtr() override{return nullptr;}
    void SetDestroyedOnRecreateEntities() override{}
};

int main()
{
    Controlled fixture;
    IClientNetworkable* p=&fixture;
    void** table=nullptr;
    std::memcpy(&table,p,sizeof(table));
    using Owner=IClientUnknown*(__thiscall*)(IClientNetworkable*);
    using Class=ClientClass*(__thiscall*)(IClientNetworkable*);
    using Notify=void(__thiscall*)(IClientNetworkable*,ShouldTransmitState_t);
    if(reinterpret_cast<Owner>(table[0])(p)!=reinterpret_cast<IClientUnknown*>(&fixture.calls))return 1;
    if(reinterpret_cast<Class>(table[1])(p)!=reinterpret_cast<ClientClass*>(&fixture))return 2;
    reinterpret_cast<Notify>(table[2])(p,SHOULDTRANSMIT_START);
    reinterpret_cast<Notify>(table[2])(p,SHOULDTRANSMIT_END);
    if(fixture.calls!=1234)return 3;
    std::puts("PortalClientNetworkable: slots 0/1/2 and 8-byte cache layout passed on controlled x86.");
}
