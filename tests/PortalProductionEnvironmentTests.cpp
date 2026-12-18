#include "fixtures/PortalProductionEnvironmentFixture.h"
int main()
{
    // One source pair, both orientations live for the same movement command.
    {
        Fixture f;f.Select();
        V::Environment reverse{Adapter(f.native)};
        assert(reverse.Select(f.input,1,f.Live(),f.Save())==E::Status::Ok);
        const auto other=reverse.Bound().query;
        const auto built=f.native.built;
        auto forward=f.Call(),back=forward;
        back.entrySide=1;back.request.version={other.version.map,other.version.pair};
        assert(other.version.pair!=forward.request.version.pair);
        A::Gate second;assert(second.Bind(other));
        {
            A::CommandScope a(f.gate,f.player,f.execution),b(second,f.player,f.execution);
            assert(reverse.Static(second,a.Get(),back,{},f.Live()).status!=S::Status::CompleteStatic);
            assert(f.environment.Static(f.gate,a.Get(),forward,{},f.Live()).status==S::Status::CompleteStatic);
            back.request.ray.start[0]+=400;
            assert(reverse.Static(second,b.Get(),back,{},f.Live()).status==S::Status::CompleteStatic);
            assert(f.environment.Static(f.gate,a.Get(),forward,{},f.Live()).status==S::Status::CompleteStatic);
        }
        assert(f.native.built==built&&!f.native.destroyed);
        assert(f.environment.Retire()==E::Status::Ok&&reverse.Current(other,f.Live()));
        assert(reverse.Retire()==E::Status::Ok&&f.native.destroyed==built);
    }
    {Fixture f;f.Select();const auto first=f.environment.Bound();const auto models=f.native.built;
     f.Select();assert(f.saves==1&&f.native.built==models);
     f.Select(1);const auto second=f.environment.Bound();assert(second.query.version.pair>first.query.version.pair&&second.query.entrySide==1&&second.source.pair==first.source.pair);
     assert(f.native.destroyed==models&&!f.environment.Current(first.query,f.Live()));f.Select(0);
     assert(f.environment.Bound().query.version.pair>second.query.version.pair&&f.saves==3);
     assert(f.environment.Retire()==E::Status::Ok&&f.native.built==f.native.destroyed);}
    {Fixture f;f.Select();auto call=f.Call();auto claimed=f.environment.Bound().query;claimed.entrySide=1;assert(f.gate.Bind(claimed));
     {A::CommandScope scope(f.gate,f.player,f.execution);auto bad=call;bad.entrySide=1;
      assert(f.gate.Current(scope.Get(),f.player,f.execution,claimed)); // caller/ticket agree, actual owner does not
      assert(f.environment.Static(f.gate,scope.Get(),bad,{},f.Live()).status!=S::Status::CompleteStatic&&f.native.queries==0);}
     call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);
     auto ok=f.environment.Static(f.gate,scope.Get(),call,{},f.Live());assert(ok.status==S::Status::CompleteStatic&&f.native.queries>0);}
    {Fixture f;f.Select();const auto old=f.environment.Bound();const auto models=f.native.built;auto oldLease=f.input;
     f.Publish();assert(!f.environment.Current(old.query,f.Live()));f.Select();assert(f.native.built>models&&f.environment.Bound().query.version.pair>old.query.version.pair);
     assert(f.environment.Select(oldLease,0,f.Live(),f.Save())==E::Status::Inactive&&!f.environment.Current(f.environment.Bound().query,f.Live()));}
    {Fixture f;assert(f.environment.Select(f.input,0,f.Live(),[](const V::Binding&,const E::Snapshot&,const S::Scene&){return false;})==E::Status::SnapshotFailed);
     assert(f.native.built==0&&!f.environment.RestartRequired());f.Select();}
    {Fixture f;assert(f.environment.Select(f.input,0,f.Live(),[&](const V::Binding&,const E::Snapshot&,const S::Scene&){f.store.Revoke();return true;})!=E::Status::Ok);
     assert(f.native.built==0&&!f.environment.RestartRequired());}
    {Fixture f;assert(f.environment.Select(f.input,0,f.Live(),[&](const V::Binding&,const E::Snapshot&,const S::Scene&){assert(f.environment.Retire()==E::Status::Pending);return true;})!=E::Status::Ok);
     assert(f.native.built==0);f.Select();}
    {Fixture f;f.Select();auto call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);
     f.native.during=[&]{assert(f.environment.Retire()==E::Status::Pending);};
     assert(f.environment.Static(f.gate,scope.Get(),call,{},f.Live()).status!=S::Status::CompleteStatic);
     assert(f.native.built==f.native.destroyed);f.native.during={};f.Select();}
    {Fixture f;f.Select();auto call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);f.native.fail=true;
     assert(f.environment.Static(f.gate,scope.Get(),call,{},f.Live()).status!=S::Status::CompleteStatic&&f.environment.RestartRequired());
     ++f.context.version.map;f.Publish();assert(f.environment.Select(f.input,0,f.Live(),f.Save())==E::Status::NativeFailed);}
    {Fixture f;f.Select();const auto old=f.environment.Bound();unsigned models=f.native.built;
     std::thread t([&]{assert(f.environment.Select(f.input,1,f.Live(),f.Save())==E::Status::WrongThread);assert(f.environment.Retire()==E::Status::WrongThread);});t.join();
     assert(f.environment.Current(old.query,f.Live())&&f.native.built==models);}
    {Fixture a,b;a.Select();b.Select();assert(a.environment.Bound().query.version.pair!=b.environment.Bound().query.version.pair);
     assert(!a.environment.Current(b.environment.Bound().query,a.Live()));}
    {Fixture f;f.Select();auto call=f.Call();call.request.type=S::TraceType::FilterProps;A::CommandScope scope(f.gate,f.player,f.execution);
     PortalStaticQueryOwner::Callbacks callbacks;callbacks.prop=[&](const S::Item&,S::Q::Word){f.store.Revoke();return S::Filter::Allow;};
     assert(f.environment.Static(f.gate,scope.Get(),call,callbacks,f.Live()).status!=S::Status::CompleteStatic);}
    {Fixture f;f.Select();auto call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);
     f.native.during=[&]{assert(f.environment.Select(f.input,1,f.Live(),f.Save())==E::Status::Busy);};
     assert(f.environment.Static(f.gate,scope.Get(),call,{},f.Live()).status==S::Status::CompleteStatic&&f.saves==1);}
    {Fixture f;f.Select();const auto built=f.native.built;
     assert(f.environment.Select(f.input,0,[&](const L::Lease&){assert(f.environment.Retire()==E::Status::Ok);return true;},f.Save())==E::Status::Inactive);
     assert(f.native.built==built&&f.native.destroyed==built);}
    {Fixture f;f.Select();auto call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);
     call.kind=R::Kind::Ground;C::GroundInput ground;ground.sweep={{4,0,0},{-4,0,0},{-1,-1,-1},{1,1,1}};ground.mask=1;
     assert(f.environment.Ground(f.gate,scope.Get(),call,{},ground,f.Live()).status==C::Status::CompleteValue);
     call.kind=R::Kind::Position;C::Sweep stationary{{4,0,0},{4,0,0},{-1,-1,-1},{1,1,1}};
     unsigned masks=0;auto mask=[&](S::Q::Word& out){++masks;out=1;return true;};
     assert(f.environment.Position(f.gate,scope.Get(),call,{},stationary,mask,{},f.Live()).status==C::Status::CompleteValue&&masks==2);
     f.store.Revoke();const auto queries=f.native.queries;
     assert(f.environment.Position(f.gate,scope.Get(),call,{},stationary,mask,{},f.Live()).status==C::Status::Unavailable&&f.native.queries==queries);}
    {Fixture f;f.Select(1);std::array<G::Frame,2> frames;
     assert(f.environment.CollisionFrames(f.environment.Bound().query,f.Live(),frames)&&frames[0].center.x==400&&frames[1].center.x==0);
     const auto binding=f.environment.Bound().query;f.store.Revoke();frames[0].center.x=999;
     assert(!f.environment.CollisionFrames(binding,f.Live(),frames)&&frames[0].center.x==999);}
    {Fixture f;f.Select();auto call=f.Call();A::CommandScope scope(f.gate,f.player,f.execution);
     f.native.during=[&]{assert(f.environment.ReportNativeFailure()==E::Status::NativeFailed);};
     assert(f.environment.Static(f.gate,scope.Get(),call,{},f.Live()).status!=S::Status::CompleteStatic);
     assert(f.environment.RestartRequired()&&f.native.built==f.native.destroyed);
     assert(f.environment.Select(f.input,0,f.Live(),f.Save())==E::Status::NativeFailed);}
    {Fixture f;f.Select();auto call=f.Call();const auto ordinary=call;A::CommandScope scope(f.gate,f.player,f.execution);
     call.request.ray.isRay=1;call.request.ray.extents[0]=.0002f;call.request.ray.extents[1]=.0004f;call.request.ray.extents[2]=.0006f;
     const auto before=f.native.queries;
     assert(f.environment.Static(f.gate,scope.Get(),call,{},f.Live()).status==S::Status::Unavailable);
     assert(f.native.queries==before&&!f.environment.RestartRequired());
     assert(f.environment.Static(f.gate,scope.Get(),ordinary,{},f.Live()).status==S::Status::CompleteStatic);}
    puts("PortalProductionEnvironment: paired directions, ownership and invalidation checks passed.");
}
