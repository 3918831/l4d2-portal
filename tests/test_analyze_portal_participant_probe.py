import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("participant_analysis", Path(__file__).resolve().parents[1] / "tools/analyze_portal_participant_probe.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class CaptureTests(unittest.TestCase):
    def fixture(self):
        trace = [0] * 21
        return [
            {"type": "header", "schema": "portal-participant-1", "build": "fixture", "entry": 0},
            {"type": "request", "sequence": 0, "domain": 1, "actual": trace},
            {"type": "result", "sequence": 0, "consumer": "static", "status": 3,
             "reason": "complete-static", "candidate": trace, "remoteRelevant": False},
            {"type": "canonical-original", "sequence": 0, "ok": True, "trace": trace},
            {"type": "preservation", "sequence": 0, "originalUnchanged": True},
            {"type": "summary", "records": 1, "completeStaticOrValue": 1, "unavailable": 0,
             "originalUnchanged": 1, "created": 3, "destroyed": 3, "restartRequired": False, "complete": True}]

    def analyze(self, rows):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "capture.jsonl"
            path.write_text("\n".join(map(json.dumps, rows)), encoding="utf-8")
            return module.analyze(path)

    def test_execution_does_not_certify_movement_or_coverage(self):
        report = self.analyze(self.fixture())
        self.assertTrue(report["executionComplete"])
        self.assertFalse(report["movementValidated"])
        self.assertIn("domain-2-static", report["coverageGaps"])

    def test_preserves_failure_and_missing_tail(self):
        rows = self.fixture()
        self.assertFalse(self.analyze(rows[:-1])["executionComplete"])
        rows[-1]["destroyed"] = 2
        self.assertIn("native-cleanup-or-restart", self.analyze(rows)["issues"])

    def test_mutation_duplicate_and_orphan(self):
        rows = self.fixture()
        rows[4]["originalUnchanged"] = False
        rows.append(dict(rows[2]))
        rows.append({"type": "consumer-result", "sequence": 5})
        issues = self.analyze(rows)["issues"]
        self.assertIn("original-mutated-0", issues)
        self.assertIn("duplicate-result-0", issues)
        self.assertIn("orphan-consumer-result", issues)

    def test_value_unavailable_uses_value_status(self):
        rows = self.fixture()
        rows[2]["consumer"] = "ground-value"
        rows.insert(3, {"type": "consumer-result", "sequence": 0, "status": 0, "reason": "local-coverage"})
        rows[-1].update(completeStaticOrValue=0, unavailable=1)
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["unavailableReasons"], {"local-coverage": 1})

    def test_numeric_difference_is_observation_not_failure(self):
        rows = self.fixture()
        rows[2]["candidate"] = list(rows[2]["candidate"])
        rows[2]["candidate"][11] = 1056964608
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["comparisons"][0]["canonicalDifferingWords"], [11])

    def test_optional_timing_and_missing_record(self):
        rows = self.fixture()
        self.assertFalse(self.analyze(rows)["timingAvailable"])
        rows.append({"type": "pacing-summary", "sampleGapMs": 250})
        self.assertIn("timing-coverage", self.analyze(rows)["issues"])
        rows.append({"type": "timing", "sequence": 0, "frame": 1, "sampleAtMs": 0, "sampleFinishedAtMs": 10})
        report = self.analyze(rows)
        self.assertTrue(report["timingAvailable"])
        self.assertNotIn("timing-coverage", report["issues"])

    def test_frame_burst_and_completion_gap_are_detected(self):
        rows = self.fixture()
        rows.extend([{"type": "pacing-summary", "sampleGapMs": 250},
                     {"type": "timing", "sequence": 0, "frame": 1, "sampleAtMs": 0, "sampleFinishedAtMs": 20},
                     {"type": "timing", "sequence": 1, "frame": 1, "sampleAtMs": 250, "sampleFinishedAtMs": 270}])
        issues = self.analyze(rows)["issues"]
        self.assertIn("sampling-frame-burst", issues)
        self.assertIn("sampling-gap", issues)

    def bound_fixture(self):
        rows = self.fixture()
        rows[0].update(schema="portal-participant-2", map=8, pair=12)
        rows[1:1] = [
            {"type": "entry-binding", "entry": 0, "sourceMap": 8, "sourcePair": 12,
             "queryMap": 8, "queryPair": 45},
            {"type": "snapshot", "direction": 0, "mapGeneration": 8, "pair": 45}]
        return rows

    def test_source_and_model_generations_are_distinct(self):
        report = self.analyze(self.bound_fixture())
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["entryBinding"]["sourcePair"], 12)
        self.assertEqual(report["entryBinding"]["queryPair"], 45)

    def test_missing_wrong_entry_or_stale_model_binding(self):
        for failure in ("missing", "entry", "source", "model", "order"):
            rows = self.bound_fixture()
            if failure == "missing":
                rows.pop(1)
            elif failure == "entry":
                rows[1]["entry"] = 1
            elif failure == "source":
                rows[1]["sourcePair"] = 11
            elif failure == "model":
                rows[2]["pair"] = 44
            else:
                rows[1], rows[2] = rows[2], rows[1]
            self.assertFalse(self.analyze(rows)["executionComplete"], failure)

    def physical_fixture(self):
        rows = self.bound_fixture()
        rows[3:3] = [
            {"type": "model-input", "model": 3, "pieces": [{"vertices": [0] * 24}], "triangles": []},
            {"type": "physical-value-prepared", "candidate": True, "map": 8, "pair": 45, "model": 3,
             "geometry": "saved-vertices", "status": 1, "pieces": 1, "vertices": 8},
            {"type": "physical-value-preparation", "map": 8, "pair": 45, "model": 3, "status": 1,
             "pieces": 1, "vertices": 8, "prepareMicros": 500, "frame": 1, "outsideCommand": True}]
        next(r for r in rows if r["type"] == "result").update(
            physicalValue=True, physicalGeneratedSurface=True, physicalModel=3, physicalPiece=0,
            physicalFeature=2, physicalValueQueries=2)
        return rows

    def test_physical_value_preparation_does_not_certify_native_correspondence(self):
        report = self.analyze(self.physical_fixture())
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["physicalValues"]["readyModels"], 1)
        self.assertEqual(report["physicalValues"]["selectedValueResults"], 1)
        self.assertFalse(report["physicalValues"]["nativeCorrespondenceVerified"])
        self.assertFalse(report["movementValidated"])

    def test_physical_preparation_rejects_missing_stale_or_late_evidence(self):
        for mode in ("input", "candidate", "publication", "version", "late", "piece", "count", "scope", "duplicate", "frame"):
            rows = self.physical_fixture()
            candidate = next(r for r in rows if r["type"] == "physical-value-prepared")
            publication = next(r for r in rows if r["type"] == "physical-value-preparation")
            result = next(r for r in rows if r["type"] == "result")
            if mode == "input":
                rows.remove(next(r for r in rows if r["type"] == "model-input"))
            elif mode == "candidate":
                rows.remove(candidate)
            elif mode == "publication":
                publication["status"] = 2
            elif mode == "version":
                candidate["pair"] = 44
            elif mode == "late":
                rows.remove(publication)
                rows.insert(-1, publication)
            elif mode == "piece":
                result["physicalPiece"] = 1
            elif mode == "count":
                candidate["vertices"] = 9
            elif mode == "scope":
                publication["outsideCommand"] = False
            elif mode == "duplicate":
                rows.insert(5, dict(candidate))
            else:
                rows.insert(-1, {"type": "bsp-preparation", "frame": 1, "outsideCommand": True})
            self.assertFalse(self.analyze(rows)["executionComplete"], mode)

    def test_failed_value_preparation_is_recorded_without_false_completion(self):
        rows = self.physical_fixture()
        for row in rows:
            if row["type"] in ("physical-value-prepared", "physical-value-preparation"):
                row["status"] = 2
        result = next(r for r in rows if r["type"] == "result")
        result.update(status=0, reason="hole-query", physicalValue=False, physicalGeneratedSurface=False, physicalValueQueries=0)
        rows[-1].update(completeStaticOrValue=0, unavailable=1)
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["physicalValues"]["readyModels"], 0)

    def triangle_fixture(self):
        rows = self.physical_fixture()
        source = next(r for r in rows if r["type"] == "model-input")
        source.update(pieces=[], triangles=[{"points": [[-16, -16, 0], [0, 16, 0], [16, -16, 0]]}])
        for row in rows:
            if row["type"] in ("physical-value-prepared", "physical-value-preparation"):
                row.update(pieces=0, vertices=3, triangles=1)
                if row["type"] == "physical-value-prepared":
                    row["geometry"] = "saved-triangles"
        next(r for r in rows if r["type"] == "result")["physicalTriangles"] = True
        return rows

    def test_triangle_preparation_preserves_geometry_kind(self):
        report = self.analyze(self.triangle_fixture())
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["physicalValues"]["readyModels"], 1)
        self.assertFalse(report["physicalValues"]["nativeCorrespondenceVerified"])

    def test_triangle_preparation_requires_matching_input_and_receipt(self):
        for mode in ("count", "missing", "mixed", "nonfinite", "publication", "receipt", "piece", "work"):
            rows = self.triangle_fixture()
            source = next(r for r in rows if r["type"] == "model-input")
            result = next(r for r in rows if r["type"] == "result")
            if mode == "count":
                next(r for r in rows if r["type"] == "physical-value-prepared")["triangles"] = 2
            elif mode == "missing":
                source["triangles"] = []
            elif mode == "mixed":
                source["pieces"] = [{"vertices": [0] * 24}]
            elif mode == "nonfinite":
                source["triangles"][0]["points"][0][0] = float("inf")
            elif mode == "publication":
                next(r for r in rows if r["type"] == "physical-value-preparation")["triangles"] = 0
            elif mode == "receipt":
                result["physicalTriangles"] = False
            elif mode == "piece":
                result["physicalPiece"] = 1
            else:
                result["physicalValueQueries"] = 0
            self.assertFalse(self.analyze(rows)["executionComplete"], mode)

    def dynamic_fixture(self):
        rows = self.bound_fixture()
        rows[0].update(schema="portal-participant-3", nativeDynamicComparison=True,
                       filterPolicy="actual-engine-filter-with-canonical-consumer-controls")
        request = next(r for r in rows if r["type"] == "request")
        request.update(kind=9)
        result = next(r for r in rows if r["type"] == "result")
        result["consumer"] = "actual-filter-static"
        rows.insert(-1, {"type": "dynamic-result", "sequence": 0, "status": 3, "reason": "complete-value",
                         "detail": "complete-value", "filterKnown": True, "staticKnown": True, "traceType": 0,
                         "restartRequired": False, "propFilters": 0, "candidates": 1, "filters": 1, "clips": 1,
                         "source": 2, "side": 0, "map": 8, "domain": 1, "handle": 0xabcde002,
                         "candidate": [0] * 21, "surface": "dynamic-material"})
        return rows

    def returned_fixture(self):
        rows = self.dynamic_fixture()
        rows[0].update(schema="portal-participant-4", filterPolicy="returned-query-no-filter-replay")
        req = next(r for r in rows if r["type"] == "request")
        req.update(actualFilter=512)
        result = next(r for r in rows if r["type"] == "result")
        missing = "original-filter-decisions-unavailable"
        result.update(status=0, reason=missing, queries=0)
        res = next(r for r in rows if r["type"] == "dynamic-result")
        res.update(status=0, reason=missing, detail=missing, filterKnown=False, staticKnown=False,
                   staticQueries=0, candidates=0, filters=0, clips=0, source=0, handle=0xffffffff,
                   candidate=[0] * 21, surface="")
        rows[-1].update(completeStaticOrValue=0, unavailable=1)
        return rows

    def test_post_return_unobserved_filter_is_not_a_completed_comparison(self):
        for kind in (9, 13):
            rows = self.returned_fixture()
            next(r for r in rows if r["type"] == "request")["kind"] = kind
            report = self.analyze(rows)
            self.assertTrue(report["executionComplete"], report["issues"])
            self.assertEqual(report["dynamic"]["completeValues"], 0)
            self.assertEqual(report["dynamic"]["returnedOpaqueFilters"], 1)
            self.assertFalse(report["movementValidated"])
            self.assertIn("domain-1-actual-filter-static", report["coverageGaps"])

    def test_returned_filter_replay_and_undocumented_default_rejected(self):
        for field in ("filterKnown", "staticKnown", "filters", "propFilters", "clips", "source",
                      "status", "candidates", "staticQueries", "detail", "reason", "missing", "null",
                      "invalid", "policy", "query", "result", "label", "hit", "orphan", "malformed"):
            rows = self.returned_fixture()
            req = next(r for r in rows if r["type"] == "request")
            result = next(r for r in rows if r["type"] == "result")
            res = next(r for r in rows if r["type"] == "dynamic-result")
            if field == "missing":
                del req["actualFilter"]
            elif field == "null":
                req["actualFilter"] = 0
            elif field == "invalid":
                req["actualFilter"] = True
            elif field == "policy":
                rows[0]["filterPolicy"] = "actual-engine-filter-with-canonical-consumer-controls"
            elif field == "query":
                result["queries"] = 1
            elif field == "result":
                result["status"] = 3
            elif field == "label":
                result["consumer"] = "static"
            elif field == "hit":
                res["candidate"][19] = 123
            elif field == "malformed":
                res["candidate"] = None
            elif field == "orphan":
                rows.insert(-1, dict(res, sequence=99))
            else:
                res[field] = True if field.endswith("Known") else 1
            self.assertFalse(self.analyze(rows)["executionComplete"], field)

    def test_missing_token_never_counts_as_dynamic_completion(self):
        rows = self.dynamic_fixture()
        rows[0].update(schema="portal-participant-4", filterPolicy="returned-query-no-filter-replay")
        next(r for r in rows if r["type"] == "request").pop("actualFilter", None)
        report = self.analyze(rows)
        self.assertFalse(report["executionComplete"])
        self.assertEqual(report["dynamic"]["completeValues"], 0)

    def test_returned_null_filter_keeps_engine_default(self):
        rows = self.dynamic_fixture()
        rows[0].update(schema="portal-participant-4", filterPolicy="returned-query-no-filter-replay")
        next(r for r in rows if r["type"] == "request")["actualFilter"] = 0
        res = next(r for r in rows if r["type"] == "dynamic-result")
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"], report["issues"])
        self.assertEqual(report["dynamic"]["returnedOpaqueFilters"], 0)
        self.assertEqual(report["dynamic"]["completeValues"], 1)
        res["traceType"] = 3
        self.assertFalse(self.analyze(rows)["executionComplete"])

    def studio_fixture(self):
        rows = self.dynamic_fixture()
        request = next(r for r in rows if r["type"] == "request")
        request["mask"] = 3
        dynamic = next(r for r in rows if r["type"] == "dynamic-result")
        dynamic.update(side=1, studioValue=True, studioPiece=1, studioRawContents=2, surface="**studio**")
        dynamic["candidate"][12] = 0x80000009
        dynamic["candidate"][16] = 65535
        points = [[0, 0, 0], [0x3f800000, 0, 0], [0, 0x3f800000, 0], [0, 0, 1]]
        raw = {"type": "studio-input", "map": 8, "pair": 45, "entry": 0, "domain": 1,
               "entity": dynamic["handle"], "studio": 0, "word": 0x8002, "count": 2,
               "offset": 512, "length": 944, "contents": 0x80000009, "surface": 65535, "bones": [1, 2],
               "pieces": [{"id": 0, "verticesBits": points}, {"id": 2, "verticesBits": points}]}
        rows.insert(rows.index(request), raw)
        return rows, raw, request, dynamic

    def test_studio_contents_and_outer_header_are_distinct(self):
        rows, _, _, _ = self.studio_fixture()
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["studioValues"]["consistentSelections"], 1)
        self.assertFalse(report["studioValues"]["resourceLifetimeVerified"])
        self.assertFalse(report["movementValidated"])

    def published_studio_fixture(self):
        rows, raw, request, result = self.studio_fixture()
        raw["resource"] = 19
        result.update(studioResource=19, studioHandle=0, studioOrigin=[1, 2, 3],
                      studioRotation=[0, -1, 0, 1, 0, 0, 0, 0, 1])
        receipt = {k: raw[k] for k in ("map", "pair", "entry", "domain", "entity", "studio", "resource")}
        receipt.update(type="studio-preparation", status=2, pieces=2, frame=12, outsideCommand=True,
                       created=2, totalCreated=2, totalReleased=2, prepareMicros=100, reason="studio-ready")
        rows.insert(rows.index(request), receipt)
        return rows, raw, receipt, result

    def test_studio_publication_order_and_shared_budget(self):
        for case in ("missing", "late", "failed", "stale", "wrong-model", "short", "non-rigid", "scope", "budget",
                     "ownership", "incomplete", "generation", "cross-binding", "duplicate", "unresolved"):
            with self.subTest(case=case):
                rows, raw, receipt, result = self.published_studio_fixture()
                if case == "missing": rows.remove(receipt)
                if case == "late":
                    rows.remove(receipt)
                    rows.insert(rows.index(result), receipt)
                if case == "failed": receipt.update(status=3, reason="studio-input-not-saved")
                if case == "stale": result["studioResource"] = 18
                if case == "wrong-model": result["studioHandle"] = 1
                if case == "short": result["studioOrigin"].pop()
                if case == "non-rigid": result["studioRotation"][8] = -1
                if case == "scope": receipt["outsideCommand"] = False
                if case == "budget": rows.insert(-1, {"type": "bsp-preparation", "frame": 12, "outsideCommand": True})
                if case == "ownership": receipt["totalReleased"] = 1
                if case == "incomplete": receipt["pieces"] = 1
                if case == "generation": raw["resource"] = 0
                if case == "cross-binding": receipt["pair"] += 1
                if case == "duplicate": rows.insert(rows.index(receipt), dict(receipt, frame=11))
                if case == "unresolved": raw["pieces"][0]["id"] = 3
                self.assertFalse(self.analyze(rows)["executionComplete"])

    def test_studio_receipt_and_pose_do_not_certify_game_lifetime(self):
        rows, _, _, _ = self.published_studio_fixture()
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"], report["issues"])
        self.assertEqual(report["studioValues"]["matchedPreparations"], 1)
        self.assertEqual(report["studioValues"]["matchedSelections"], 1)
        self.assertFalse(report["studioValues"]["resourceLifetimeVerified"])

    def test_studio_malformed_or_late_input_and_attribution(self):
        for case in ("missing", "late", "version", "serial", "piece", "mask", "raw", "outer", "surface",
                     "side", "metadata", "word", "short", "nan", "boolean", "disabled", "id"):
            with self.subTest(case=case):
                rows, raw, request, dynamic = self.studio_fixture()
                if case == "missing": rows.remove(raw)
                if case == "late":
                    rows.remove(raw)
                    rows.insert(rows.index(request) + 1, raw)
                if case == "version": raw["pair"] = 12
                if case == "serial": raw["entity"] ^= 0x10000
                if case == "piece": dynamic["studioPiece"] = 0
                if case == "mask": request["mask"] = 1
                if case == "raw": dynamic["studioRawContents"] = 0x80000009
                if case == "outer": dynamic["candidate"][12] = 2
                if case == "surface": dynamic["candidate"][16] = 0
                if case == "side": dynamic["side"] = 0
                if case == "metadata": raw["length"] -= 1
                if case == "word": raw["word"] = 0x8000
                if case == "short": raw["pieces"][1]["verticesBits"].pop()
                if case == "nan": raw["pieces"][0]["verticesBits"][0][0] = 0x7fc00000
                if case == "boolean": dynamic["studioPiece"] = True
                if case == "disabled": dynamic["studioValue"] = False
                if case == "id": raw["pieces"][0]["id"] = 0xffffffff
                self.assertFalse(self.analyze(rows)["executionComplete"])

    def test_unresolvable_studio_id_can_be_preserved_without_publication(self):
        rows, raw, _, dynamic = self.studio_fixture()
        raw["pieces"][0]["id"] = 3
        dynamic.update(studioValue=False, studioPiece=0xffffffff, studioRawContents=0)
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["studioValues"]["unresolvableInputs"], 1)
        self.assertEqual(report["studioValues"]["consistentSelections"], 0)

    def test_actual_filter_result_is_separate_from_canonical_control(self):
        rows = self.dynamic_fixture()
        dynamic = next(r for r in rows if r["type"] == "dynamic-result")
        dynamic["candidate"][11] = 1056964608
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertFalse(report["movementValidated"])
        self.assertEqual(report["dynamic"]["completeValues"], 1)
        self.assertEqual(report["dynamic"]["handles"], [0xabcde002])
        self.assertEqual(report["dynamic"]["comparisons"][0]["actualDifferingWords"], [11])
        self.assertEqual(report["comparisons"], [])

    def test_incomplete_dynamic_query_does_not_inherit_static_success(self):
        rows = self.dynamic_fixture()
        next(r for r in rows if r["type"] == "dynamic-result").update(status=0, detail="remote-client-inventory-unavailable")
        rows[-1].update(completeStaticOrValue=0, unavailable=1)
        report = self.analyze(rows)
        self.assertTrue(report["executionComplete"])
        self.assertEqual(report["unavailableReasons"], {"remote-client-inventory-unavailable": 1})
        self.assertEqual(report["dynamic"]["completeValues"], 0)

    def test_missing_invalid_or_unqualified_dynamic_result_is_rejected(self):
        for mode in ("missing", "filter", "type", "restart", "scope", "policy", "handle", "domain"):
            rows = self.dynamic_fixture()
            dynamic = next(r for r in rows if r["type"] == "dynamic-result")
            if mode == "missing":
                rows.remove(dynamic)
            elif mode == "filter":
                dynamic["filterKnown"] = False
            elif mode == "type":
                dynamic["traceType"] = 4
            elif mode == "restart":
                dynamic["restartRequired"] = True
            elif mode == "scope":
                next(r for r in rows if r["type"] == "request")["kind"] = 12
            elif mode == "policy":
                rows[0]["nativeDynamicComparison"] = False
            elif mode == "handle":
                dynamic["handle"] = 0xffffffff
            else:
                dynamic["domain"] = 0
            self.assertFalse(self.analyze(rows)["executionComplete"], mode)


if __name__ == "__main__":
    unittest.main()
