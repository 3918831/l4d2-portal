#include "fixtures/PortalProductionEnvironmentFixture.h"
#include "fixtures/PortalBrushModelMemory.h"
#include "../src/Portal/PortalBrushModelCache.h"
namespace B=PortalBrushModelCache;namespace M=PortalBrushModelQuery;
int main()
{
    unsigned groups=0;const auto engine=BrushModelTest::engine;
    {Fixture f;f.Select();BrushModelTest::Memory memory;M::Result out;const auto binding=f.environment.Bound().query;
     const auto ray=f.Call().request.ray;
     assert(f.environment.Brush(binding,f.Live(),memory,engine,2,{},ray,~0u,out)==B::Status::Pending);
     const auto built=f.native.built;assert(f.environment.PrepareBrush(binding,f.Live(),memory).status==B::Status::Ready&&f.native.built==built);
     assert(f.environment.Brush(binding,f.Live(),memory,engine,2,{},ray,~0u,out)==B::Status::Ready);
     f.environment.Retire();out.trace.contents=5;
     assert(f.environment.Brush(binding,f.Live(),memory,engine,2,{},ray,~0u,out)==B::Status::Stale&&out.trace.contents==5);
     f.Select();assert(f.environment.PrepareBrush(f.environment.Bound().query,f.Live(),memory).status==B::Status::Idle);++groups;}
    {Fixture f;f.Select();BrushModelTest::Memory memory;M::Result out;const auto binding=f.environment.Bound().query;const auto ray=f.Call().request.ray;
     assert(f.environment.Brush(binding,f.Live(),memory,engine,2,{},ray,~0u,out)==B::Status::Pending);
     bool once=false;memory.onRead=[&](std::uintptr_t){if(!once){once=true;assert(f.environment.Select(f.input,1,f.Live(),f.Save())==E::Status::Busy);
         assert(f.environment.PrepareBrush(binding,f.Live(),memory).status==B::Status::Busy);f.environment.Retire();}};
     assert(f.environment.PrepareBrush(binding,f.Live(),memory).status==B::Status::Stale&&f.native.built==f.native.destroyed);++groups;}
    {Fixture f;f.Select();BrushModelTest::Memory memory;M::Result out;const auto binding=f.environment.Bound().query;const auto ray=f.Call().request.ray;
     f.environment.Brush(binding,f.Live(),memory,engine,2,{},ray,~0u,out);f.Publish();
     assert(f.environment.PrepareBrush(binding,f.Live(),memory).status==B::Status::Stale);f.Select(1);
     assert(f.environment.PrepareBrush(f.environment.Bound().query,f.Live(),memory).status==B::Status::Idle);++groups;}
    {Fixture f;f.Select();BrushModelTest::Memory memory;const auto binding=f.environment.Bound().query;
     f.environment.ReportNativeFailure();assert(f.environment.PrepareBrush(binding,f.Live(),memory).status==B::Status::Stale);
     assert(f.environment.RestartRequired());++groups;}
    std::printf("PortalEnvironmentBrush: %u behavior groups passed.\n",groups);
}
