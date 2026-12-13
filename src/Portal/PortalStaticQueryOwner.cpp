#include "PortalStaticQueryOwner.h"
#include "PortalBrushMetadata.h"
#include "PortalDisplacement.h"
namespace PortalStaticQueryOwner
{
    namespace
    {
        bool Same(S::G::V a,S::G::V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
        bool Matches(const E::Snapshot& models,const S::Scene& scene)
        {
            if(!S::ValidScene(scene)||models.models.empty()||models.models.size()>2048
                ||models.version.map!=scene.version.map||models.version.pair!=scene.version.pair
                ||models.calibrated!=scene.calibrated)return false;
            for(unsigned side=0;side<2;++side)
            {
                if(models.completeKinds[side]!=scene.coverage[side].completeKinds
                    ||!Same(models.collision[side].center,scene.collision[side].center)
                    ||!Same(models.collision[side].angles,scene.collision[side].angles)
                    ||models.aperture[side].count!=scene.aperture[side].count)return false;
                for(unsigned i=0;i<scene.aperture[side].count;++i)
                    if(models.aperture[side].vertices[i].left!=scene.aperture[side].vertices[i].left
                        ||models.aperture[side].vertices[i].up!=scene.aperture[side].vertices[i].up)return false;
            }
            std::vector<bool> used(models.models.size(),false);
            for(const auto& records:scene.props)for(const auto& record:records)if(record.outputPieces)
            {
                if(record.item>=scene.items.size())return false;
                const auto model=scene.items[record.item].model;
                if(model>=models.models.size()||models.models[model].pieces.size()!=record.outputPieces)return false;
            }
            for(const auto& item:scene.items)
            {
                if(item.querySpace||item.model>=models.models.size()||used[item.model])return false;
                const auto& model=models.models[item.model];
                if((model.pieces.empty()&&model.triangles.empty())||model.origin.x||model.origin.y||model.origin.z
                    ||model.angles.x||model.angles.y||model.angles.z)return false;
                if(!PortalBrushMetadata::ValidBinding(model.pieces,item,scene.version.map))return false;
                if((item.kind==S::Kind::Displacement)!=!model.triangles.empty())return false;
                if(!model.triangles.empty())
                {
                    if(!model.pieces.empty()||!item.contentsKnown||item.surfaces.size()!=1||!item.surfaces[0].complete)return false;
                    for(const auto& t:model.triangles)
                        if(t.source!=item.sourceIndex||t.contents!=item.contents||item.rayEnabled!=!(t.flags&8)
                            ||item.hullEnabled!=!(t.flags&4)||item.surfaces[0].displacement!=PortalDisplacement::TraceFlags(t.triangleFlags)
                            ||int(item.surfaces[0].props)!=((PortalDisplacement::TraceFlags(t.triangleFlags)&0x10)?t.surfaceBack:t.surface))return false;
                }
                used[item.model]=true;
            }
            for(unsigned i=0;i<models.models.size();++i)if(!used[i]&&(!models.models[i].pieces.empty()||!models.models[i].triangles.empty()))return false;
            return true;
        }
        class Backend final:public S::Backend
        {
        public:
            Backend(E::Environment& environment,S::Version version,const Callbacks& callbacks)
                :environment_(environment),version_(version),callbacks_(callbacks){}
            bool Current(S::Version version)const override
            {
                auto ready=[&]{return version.map==version_.map&&version.pair==version_.pair
                    &&environment_.CurrentPhase()==E::Phase::Ready
                    &&bool(environment_.Describe({version.map,version.pair}));};
                if(!ready())return false;
                return !callbacks_.current||(callbacks_.current()&&ready());
            }
            bool Trace(const S::Item& item,const S::Q::Ray& ray,const S::G::Pose& pose,S::Hit& hit)override
            {
                const auto values=environment_.Describe({version_.map,version_.pair});
                if(!values||item.model>=values->models.size())return false;
                const S::Q::Vec origin{float(pose.origin.x),float(pose.origin.y),float(pose.origin.z)};
                const S::Q::Vec angles{float(pose.angles.x),float(pose.angles.y),float(pose.angles.z)};
                E::ValueReceipt receipt;
                if(environment_.QueryModelAt({version_.map,version_.pair},item.model,ray,origin,angles,hit.trace,&receipt)
                    !=E::Status::Ok)return false;
                if(receipt.used)hit.value={true,false,item.model,receipt.piece,unsigned(receipt.feature.kind),receipt.triangles};
                if(!receipt.used&&!item.faces.empty()&&hit.trace.fraction==1&&!hit.trace.startsolid&&!hit.trace.allsolid
                    &&PortalBrushMetadata::CenterSegmentMayIntersect(values->models[item.model].pieces,ray,pose))return false;
                if(!item.faces.empty())hit.surface=receipt.used
                    ?PortalBrushMetadata::ResolveValue(values->models[item.model].pieces,item,ray,pose,receipt.piece,receipt.feature,hit.trace,hit.value.generatedSurface)
                    :PortalBrushMetadata::ResolveTrace(values->models[item.model].pieces,item,ray,pose,hit.trace);
                else if(item.kind==S::Kind::Displacement)
                {
                    if(receipt.used)
                    {if(!receipt.triangles||!PortalDisplacement::ResolveValue(values->models[item.model].triangles,receipt.piece,receipt.feature,hit.trace,hit.value.generatedSurface))return false;}
                    else if(!PortalDisplacement::ResolveTrace(values->models[item.model].triangles,ray,pose,hit.trace))return false;
                }
                else if(item.surfaces.size()>1&&callbacks_.surface)hit.surface=callbacks_.surface(item,hit.trace);
                return true;
            }
            S::Filter FilterProp(const S::Item& item,S::Q::Word mask)override
            {return callbacks_.prop?callbacks_.prop(item,mask):S::Filter::Unavailable;}
        private:
            E::Environment& environment_;
            S::Version version_;
            const Callbacks& callbacks_;
        };
    }
    E::Status Owner::Prepare(const E::Snapshot& models,const S::Scene& scene,
        const std::function<bool(const E::Snapshot&,const S::Scene&)>& persist)
    {
        if(!environment_.IsOwnerThread())return E::Status::WrongThread;
        if(environment_.CurrentPhase()==E::Phase::Poisoned)return E::Status::NativeFailed;
        if(environment_.CurrentPhase()!=E::Phase::Empty)return E::Status::Busy;
        std::shared_ptr<const S::Scene> copy;
        E::Snapshot prepared;
        try
        {
            if(!persist||!Matches(models,scene))return E::Status::InvalidInput;
            prepared=models;S::Scene bound=scene;
            const auto pose=S::G::Link(scene.collision[0],scene.collision[1]);
            for(auto& item:bound.items)if(item.group==S::G::Remote)
            {
                for(auto& piece:prepared.models[item.model].pieces)
                    if(!PortalStaticGeometry::TransformConvex(piece,pose.rotation,pose.origin,piece))return E::Status::InvalidInput;
                for(auto& triangle:prepared.models[item.model].triangles)for(auto& point:triangle.points)
                    point=S::G::Add(S::G::Apply(pose.rotation,point),pose.origin);
                item.querySpace=true;
            }
            copy=std::make_shared<const S::Scene>(std::move(bound));
        }
        catch(...){return E::Status::SnapshotFailed;}
        const auto status=environment_.Prepare(prepared,[&](const E::Snapshot& saved){return persist(saved,*copy);});
        if(status==E::Status::Ok)scene_=std::move(copy);
        return status;
    }
    E::Status Owner::Retire()
    {
        const auto status=environment_.Retire();
        if(status==E::Status::Ok)scene_.reset();
        return status;
    }
    S::Result Owner::Query(const S::Request& request,const Callbacks& callbacks)
    {
        if(!environment_.IsOwnerThread()){S::Result result;result.reason="wrong-thread";return result;}
        // Retire from a filter/resolver may release native models; retain only
        // immutable values here, and recheck owner/version before further use.
        const auto scene=scene_;
        if(!scene)return {};
        Backend backend(environment_,scene->version,callbacks);
        if(callbacks.linked)
        {
            if(callbacks.parts||callbacks.prop)return {};
            return S::VisitLinkedParts(*scene,request,backend,callbacks.linked);
        }
        if(callbacks.parts)
        {
            if(callbacks.prop)return {};
            return S::VisitParts(*scene,request,backend,callbacks.parts);
        }
        return S::Query(*scene,request,backend);
    }
    bool Owner::Current(S::Version version) const
    {
        return environment_.IsOwnerThread()&&scene_&&scene_->version.map==version.map
            &&scene_->version.pair==version.pair&&environment_.CurrentPhase()==E::Phase::Ready
            &&bool(environment_.Describe({version.map,version.pair}));
    }
}
