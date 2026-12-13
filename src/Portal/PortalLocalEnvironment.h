#pragma once

#include "PortalApertureQuery.h"
#include "PortalGroupNative.h"
#include "PortalPhysicalTraceValue.h"
#include <functional>
#include <memory>

// Owns local query models, not player proxies or native physics contacts.
// All native operations run on the constructing thread. No model pointer escapes.
namespace PortalLocalEnvironment
{
    namespace G = PortalGroupGeometry;
    namespace N = PortalGroupNative;
    namespace Q = PortalQueryComparisonPolicy;
    struct Version { std::uint64_t map = 0, pair = 0; };
    enum GeometryKind : unsigned { Brushes = 1, StaticProps = 2, Displacements = 4, AllStatic = 7 };
    struct Model
    {
        std::vector<G::Piece> pieces;
        std::vector<PortalStaticGeometry::Triangle> triangles; // mutually exclusive with pieces
        Q::Vec origin{}, angles{};
    };
    struct Snapshot
    {
        Version version;
        std::string mapName;
        std::array<G::Frame, 2> render{}, collision{};
        std::array<PortalApertureQuery::Aperture, 2> aperture{};
        // Producer evidence, not inferred from a non-null model or an empty list.
        bool calibrated = false;
        std::array<unsigned, 2> completeKinds{};
        // Legacy snapshots keep the first five group slots. New snapshots may
        // append per-source models; every slot shares ONE poison/lifetime owner.
        std::vector<Model> models = std::vector<Model>(G::Count);
    };
    enum class Phase { Empty, Preparing, Prepared, Ready, Retiring, Poisoned };
    enum class Status
    {
        Ok, Busy, WrongThread, InvalidInput, SnapshotFailed, NativeFailed,
        StaleVersion, Inactive, Uncalibrated, MissingGeometry, EmptyModel, InvalidQuery, Pending,
        VolumeUnavailable
    };
    struct Report
    {
        unsigned created = 0, destroyed = 0, failedGroup = UINT32_MAX;
        N::Failure firstFailure{};
        // failedGroup is the model slot, also for appended per-source models.
        std::vector<N::Failure> releaseFailures = std::vector<N::Failure>(G::Count);
        std::vector<std::uintptr_t> retained = std::vector<std::uintptr_t>(G::Count);
        bool queryFailed = false;
        unsigned valuesQueued=0,valuesPrepared=0,valuesFailed=0,valueQueries=0;
    };
    enum class ValueStatus {Idle,Ready,Unavailable,Stale,Busy,WrongThread};
    struct ValuePreparation
    {
        ValueStatus status=ValueStatus::Idle;const char* reason="idle";
        Version version;unsigned model=UINT32_MAX,pieces=0,vertices=0,triangles=0;
    };
    struct ValueReceipt
    {
        bool used=false;unsigned piece=UINT32_MAX;
        PortalConvexSweep::Feature feature;
        bool triangles=false;
    };
    using PersistValues=std::function<bool(const Snapshot&,const ValuePreparation&)>;

    class Environment
    {
    public:
        // Construct on the native query thread (not the DLL injection worker),
        // and retire/destroy here before unloading any host module.
        // Transfer one verified adapter into this owner. Do not use another
        // adapter to bypass its poison state after uncertain native ownership.
        explicit Environment(N::Adapter);
        ~Environment();
        Environment(const Environment&) = delete;
        Environment& operator=(const Environment&) = delete;
        Environment(Environment&&) = delete;
        Environment& operator=(Environment&&) = delete;

        // Deep-copies input. persist must durably save this exact copy before
        // the first native Build; failure or cancellation never publishes it.
        Status Prepare(const Snapshot&, const std::function<bool(const Snapshot&)>& persist);
        Status Publish(Version);
        Status Retire();
        // Internal model result only: not a complete movement trace, consumer
        // return, entity query, or C04 approval. Output is unchanged on failure.
        Status QueryModel(Version, unsigned group, const Q::Ray&, Q::Trace& output);
        Status QueryModelAt(Version, unsigned model, const Q::Ray&,
            Q::Vec origin, Q::Vec angles, Q::Trace& output,ValueReceipt* = nullptr);
        // One queued convex/triangle model, OUTSIDE command/trace callbacks. Uses the
        // already-persisted immutable saved vertices; never borrows native
        // geometry or allocates a second native model. Publish only after the
        // preparation record is durably saved and source/owner still current.
        ValuePreparation PrepareValueNext(Version,const std::function<bool()>& current,const PersistValues&);
        // Shared immutable values can outlive retirement; they contain no native pointers.
        std::shared_ptr<const Snapshot> Describe(Version) const;
        Phase CurrentPhase() const { return phase_; }
        const Report& LastReport() const { return report_; }
        bool IsOwnerThread() const { return OnOwnerThread(); }

    private:
        bool OnOwnerThread() const;
        void FinishCall();
        void ReleaseModels();
        N::Adapter native_;
        const unsigned thread_;
        Phase phase_ = Phase::Empty;
        Version lastPublished_{};
        std::shared_ptr<const Snapshot> snapshot_;
        std::vector<void*> models_;
        enum class ValuePhase {Cold,Pending,Ready,Failed};
        struct ValueSlot {ValuePhase phase=ValuePhase::Cold;std::shared_ptr<const PortalPhysicalTraceValue::Model> model;};
        std::vector<ValueSlot> values_;
        unsigned nextValue_=0;
        bool valuesRequested_=false;
        unsigned depth_ = 0;
        Report report_;
    };
}
