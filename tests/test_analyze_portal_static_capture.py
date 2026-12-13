import struct
import copy
import unittest
from analyze_portal_static_capture import analyze, ENGINE, PHYSICS


def capture():
    records = [{"schema": "portal-static-geometry-2", "build": "test-candidate", "moduleSha": [ENGINE, PHYSICS],
                "readonly": True, "bspMutation": False, "movementReplacement": False}]
    words = list(struct.unpack("<12I", struct.pack("<12f", -1, -32, -54, 1, 32, 54, -1, -32, -54, 1, 32, 54)))
    for side in range(2):
        for kind in ("brush", "prop", "displacement"):
            records.append({"type": kind + "-inventory", "side": side, "complete": True,
                            "selectedTriangles" if kind == "displacement" else "selected": 0})
        records.append({"type": "model-bounds", "side": side, "ok": True,
                        "evidence": "bounds-only-not-aperture", "boundsWords": words})
    records.append({"type": "end", "geometryComplete": True, "created": 0, "released": 0, "retained": 0,
                    "creationLimit": 2048,
                    "restartRequired": False, "wrongThread": 0, "queryComplete": False, "calibrationReady": False,
                    "modelBoundsObserved": [True, True]})
    return records


def prop_capture(solid=6):
    records = capture()
    next(r for r in records if r.get("type") == "prop-inventory")["selected"] = 1
    records.insert(-1, {"type": "prop-begin", "side": 0, "index": 7, "solid": solid})
    return records


def shape():
    # A serialized tetrahedron; values use the existing capture's DWORD format.
    points = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)]
    faces = [(0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3)]
    normals = [(0, 0, -1), (0, -1, 0), (-1, 0, 0), (3**-.5,) * 3]
    def words(values):
        return list(struct.unpack(f"<{len(values)}I", struct.pack(f"<{len(values)}f", *values)))
    edges, refs, polygons, planes = [], [], [], []
    for face, normal in zip(faces, normals):
        polygons += [len(refs) | (3 << 16), *words(normal)]
        for a, b in zip(face, face[1:] + face[:1]):
            edge = tuple(sorted((a, b)))
            if edge not in edges:
                edges.append(edge)
            refs.append(edges.index(edge) | (edge.index(a) << 16))
        planes.append({"normal": normal, "distance": sum(a*b for a, b in zip(normal, points[face[0]]))})
    return {"contents": 0, "planes": planes, "vertices": words([v for p in points for v in p]),
            "lines": [a | b << 16 for a, b in edges], "refs": refs, "polygons": polygons}


def complete_prop(solid=6):
    records = prop_capture(solid)
    if solid == 2:
        records.insert(-1, {"type": "prop-box", "side": 0, "index": 7, "metadataComplete": False, "piece": shape()})
    else:
        records[-1].update(created=1, released=1)
        records[-1:-1] = [
            {"type": "prop-solids", "side": 0, "index": 7, "count": 1},
            {"type": "prop-solid-begin", "side": 0, "index": 7, "solidIndex": 0},
            {"type": "prop-solid", "side": 0, "index": 7, "solidIndex": 0, "metadataComplete": False, "localPieces": [shape()]},
        ]
    return records


def extended_capture():
    records = complete_prop()
    records[0]["features"] = ["prop-studio", "model-pose"]
    records[-1].update(propMetadataComplete=True, modelPoseObserved=[True, True])
    records.insert(-1, {"type": "prop-studio", "side": 0, "index": 7, "complete": True,
                        "contents": 1, "surfaceProps": 19, "reason": "complete"})
    words = list(struct.unpack("<12I", struct.pack("<12f", 1, 0, 0, 3, 0, 1, 0, 4, 0, 0, 1, 5)))
    for side in (0, 1):
        records.insert(-1, {"type": "model-pose", "side": side, "complete": True, "boneCount": 1,
                            "modelToWorldWords": words[:], "boneToWorldWords": words[:], "apertureCertified": False})
    return records


class CaptureTests(unittest.TestCase):
    def test_declared_extensions_cannot_pass_with_missing_records(self):
        records = complete_prop()
        records[0]["features"] = ["prop-studio", "model-pose"]
        self.assertFalse(analyze(records)["usable"])

    def test_extended_values_remain_observations_not_query_certification(self):
        result = analyze(extended_capture())
        self.assertTrue(result["usable"])
        self.assertTrue(result["extensions"]["complete"])
        self.assertEqual(result["extensions"]["props"][0]["surfaceProps"], 19)
        self.assertFalse(result["calibrationCertified"])
        self.assertFalse(result["queryCertified"])

    def test_missing_duplicate_and_unknown_properties(self):
        for kind in ("missing", "duplicate", "wrong-index", "unknown", "negative-surface", "overflow-contents"):
            records = extended_capture()
            row = next(r for r in records if r.get("type") == "prop-studio")
            if kind == "missing": records.remove(row)
            elif kind == "duplicate": records.insert(-1, row.copy())
            elif kind == "wrong-index": row["index"] = 8
            elif kind == "unknown": row["complete"] = False
            elif kind == "negative-surface": row["surfaceProps"] = -1
            else: row["contents"] = 1 << 32
            with self.subTest(kind=kind): self.assertFalse(analyze(records)["usable"])

    def test_invalid_pose_and_missing_pose_receipt(self):
        for kind in ("missing", "duplicate", "bone-count", "nonfinite", "short", "receipt", "false-certification"):
            records = extended_capture()
            row = next(r for r in records if r.get("type") == "model-pose")
            if kind == "missing": records.remove(row)
            elif kind == "duplicate": records.insert(-1, row.copy())
            elif kind == "bone-count": row["boneCount"] = 2
            elif kind == "nonfinite": row["boneToWorldWords"][0] = 0x7fc00000
            elif kind == "short": row["modelToWorldWords"].pop()
            elif kind == "receipt": records[-1]["modelPoseObserved"] = [False, True]
            else: row["apertureCertified"] = True
            with self.subTest(kind=kind): self.assertFalse(analyze(records)["usable"])

    def test_legacy_capture_never_acquires_extension_evidence(self):
        result = analyze(capture())
        self.assertTrue(result["usable"])
        self.assertFalse(result["extensions"]["complete"])

    def test_prop_begin_without_shape_never_counts_as_complete(self):
        for solid in (2, 6):
            with self.subTest(solid=solid):
                self.assertIn("side-0-prop-shape-coverage", analyze(prop_capture(solid))["issues"])

    def test_native_creation_budget_is_enforced_in_receipt(self):
        records = capture()
        records[-1].update(created=2049, released=2049)
        self.assertIn("native-creation-budget", analyze(records)["issues"])

    def test_complete_box_and_native_prop_payloads(self):
        for solid in (2, 6):
            with self.subTest(solid=solid):
                self.assertTrue(analyze(complete_prop(solid))["usable"])

    def test_missing_duplicate_empty_and_misattributed_prop_payloads(self):
        for kind in ("missing", "duplicate", "empty", "wrong-index", "orphan-side", "empty-box"):
            records = complete_prop(2 if kind == "empty-box" else 6)
            payload = next(r for r in records if r.get("type") in ("prop-solid", "prop-box"))
            if kind == "missing":
                next(r for r in records if r.get("type") == "prop-solids")["count"] = 2
            elif kind == "duplicate":
                records.insert(-1, copy.deepcopy(payload))
            elif kind == "empty":
                payload["localPieces"] = []
            elif kind == "wrong-index":
                payload["solidIndex"] = 1
            elif kind == "orphan-side":
                payload["side"] = 1
            else:
                payload["piece"] = {}
            with self.subTest(kind=kind):
                self.assertFalse(analyze(records)["usable"])

    def test_valid_empty_is_evidence_not_query_or_outline_acceptance(self):
        result = analyze(capture(), "test-candidate")
        self.assertTrue(result["usable"])
        self.assertFalse(result["queryCertified"])
        self.assertFalse(result["calibrationCertified"])
        self.assertEqual(result["sides"][0]["modelBounds"]["render"][1], (1, 32, 54))

    def test_missing_end_and_identity_mismatch(self):
        self.assertIn("missing-end", analyze(capture()[:-1])["issues"])
        self.assertIn("candidate-identity", analyze(capture(), "old-candidate")["issues"])

    def test_truncated_triangle_inventory(self):
        records = capture()
        next(r for r in records if r.get("type") == "displacement-inventory")["selectedTriangles"] = 1
        self.assertIn("side-0-displacement-coverage", analyze(records)["issues"])

    def test_failure_and_unreleased_resource(self):
        records = capture()
        records.insert(-1, {"type": "prop-failure", "reason": "convex-budget"})
        records[-1]["released"] = 1
        issues = analyze(records)["issues"]
        self.assertIn("native-lifecycle", issues)
        self.assertIn("prop-extraction-failure", issues)

    def test_invalid_model_data_and_false_certification(self):
        records = capture()
        next(r for r in records if r.get("type") == "model-bounds")["boundsWords"] = [0x7fc00000] * 12
        records[-1]["calibrationReady"] = True
        issues = analyze(records)["issues"]
        self.assertIn("side-0-model-bounds", issues)
        self.assertIn("unexpected-certification", issues)


if __name__ == "__main__":
    unittest.main()
