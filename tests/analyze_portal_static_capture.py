"""Analyze bounded Task 4 JSONL captures; never certifies query or calibration."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct

ENGINE = "677bbdc3430879a3c2bf25bd3a181791f2286e540260c946425746456cd3ce2f"
PHYSICS = "fb67731de574e015cfcbd5c2544098f4a2305695bbcd3c529356bc22890323bf"


def piece_present(piece):
    """Check capture payload completeness; this is not a collision certificate."""
    if not isinstance(piece, dict) or piece.get("contents") != 0:
        return False
    planes = piece.get("planes", [])
    if not isinstance(planes, list) or not 4 <= len(planes) <= 512:
        return False
    for plane in planes:
        if not isinstance(plane, dict):
            return False
        normal = plane.get("normal", [])
        if not isinstance(normal, (list, tuple)) or len(normal) != 3:
            return False
        if not all(type(v) in (int, float) and math.isfinite(v) for v in (*normal, plane.get("distance"))):
            return False
    for field, stride, minimum in (("vertices", 3, 4), ("lines", 1, 6), ("refs", 1, 12), ("polygons", 4, 4)):
        words = piece.get(field, [])
        if not isinstance(words, list) or len(words) < stride * minimum or len(words) % stride:
            return False
        if any(type(w) is not int or not 0 <= w <= 0xffffffff for w in words):
            return False
    return True


PROP_PAYLOADS = {"prop-solids", "prop-solid-begin", "prop-solid", "prop-box"}


def prop_shapes(records, side):
    begins = [r for r in records if r.get("type") == "prop-begin" and r.get("side") == side]
    indices = [r.get("index") for r in begins]
    if any(type(i) is not int or i < 0 for i in indices) or len(set(indices)) != len(indices):
        return False, 0
    payloads = [r for r in records if r.get("type") in PROP_PAYLOADS and r.get("side") == side]
    if any(r.get("index") not in indices for r in payloads):
        return False, 0
    native_pieces = 0
    for begin in begins:
        rows = [r for r in payloads if r.get("index") == begin["index"]]
        if begin.get("solid") == 2:
            if len(rows) != 1 or rows[0].get("type") != "prop-box" or rows[0].get("metadataComplete") is not False or not piece_present(rows[0].get("piece")):
                return False, native_pieces
        elif begin.get("solid") == 6:
            declarations = [r for r in rows if r.get("type") == "prop-solids"]
            if len(declarations) != 1:
                return False, native_pieces
            count = declarations[0].get("count")
            if type(count) is not int or not 1 <= count <= 64 or len(rows) != 1 + 2 * count:
                return False, native_pieces
            for kind in ("prop-solid-begin", "prop-solid"):
                solids = [r for r in rows if r.get("type") == kind]
                ids = [r.get("solidIndex") for r in solids]
                if any(type(i) is not int for i in ids) or sorted(ids) != list(range(count)):
                    return False, native_pieces
                if kind == "prop-solid":
                    for solid in solids:
                        pieces = solid.get("localPieces", [])
                        if solid.get("metadataComplete") is not False or not isinstance(pieces, list) or not 1 <= len(pieces) <= 1024 or not all(piece_present(p) for p in pieces):
                            return False, native_pieces
                        native_pieces += len(pieces)
        else:
            return False, native_pieces
    return True, native_pieces


def analyze_extensions(records, header, end, issues):
    """Optional schema-2 observations: keep old captures explicitly unmeasured."""
    features = header.get("features", [])
    result = {"declared": features, "complete": False, "props": [], "poses": []}
    metadata = [r for r in records if r.get("type") == "prop-studio"]
    poses = [r for r in records if r.get("type") == "model-pose"]
    if not features and not metadata and not poses:
        return result
    before = len(issues)
    if features != ["prop-studio", "model-pose"]:
        issues.append("extension-contract")
        return result
    begins = [r for r in records if r.get("type") == "prop-begin"]
    if any(type(r.get("side")) is not int or r["side"] not in (0, 1)
           or type(r.get("index")) is not int or r["index"] < 0 for r in [*begins, *metadata]):
        issues.append("prop-studio-identity")
    else:
        expected = [(r["side"], r["index"]) for r in begins]
        observed = [(r["side"], r["index"]) for r in metadata]
        if sorted(expected) != sorted(observed) or len(set(observed)) != len(observed):
            issues.append("prop-studio-coverage")
    for r in metadata:
        if (r.get("complete") is not True or type(r.get("contents")) is not int
                or not 0 <= r["contents"] <= 0xffffffff or type(r.get("surfaceProps")) is not int
                or not 0 <= r["surfaceProps"] <= 32767):
            issues.append("prop-studio-properties")
        else:
            result["props"].append({k: r.get(k) for k in ("side", "index", "contents", "surfaceProps")})
    if end.get("propMetadataComplete") is not True:
        issues.append("prop-studio-receipt")
    if any(type(r.get("side")) is not int or r["side"] not in (0, 1) for r in poses):
        issues.append("model-pose-identity")
    for side in (0, 1):
        rows = [r for r in poses if r.get("side") == side]
        if len(rows) != 1 or rows[0].get("complete") is not True or type(rows[0].get("boneCount")) is not int or rows[0]["boneCount"] != 1:
            issues.append(f"side-{side}-model-pose-coverage")
            continue
        row, decoded = rows[0], {"side": side, "apertureCertified": False}
        if row.get("apertureCertified") is not False:
            issues.append("pose-unexpected-certification")
        for field in ("modelToWorldWords", "boneToWorldWords"):
            words = row.get(field)
            if not isinstance(words, list) or len(words) != 12 or any(type(w) is not int or not 0 <= w <= 0xffffffff for w in words):
                issues.append(f"side-{side}-{field}-shape")
                continue
            values = struct.unpack("<12f", struct.pack("<12I", *words))
            if not all(math.isfinite(v) and abs(v) < 1e6 for v in values):
                issues.append(f"side-{side}-{field}-values")
                continue
            decoded[field.removesuffix("Words")] = [values[i:i+4] for i in (0, 4, 8)]
        result["poses"].append(decoded)
    if end.get("modelPoseObserved") != [True, True]:
        issues.append("model-pose-receipt")
    result["complete"] = len(issues) == before
    return result


def analyze(records, expected_build=None):
    issues = []
    if not records:
        return {"usable": False, "issues": ["empty-capture"]}
    header = records[0]
    if header.get("schema") != "portal-static-geometry-2":
        issues.append("schema")
    if header.get("moduleSha") != [ENGINE, PHYSICS]:
        issues.append("module-identity")
    if expected_build and header.get("build") != expected_build:
        issues.append("candidate-identity")
    if header.get("readonly") is not True or header.get("bspMutation") is not False or header.get("movementReplacement") is not False:
        issues.append("observation-scope")
    end = records[-1] if records[-1].get("type") == "end" else {}
    if not end:
        issues.append("missing-end")
    if not end.get("geometryComplete"):
        issues.append("incomplete-extraction")
    if end.get("modelBoundsObserved") != [True, True]:
        issues.append("incomplete-model-observation")
    if end.get("created") != end.get("released") or end.get("retained") or end.get("restartRequired") or end.get("wrongThread"):
        issues.append("native-lifecycle")
    created, limit = end.get("created"), end.get("creationLimit")
    if type(created) is not int or type(limit) is not int or not 0 <= created <= limit <= 2048:
        issues.append("native-creation-budget")
    if end.get("queryComplete") is not False or end.get("calibrationReady") is not False:
        issues.append("unexpected-certification")
    sides, native_pieces = [], 0
    if any(type(r.get("side")) is not int or r.get("side") not in (0, 1) for r in records if r.get("type") in PROP_PAYLOADS | {"prop-begin"}):
        issues.append("prop-payload-side")
    for side in range(2):
        summary = {"side": side}
        for kind, detail, field in (("brush", "brush-planes", "selected"),
                                    ("prop", "prop-begin", "selected"),
                                    ("displacement", "displacement-triangle", "selectedTriangles")):
            inventory = [r for r in records if r.get("type") == kind + "-inventory" and r.get("side") == side]
            details = [r for r in records if r.get("type") == detail and r.get("side") == side]
            if len(inventory) != 1 or not inventory[0].get("complete") or inventory[0].get(field) != len(details):
                issues.append(f"side-{side}-{kind}-coverage")
            summary[kind] = {"recorded": len(details), "inventory": inventory}
        complete, count = prop_shapes(records, side)
        if not complete:
            issues.append(f"side-{side}-prop-shape-coverage")
        native_pieces += count
        samples = [r for r in records if r.get("type") == "model-bounds" and r.get("side") == side]
        if len(samples) != 1 or not samples[0].get("ok") or samples[0].get("evidence") != "bounds-only-not-aperture":
            issues.append(f"side-{side}-model-observation")
        else:
            words = samples[0].get("boundsWords", [])
            if len(words) != 12 or any(type(w) is not int or not 0 <= w <= 0xffffffff for w in words):
                issues.append(f"side-{side}-model-words")
            else:
                values = struct.unpack("<12f", struct.pack("<12I", *words))
                if not all(math.isfinite(v) for v in values) or any(values[i] > values[i + 3] for i in (0, 1, 2, 6, 7, 8)):
                    issues.append(f"side-{side}-model-bounds")
                summary["modelBounds"] = {"name": samples[0].get("name"), "collision": [values[:3], values[3:6]],
                                          "render": [values[6:9], values[9:12]], "drawFrame": samples[0].get("drawFrame"),
                                          "apertureCertified": False}
        sides.append(summary)
    if created != native_pieces:
        issues.append("native-payload-coverage")
    failures = [r for r in records if r.get("type") == "prop-failure"]
    if failures:
        issues.append("prop-extraction-failure")
    extensions = analyze_extensions(records, header, end, issues)
    return {"usable": not issues, "build": header.get("build"), "map": header.get("map"),
            "generation": header.get("generation"), "issues": issues, "sides": sides, "failures": failures,
            "lifecycle": end, "extensions": extensions, "queryCertified": False, "calibrationCertified": False}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("capture", type=Path)
    parser.add_argument("--build")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    raw = args.capture.read_bytes()
    try:
        report = analyze([json.loads(line) for line in raw.decode("utf-8").splitlines() if line.strip()], args.build)
    except (ValueError, TypeError, KeyError) as exc:
        report = {"usable": False, "issues": ["malformed-capture"], "error": str(exc)}
    report.update(input=str(args.capture.resolve()), sha256=hashlib.sha256(raw).hexdigest())
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"usable": report["usable"], "issues": report["issues"]}, ensure_ascii=False))
    return 0 if report["usable"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
