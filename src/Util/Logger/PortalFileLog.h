#pragma once

#include <cstdio>
#include <cstdarg>
#include <cstring>

namespace U::PortalFileLog
{
    // Relative to the game process working directory. The launcher starts the
    // game from the L4D2 root, so this lands next to L4D2_Portal.dll/exe.
    inline constexpr const char* kPath = "portal_l4d2_traversal.log";

    inline constexpr bool kCaptureGModTraversal = true;
    inline constexpr bool kCaptureLegacyBridge = false;
    inline constexpr bool kCaptureLegacyStageProbe = false;
    inline constexpr bool kCaptureLegacySimulator = false;
    inline constexpr bool kCaptureRenderDiagnostics = true;
    inline constexpr bool kSuppressLegacyConsoleNoise = true;

    // Independent of functional fall repair and the existing transaction probe.
    // Off also prevents the producers from collecting expensive frame evidence.
    inline bool g_nativeDiagnosticsEnabled = false;
    inline void SetNativeDiagnosticsEnabled(bool enabled) { g_nativeDiagnosticsEnabled=enabled; }
    inline bool NativeDiagnosticsEnabled() { return g_nativeDiagnosticsEnabled; }
    inline bool ShouldCollectNativeDiagnostics(bool transactionDiagnostics,bool clockReady)
    { return g_nativeDiagnosticsEnabled&&transactionDiagnostics&&clockReady; }
    inline bool ShouldEmitFallWriteDetail(unsigned printed,bool failed)
    { return failed||(g_nativeDiagnosticsEnabled&&printed<8); }

    inline constexpr const char* kNativeDetailNeedles[] = {
        "[PortalNativeCadenceFrame]", "[PortalNativeCadenceStage]",
        "[PortalNativeCadenceCommand]", "[PortalNativeCadenceCommandBatch]",
        "[PortalNativeInterpolationFrame]", "[PortalNativePart1Frame]",
        "[PortalNativeMapFrame]", "[PortalNativeOriginFrame]",
        "[PortalNativeOriginReset]", "[PortalNativeOriginResetSamples]",
        "[PortalNativePredictionError]", "[PortalNativePredictionField]",
        "[PortalNativeFallState]",
    };

    inline constexpr const char* kAlwaysNeedles[] = {
        "[PortalEntry]",
        "[PortalProductionSource]",
        "[PortalParticipant]",
        "[PortalProduction]",
        "[PortalSharedCalibration]",
        "[PortalGroupProbe]",
        "[PortalQueryProbe]",
        "[PortalMovementProbe]",
        "PortalPhysicsProbe",
        "PortalFileLog",
        "PortalBsp",
        "PortalPhysicsMode",
    };

    inline constexpr const char* kGModTraversalNeedles[] = {
        "PortalGModTraversal",
        "PortalMoveTypeProbe",
        "PortalDataMapProbe",
        "PortalServerEntProp",
        "PortalServerMoveType",
        "PortalHookProbe",
        "PortalEnterState",
        "PortalControlledMove",
        "PortalBounds",
        "PortalNearMiss",
        "PortalGModOffset",
        "PortalPredictionObservation",
		"PortalPredictionAngleSync",
		"PortalPredictionMovement",
        "PortalMovementCommandTiming",
        "PortalRenderCadence",
        "PortalPredictionFinish",
        "PortalTxnBoundary",
        "PortalServerTeleportTxn",
        "PortalServerRunCommandHook",
        "PortalServerRunCommand",
        "PortalEyeResidualBaseline",
        "PortalLocalClamp",
        "PortalCrossing",
        "PortalVisualTxn",
        "PortalTeleportCommit",
        "PortalContinuity",
        "PortalEyeHistory",
        "PortalProjectedEyeHistoryRebase",
        "PortalEyeShadowPredictor",
        "[PortalEyeSingleOwner]",
        "[PortalEyeLeafHandoffProbe]",
        "[PortalEyeLeafHandoffDecision]",
        "[PortalEyeReleaseTailProbe]",
        "PortalEyeSafety",
        "PortalPredictionCommandWindow",
        "PortalOfficialCommandEndCandidate",
        "PortalOfficialActualCommandEnd",
        "PortalOfficialCommandEndAuthoritative",
        "PortalServerCommandMovement",
        "PortalGroundLiveCommit",
        "PortalGroundCommitMode",
        "[PortalInputAdjustAnglesHook]",
        "[PortalInputAdjustAnglesProbe]",
        "[PortalInputRollClamp]",
        "[PortalViewReorientationBegin]",
        "[PortalViewReorientationFrame]",
        "[PortalViewReorientationEnd]",
        "[PortalViewReorientationReset]",
        "PortalFloorWallBegin",
        "[PortalFloorWallCommand]",
        "[PortalFloorWallServerCommand]",
        "[PortalNativeCadenceBegin]",
        "[PortalNativeCadenceFrame]",
        "[PortalNativeCadenceStage]",
        "[PortalNativeCadenceCommand]",
        "[PortalNativeCadenceSummary]",
        "[PortalNativeCadenceCvar]",
        "[PortalNativeInterpolationHook]",
        "[PortalNativeInterpolationFrame]",
        "[PortalNativePart1Hook]",
        "[PortalNativePart1Frame]",
        "[PortalNativePart1Summary]",
        "[PortalNativeMapHook]",
        "[PortalNativeMapFrame]",
        "[PortalNativeMapSummary]",
        "[PortalNativeOriginHook]",
        "[PortalNativeOriginFrame]",
        "[PortalNativeOriginSummary]",
        "[PortalNativeOriginResetHook]",
        "[PortalNativeOriginReset]",
        "[PortalNativeOriginResetSamples]",
        "[PortalNativeOriginResetSummary]",
        "[PortalNativeOriginResetCaller]",
        "[PortalNativeResetLatchedHook]",
        "[PortalNativeOriginResetParentCaller]",
        "[PortalNativePredictionFieldHook]",
        "[PortalNativeFallStateProbe]",
        "[PortalFallWriteHook]",
        "[PortalFallWriteBind]",
        "[PortalFallWrite]",
        "[PortalFallWriteSummary]",
        "[PortalNativeFallState]",
        "[PortalNativeFallStateSummary]",
        "[PortalNativePredictionField]",
        "[PortalNativePredictionFieldSummary]",
        "[PortalNativePredictionFieldAggregate]",
        "[PortalNativePredictionErrorHook]",
        "[PortalNativePredictionError]",
        "[PortalNativePredictionErrorSummary]",
        "[PortalNativePredictionErrorEntity]",
        "[PortalNativeCadenceCommandBatch]",
        "PortalTraversalCadence",
        "PortalTraversalGate",
        "PortalTraversalHistoryRebase",
        "PortalExitRearmCatchup",
        "PortalVisualMarker",
        "PortalExitRearm",
        "PortalExitState",
        "PortalRestoreWalk",
    };

    inline constexpr const char* kLegacyBridgeNeedles[] = {
        "PortalBridge",
        "PortalTraversalFrame",
    };

    inline constexpr const char* kLegacyStageProbeNeedles[] = {
        "PortalStage1Probe",
    };

    inline constexpr const char* kLegacySimulatorNeedles[] = {
        "PortalSim",
        "PortalTeleport",
        "PortalTransition",
    };

    inline constexpr const char* kRenderNeedles[] = {
        "PortalEnvironment",
        "PortalRenderState",
        "PortalTone",
        "PortalVisualPlaneProbe",
        "PortalNearClipFix",
        "PortalEntryViewHandoff",
        "PortalOfficialRemoteView",
        "PortalRenderFix",
        "PortalExitVisibility",
    };

    inline bool ContainsAny(const char* text, const char* const* needles, size_t count)
    {
        if (!text)
            return false;

        for (size_t i = 0; i < count; ++i)
        {
            if (needles[i] && std::strstr(text, needles[i]))
                return true;
        }

        return false;
    }

    inline bool ShouldCapture(const char* text)
    {
        if (!text)
            return false;

        if (!g_nativeDiagnosticsEnabled && ContainsAny(text, kNativeDetailNeedles,
            sizeof(kNativeDetailNeedles) / sizeof(kNativeDetailNeedles[0])))
            return false;

        if (ContainsAny(text, kAlwaysNeedles, sizeof(kAlwaysNeedles) / sizeof(kAlwaysNeedles[0])))
            return true;

        if (kCaptureGModTraversal && ContainsAny(text, kGModTraversalNeedles, sizeof(kGModTraversalNeedles) / sizeof(kGModTraversalNeedles[0])))
            return true;

        if (kCaptureLegacyBridge && ContainsAny(text, kLegacyBridgeNeedles, sizeof(kLegacyBridgeNeedles) / sizeof(kLegacyBridgeNeedles[0])))
            return true;

        if (kCaptureLegacyStageProbe && ContainsAny(text, kLegacyStageProbeNeedles, sizeof(kLegacyStageProbeNeedles) / sizeof(kLegacyStageProbeNeedles[0])))
            return true;

        if (kCaptureLegacySimulator && ContainsAny(text, kLegacySimulatorNeedles, sizeof(kLegacySimulatorNeedles) / sizeof(kLegacySimulatorNeedles[0])))
            return true;

        if (kCaptureRenderDiagnostics && ContainsAny(text, kRenderNeedles, sizeof(kRenderNeedles) / sizeof(kRenderNeedles[0])))
            return true;

        return false;
    }

    inline bool ShouldSuppressConsole(const char* text)
    {
        if (!kSuppressLegacyConsoleNoise || !text)
            return false;

        static constexpr const char* kConsoleSummaryNeedles[] = {
            "[PortalEntry]",
            "[PortalProductionSource]",
            "[PortalParticipant]",
            "[PortalProduction]",
            "[PortalSharedCalibration]",
            "[PortalGroupProbe]",
            "[PortalQueryProbe]",
            "[PortalMovementProbe]",
            "[PortalPhysicsProbe]",
            "[PortalFileLog]",
            "[PortalPhysicsMode]",
            "[PortalBsp][Command]",
            "[PortalBsp][Phase1Status]",
        };

        if (ContainsAny(text, kConsoleSummaryNeedles, sizeof(kConsoleSummaryNeedles) / sizeof(kConsoleSummaryNeedles[0])))
            return false;

        // Suppression must not depend on whether file detail is currently on.
        if (ContainsAny(text, kNativeDetailNeedles, sizeof(kNativeDetailNeedles) / sizeof(kNativeDetailNeedles[0])))
            return true;

        // Focused traversal/BSP/render diagnostics have already been routed to
        // the dedicated file. LogError bypasses this console policy entirely.
        if (ShouldCapture(text))
            return true;

        static constexpr const char* kLegacyConsoleNoiseNeedles[] = {
            "PortalBridge",
            "PortalStage1Probe",
            "PortalSim",
            "PortalTransition",
            "PortalTeleport",
            "PortalEnvironment",
            "PortalRenderState",
            "PortalTone",
            "PortalTraversalFrame",
        };

        return ContainsAny(text, kLegacyConsoleNoiseNeedles, sizeof(kLegacyConsoleNoiseNeedles) / sizeof(kLegacyConsoleNoiseNeedles[0]));
    }

    // Runtime file I/O is implemented out-of-line so every caller shares one
    // persistent, fully buffered session instead of reopening the file for
    // every diagnostic record.
    void Reset();
    void Write(const char* text);
    void WriteFormat(const char* format, ...);

    // Critical runtime evidence bypasses tag routing but remains buffered.
    void WriteAlways(const char* text);
    void WriteAlwaysFormat(const char* format, ...);

    void Flush();
    void Shutdown();

    const char* GetBuildId();
    const char* GetLoadedModulePath();
    bool IsSessionOpen();
    unsigned int GetSessionOpenCountForDiagnostics();
}
