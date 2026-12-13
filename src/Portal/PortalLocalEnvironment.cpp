#include "PortalLocalEnvironment.h"
#include "PortalPhysicalVolume.h"
#include "PortalFloatValue.h"
#include <Windows.h>
#include <cmath>

namespace PortalLocalEnvironment
{
    namespace
    {
        bool Same(Version a, Version b) { return a.map == b.map && a.pair == b.pair; }
        bool Newer(Version a, Version b) { return a.map > b.map || (a.map == b.map && a.pair > b.pair); }
        bool Finite(float value) { return std::isfinite(value) && std::fabs(value) < 1e6f; }
        bool Finite(Q::Vec value) { return Finite(value.x) && Finite(value.y) && Finite(value.z); }

        bool Valid(const Snapshot& input)
        {
            if (!input.version.map || !input.version.pair || input.mapName.empty()
                || input.models.empty() || input.models.size()>2048) return false;
            for (unsigned side = 0; side < 2; ++side)
            {
                if (input.completeKinds[side] & ~AllStatic) return false;
                for (const auto& frame : {input.render[side], input.collision[side]})
                {
                    const PortalApertureQuery::Sweep point{frame.center, frame.center, {}, {}};
                    if (PortalApertureQuery::Evaluate(frame, input.aperture[side], point).state
                        == PortalApertureQuery::State::Unavailable) return false;
                }
            }
            for (const auto& model : input.models)
            {
                if (!Finite(model.origin) || !Finite(model.angles) || model.pieces.size() > 512) return false;
                if(model.triangles.size()>65535||(!model.triangles.empty()&&!model.pieces.empty()))return false;
                for(const auto& triangle:model.triangles)
                    if(PortalStaticGeometry::Intersects(triangle,{{-999999,-999999,-999999},{999999,999999,999999}})
                        ==PortalStaticGeometry::Intersection::Unavailable)return false;
                for (const auto& piece : model.pieces)
                {
                    if (piece.vertices.size() < 4 || piece.vertices.size() > 256
                        || piece.lines.empty() || piece.lines.size() > 65535 || piece.refs.size() > 65535
                        || piece.polygons.size() < 4 || piece.polygons.size() > 64) return false;
                    for (auto vertex : piece.vertices)
                        if (!Finite(vertex.x) || !Finite(vertex.y) || !Finite(vertex.z)) return false;
                    for (auto line : piece.lines)
                        if (line.ends[0] >= piece.vertices.size() || line.ends[1] >= piece.vertices.size()
                            || line.ends[0] == line.ends[1]) return false;
                    for (auto ref : piece.refs)
                        if (ref.line >= piece.lines.size() || ref.end > 1) return false;
                    for (auto polygon : piece.polygons)
                        if (polygon.count < 3 || unsigned(polygon.first) + polygon.count > piece.refs.size()
                            || !Finite(polygon.normal.x) || !Finite(polygon.normal.y) || !Finite(polygon.normal.z)) return false;
                }
            }
            return true;
        }

        bool Valid(const Q::Ray& ray)
        {
            if (ray.axis || ray.swept > 1 || ray.isRay > 1) return false;
            for (unsigned i = 0; i < 3; ++i)
                if (!Finite(ray.start[i]) || !Finite(ray.delta[i]) || !Finite(ray.offset[i])
                    || !Finite(ray.extents[i]) || ray.extents[i] < 0) return false;
            return true;
        }
    }

    Environment::Environment(N::Adapter native) : native_(native), thread_(GetCurrentThreadId())
    {
        if (native_.poisoned) phase_ = Phase::Poisoned;
    }

    Environment::~Environment()
    {
        // The owner must be retired before its host modules are unloaded.
        // A foreign thread must never invoke native destruction as a fallback.
        if (OnOwnerThread()) Retire();
    }

    Status Environment::Prepare(const Snapshot& input, const std::function<bool(const Snapshot&)>& persist)
    {
        if (!OnOwnerThread()) return Status::WrongThread;
        if (phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (phase_ != Phase::Empty || depth_) return Status::Busy;
        if (!Valid(input) || !persist) return Status::InvalidInput;
        if (!Newer(input.version, lastPublished_)) return Status::StaleVersion;
        try { snapshot_ = std::make_shared<const Snapshot>(input); }
        catch (...) { return Status::SnapshotFailed; }

        // Allocate bookkeeping before the first native allocation.
        try
        {
            report_ = {};
            models_.assign(snapshot_->models.size(), nullptr);
            values_.assign(models_.size(),{});valuesRequested_=false;nextValue_=0;
            report_.releaseFailures.resize(models_.size());
            report_.retained.resize(models_.size());
        }
        catch (...) { snapshot_.reset(); return Status::SnapshotFailed; }
        phase_ = Phase::Preparing;
        ++depth_;
        bool saved = false;
        try { saved = persist(*snapshot_); }
        catch (...) { saved = false; }
        if (!saved || phase_ != Phase::Preparing)
        {
            phase_ = Phase::Retiring;
            FinishCall();
            return saved ? Status::Inactive : Status::SnapshotFailed;
        }
        for (unsigned group = 0; group < models_.size(); ++group)
        {
            const auto& value=snapshot_->models[group];
            const bool built=value.triangles.empty()?native_.Build(value.pieces,models_[group]):native_.BuildTriangles(value.triangles,models_[group]);
            if (!built)
            {
                report_.failedGroup = group;
                report_.firstFailure = native_.LastFailure();
                phase_ = Phase::Retiring;
                FinishCall();
                return Status::NativeFailed;
            }
            if (models_[group]) ++report_.created;
            if (phase_ != Phase::Preparing)
            {
                FinishCall();
                return phase_ == Phase::Poisoned ? Status::NativeFailed : Status::Inactive;
            }
        }
        for (unsigned group = 0; group < models_.size(); ++group)
            report_.retained[group] = reinterpret_cast<std::uintptr_t>(models_[group]);
        phase_ = Phase::Prepared;
        FinishCall();
        return Status::Ok;
    }

    Status Environment::Publish(Version version)
    {
        if (!OnOwnerThread()) return Status::WrongThread;
        if (phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (phase_ != Phase::Prepared) return Status::Inactive;
        if (!Same(version, snapshot_->version)) return Status::StaleVersion;
        if (!snapshot_->calibrated) return Status::Uncalibrated;
        for (auto kinds : snapshot_->completeKinds)
            if ((kinds & AllStatic) != AllStatic) return Status::MissingGeometry;
        lastPublished_ = version;
        phase_ = Phase::Ready;
        return Status::Ok;
    }

    Status Environment::Retire()
    {
        if (!OnOwnerThread()) return Status::WrongThread;
        if (phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (phase_ == Phase::Empty) return Status::Ok;
        phase_ = Phase::Retiring;
        if (depth_) return Status::Pending;
        ReleaseModels();
        return phase_ == Phase::Poisoned ? Status::NativeFailed : Status::Ok;
    }

    Status Environment::QueryModel(Version version, unsigned group, const Q::Ray& ray, Q::Trace& output)
    {
        if (!OnOwnerThread()) return Status::WrongThread;
        if (phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (phase_ != Phase::Ready) return Status::Inactive;
        if (!Same(version, snapshot_->version)) return Status::StaleVersion;
        if (group >= models_.size()) return Status::InvalidQuery;
        const auto& model=snapshot_->models[group];
        return QueryModelAt(version,group,ray,model.origin,model.angles,output);
    }

    Status Environment::QueryModelAt(Version version, unsigned group, const Q::Ray& ray,
        Q::Vec origin, Q::Vec angles, Q::Trace& output,ValueReceipt* receipt)
    {
        if (!OnOwnerThread()) return Status::WrongThread;
        if (phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (phase_ != Phase::Ready) return Status::Inactive;
        if (!Same(version, snapshot_->version)) return Status::StaleVersion;
        if (group >= models_.size() || !Valid(ray) || !Finite(origin) || !Finite(angles)) return Status::InvalidQuery;
        if (!models_[group]) return Status::EmptyModel;
        if (PortalPhysicalVolume::NeedsValues(ray))
        {
            namespace V=PortalPhysicalTraceValue;namespace F=PortalFloatValue;
            G::Pose pose;pose.origin={F::Exact(origin.x),F::Exact(origin.y),F::Exact(origin.z)};
            pose.angles={F::Exact(angles.x),F::Exact(angles.y),F::Exact(angles.z)};pose.rotation=G::Rotation(pose.angles);
            if(!PortalConvexSweep::ValidInput(pose,ray))return Status::InvalidQuery;
            if(!valuesRequested_)
            {
                // Only mark bounded existing slots. No hull construction,
                // extraction, native allocation or model preparation in trace.
                valuesRequested_=true;nextValue_=group;
                for(unsigned i=0;i<values_.size();++i)
                    if(models_[i]&&(!snapshot_->models[i].pieces.empty()||!snapshot_->models[i].triangles.empty()))
                    {values_[i].phase=ValuePhase::Pending;++report_.valuesQueued;}
            }
            const auto model=values_[group].model;
            if(values_[group].phase!=ValuePhase::Ready||!model)return Status::VolumeUnavailable;
            ++depth_;V::Result candidate;const bool ok=V::Query(*model,pose,ray,candidate);
            const bool stillCurrent=phase_==Phase::Ready;FinishCall();
            if(phase_==Phase::Poisoned)return Status::NativeFailed;
            if(!stillCurrent)return Status::Inactive;
            if(!ok)return Status::VolumeUnavailable;
            ++report_.valueQueries;output=candidate.trace;
            if(receipt)*receipt={true,candidate.piece,candidate.feature,!snapshot_->models[group].triangles.empty()};
            return Status::Ok;
        }
        ++depth_;
        Q::Trace candidate{};
        const bool ok = native_.Query(ray, models_[group], origin, angles, candidate);
        if (!ok)
        {
            report_.queryFailed = true;
            phase_ = Phase::Retiring;
        }
        const bool stillCurrent = phase_ == Phase::Ready;
        FinishCall();
        if (!ok || phase_ == Phase::Poisoned) return Status::NativeFailed;
        if (!stillCurrent) return Status::Inactive;
        output = candidate;
        if(receipt)*receipt={};
        return Status::Ok;
    }

    ValuePreparation Environment::PrepareValueNext(Version version,const std::function<bool()>& current,const PersistValues& persist)
    {
        ValuePreparation result;result.version=version;
        auto fail=[&](ValueStatus status,const char* reason){result.status=status;result.reason=reason;return result;};
        if(!OnOwnerThread())return fail(ValueStatus::WrongThread,"wrong-thread");
        if(depth_)return fail(ValueStatus::Busy,"owner-busy");
        if(phase_==Phase::Poisoned)return fail(ValueStatus::Unavailable,"native-owner-poisoned");
        if(phase_!=Phase::Ready||!Same(version,snapshot_->version))return fail(ValueStatus::Stale,"inactive-owner");
        if(!current||!persist)return fail(ValueStatus::Unavailable,"missing-value-callback");
        if(!valuesRequested_)return result;
        unsigned selected=UINT32_MAX;
        if(nextValue_<values_.size()&&values_[nextValue_].phase==ValuePhase::Pending)selected=nextValue_;
        else for(unsigned i=0;i<values_.size();++i)if(values_[i].phase==ValuePhase::Pending){selected=i;break;}
        if(selected==UINT32_MAX)return result;
        result.model=selected;
        const auto saved=snapshot_;const auto& input=saved->models[selected];
        result.pieces=unsigned(input.pieces.size());result.triangles=unsigned(input.triangles.size());
        result.vertices=3*result.triangles;for(const auto& p:input.pieces)result.vertices+=unsigned(p.vertices.size());
        ++depth_;
        auto live=[&]{
            if(phase_!=Phase::Ready||snapshot_!=saved)return false;
            bool ok=false;try{ok=current();}catch(...){return false;}
            return ok&&phase_==Phase::Ready&&snapshot_==saved;};
        if(!live()){FinishCall();return fail(ValueStatus::Stale,"source-changed-before-values");}
        std::shared_ptr<PortalPhysicalTraceValue::Model> model;
        bool ready=false;
        try
        {
            model=std::make_shared<PortalPhysicalTraceValue::Model>();
            if(input.triangles.empty())
            {
                std::vector<std::vector<G::Vertex>> vertices;vertices.reserve(input.pieces.size());
                for(const auto& piece:input.pieces)vertices.push_back(piece.vertices);
                ready=PortalPhysicalTraceValue::Prepare(vertices,*model);
            }
            else
            {
                // Same saved post-bake coordinates, rounded once to the float32
                // vertices consumed by the native soup boundary. No thickness.
                std::vector<std::array<G::Vertex,3>> triangles;triangles.reserve(input.triangles.size());
                for(const auto& source:input.triangles)
                {
                    std::array<G::Vertex,3> points;for(unsigned i=0;i<3;++i)
                        points[i]={PortalFloatValue::Rounded(source.points[i].x),PortalFloatValue::Rounded(source.points[i].y),PortalFloatValue::Rounded(source.points[i].z)};
                    triangles.push_back(points);
                }
                ready=PortalPhysicalTraceValue::PrepareTriangles(triangles,*model);
            }
        }
        catch(...){ready=false;}
        result.status=ready?ValueStatus::Ready:ValueStatus::Unavailable;
        result.reason=ready?(input.triangles.empty()?"prepared-saved-vertices":"prepared-saved-triangles"):"value-preparation-failed";
        if(!live()){FinishCall();return fail(ValueStatus::Stale,"source-changed-during-values");}
        bool persisted=false;
        try{persisted=persist(*saved,result);}catch(...){persisted=false;}
        if(!live()){FinishCall();return fail(ValueStatus::Stale,"source-changed-during-value-save");}
        if(!persisted){result.status=ValueStatus::Unavailable;result.reason="value-preparation-save-failed";}
        auto& slot=values_[selected];
        if(ready&&persisted){slot.model=std::move(model);slot.phase=ValuePhase::Ready;++report_.valuesPrepared;}
        else{slot.phase=ValuePhase::Failed;++report_.valuesFailed;}
        nextValue_=0;FinishCall();return result;
    }

    std::shared_ptr<const Snapshot> Environment::Describe(Version version) const
    {
        if (!OnOwnerThread() || (phase_ != Phase::Prepared && phase_ != Phase::Ready)
            || !Same(version, snapshot_->version)) return {};
        return snapshot_;
    }

    bool Environment::OnOwnerThread() const { return GetCurrentThreadId() == thread_; }

    void Environment::FinishCall()
    {
        --depth_;
        if (!depth_ && phase_ == Phase::Retiring) ReleaseModels();
    }

    void Environment::ReleaseModels()
    {
        for (unsigned group = 0; group < models_.size(); ++group)
        {
            if (!models_[group] || native_.poisoned) continue;
            if (native_.Release(models_[group])) ++report_.destroyed;
            else
            {
                report_.releaseFailures[group] = native_.LastFailure();
                // A failed release may be a capability/precondition failure,
                // not just an SEH failure that the adapter already poisoned.
                // Either way, this owner still holds a model and cannot reset.
                native_.poisoned = true;
            }
        }
        for (unsigned group = 0; group < models_.size(); ++group)
            report_.retained[group] = reinterpret_cast<std::uintptr_t>(models_[group]);
        if (native_.poisoned)
        {
            // Preserve all unknown references and the original failure. Never
            // reset the adapter, retry a native free, or guess convex ownership.
            phase_ = Phase::Poisoned;
            return;
        }
        snapshot_.reset();
        values_.clear();valuesRequested_=false;nextValue_=0;
        phase_ = Phase::Empty;
    }
}
