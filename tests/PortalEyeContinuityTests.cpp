#include <cmath>
#include <cstdlib>
#include <iostream>

#include "../src/Portal/PortalEyeContinuity.h"

namespace
{
    void Expect(bool condition, const char* message)
    {
        if (condition)
            return;

        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }

    void ExpectNear(float actual, float expected, const char* message)
    {
        Expect(std::fabs(actual - expected) < 0.001f, message);
    }

    matrix3x4_t Translation(float x, float y, float z)
    {
        return matrix3x4_t(
            1.0f, 0.0f, 0.0f, x,
            0.0f, 1.0f, 0.0f, y,
            0.0f, 0.0f, 1.0f, z);
    }
}

int main()
{
    PortalEyeContinuity::ShadowPredictor shadowPredictor;
    const PortalEyeContinuity::ShadowPredictionResult shadowDisabled =
        shadowPredictor.Update(
            false,
            true,
            true,
            Vector(100.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            true,
            false);
    Expect(!shadowDisabled.applied,
        "the disabled shadow predictor must preserve the official eye-history output");
    ExpectNear(shadowDisabled.eyeOrigin.x, 100.0f,
        "the disabled shadow predictor must not move the camera");

    PortalEyeContinuity::ShadowRestartSeedInput restartSeed;
    restartSeed.enabled = true;
    restartSeed.candidate = true;
    restartSeed.transactionId = 17;
    restartSeed.pendingTransactionId = 17;
    restartSeed.source =
        PortalEyeContinuity::ShadowRestartSeedSource::OfficialCommandEnd;
    restartSeed.eye = Vector(110.0f, 20.0f, 64.0f);
    restartSeed.velocity = Vector(200.0f, -50.0f, 0.0f);
    restartSeed.publicationTime = 10.0f;
    restartSeed.renderTime = 10.02f;

    PortalEyeContinuity::ShadowPredictor restartSeedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult seededRestart =
        restartSeedPredictor.Update(
            true,
            true,
            true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            true,
            false,
            restartSeed);
    Expect(seededRestart.restartSeedCandidate,
        "a published official command-end eye must be reported as a restart-seed candidate");
    Expect(seededRestart.restartSeedValid,
        "a finite current seed matching the pending transaction must validate");
    Expect(seededRestart.restartSeedApplied && seededRestart.applied,
        "a valid enabled restart seed must replace the baseline on the restart frame");
    ExpectNear(seededRestart.restartSeedElapsed, 0.02f,
        "publication-to-render elapsed must be retained when it is inside the horizon");
    ExpectNear(seededRestart.restartSeedEye.x, 110.0f,
        "restart diagnostics must expose the unadvanced official command-end eye");
    ExpectNear(seededRestart.advancedRestartSeedEye.x, 114.0f,
        "200 units per second for 20 ms must advance the restart seed by four units");
    ExpectNear(seededRestart.advancedRestartSeedEye.y, 19.0f,
        "the restart seed must advance independently on every velocity axis");
    ExpectNear(seededRestart.eyeOrigin.x, 114.0f,
        "the restart frame must render from the advanced command-end eye");

    const PortalEyeContinuity::ShadowPredictionResult seededDuplicate =
        restartSeedPredictor.Update(
            true,
            true,
            false,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            false,
            false);
    Expect(seededDuplicate.restartSeedApplied && seededDuplicate.applied,
        "duplicate CalcView calls must retain the applied restart-seed identity");
    ExpectNear(seededDuplicate.eyeOrigin.x, 114.0f,
        "duplicate CalcView calls must reuse the same seeded eye without advancing");
    ExpectNear(seededDuplicate.restartSeedElapsed, 0.02f,
        "duplicate CalcView calls must reuse the same clamped publication elapsed");

    PortalEyeContinuity::ShadowRestartSeedInput disabledRestartSeed = restartSeed;
    disabledRestartSeed.enabled = false;
    PortalEyeContinuity::ShadowPredictor disabledRestartSeedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult disabledRestart =
        disabledRestartSeedPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            disabledRestartSeed);
    Expect(disabledRestart.restartSeedCandidate && !disabledRestart.restartSeedValid,
        "a candidate must fail closed while the independent restart-seed factor is disabled");
    Expect(!disabledRestart.restartSeedApplied && !disabledRestart.applied,
        "a disabled restart seed must preserve the existing restart behavior");
    ExpectNear(disabledRestart.eyeOrigin.x, 100.0f,
        "a disabled restart seed must leave the restart baseline unchanged");

    PortalEyeContinuity::ShadowRestartSeedInput nonFiniteRestartSeed = restartSeed;
    nonFiniteRestartSeed.eye.x = std::nanf("");
    PortalEyeContinuity::ShadowPredictor nonFiniteRestartSeedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult nonFiniteRestart =
        nonFiniteRestartSeedPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            nonFiniteRestartSeed);
    Expect(nonFiniteRestart.restartSeedCandidate && !nonFiniteRestart.restartSeedValid,
        "a non-finite restart eye must fail closed");
    Expect(!nonFiniteRestart.restartSeedApplied && !nonFiniteRestart.applied,
        "a non-finite restart seed must preserve the existing restart behavior");
    ExpectNear(nonFiniteRestart.eyeOrigin.x, 100.0f,
        "a non-finite restart seed must return the baseline eye");

    PortalEyeContinuity::ShadowRestartSeedInput mismatchedRestartSeed = restartSeed;
    mismatchedRestartSeed.pendingTransactionId = 18;
    PortalEyeContinuity::ShadowPredictor mismatchedRestartSeedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult mismatchedRestart =
        mismatchedRestartSeedPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            mismatchedRestartSeed);
    Expect(mismatchedRestart.restartSeedCandidate && !mismatchedRestart.restartSeedValid,
        "a restart seed from another transaction must fail closed");
    ExpectNear(mismatchedRestart.eyeOrigin.x, 100.0f,
        "a mismatched restart seed must preserve the baseline eye");

    PortalEyeContinuity::ShadowRestartSeedInput staleRestartSeed = restartSeed;
    staleRestartSeed.stale = true;
    PortalEyeContinuity::ShadowPredictor staleRestartSeedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult staleRestart =
        staleRestartSeedPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            staleRestartSeed);
    Expect(staleRestart.restartSeedCandidate && !staleRestart.restartSeedValid,
        "an explicitly stale restart seed must fail closed");
    ExpectNear(staleRestart.eyeOrigin.x, 100.0f,
        "a stale restart seed must preserve the baseline eye");

    PortalEyeContinuity::ShadowPredictor restartMetadataPredictor;
    const PortalEyeContinuity::ShadowPredictionResult metadataSeeded =
        restartMetadataPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            restartSeed);
    Expect(metadataSeeded.restartSeedApplied,
        "the metadata isolation fixture must begin from a successful seeded restart");
    const PortalEyeContinuity::ShadowPredictionResult metadataMissingRestart =
        restartMetadataPredictor.Update(
            true, true, true,
            Vector(300.0f, 40.0f, 72.0f),
            Vector(300.0f, 40.0f, 72.0f),
            Vector(50.0f, 0.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true,
            false);
    Expect(!metadataMissingRestart.restartSeedValid
            && !metadataMissingRestart.restartSeedApplied,
        "a missing seed on a new restart must not inherit the previous successful identity");
    Expect(
        metadataMissingRestart.restartSeedSource
            == PortalEyeContinuity::ShadowRestartSeedSource::None,
        "a missing seed restart must report source none instead of the previous source");
    ExpectNear(metadataMissingRestart.restartSeedEye.x, 0.0f,
        "a missing seed restart must clear the previous raw seed eye");
    ExpectNear(metadataMissingRestart.advancedRestartSeedEye.x, 0.0f,
        "a missing seed restart must clear the previous advanced seed eye");
    ExpectNear(metadataMissingRestart.eyeOrigin.x, 300.0f,
        "a missing seed restart must return its current baseline eye");

    PortalEyeContinuity::ShadowRestartSeedInput currentMismatchedSeed = restartSeed;
    currentMismatchedSeed.eye = Vector(210.0f, 30.0f, 64.0f);
    currentMismatchedSeed.transactionId = 21;
    currentMismatchedSeed.pendingTransactionId = 22;
    const PortalEyeContinuity::ShadowPredictionResult metadataMismatchedRestart =
        restartMetadataPredictor.Update(
            true, true, true,
            Vector(400.0f, 50.0f, 72.0f),
            Vector(400.0f, 50.0f, 72.0f),
            Vector(50.0f, 0.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            currentMismatchedSeed);
    Expect(!metadataMismatchedRestart.restartSeedValid
            && !metadataMismatchedRestart.restartSeedApplied,
        "a mismatched new restart must not inherit previous valid/applied metadata");
    ExpectNear(metadataMismatchedRestart.restartSeedEye.x, 210.0f,
        "a rejected restart must expose its current candidate rather than the previous seed");
    ExpectNear(metadataMismatchedRestart.advancedRestartSeedEye.x, 210.0f,
        "a rejected restart must not expose the previous advanced seed");
    ExpectNear(metadataMismatchedRestart.eyeOrigin.x, 400.0f,
        "a mismatched restart must return its current baseline eye");

    PortalEyeContinuity::ShadowRestartSeedInput negativeElapsedSeed = restartSeed;
    negativeElapsedSeed.publicationTime = 20.02f;
    negativeElapsedSeed.renderTime = 20.0f;
    PortalEyeContinuity::ShadowPredictor negativeElapsedPredictor;
    const PortalEyeContinuity::ShadowPredictionResult negativeElapsedRestart =
        negativeElapsedPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            negativeElapsedSeed);
    ExpectNear(negativeElapsedRestart.restartSeedElapsed, 0.0f,
        "a publication timestamp after render time must clamp elapsed to zero");
    ExpectNear(negativeElapsedRestart.eyeOrigin.x, 110.0f,
        "a negative elapsed must not move the restart seed backward");

    PortalEyeContinuity::ShadowRestartSeedInput overHorizonSeed = restartSeed;
    overHorizonSeed.publicationTime = 30.0f;
    overHorizonSeed.renderTime = 30.2f;
    PortalEyeContinuity::ShadowPredictor overHorizonPredictor;
    const PortalEyeContinuity::ShadowPredictionResult overHorizonRestart =
        overHorizonPredictor.Update(
            true, true, true,
            Vector(100.0f, 20.0f, 64.0f),
            Vector(100.0f, 20.0f, 64.0f),
            Vector(200.0f, -50.0f, 0.0f),
            0.01f, 1.0f / 30.0f, true, false,
            overHorizonSeed);
    ExpectNear(overHorizonRestart.restartSeedElapsed, 1.0f / 30.0f,
        "publication-to-render elapsed must clamp to the one-tick prediction horizon");
    ExpectNear(overHorizonRestart.eyeOrigin.x, 116.666664f,
        "an over-horizon seed must advance by exactly one 30 Hz tick");

    PortalEyeContinuity::ShadowDiagnosticLogGate shadowLogGate;
    PortalEyeContinuity::ShadowPredictionResult quietShadowFrame;
    quietShadowFrame.enabled = true;
    quietShadowFrame.active = true;
    quietShadowFrame.initializedBefore = true;
    quietShadowFrame.initializedAfter = true;
    quietShadowFrame.applied = true;
    Expect(shadowLogGate.ShouldLog(
            quietShadowFrame,
            false,
            false,
            false),
        "the first observed shadow-predictor state must establish a diagnostic baseline");
    Expect(!shadowLogGate.ShouldLog(
            quietShadowFrame,
            false,
            false,
            false),
        "unchanged render frames must not emit repeated shadow-predictor diagnostics");

    PortalEyeContinuity::ShadowPredictionResult rawAdvanceFrame = quietShadowFrame;
    rawAdvanceFrame.rawAdvanced = true;
    Expect(shadowLogGate.ShouldLog(
            rawAdvanceFrame,
            false,
            false,
            false),
        "an authoritative raw-eye advance must remain observable");
    Expect(!shadowLogGate.ShouldLog(
            rawAdvanceFrame,
            false,
            false,
            false),
        "repeated raw-eye advances in one predictor lifecycle must be summarized");

    PortalEyeContinuity::ShadowPredictionResult horizonFrame = quietShadowFrame;
    horizonFrame.horizonClamped = true;
    Expect(shadowLogGate.ShouldLog(
            horizonFrame,
            false,
            false,
            false),
        "the first prediction-horizon clamp must remain observable");
    Expect(!shadowLogGate.ShouldLog(
            horizonFrame,
            false,
            false,
            false),
        "a sustained prediction-horizon clamp must not log every render frame");
    Expect(shadowLogGate.ShouldLog(
            horizonFrame,
            false,
            false,
            true),
        "runtime safety fallback must always remain observable");

    const PortalEyeContinuity::ShadowPredictionResult shadowPrimed =
        shadowPredictor.Update(
            true,
            true,
            true,
            Vector(100.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            true,
            false);
    Expect(shadowPrimed.restarted,
        "the teleport frame must establish a new exit-space prediction anchor");
    Expect(!shadowPrimed.applied,
        "the teleport frame must not predict from entry-space render time");

    const PortalEyeContinuity::ShadowPredictionResult shadowFrozen =
        shadowPredictor.Update(
            true,
            true,
            false,
            Vector(101.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            true,
            false);
    Expect(shadowFrozen.applied,
        "a frozen 30 Hz raw eye must receive render-time extrapolation");
    ExpectNear(shadowFrozen.predictionElapsed, 0.01f,
        "the predictor must accumulate one render frame of time");
    ExpectNear(shadowFrozen.shadowFrameDelta.x, 6.0f,
        "600 units per second for 10 ms must advance the shadow eye by six units");
    ExpectNear(shadowFrozen.predictionOffset.x, 5.0f,
        "the reported offset must compare the world-space shadow eye with the current baseline");
    ExpectNear(shadowFrozen.eyeOrigin.x, 106.0f,
        "the shadow eye must advance from the previously rendered world-space position");

    const PortalEyeContinuity::ShadowPredictionResult shadowDuplicateView =
        shadowPredictor.Update(
            true,
            true,
            false,
            Vector(101.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            false,
            false);
    ExpectNear(shadowDuplicateView.predictionElapsed, 0.01f,
        "additional CalcView calls in one frame must not advance the predictor clock");
    ExpectNear(shadowDuplicateView.eyeOrigin.x, 106.0f,
        "additional CalcView calls in one frame must reuse the same prediction");

    const PortalEyeContinuity::ShadowPredictionResult shadowClamped =
        shadowPredictor.Update(
            true,
            true,
            false,
            Vector(102.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.10f,
            1.0f / 30.0f,
            true,
            false);
    Expect(shadowClamped.horizonClamped,
        "prediction must stop at one simulation tick when the raw eye stalls");
    ExpectNear(shadowClamped.eyeOrigin.x, 120.0f,
        "the 30 Hz horizon must cap world-space shadow travel at twenty units from its start");
    ExpectNear(shadowClamped.predictionOffset.x, 18.0f,
        "baseline movement must reduce residual without retracting the rendered shadow eye");

    PortalEyeContinuity::ShadowPredictor continuousCatchUpPredictor;
    continuousCatchUpPredictor.Update(
        true,
        true,
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(600.0f, 0.0f, 0.0f),
        0.0f,
        1.0f / 30.0f,
        true,
        false);
    const PortalEyeContinuity::ShadowPredictionResult beforeRawCatchUp =
        continuousCatchUpPredictor.Update(
            true,
            true,
            false,
            Vector(100.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            1.0f / 30.0f,
            1.0f / 30.0f,
            true,
            false);
    ExpectNear(beforeRawCatchUp.eyeOrigin.x, 120.0f,
        "one frozen simulation tick must advance the shadow eye by twenty units");

    const PortalEyeContinuity::ShadowPredictionResult duringRawCatchUp =
        continuousCatchUpPredictor.Update(
            true,
            true,
            false,
            Vector(100.14f, 0.0f, 64.0f),
            Vector(120.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            1.0f / 750.0f,
            1.0f / 30.0f,
            true,
            false);
    Expect(duringRawCatchUp.rawAdvanced,
        "the authoritative eye catch-up must remain observable");
    ExpectNear(duringRawCatchUp.eyeOrigin.x, 120.8f,
        "raw-eye catch-up must not retract motion that was already rendered");

    PortalEyeContinuity::ShadowPredictor partialRawAdvancePredictor;
    partialRawAdvancePredictor.Update(
        true,
        true,
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(600.0f, 0.0f, 0.0f),
        0.0f,
        1.0f / 30.0f,
        true,
        false);
    partialRawAdvancePredictor.Update(
        true,
        true,
        false,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(600.0f, 0.0f, 0.0f),
        1.0f / 30.0f,
        1.0f / 30.0f,
        true,
        false);
    const PortalEyeContinuity::ShadowPredictionResult shadowPartialRawAdvance =
        partialRawAdvancePredictor.Update(
            true,
            true,
            false,
            Vector(102.0f, 0.0f, 64.0f),
            Vector(100.18f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.001f,
            1.0f / 30.0f,
            true,
            false);
    Expect(shadowPartialRawAdvance.rawAdvanced,
        "a small authoritative raw-eye change must remain observable");
    ExpectNear(shadowPartialRawAdvance.predictionElapsed, 0.001f,
        "a new authoritative sample must open a fresh prediction horizon");
    ExpectNear(shadowPartialRawAdvance.shadowFrameDelta.x, 0.6f,
        "the catch-up frame must still advance at physical render speed");
    ExpectNear(shadowPartialRawAdvance.predictionOffset.x, 18.6f,
        "baseline catch-up must reduce residual without subtracting world-space motion");
    ExpectNear(shadowPartialRawAdvance.eyeOrigin.x, 120.6f,
        "a partial raw advance must continue from the previously rendered shadow eye");

    const PortalEyeContinuity::ShadowPredictionResult shadowRebased =
        shadowPredictor.Update(
            true,
            true,
            false,
            Vector(122.0f, 0.0f, 64.0f),
            Vector(120.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.001f,
            1.0f / 30.0f,
            true,
            false);
    Expect(shadowRebased.rawAdvanced,
        "a new simulation position must rebase the predictor");
    Expect(shadowRebased.applied,
        "a new raw position must not discard the persistent world-space shadow eye");
    ExpectNear(shadowRebased.predictionElapsed, 0.001f,
        "the raw position update must start a fresh frame-time horizon");
    ExpectNear(shadowRebased.eyeOrigin.x, 120.6f,
        "the catch-up frame must advance from the previously displayed world-space eye");

    const PortalEyeContinuity::ShadowPredictionResult shadowInactive =
        shadowPredictor.Update(
            true,
            false,
            false,
            Vector(130.0f, 0.0f, 64.0f),
            Vector(120.0f, 0.0f, 64.0f),
            Vector(600.0f, 0.0f, 0.0f),
            0.01f,
            1.0f / 30.0f,
            true,
            false);
    Expect(!shadowInactive.applied,
        "the predictor must not outlive the official eye-history override");
    ExpectNear(shadowInactive.eyeOrigin.x, 130.0f,
        "inactive eye history must return the engine-owned camera unchanged");

    PortalEyeContinuity::ShadowPredictor releaseTailPredictor;
    releaseTailPredictor.Update(
        true,
        true,
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(220.0f, 0.0f, 0.0f),
        0.0f,
        1.0f / 30.0f,
        true,
        true);
    releaseTailPredictor.Update(
        true,
        true,
        false,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(220.0f, 0.0f, 0.0f),
        1.0f / 30.0f,
        1.0f / 30.0f,
        true,
        true);
    const PortalEyeContinuity::ShadowPredictionResult releaseTailStarted =
        releaseTailPredictor.Update(
            true,
            false,
            false,
            Vector(100.2f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(220.0f, 0.0f, 0.0f),
            0.005f,
            1.0f / 30.0f,
            true,
            true);
    Expect(releaseTailStarted.releaseTailStarted,
        "eye-history release must start the optional one-tick shadow handoff");
    Expect(releaseTailStarted.releaseTailActive,
        "the release frame must keep the render-only shadow handoff active");
    Expect(releaseTailStarted.applied,
        "the release frame must not snap immediately back to the frozen engine eye");
    ExpectNear(releaseTailStarted.eyeOrigin.x, 108.433334f,
        "the release tail must continue from the persistent world-space shadow eye");

    const PortalEyeContinuity::ShadowPredictionResult releaseTailDuplicate =
        releaseTailPredictor.Update(
            true,
            false,
            false,
            Vector(100.2f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(220.0f, 0.0f, 0.0f),
            0.005f,
            1.0f / 30.0f,
            false,
            true);
    ExpectNear(releaseTailDuplicate.eyeOrigin.x, 108.433334f,
        "duplicate CalcView calls must reuse the release-tail eye without advancing it");

    const PortalEyeContinuity::ShadowPredictionResult releaseTailConverged =
        releaseTailPredictor.Update(
            true,
            false,
            false,
            Vector(108.3f, 0.0f, 64.0f),
            Vector(108.0f, 0.0f, 64.0f),
            Vector(220.0f, 0.0f, 0.0f),
            0.005f,
            1.0f / 30.0f,
            true,
            true);
    Expect(releaseTailConverged.releaseTailEnded,
        "the first authoritative raw-eye catch-up must end a converged release tail");
    Expect(
        releaseTailConverged.releaseTailEndReason
            == PortalEyeContinuity::ShadowReleaseTailEndReason::Converged,
        "the release-tail handoff must distinguish convergence from timeout");
    Expect(!releaseTailConverged.applied,
        "a converged handoff must return camera ownership to the engine");
    ExpectNear(releaseTailConverged.eyeOrigin.x, 108.3f,
        "a converged handoff must use the authoritative engine eye");

    PortalEyeContinuity::ShadowPredictor releaseTailExpiryPredictor;
    releaseTailExpiryPredictor.Update(
        true,
        true,
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(220.0f, 0.0f, 0.0f),
        0.0f,
        1.0f / 30.0f,
        true,
        true);
    releaseTailExpiryPredictor.Update(
        true,
        true,
        false,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        Vector(220.0f, 0.0f, 0.0f),
        0.005f,
        1.0f / 30.0f,
        true,
        true);
    const PortalEyeContinuity::ShadowPredictionResult releaseTailExpired =
        releaseTailExpiryPredictor.Update(
            true,
            false,
            false,
            Vector(100.0f, 0.0f, 64.0f),
            Vector(100.0f, 0.0f, 64.0f),
            Vector(220.0f, 0.0f, 0.0f),
            0.04f,
            1.0f / 30.0f,
            true,
            true);
    Expect(releaseTailExpired.releaseTailEnded,
        "a frozen engine eye must not keep the release tail alive indefinitely");
    Expect(
        releaseTailExpired.releaseTailEndReason
            == PortalEyeContinuity::ShadowReleaseTailEndReason::HorizonExpired,
        "the one-tick safety cap must be explicit in diagnostics");
    ExpectNear(releaseTailExpired.releaseTailElapsed, 1.0f / 30.0f,
        "the release tail must never exceed one runtime tick");
    Expect(!releaseTailExpired.applied,
        "an expired release tail must return ownership to the engine");

    PortalEyeContinuity::State state;

    const PortalEyeContinuity::UpdateResult primed = state.Update(
        true,
        Vector(10.0f, 2.0f, 64.0f),
        Vector(8.0f, 4.0f, 64.0f),
        0.01f);
    Expect(!primed.overrideOriginalView, "ordinary frames must keep the engine camera before a teleport");
    Expect(!primed.initializedBefore && primed.initializedAfter,
        "the first update must expose eye-history initialization");
    ExpectNear(primed.previousRawEyeAfter.x, 10.0f,
        "the initialized raw history must be observable");
    ExpectNear(primed.continuityEyeAfter.x, 8.0f,
        "the initialized continuity history must be observable");

    Expect(
        state.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            7u,
            42),
        "a new traversal epoch must publish one pending eye-history transform");
    Expect(
        !state.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            7u,
            42),
        "the same traversal epoch must not publish the transform twice");

    const PortalEyeContinuity::UpdateResult consumed = state.Update(
        true,
        Vector(115.0f, 20.0f, 70.0f),
        Vector(100.25f, 10.0f, 66.0f),
        0.01f);
    Expect(consumed.consumedPendingTeleport, "the first post-teleport view must consume the pending matrix");
    Expect(consumed.hadPendingTeleport,
        "the update trace must report that pending state existed on entry");
    Expect(consumed.interpolatingAfter,
        "the consumed teleport must expose its active interpolation state");
    ExpectNear(consumed.previousRawEyeBefore.x, 10.0f,
        "the trace must preserve the entry-space raw history");
    ExpectNear(consumed.continuityEyeBefore.x, 8.0f,
        "the trace must preserve the entry-space continuity history");
    ExpectNear(consumed.previousRawEyeAfterTransform.x, 110.0f,
        "the trace must expose the transformed raw history before free movement");
    ExpectNear(consumed.continuityEyeAfterTransform.x, 108.0f,
        "the trace must expose the transformed continuity history before following");
    ExpectNear(consumed.previousRawEyeAfter.x, 115.0f,
        "the trace must expose the current exit-space raw history");
    Expect(!consumed.planeConstrained,
        "a positive-depth transformed eye must retain its official-style portal-normal history");
    Expect(!consumed.safetyFallbackToOriginal,
        "a valid exit-side engine eye must not trigger the safety fallback");
    ExpectNear(consumed.freeMovementDelta.x, 5.0f,
        "the raw first-frame delta must remain observable for diagnostics");
    ExpectNear(consumed.engineViewMovementDelta.x, -7.75f,
        "the transformed engine-view delta must remain observable");
    ExpectNear(consumed.unconstrainedEye.x, 108.0f,
        "the shadow diagnostic must preserve the official-style unconstrained candidate");
    ExpectNear(consumed.unconstrainedExitDepth, 8.0f,
        "the shadow diagnostic must expose the unconstrained exit depth");
    ExpectNear(consumed.normalCorrection, 0.0f,
        "a positive-depth transformed eye must not receive a normal correction");
    ExpectNear(consumed.originalExitDepth, 0.25f,
        "the engine view must be measured against the exit plane");
    ExpectNear(consumed.outputExitDepth, 7.225242f,
        "the safe transformed eye must advance by the official full-vector follow step");
    ExpectNear(consumed.continuityEyeAfter.x, 107.225242f,
        "the portal-normal residual must remain continuous instead of snapping to the engine camera");
    ExpectNear(consumed.continuityEyeAfter.y, 4.599813f,
        "the portal-tangent residual must receive the same full-vector follow step");
    ExpectNear(consumed.continuityEyeAfter.z, 64.199936f,
        "the portal-up residual must receive the same full-vector follow step");
    Expect(consumed.overrideOriginalView, "the corrected eye must override the stale engine view");
    Expect(consumed.traversalEpoch == 7u, "the consumed update must retain the traversal epoch");
    Expect(consumed.commandNumber == 42, "the consumed update must retain the teleport command");
    ExpectNear(consumed.activeExitPlaneOrigin.x, 100.0f,
        "the consumed update must expose the active exit plane for runtime safety checks");
    ExpectNear(consumed.activeExitPlaneNormal.x, 1.0f,
        "the release tail must retain the normalized exit-plane direction");
    ExpectNear(
        consumed.eyeOrigin.x,
        107.225242f,
        "the safe result must retain portal-normal continuity");

    const PortalEyeContinuity::UpdateResult held = state.Update(
        true,
        Vector(117.0f, 22.0f, 71.0f),
        Vector(102.25f, 12.0f, 67.0f),
        0.01f);
    Expect(!held.consumedPendingTeleport, "later views must not apply the portal matrix again");
    Expect(held.overrideOriginalView, "the corrected eye must remain active while the engine view is stale");
    ExpectNear(held.engineViewMovementDelta.x, 2.0f,
        "later frames must carry the engine camera's free movement");
    ExpectNear(held.eyeOrigin.x, 108.450485f,
        "later movement must continue the official full-vector catch-up");

    const PortalEyeContinuity::UpdateResult released = state.Update(
        true,
        Vector(117.0f, 22.0f, 71.0f),
        Vector(102.25f, 12.0f, 67.0f),
        1.0f);
    Expect(released.releasedOverride, "the adapter must release after the engine camera catches up");
    Expect(!released.overrideOriginalView, "release must return ownership to the engine camera");
    ExpectNear(released.eyeOrigin.x, 102.25f, "release must not introduce a final eye-position jump");

    Expect(
        state.PublishTeleport(
            Translation(50.0f, 0.0f, 0.0f),
            Vector(150.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            8u,
            55),
        "a later traversal epoch must be accepted");
    const PortalEyeContinuity::UpdateResult disabled = state.Update(
        false,
        Vector(170.0f, 0.0f, 64.0f),
        Vector(150.0f, 0.0f, 64.0f),
        0.01f);
    Expect(!disabled.overrideOriginalView, "the A/B off path must preserve the original engine view");
    ExpectNear(disabled.eyeOrigin.x, 150.0f, "the A/B off path must not modify the eye origin");

    PortalEyeContinuity::State unsafeState;
    unsafeState.Update(
        true,
        Vector(10.0f, 0.0f, 64.0f),
        Vector(8.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        unsafeState.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            9u,
            60),
        "the safety case must publish a teleport");
    const PortalEyeContinuity::UpdateResult unsafe = unsafeState.Update(
        true,
        Vector(99.0f, 0.0f, 64.0f),
        Vector(99.75f, 0.0f, 64.0f),
        0.01f);
    Expect(unsafe.safetyFallbackToOriginal,
        "an engine eye behind the exit plane must disable the custom camera");
    Expect(!unsafe.overrideOriginalView,
        "the unsafe case must return camera ownership to the engine");
    ExpectNear(unsafe.eyeOrigin.x, 99.75f,
        "the unsafe case must preserve the baseline engine view");

    PortalEyeContinuity::State negativeCandidateState;
    negativeCandidateState.Update(
        true,
        Vector(-10.0f, 0.0f, 64.0f),
        Vector(-8.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        negativeCandidateState.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            10u,
            61),
        "the negative-candidate safety case must publish a teleport");
    const PortalEyeContinuity::UpdateResult negativeCandidate = negativeCandidateState.Update(
        true,
        Vector(115.0f, 0.0f, 64.0f),
        Vector(100.25f, 0.0f, 64.0f),
        0.01f);
    Expect(negativeCandidate.planeConstrained,
        "a transformed eye behind the exit plane must retain the compatibility safety constraint");
    ExpectNear(negativeCandidate.unconstrainedExitDepth, -8.0f,
        "the safety trace must expose the original negative candidate depth");
    ExpectNear(negativeCandidate.normalCorrection, 8.25f,
        "the compatibility correction must move a negative candidate to the safe engine depth");
    ExpectNear(negativeCandidate.outputExitDepth, 0.25f,
        "the protected candidate must remain on the safe side of the exit plane");

    PortalEyeContinuity::State projectedRebaseState;
    projectedRebaseState.Update(
        true,
        Vector(-10.0f, 0.0f, 64.0f),
        Vector(-8.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        projectedRebaseState.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            11u,
            62,
            true,
            Vector(8.25f, 0.0f, 0.0f)),
        "a projected teleport must accept an explicit pre-transform history rebase");
    const PortalEyeContinuity::UpdateResult projectedRebased =
        projectedRebaseState.Update(
            true,
            Vector(115.0f, 0.0f, 64.0f),
            Vector(100.25f, 0.0f, 64.0f),
            0.01f);
    Expect(projectedRebased.historyRebaseApplied,
        "the first post-teleport view must report the projected history rebase");
    ExpectNear(projectedRebased.historyRebaseDelta.x, 8.25f,
        "the history rebase trace must retain the projected lead delta");
    ExpectNear(projectedRebased.continuityEyeAfterRebase.x, 0.25f,
        "the projected lead delta must be applied in entry space before the portal matrix");
    ExpectNear(projectedRebased.continuityEyeAfterTransform.x, 100.25f,
        "the rebased history must transform onto the projected exit commit depth");
    Expect(!projectedRebased.planeConstrained,
        "a rebased projected history already on the exit side must not need the BSP safety constraint");
    ExpectNear(projectedRebased.unconstrainedExitDepth, 0.25f,
        "the rebased projected history must preserve the projected commit exit depth");

    PortalEyeContinuity::State projectedControlState;
    projectedControlState.Update(
        true,
        Vector(-10.0f, 0.0f, 64.0f),
        Vector(-8.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        projectedControlState.PublishTeleport(
            Translation(100.0f, 0.0f, 0.0f),
            Vector(100.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            12u,
            63,
            false,
            Vector(8.25f, 0.0f, 0.0f)),
        "the A/B control must retain the projected rebase candidate without applying it");
    const PortalEyeContinuity::UpdateResult projectedControl =
        projectedControlState.Update(
            true,
            Vector(115.0f, 0.0f, 64.0f),
            Vector(100.25f, 0.0f, 64.0f),
            0.01f);
    Expect(projectedControl.historyRebaseCandidate,
        "the control trace must expose that a projected rebase candidate existed");
    Expect(!projectedControl.historyRebaseApplied,
        "the control trace must not mutate the official-style history input");
    ExpectNear(projectedControl.continuityEyeCandidateAfterTransform.x, 100.25f,
        "the control trace must expose the hypothetical rebased exit eye");
    ExpectNear(projectedControl.continuityEyeAfterTransform.x, 92.0f,
        "the disabled path must preserve the unrevised transformed history");
    Expect(projectedControl.planeConstrained,
        "the disabled path must retain the existing BSP compatibility constraint");

    // Test 12 exposed two serial camera owners: State released below the
    // 0.5-unit tolerance while the independent shadow still carried as much
    // as 6.649 units.  The single-owner experiment must put the validated
    // command-end seed into State itself so no second post-State tail exists.
    PortalEyeContinuity::State singleOwnerState;
    singleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        singleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            17u,
            170),
        "the single-owner fixture must publish a pending teleport");

    PortalEyeContinuity::ShadowRestartSeedInput singleOwnerSeed;
    singleOwnerSeed.enabled = true;
    singleOwnerSeed.candidate = true;
    singleOwnerSeed.transactionId = 17u;
    singleOwnerSeed.pendingTransactionId = 17u;
    singleOwnerSeed.source =
        PortalEyeContinuity::ShadowRestartSeedSource::OfficialCommandEnd;
    singleOwnerSeed.eye = Vector(110.0f, 0.0f, 64.0f);
    singleOwnerSeed.velocity = Vector(200.0f, 0.0f, 0.0f);
    singleOwnerSeed.publicationTime = 10.0f;
    singleOwnerSeed.renderTime = 10.02f;

    const PortalEyeContinuity::UpdateResult singleOwnerConsumed =
        singleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            singleOwnerSeed);
    Expect(singleOwnerConsumed.singleOwnerSeedCandidate,
        "the matching command-end seed must be observable at State ownership transfer");
    Expect(singleOwnerConsumed.singleOwnerSeedValid
            && singleOwnerConsumed.singleOwnerSeedApplied,
        "State must accept the finite current seed for the matching pending transaction");
    ExpectNear(singleOwnerConsumed.singleOwnerSeedElapsed, 0.02f,
        "State must retain publication-to-render elapsed inside one tick");
    ExpectNear(singleOwnerConsumed.singleOwnerSeedEye.x, 110.0f,
        "State diagnostics must retain the unadvanced command-end eye");
    ExpectNear(singleOwnerConsumed.singleOwnerAdvancedSeedEye.x, 114.0f,
        "State must advance the command-end eye across the render gap exactly once");
    ExpectNear(singleOwnerConsumed.eyeOrigin.x, 113.0f,
        "the seeded State owner must apply its official one-frame catch-up without a shadow owner");

    const PortalEyeContinuity::UpdateResult singleOwnerReleased =
        singleOwnerState.Update(
            true,
            Vector(106.0f, 0.0f, 64.0f),
            Vector(106.0f, 0.0f, 64.0f),
            1.0f);
    Expect(singleOwnerReleased.releasedOverride,
        "the seeded State owner must release directly to the engine eye");
    ExpectNear(singleOwnerReleased.eyeOrigin.x, 106.0f,
        "single-owner release must have no second-layer residual or tail");

    PortalEyeContinuity::State rejectedSingleOwnerState;
    rejectedSingleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        rejectedSingleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            18u,
            180),
        "the rejected single-owner fixture must publish a pending teleport");
    PortalEyeContinuity::ShadowRestartSeedInput mismatchedSingleOwnerSeed =
        singleOwnerSeed;
    mismatchedSingleOwnerSeed.transactionId = 18u;
    mismatchedSingleOwnerSeed.pendingTransactionId = 19u;
    const PortalEyeContinuity::UpdateResult mismatchedSingleOwner =
        rejectedSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            mismatchedSingleOwnerSeed);
    Expect(mismatchedSingleOwner.singleOwnerSeedCandidate
            && !mismatchedSingleOwner.singleOwnerSeedValid
            && !mismatchedSingleOwner.singleOwnerSeedApplied,
        "a single-owner seed from another pending transaction must fail closed");

    PortalEyeContinuity::State staleSingleOwnerState;
    staleSingleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        staleSingleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            21u,
            210),
        "the stale single-owner fixture must publish a pending teleport");
    PortalEyeContinuity::ShadowRestartSeedInput staleSingleOwnerSeed =
        singleOwnerSeed;
    staleSingleOwnerSeed.transactionId = 21u;
    staleSingleOwnerSeed.pendingTransactionId = 21u;
    staleSingleOwnerSeed.stale = true;
    const PortalEyeContinuity::UpdateResult staleSingleOwner =
        staleSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            staleSingleOwnerSeed);
    Expect(!staleSingleOwner.singleOwnerSeedValid
            && !staleSingleOwner.singleOwnerSeedApplied,
        "a stale single-owner seed must fail closed");

    PortalEyeContinuity::State nonFiniteSingleOwnerState;
    nonFiniteSingleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        nonFiniteSingleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            19u,
            190),
        "the non-finite single-owner fixture must publish a pending teleport");
    PortalEyeContinuity::ShadowRestartSeedInput nonFiniteSingleOwnerSeed =
        singleOwnerSeed;
    nonFiniteSingleOwnerSeed.transactionId = 19u;
    nonFiniteSingleOwnerSeed.pendingTransactionId = 19u;
    nonFiniteSingleOwnerSeed.eye.x = std::nanf("");
    const PortalEyeContinuity::UpdateResult nonFiniteSingleOwner =
        nonFiniteSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            nonFiniteSingleOwnerSeed);
    Expect(!nonFiniteSingleOwner.singleOwnerSeedValid
            && !nonFiniteSingleOwner.singleOwnerSeedApplied,
        "a non-finite single-owner seed must fail closed");

    PortalEyeContinuity::State negativeElapsedSingleOwnerState;
    negativeElapsedSingleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        negativeElapsedSingleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            22u,
            220),
        "the negative-elapsed single-owner fixture must publish a pending teleport");
    PortalEyeContinuity::ShadowRestartSeedInput negativeElapsedSingleOwnerSeed =
        singleOwnerSeed;
    negativeElapsedSingleOwnerSeed.transactionId = 22u;
    negativeElapsedSingleOwnerSeed.pendingTransactionId = 22u;
    negativeElapsedSingleOwnerSeed.publicationTime = 30.02f;
    negativeElapsedSingleOwnerSeed.renderTime = 30.0f;
    const PortalEyeContinuity::UpdateResult negativeElapsedSingleOwner =
        negativeElapsedSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            negativeElapsedSingleOwnerSeed);
    Expect(negativeElapsedSingleOwner.singleOwnerSeedApplied,
        "a finite negative-elapsed seed remains usable after clamping");
    ExpectNear(negativeElapsedSingleOwner.singleOwnerSeedElapsed, 0.0f,
        "publication after render time must not move the State seed backward");

    PortalEyeContinuity::State clampedSingleOwnerState;
    clampedSingleOwnerState.Update(
        true,
        Vector(100.0f, 0.0f, 64.0f),
        Vector(100.0f, 0.0f, 64.0f),
        0.01f);
    Expect(
        clampedSingleOwnerState.PublishTeleport(
            Translation(0.0f, 0.0f, 0.0f),
            Vector(0.0f, 0.0f, 0.0f),
            Vector(1.0f, 0.0f, 0.0f),
            20u,
            200),
        "the clamped single-owner fixture must publish a pending teleport");
    PortalEyeContinuity::ShadowRestartSeedInput clampedSingleOwnerSeed =
        singleOwnerSeed;
    clampedSingleOwnerSeed.transactionId = 20u;
    clampedSingleOwnerSeed.pendingTransactionId = 20u;
    clampedSingleOwnerSeed.publicationTime = 20.0f;
    clampedSingleOwnerSeed.renderTime = 20.2f;
    const PortalEyeContinuity::UpdateResult clampedSingleOwner =
        clampedSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.01f,
            1.0f / 30.0f,
            clampedSingleOwnerSeed);
    ExpectNear(clampedSingleOwner.singleOwnerSeedElapsed, 1.0f / 30.0f,
        "single-owner publication-to-render advance must not exceed one command tick");
    const PortalEyeContinuity::UpdateResult clampedSingleOwnerDuplicate =
        clampedSingleOwnerState.Update(
            true,
            Vector(105.0f, 0.0f, 64.0f),
            Vector(105.0f, 0.0f, 64.0f),
            0.0f,
            1.0f / 30.0f,
            clampedSingleOwnerSeed);
    Expect(!clampedSingleOwnerDuplicate.consumedPendingTeleport
            && !clampedSingleOwnerDuplicate.singleOwnerSeedApplied,
        "duplicate CalcView consumption must not apply the command-end seed twice");

    // ssv1, command 1421. The first raw movement catches the old predictor
    // but the next frame still has no horizontal progress for 15.78 ms.
    const auto exitStep = [](bool standing)
    {
        PortalEyeContinuity::ShadowPredictor tracker;
        const float tick = 1.0f / 30.0f;
        auto sample = [&](float depth, float speed, float dt, bool first, bool advance = true)
        {
            const Vector p(depth, 0, 62);
            return tracker.Update(true, first, first, p, p, Vector(speed, 0, 0),
                dt, tick, advance, true, {}, standing);
        };
        sample(2.610f, 184.548f, .003334f, true);
        sample(2.610f, 184.548f, .014238f, false);
        for (int i = 0; i < 5; ++i)
            sample(2.610f, 184.548f, .0033336f, false);
        const auto step = sample(9.158f, 196.609f, .003379f, false);
        const auto hold = sample(9.158f, 196.609f, .015780f, false);
        const float advance = hold.eyeOrigin.x - step.eyeOrigin.x;
        if (!standing)
            return advance;
        Expect(hold.releaseTailActive && hold.releaseTailResidual < 7.0f,
            "early raw step must not end the standing exit handoff");
        const auto duplicate = sample(9.158f, 196.609f, .015780f, false, false);
        ExpectNear(duplicate.eyeOrigin.x, hold.eyeOrigin.x, "duplicate render call advanced the eye");
        ExpectNear(duplicate.releaseTailElapsed, hold.releaseTailElapsed, "duplicate call advanced the clock");
        float previous = hold.eyeOrigin.x;
        for (int frame = 1; frame <= 52; ++frame)
        {
            const float baseline = 9.158f + (frame > 5 ? (frame - 5) * .68f : 0.0f);
            const auto r = sample(baseline, 204.0f, tick / 10, false);
            Expect(r.eyeOrigin.x > previous && r.eyeOrigin.x - previous < 1.1f,
                "exit handoff stopped, reversed or snapped during recovery");
            ExpectNear(r.eyeOrigin.z, 62, "standing exit changed height");
            if (frame >= 46)
                ExpectNear(r.eyeOrigin.x, baseline, "render correction outlived its bounded window");
            previous = r.eyeOrigin.x;
        }
        return advance;
    };
    ExpectNear(exitStep(false), 0, "single-tick control no longer reproduces the recorded hold");
    const float bridged = exitStep(true);
    Expect(bridged > 2.0f && bridged < 3.5f, "second interval lost forward progress");

    // ssv1 1076/1136/1216. X is depth relative to the rendered orange
    // plane. A negative value still has to be presented from blue.
    const auto checkEntryFrame = [](float before, float end, float speed, float dt)
    {
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.enabled = seed.candidate = true;
        seed.transactionId = seed.pendingTransactionId = 17;
        seed.source = PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye = Vector(before, 0, 62);
        seed.velocity = Vector(speed, 0, 0);
        seed.renderTime = dt;
        const float tick = 1.0f / 30.0f;
        const Vector raw(end, 0, 62);
        const auto first = tracker.Update(true, true, true, raw, raw, seed.velocity,
            dt, tick, true, true, seed, true);
        Expect(first.restartSeedApplied && first.eyeOrigin.x < 0, "camera skipped the entry side");
        ExpectNear(first.eyeOrigin.x - before, speed * dt, "camera jumped to the command endpoint");
        const auto duplicate = tracker.Update(true, false, false, raw, raw, seed.velocity,
            dt, tick, false, true, {}, true);
        ExpectNear(duplicate.eyeOrigin.x, first.eyeOrigin.x, "duplicate call advanced the entry eye");
        float depth = first.eyeOrigin.x;
        for (int frame = 0; frame < 70 && depth < 0; ++frame)
        {
            const auto step = tracker.Update(true, false, false, raw, raw, seed.velocity,
                dt, tick, true, true, {}, true);
            ExpectNear(step.eyeOrigin.x - depth, speed * dt, "lost continuity at the rendered plane");
            depth = step.eyeOrigin.x;
        }
        Expect(depth >= 0, "camera did not cross the rendered plane");
    };
    checkEntryFrame(-4.890f, 2.003f, 217.064f, .003840f);
    checkEntryFrame(-4.342f, 2.392f, 219.404f, .003333f);
    checkEntryFrame(-.820f, 5.581f, 219.749f, .000815f);
    // 5E-11, backwards through orange (3162, 3313). Express depth in
    // the blue display plane's normal, with the eye still in the other room.
    checkEntryFrame(-6.551f, .302f, 219.999f, .003333f);
    checkEntryFrame(-6.639f, .301f, 219.999f, .003333f);

    // ssv1 2327 and 2410. Work in the exit's normal/tangent coordinates.
    // The raw eye holds for a tick, advances by ~20 and holds again.
    const auto fastWall = [](Vector before, Vector raw, Vector next, Vector velocity,
        int advanceFrame, float secondDt)
    {
        const float tick = 1.f / 30, dt = .001333f;
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.transactionId = seed.pendingTransactionId = 19;
        seed.source = PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye = before;
        seed.velocity = velocity;
        seed.renderTime = dt;
        seed.enabled = seed.candidate = PortalEyeContinuity::CanCarryWallEye(
            -before.x, before + velocity * dt - raw, velocity, tick);
        Expect(seed.candidate, "lost previous wall frame at 600 u/s");
        Vector last = before;
        for (int frame = 0; frame < 47; ++frame)
        {
            if (frame == advanceFrame)
                velocity.z -= 800.f * tick;
            const Vector sample = frame < advanceFrame ? raw : next;
            const float elapsed = frame == 1 ? secondDt : dt;
            const auto eye = tracker.Update(true, !frame, !frame, sample, sample, velocity,
                elapsed, tick, true, true, seed, true);
            ExpectNear(eye.eyeOrigin.x - last.x, velocity.x * elapsed,
                "fast exit snapped, reversed or stopped across the native update");
            last = eye.eyeOrigin;
        }
    };
    fastWall(Vector(-.707f, 1.706f, -27.469f), Vector(18.443f, 2.777f, -23.993f),
        Vector(38.415f, 3.838f, -21.444f), Vector(599.155f, 31.838f, 89.8f), 23, .002999f);
    fastWall(Vector(-11.720f, -7.315f, -31.903f), Vector(7.842f, -7.559f, -27.431f),
        Vector(27.841f, -7.796f, -23.993f), Vector(599.958f, -7.116f, 116.467f), 22, .005356f);
    const Vector fast(600, 0, 0);
    Expect(PortalEyeContinuity::CanCarryWallEye(18, Vector(-19, 0, 0), fast, 1.f / 30)
        && !PortalEyeContinuity::CanCarryWallEye(1, Vector(19, 0, 0), fast, 1.f / 30)
        && !PortalEyeContinuity::CanCarryWallEye(1, Vector(-1, 19, 0), fast, 1.f / 30)
        && !PortalEyeContinuity::CanCarryWallEye(1, Vector(-21, 0, 0), fast, 1.f / 30),
        "one tick of lag must not permit forward, lateral or stale seeds");
    Expect(PortalEyeContinuity::CanCarryWallEye(108, Vector(-106, 0, 0), Vector(3500,0,0), 1.f/30)
        && !PortalEyeContinuity::CanCarryWallEye(108, Vector(-119, 0, 0), Vector(3500,0,0), 1.f/30),
        "the extreme wall eye must stay within a single native step");
    // The mapped entry eye starts behind the wall, at the aperture centre.
    // Keep it there vertically until the viewpoint has moved through.
    {
        const float tick=1.f/30, dt=tick/8;
        const Vector physical(17.28125f,0,26.5f), v(560,0,0);
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.transactionId=seed.pendingTransactionId=8001;
        seed.source=PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye=Vector(-27.44f,0,0);
        seed.velocity=v;seed.renderTime=dt;
        seed.enabled=seed.candidate=PortalEyeContinuity::CanCarryFloorToWallEye(
            27.44f,seed.eye+v*dt-physical,v,tick);
        Expect(seed.candidate&&!PortalEyeContinuity::CanCarryFloorToWallEye(
            27.44f,Vector(-42,0,0),v,tick),"turn requires an upright wall eye");
        auto result=tracker.Update(true,true,true,physical,physical,v,dt,tick,true,true,seed,true,false,true);
        Expect(result.restartSeedApplied&&result.eyeOrigin.x<0,"turn lost the entry view");
        for(int i=1;i<=12;++i)
        {
            const auto raw=i<8?physical:physical+v*tick;
            result=tracker.Update(true,false,false,raw,raw,v,dt,tick,true,true,{},true,false,true);
            Expect(std::fabs(result.eyeOrigin.z)<.01f,"turn raised the eye behind the wall");
        }
        Expect(result.eyeOrigin.x>0&&result.eyeOrigin.x<5,"turn missed the wall switch");
    }
    // ssv1 drop 1114. The engine eye held for six frames, then advanced
    // 18.222 units at 9201 and held again until 9210.
    {
        const float tick=1.f/30;
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.transactionId=seed.pendingTransactionId=1114;
        seed.source=PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye=Vector(191.969f,322,167.104f);
        seed.velocity=Vector(0,0,-533.333f);
        seed.renderTime=.003333f;
        const Vector raw(191.969f,322,150.160f);
        seed.enabled=seed.candidate=PortalEyeContinuity::CanCarryDropEye(
            39.635f,seed.eye+seed.velocity*seed.renderTime-raw,seed.velocity,tick);
        Expect(seed.candidate&&!PortalEyeContinuity::CanCarryDropEye(39,Vector(0,0,27),seed.velocity,tick)
            &&!PortalEyeContinuity::CanCarryDropEye(39,Vector(4,0,10),seed.velocity,tick),
            "drop history must be close to both the axis and the simulated step");
        auto previous=tracker.Update(true,true,true,raw,raw,seed.velocity,seed.renderTime,tick,true,true,seed,true,true);
        Expect(previous.restartSeedApplied,"drop did not carry the prior rendered eye");
        for(int i=1;i<=15;++i)
        {
            const float dt=i==1?.011145f:i==8?.008367f:.003333f;
            const Vector baseline(191.969f,322,i<7?150.160f:131.938f);
            const Vector v(0,0,i<7?-533.333f:-560.f);
            auto next=tracker.Update(true,false,false,baseline,baseline,v,dt,tick,true,true,{},true,true);
            const float distance=previous.eyeOrigin.z-next.eyeOrigin.z;
            Expect(distance>-.5f*dt*v.z&&distance<-1.5f*dt*v.z,"drop eye stalled or skipped at tick boundary");
            previous=next;
        }
    }
    // 2852: land on commit, jump again at 18716. The native physical eye
    // rose while the engine's corrected view moved down by 17.57 units.
    {
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.transactionId = seed.pendingTransactionId = 2852;
        seed.enabled = seed.candidate = true;
        seed.source = PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye = Vector(-779.178f,-1403.450f,-57.713f);
        const float tick = 1.f/30;
        const Vector velocity(599.813f,14.959f,223.133f);
        const Vector prior(-779.763f,-1403.440f,-57.713f);
        tracker.Update(true,true,true,prior,prior,velocity,0,tick,true,true,seed,true);
        const Vector raw(-759.770f,-1402.941f,-50.071f);
        const auto jump = tracker.Update(true,false,false,Vector(-772.098f,-1403.249f,-75.285f),
            raw,velocity,.003333f,tick,true,true,{},true);
        const auto hold = tracker.Update(true,false,false,Vector(-768.073f,-1403.148f,-67.247f),
            raw,velocity,.026667f,tick,true,true,{},true);
        Expect(jump.eyeOrigin.z > seed.eye.z && hold.eyeOrigin.z > jump.eyeOrigin.z,
            "re-jump followed the downward correction");
        ExpectNear(hold.eyeOrigin.x-seed.eye.x,velocity.x*.03f,"re-jump lost horizontal progress");
    }

    // ssv1 cmd 1344. Raw feet have already moved down one command, but
    // the previous rendered eye is still on the entrance side.
    {
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.enabled = seed.candidate = true;
        seed.transactionId = seed.pendingTransactionId = 1344;
        seed.source = PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye = Vector(-784.587f, -1400, -38.819f);
        seed.velocity = Vector(220, 0, -220);
        seed.renderTime = .003334f;
        const Vector raw(-776.937f, -1400, -45.969f);
        const float tick = 1.f / 30;
        auto first = tracker.Update(true, true, true, raw, raw, seed.velocity,
            seed.renderTime, tick, true, true, seed, true);
        auto next = tracker.Update(true, false, false, raw, raw, seed.velocity,
            .011797f, tick, true, true, {}, true);
        ExpectNear(next.eyeOrigin.x - first.eyeOrigin.x, 220 * .011797f, "lost forward step in descent");
        ExpectNear(next.eyeOrigin.z - first.eyeOrigin.z, -220 * .011797f, "snapped down to raw feet");
    }
    // ssv1 commands 929 and 1198. Start at the submitted commit eye in
    // orange space, then replay the long frame and the first raw hold.
    const auto longSwitch = [](Vector commit, Vector raw, Vector next, Vector velocity,
        float dt, float holdDt, Vector nextDelta = Vector())
    {
        PortalEyeContinuity::ShadowPredictor tracker;
        PortalEyeContinuity::ShadowRestartSeedInput seed;
        seed.enabled = seed.candidate = true;
        seed.transactionId = seed.pendingTransactionId = 18;
        seed.source = PortalEyeContinuity::ShadowRestartSeedSource::RenderedEntry;
        seed.eye = commit;
        const float tick = 1.0f / 30.0f;
        tracker.Update(true, true, true, raw, raw, velocity, 0, tick, true, true, seed, true);
        const auto step = tracker.Update(true, false, false, next, next, velocity,
            dt, tick, true, true, {}, true);
        const float advance = step.eyeOrigin.x - commit.x;
        std::cout << "switch " << dt * 1000 << " ms, actual " << advance
                  << ", expected " << velocity.x * dt << '\n';
        if (!holdDt)
        {
            Expect(step.releaseTailEnded && !step.releaseTailActive, "unsafe frame kept the handoff");
            ExpectNear(step.eyeOrigin.x, next.x, "unsafe frame did not return to the native view");
            return;
        }
        ExpectNear(advance, velocity.x * dt, "long frame snapped to the native command");
        Expect(step.releaseTailActive && step.releaseTailResidual < 7.34f, "invalid switch residual");
        const auto hold = tracker.Update(true, false, false, next + nextDelta, next + nextDelta, velocity,
            holdDt, tick, true, true, {}, true);
        ExpectNear(hold.eyeOrigin.x - step.eyeOrigin.x, velocity.x * holdDt, "stalled after long frame");
    };
    longSwitch(Vector(-786.934f,-1291.456f,62), Vector(-780.663f,-1291.636f,62),
        Vector(-773.331f,-1291.792f,62), Vector(219.950f,-4.669f,0), .035441f, .010102f);
    longSwitch(Vector(-782.879f,-1292.665f,62), Vector(-776.550f,-1292.674f,62),
        Vector(-769.216f,-1292.684f,62), Vector(219.999f,-.322f,0), .038314f, .008008f);
    // ssv1 descent, second landing. Preserve forward progress through the
    // long frame even though the native eye is now on the ground.
    longSwitch(Vector(-762.277f,-1400,-53.957f), Vector(-769.237f,-1400,-53.957f),
        Vector(-760.494f,-1400,-58.551f), Vector(190.666f,0,0), .040255f, .003494f,
        Vector(.672f,0,-.024f));
    // Time bound and spatial bound fail independently.
    longSwitch(Vector(-6,0,62), Vector(0,0,62), Vector(8,0,62), Vector(220,0,0), .072f, 0);
    longSwitch(Vector(-6,0,62), Vector(0,0,62), Vector(12,0,62), Vector(220,0,0), .038f, 0);
    std::cout << "PortalEyeContinuity tests passed, second interval " << bridged << " units\n";
    return 0;
}
