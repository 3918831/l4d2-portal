#define NOMINMAX
#include "fixtures/PortalStudioCacheFixture.h"
#include <cstdio>
#include <thread>
#include <stdexcept>
namespace C=PortalStudioCache;
int main()
{
    unsigned groups=0;
    {
        StudioTest::Cache f;C::Adapter c(f.Calls());unsigned calls=0;
        assert(c.With(17,[&](const C::Header& h){++calls;assert(f.refs==4&&f.locks==1);
            assert(h.address==f.header&&h.contents==0x80000009&&h.surface==0xffff);return C::Use::Complete;}));
        assert(calls==1&&f.refs==3&&!f.locks&&f.calls=="rabhrherd"&&!c.Faulted());
        assert(!c.HoldsReference()&&!c.HoldsLock()&&!c.Uncertain());++groups;
    }
    {
        for(int refs:{0,-1,32767,32768}){StudioTest::Cache f;f.refs=refs;C::Adapter c(f.Calls());
            assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));
            assert(f.calls=="r"&&!c.Faulted()&&!c.HoldsReference());}++groups;
    }
    {StudioTest::Cache f;f.refs=32766;C::Adapter c(f.Calls());
     assert(c.With(17,[](const C::Header&){return C::Use::Complete;})&&f.refs==32766);++groups;}
    {
        for(bool invalid:{false,true}){StudioTest::Cache f;f.header=invalid?reinterpret_cast<void*>(1):nullptr;C::Adapter c(f.Calls());
            assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));
            assert(f.refs==3&&!f.locks&&!c.Faulted()&&!c.HoldsReference());}++groups;
    }
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[](const C::Header&){return C::Use::Unavailable;}));
     assert(f.refs==3&&!f.locks&&!c.Faulted());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[](const C::Header&)->C::Use{throw std::runtime_error("fixture");}));
     assert(f.refs==3&&!f.locks&&!c.Faulted());++groups;}
    {
        for(int mode=0;mode<3;++mode){StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[&](const C::Header&){
            if(mode==0)f.header=f.other.data();if(mode==1)f.Metadata(2,0xffff);if(mode==2)f.Metadata(0x80000009,17);
            return C::Use::Complete;}));assert(f.refs==3&&!f.locks&&!c.Faulted());}++groups;
    }
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(c.With(17,[&](const C::Header&){
        assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));
        assert(!c.Bind(nullptr,0));return C::Use::Complete;}));assert(f.refs==3&&!f.locks);++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());std::thread thread([&]{assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));});
     thread.join();assert(f.calls.empty()&&!c.Faulted());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(0xffff,[](const C::Header&){assert(false);return C::Use::Complete;}));
     assert(!c.With(17,{})&&f.calls.empty());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());f.table[7]=nullptr;
     assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;})&&!c.Faulted()&&f.calls.empty());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[&](const C::Header&){f.table[27]=nullptr;return C::Use::Complete;}));
     assert(c.Faulted()&&c.HoldsLock()&&c.HoldsReference()&&c.Uncertain()&&f.calls=="rabh");++groups;}
    {
        for(char stage:std::string("rabh ed")){if(stage==' ')continue;StudioTest::Cache f;f.fail=stage;C::Adapter c(f.Calls());
            assert(!c.With(17,[](const C::Header&){return C::Use::Complete;})&&c.Faulted());
            const auto calls=f.calls;assert(!c.With(17,[](const C::Header&){return C::Use::Complete;})&&f.calls==calls);
            assert(!c.Bind(nullptr,0));assert(stage=='r'||c.Uncertain());}++groups;
    }
    {StudioTest::Cache f;f.wrongAdd=true;C::Adapter c(f.Calls());assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));
     assert(c.Faulted()&&c.Uncertain()&&f.calls=="ra");++groups;}
    {StudioTest::Cache f;f.wrongRelease=true;C::Adapter c(f.Calls());assert(!c.With(17,[](const C::Header&){return C::Use::Complete;}));
     assert(c.Faulted()&&c.Uncertain()&&!c.HoldsLock());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[](const C::Header&){return C::Use::Fault;}));
     assert(c.Faulted()&&c.HoldsReference()&&c.HoldsLock()&&c.Uncertain()&&f.calls=="rabh");++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[&](const C::Header&){f.refs=1;return C::Use::Complete;}));
     assert(!c.Faulted()&&!f.refs&&!f.locks&&!c.HoldsReference()&&!c.HoldsLock());++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(!c.With(17,[&](const C::Header&){f.refs=0;return C::Use::Complete;}));
     assert(c.Faulted()&&c.HoldsReference()&&c.HoldsLock()&&c.Uncertain()&&f.calls.back()=='r');++groups;}
    {StudioTest::Cache f;C::Adapter c(f.Calls());assert(c.With(17,[&](const C::Header&){++f.refs;return C::Use::Complete;}));
     assert(f.refs==4&&!f.locks&&!c.Faulted());++groups;}
    {StudioTest::Cache f;C::Adapter c;assert(!c.Bind(&f.view,1)&&!c.Faulted());
     assert(!c.With(17,[](const C::Header&){assert(false);return C::Use::Complete;}));++groups;}
    std::printf("PortalStudioCache: %u behavior groups passed.\n",groups);
}
