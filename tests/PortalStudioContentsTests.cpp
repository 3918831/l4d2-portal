#include "fixtures/PortalStudioContentsFixture.h"
#include <cstdio>
#include <limits>
namespace S=PortalStudioContents;using StudioContentsTest::Memory;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
int main()
{
    unsigned groups=0;const char* reason=nullptr;
    Memory m;S::Snapshot original;CHECK(S::Capture(m,m.base,original,reason));
    CHECK(original.Ready()&&original.Header().boneCount==3&&original.Header().length==std::int32_t(m.bytes.size()));
    CHECK(original.Header().contents==0x80000009&&original.Header().surface==0xffff);
    CHECK((original.Bones()==std::vector<unsigned>{1,0,0x80000002}));++groups;
    std::vector<unsigned> resolved{123};CHECK(S::ResolveLegacy(original,{0,1,2,3,0,3},resolved));
    CHECK((resolved==std::vector<unsigned>{0x80000009,1,0,0x80000002,0x80000009,0x80000002}));++groups;
    for(unsigned bad:{4u,0x80000000u,0xffffffffu}){auto out=resolved;CHECK(!S::ResolveLegacy(original,{0,bad},out)&&out==resolved);}++groups;
    {auto out=resolved;CHECK(!S::ResolveLegacy({}, {0},out)&&out==resolved);CHECK(!S::ResolveLegacy(original,{},out)&&out==resolved);
     CHECK(!S::ResolveLegacy(original,std::vector<unsigned>(S::kMaxConvexes+1),out)&&out==resolved);
     CHECK(S::ResolveLegacy(original,std::vector<unsigned>(S::kMaxConvexes,3),out)&&out.size()==S::kMaxConvexes&&out.back()==0x80000002);++groups;}
    {auto copy=original;m.Bone(0,42);CHECK(copy.Bones()[0]==1&&S::Same(copy,original));S::Snapshot current;
     CHECK(S::Capture(m,m.base,current,reason)&&!S::Same(current,original));m.Bone(0,1);++groups;}
    {Memory zero(0);S::Snapshot value;CHECK(S::Capture(zero,zero.base,value,reason)&&value.Bones().empty());
     CHECK(S::ResolveLegacy(value,{0},resolved)&&resolved[0]==0x80000009);CHECK(!S::ResolveLegacy(value,{1},resolved));++groups;}
    {Memory maximum(S::kMaxBones);S::Snapshot value;CHECK(S::Capture(maximum,maximum.base,value,reason));
     CHECK(S::ResolveLegacy(value,{S::kMaxBones},resolved)&&resolved[0]==0x80000002);++groups;}
    auto refused=[&](Memory& input){auto output=original;const bool ok=S::Capture(input,input.base,output,reason);return !ok&&S::Same(output,original);};
    for(int count:{-1,int(S::kMaxBones+1),INT32_MAX}){Memory bad;bad.Put(0x9c,count);CHECK(refused(bad));}++groups;
    for(int length:{0,-1,0x18d,int(S::kMaxModelBytes+1),INT32_MAX}){Memory bad;bad.Put(0x4c,length);CHECK(refused(bad));}++groups;
    {Memory bad;bad.Put<std::int32_t>(0x4c,0x90);bool beyond=false;
     bad.during=[&](std::uintptr_t at,unsigned){beyond|=at>=bad.base+0x90;};
     CHECK(refused(bad)&&!beyond);++groups;}
    for(int offset:{-1,0,0x18d,INT32_MAX}){Memory bad;bad.Put(0xa0,offset);CHECK(refused(bad));}++groups;
    {Memory bad;bad.Put<std::int32_t>(0x4c,std::int32_t(bad.bytes.size()-1));CHECK(refused(bad));++groups;}
    {Memory bad;bad.Put<std::int32_t>(0xa0,0x204);CHECK(refused(bad));++groups;}
    {Memory bad;bad.bytes.resize(0x18d);CHECK(refused(bad));++groups;}
    {Memory bad;bad.base=UINT32_MAX-0x190;CHECK(refused(bad));bad.base=0;CHECK(refused(bad));++groups;}
    for(unsigned at:{0x4cu,0x9cu,0xa0u,0x14cu,0x18cu,0x2b4u,0x38cu,0x464u})
    {Memory bad;bad.denied=bad.base+at;CHECK(refused(bad));bad.denied=0;bad.failed=bad.base+at;CHECK(refused(bad));}++groups;
    for(unsigned at:{0x4cu,0x9cu,0xa0u,0x14cu,0x18cu,0x2b4u,0x38cu,0x464u})
    {
        Memory changing;unsigned hits=0;changing.during=[&](std::uintptr_t address,unsigned){if(address==changing.base+at&&++hits==2)changing.bytes[at]^=1;};
        CHECK(refused(changing));
    }++groups;
    {Memory zero;zero.Put<unsigned>(0x14c,0);zero.Put<std::uint16_t>(0x18c,0);S::Snapshot value;
     CHECK(S::Capture(zero,zero.base,value,reason)&&S::ResolveLegacy(value,{0,2},resolved)&&resolved[0]==0&&resolved[1]==0);++groups;}
    {Memory a;S::Snapshot b;CHECK(S::Capture(a,a.base,b,reason));a.base+=0x1000;S::Snapshot c;
     CHECK(S::Capture(a,a.base,c,reason)&&S::Same(b,c));CHECK(!S::Same({},b));++groups;}
    std::printf("PortalStudioContents: %u groups passed; length/IDs/full words/transaction/stability checked.\n",groups);
}
