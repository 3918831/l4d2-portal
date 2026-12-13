import copy
import struct
import unittest

from analyze_portal_production_capture import ASSETS, analyze


def capture(complete=False, triangles=0):
    records = [{"schema": "portal-production-2", "build": "test", "movementReplacement": False, "bspWrites": 0}]
    matrix = list(struct.unpack("<12I", struct.pack("<12f", 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)))
    for side, (mdl, vvd, checksum) in enumerate(ASSETS):
        records += [{"type": "mounted-asset", "side": side, "mdlSha256": mdl, "vvdSha256": vvd},
                    {"type": "draw-pose", "side": side, "checksum": checksum, "checksumMatched": True,
                     "complete": True, "modelToWorld": matrix, "boneToWorld": matrix}]
    if complete:
        for side in range(2):
            records.append({"type": "inventory", "side": side, "brushes": 1, "props": 0,
                            "displacementAvailable": 1 if triangles else 0, "triangles": triangles, "completeKinds": 7})
        trace = [0] * 21
        trace[11] = 0x3f800000
        for direction in range(2):
            records += [{"type": "snapshot", "direction": direction, "models": 1},
                        {"type": "model-input", "model": 0}]
            for local in range(24):
                sequence = direction * 24 + local
                records += [{"type": "query-input", "direction": direction, "sequence": sequence, "kind": local % 4, "ray": [0] * 20},
                            {"type": "query-result", "sequence": sequence, "status": 3,
                             "candidate": trace, "original": trace}]
    records.append({"type": "end", "reason": "bounded-production-complete" if complete else "collection-unavailable",
                    "queries": 48 if complete else 0, "unavailable": 0, "created": 2 if complete else 0,
                    "destroyed": 2 if complete else 0, "extracted": 0, "extractionReleased": 0,
                    "restartRequired": False, "movementReplacement": False})
    return records


class ProductionCaptureTests(unittest.TestCase):
    def terrain_capture(self):
        records=capture(True,3)
        extra=[{'type':'terrain-oracle-plan','direction':0,'sourceTriangles':3,'cases':6},
               {'type':'terrain-oracle-plan','direction':1,'sourceTriangles':0,'cases':0}]
        trace=[0]*21;trace[11]=0x3f800000
        for sequence in range(6):
            extra += [{'type':'terrain-oracle-input','direction':0,'sequence':sequence,'source':3,'primitive':6,
                       'kind':sequence,'mask':1,'ray':[0]*20},
                      {'type':'terrain-oracle-result','sequence':sequence,'status':3,'original':trace,'candidate':trace}]
        records[-1].update(terrainQueries=6,terrainUnavailable=0)
        records[-1:-1]=extra
        return records

    def test_terrain_oracle_has_separate_completeness(self):
        result=analyze(self.terrain_capture(),'test')
        self.assertTrue(result['terrainOracle']['complete'])
        self.assertEqual(result['terrainOracle']['queryCount'],6)
        self.assertEqual(result['terrainOracle']['sources'],[3])
        self.assertFalse(analyze(capture(True,3),'test')['terrainOracle']['present'])

    def test_incomplete_or_malformed_terrain_oracle_refuses_completion(self):
        for mode in ('missing','trace','count','direction','kind'):
            records=self.terrain_capture()
            row=next(r for r in records if r.get('type')=='terrain-oracle-result')
            if mode=='missing':records.remove(row)
            elif mode=='trace':row['original']=[0]*20
            elif mode=='count':records[-1]['terrainQueries']=3
            elif mode=='direction':next(r for r in records if r.get('type')=='terrain-oracle-input')['direction']=3
            else:next(r for r in records if r.get('type')=='terrain-oracle-input')['kind']=5
            self.assertFalse(analyze(records,'test')['executionComplete'],mode)

    def test_terrain_refusal_is_recorded_not_claimed_equivalent(self):
        records=self.terrain_capture()
        next(r for r in records if r.get('type')=='terrain-oracle-result')['status']=0
        records[-1]['terrainUnavailable']=1
        result=analyze(records,'test')
        self.assertTrue(result['terrainOracle']['complete'])
        self.assertEqual(result['terrainOracle']['completeStaticQueries'],5)
        self.assertFalse(result['certifiesGeometryEquivalence'])

    def test_aborted_capture_preserves_identity_without_query_pass(self):
        result = analyze(capture(), "test")
        self.assertTrue(result["mountedIdentity"])
        self.assertTrue(result["drawPosesComplete"])
        self.assertFalse(result["executionComplete"])
        self.assertEqual(result["queryCount"], 0)
        self.assertFalse(result["nonemptyTerrainCollected"])

    def test_complete_empty_and_nonempty_are_separate(self):
        for triangles in (0, 3):
            result = analyze(capture(True, triangles), "test")
            self.assertTrue(result["executionComplete"], result["issues"])
            self.assertEqual(result["completeStaticQueries"], 48)
            self.assertEqual(result["nonemptyTerrainCollected"], bool(triangles))

    def test_completed_footer_alone_is_insufficient(self):
        records = capture()
        records[-1]["reason"] = "bounded-production-complete"
        records[-1]["queries"] = 48
        self.assertFalse(analyze(records, "test")["executionComplete"])

    def test_wrong_identity_and_duplicate_observations(self):
        for field in ("hash", "duplicate", "checksum", "nan"):
            records = capture(True)
            if field == "hash":
                records[1]["mdlSha256"] = "0" * 64
            elif field == "duplicate":
                records.insert(2, copy.deepcopy(records[1]))
            elif field == "checksum":
                records[2]["checksum"] = 0
            else:
                records[2]["boneToWorld"] = [0x7fc00000] * 12
            self.assertFalse(analyze(records, "test")["executionComplete"], field)

    def test_missing_duplicate_or_bad_query_evidence(self):
        for mode in ("missing", "duplicate", "words", "fraction", "direction"):
            records = capture(True)
            pos = next(i for i, row in enumerate(records) if row.get("type") == "query-result")
            if mode == "missing":
                records.pop(pos)
            elif mode == "duplicate":
                records[pos]["sequence"] = 1
            elif mode == "words":
                records[pos]["original"] = [0] * 20
            elif mode == "fraction":
                records[pos]["original"] = [0] * 21
                records[pos]["original"][11] = 0x7f800000
            else:
                records[pos - 1]["direction"] = 1
            self.assertFalse(analyze(records, "test")["executionComplete"], mode)

    def test_unavailable_query_is_counted_not_passed(self):
        records = capture(True)
        next(row for row in records if row.get("type") == "query-result")["status"] = 0
        records[-1]["unavailable"] = 1
        result = analyze(records, "test")
        self.assertTrue(result["executionComplete"])
        self.assertEqual(result["completeStaticQueries"], 47)

    def test_poison_lifetime_and_truncation(self):
        for mode in ("poison", "models", "extraction", "truncated", "wrong-build", "bsp"):
            records = capture(True)
            if mode == "poison":
                records[-1]["restartRequired"] = True
            elif mode == "models":
                records[-1]["destroyed"] = 1
            elif mode == "extraction":
                records[-1]["extracted"] = 1
            elif mode == "truncated":
                records.pop()
            elif mode == "bsp":
                records[0]["bspWrites"] = 1
            self.assertFalse(analyze(records, "other" if mode == "wrong-build" else "test")["executionComplete"], mode)

    def test_reports_collection_failure_with_source(self):
        records = capture()
        failure = {"type": "collection-failure", "stage": "brush-make", "side": 0, "source": 704, "reason": "convex-value-build-failed"}
        records.insert(-1, failure)
        self.assertEqual(analyze(records, "test")["failure"], failure)


if __name__ == "__main__":
    unittest.main()
