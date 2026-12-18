#pragma once

#include "../SDK/SDK.h"
#include "PortalEyeContinuity.h"
#include "PortalRenderCadenceTracker.h"
#include "PortalTransform.h"
#include "PortalTransitionDecision.h"

class C_TerrorPlayer;
class C_BasePlayer;
class CUserCmd;
class CMoveData;
struct PortalInfo_t;

class CPortalTransition
{
public:
    void Reset();
    void Update(CUserCmd* cmd);
    void OnFinishMove(C_BasePlayer* player, CUserCmd* cmd, CMoveData* move);
    bool ApplyEntryCameraHandoff(
        C_BasePlayer* player,
        Vector& eyeOrigin,
        Vector& eyeAngles,
        float fov);
    bool CanPublishEyeTeleport() const
    {
        return m_eyeContinuity.IsInitialized() && !m_eyeContinuity.HasPendingTeleport();
    }
    bool PublishPortalEyeTeleport(
        const matrix3x4_t& entryToExit,
        const Vector& exitPlaneOrigin,
        const Vector& exitPlaneNormal,
        std::uint32_t traversalEpoch,
        int commandNumber,
        std::uint32_t transactionId,
        bool projectedPath,
        const Vector& projectedHistoryRebaseDelta,
        PortalTransitionSide standingEntry = PortalTransitionSide::None);
    bool ApplyPortalEyeContinuity(
        C_BasePlayer* player,
        Vector& eyeOrigin,
        Vector& eyeAngles);
    void CapturePortalRenderCadenceCalcView(
        C_BasePlayer* player,
        const Vector& calcViewInputEye,
        const Vector& originalViewEye,
        const Vector& adaptedViewEye);
    void ApplyVisualTransition(CViewSetup& view);
    void ApplyPortalNearClipFix(CViewSetup& view);
    bool TryGetExactExitVisibilityOrigin(
        const Vector& viewOrigin,
        bool isMainView,
        Vector* safeOrigin,
        float* signedDepth = nullptr,
        int* safeLeaf = nullptr);
    void LogRenderEnvironmentSnapshot(
        const char* phase,
        const CViewSetup& view,
        bool isMainView);
    void LogVisualPlaneProbe(const CViewSetup& view);
    void LogEnvironmentSnapshot(const char* phase, C_TerrorPlayer* player, const Vector& viewOrigin, const Vector& viewAngles, const Vector* referenceOrigin = nullptr);
    void LogHookProbe(const char* domain, const char* stage, const char* point, void* gameMovement, CMoveData* move);
    void LogMoveTypeProbe(const char* phase, C_BasePlayer* player = nullptr, CMoveData* move = nullptr);
    void MaybeRunServerMoveTypeWriteDryRun(void* serverBase, const char* phase);
    bool EnterControlledNoclip(C_TerrorPlayer* player, const char* reason);
    void RestoreControlledMoveType(C_TerrorPlayer* player, const char* reason);
    bool IsControlledNoclipActive() const { return m_controlledMoveType.active; }
    void ArmEnvironmentRenderTrace(int frameCount);
    void ArmToneTransition(const char* reason);
    bool ShouldLogPortalRenderState(const char* phase, int depth) const;

    bool ShouldBypassPlayerBBoxTrace(
        const Vector& start,
        const Vector& end,
        unsigned int mask,
        int collisionGroup,
        trace_t* trace);

private:
    using PortalSide = PortalTransitionSide;

    enum class TraversalMode
    {
        Normal,
        InPortal,
        ExitingPortal,
    };

    struct PortalRuntimeState
    {
        float previousDistance = 0.0f;
        float previousEyeDistance = 0.0f;
        bool hasPreviousDistance = false;
        bool hasPreviousEyeDistance = false;
    };

    struct PlayerAnchor
    {
        Vector origin;
        Vector eye;
        Vector viewOffset;
        Vector center;
        Vector velocity;
    };

    struct TraversalSession
    {
        TraversalMode mode = TraversalMode::Normal;
        PortalSide entrySide = PortalSide::None;
        PortalSide exitSide = PortalSide::None;
        float enterTime = 0.0f;
        float lastAssistTime = 0.0f;
        float nextLogTime = 0.0f;
        Vector entryVelocity;
        bool usingNoclip = false;
        bool usingServerNoclip = false;
        bool hasEntryVelocity = false;
        unsigned char savedMoveType = 0;
        int savedServerMoveType = 0;
    };

    struct VisualTransitionState
    {
        bool active = false;
        bool loggedStart = false;
        PortalSide exitSide = PortalSide::None;
        float startTime = 0.0f;
        float endTime = 0.0f;
        float physicalExitDistance = 0.0f;
        float visualExitDistance = 0.0f;
        Vector exitNormal;
        Vector physicalEye;
    };

    struct ControlledMoveTypeState
    {
        bool active = false;
        unsigned char savedClientMoveType = 0;
        int savedServerMoveType = 0;
    };

    struct ToneTransitionState
    {
        bool pending = false;
        bool active = false;
        bool loggedStart = false;
        bool loggedPending = false;
        float startTime = 0.0f;
        float endTime = 0.0f;
        float pendingUntil = 0.0f;
        Vector startScale;
        Vector targetScale;
        const char* reason = nullptr;
    };

    struct RenderCadenceCalcViewObservation
    {
        bool valid = false;
        int frameCount = -1;
        Vector inputEye;
        Vector originalEye;
        Vector adaptedEye;
        bool eyeHistoryActive = false;
        bool eyeHistoryReleased = false;
        bool shadowPredictorApplied = false;
    };

    PortalRuntimeState m_blueState;
    PortalRuntimeState m_orangeState;
    TraversalSession m_session;
    ControlledMoveTypeState m_controlledMoveType;
    VisualTransitionState m_visualTransition;
    ToneTransitionState m_toneTransition;
    PortalEyeContinuity::State m_eyeContinuity;
    PortalEyeContinuity::ShadowPredictor m_eyeShadowPredictor;
    PortalEyeContinuity::ShadowDiagnosticLogGate m_eyeShadowDiagnosticLogGate;
    PortalRenderCadence::Tracker m_renderCadence;
    RenderCadenceCalcViewObservation m_renderCadenceCalcView;
    std::uint32_t m_eyeContinuityTransactionId = 0;
    int m_eyeContinuityLastCalcViewFrame = -1;
    int m_eyeContinuityCalcViewCallOrdinal = 0;
    bool m_eyeContinuityProjectedPath = false;
    bool m_standingExit = false;
    // The eye can trail the actor. Keep the committed direction until
    // the rendered eye has crossed, even when walking backwards.
    struct StandingView
    {
        PortalSide entrySide = PortalSide::None;
        matrix3x4_t toExit{}, toEntry{};
        Vector entryOrigin, exitOrigin, entryNormal, exitNormal, referenceEye;
        std::uint32_t transaction = 0;
        int frame = -1;
        bool seeded = false, entry = false, switched = false, airborne = false;
        bool drop = false, floorToWall = false;
    } m_standingView;
    struct MainEye
    {
        Vector origin;
        float yaw = 0;
        int frame = -1;
        bool entry = false;
    } m_lastMainEye;
    PortalEyeContinuity::ShadowRestartSeedInput StandingSeed(
        const PortalEyeContinuity::UpdateResult& result, const Vector& velocity,
        const Vector& originalEye, int frame, float dt, float tick);
    Vector TrackStandingView(const CViewSetup& view);
    bool m_eyeContinuityHistoryRebaseEnabled = false;
    PortalSide m_lastExitPortal = PortalSide::None;
    float m_nextTeleportTime = 0.0f;
    float m_nextStatusLogTime = 0.0f;
    float m_nextDistanceLogTime = 0.0f;
    float m_nextCrossingLogTime = 0.0f;
    float m_nextTraceLogTime = 0.0f;
    float m_nextVisualPlaneLogTime = 0.0f;
    float m_nextNearClipLogTime = 0.0f;
    float m_nextEntryCameraLogTime = 0.0f;
    float m_nextExitVisibilityLogTime = 0.0f;
    float m_nextEyeResidualBaselineLogTime = 0.0f;
    int m_environmentTraceSequence = 0;
    int m_pendingEnvironmentRenderFrames = 0;
    bool m_serverMoveTypeWriteDryRunDone = false;

    void RecordPortalRenderCadence(
        C_BasePlayer* player,
        const Vector& finalViewEye);

    C_TerrorPlayer* GetLocalPlayer() const;
    bool ArePortalsReady() const;
    bool TryGetPortalPair(PortalSide entrySide, PortalInfo_t*& entry, PortalInfo_t*& exit) const;
    PortalRuntimeState& RuntimeStateForSide(PortalSide side);
    const PortalRuntimeState& RuntimeStateForSide(PortalSide side) const;
    PlayerAnchor BuildPlayerAnchor(C_TerrorPlayer* player) const;
    bool IsLocalPlayer(C_BasePlayer* player) const;
    bool IsPlayerInsidePortalAperture(C_TerrorPlayer* player, PortalInfo_t& portal, const PlayerAnchor& anchor) const;
    bool IsPointCrossingPortalAperture(const PortalInfo_t& portal, const Vector& start, const Vector& end, Vector* intersection = nullptr) const;
    bool TryBeginTraversal(C_TerrorPlayer* player, CUserCmd* cmd, PortalSide side, PortalInfo_t& entry, PortalInfo_t& exit);
    void UpdateTraversalExitState(C_TerrorPlayer* player);
    void ClearTraversalSession(C_TerrorPlayer* player, const char* reason);
    bool AssistPortalEmbedding(C_TerrorPlayer* player, CUserCmd* cmd, PortalInfo_t& entry, PortalInfo_t& exit);
    void ClampMoveToPortalAperture(C_TerrorPlayer* player, CMoveData* move, PortalInfo_t& entry);
    bool UpdatePortalCrossing(C_TerrorPlayer* player, CUserCmd* cmd, PortalSide side, PortalInfo_t& entry, PortalInfo_t& exit);
    bool TeleportLocalPlayer(C_TerrorPlayer* player, PortalInfo_t& entry, PortalInfo_t& exit, PortalSide exitSide, const PlayerAnchor* anchor = nullptr);
    bool EntityTeleport(void* entity, const Vector* origin, const QAngle* angles, const Vector* velocity, bool verbose = true) const;
    void* ResolveServerLocalPlayerForDiagnostics(void** toolsBase, void** edictBase, bool* resolverAgree) const;
    void RefreshPortalDistance(C_TerrorPlayer* player, PortalSide side, PortalInfo_t& portal);
    bool ShouldLog(float currentTime, float& nextLogTime, float intervalSeconds);
    const char* SideName(PortalSide side) const;
    const char* ModeName(TraversalMode mode) const;
    void LogPortalReadiness(float currentTime);
    void LogDistanceProbe(float currentTime, C_TerrorPlayer* player, PortalInfo_t& blueEntry, PortalInfo_t& orangeEntry);
};
