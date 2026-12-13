"""Report bounded production evidence without certifying movement or C04."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import struct

ASSETS = (
    ("41e0237ff6d7a4722931090fd0a750403877ecd23bb37ebb9384b87ead43b01f", "a1d34904394c02dd614f9309321066b180ca9b41f6ca9ddc4eb40ff40cf088d4", -2018962044),
    ("bbc35eaac066e9e41694f3ab98441a9a9c5eb4f4687feceecf2fcf698754bd79", "8a0335d64b6daca5490e33c862eaf1d6d4896798e3d7c9912ed715dbe6d10f8a", 332279197),
)


def words(value, count):
    return isinstance(value, list) and len(value) == count and all(type(v) is int and 0 <= v <= 0xffffffff for v in value)


def floats(value):
    return struct.unpack("<" + "f" * len(value), struct.pack("<" + "I" * len(value), *value))


def trace_valid(value):
    if not words(value, 21):
        return False
    values = floats(value[:10] + [value[11], value[14]])
    return all(math.isfinite(v) for v in values) and 0 <= values[10] <= 1


def analyze(records, build):
    issues = []
    rows = [row for row in records if isinstance(row, dict)]
    header = rows[0] if rows else {}
    if len(rows) != len(records) or header.get("schema") not in ("portal-production-1", "portal-production-2"):
        issues.append("invalid-schema")
    if header.get("build") != build:
        issues.append("wrong-build")
    if header.get("movementReplacement") is not False or header.get("bspWrites") != 0:
        issues.append("unexpected-mutation-mode")

    def select(kind):
        return [row for row in rows if row.get("type") == kind]

    mounted, poses = select("mounted-asset"), select("draw-pose")
    mounted_ok, poses_ok = len(mounted) == 2, True
    for side, (mdl, vvd, checksum) in enumerate(ASSETS):
        assets = [row for row in mounted if row.get("side") == side]
        mounted_ok &= len(assets) == 1 and assets[0].get("mdlSha256") == mdl and assets[0].get("vvdSha256") == vvd
        samples = [row for row in poses if row.get("side") == side and row.get("complete") is True]
        valid = len(samples) == 1
        for sample in samples:
            valid &= sample.get("checksumMatched") is True and sample.get("checksum") == checksum
            for field in ("modelToWorld", "boneToWorld"):
                matrix = sample.get(field)
                valid &= words(matrix, 12) and all(math.isfinite(v) for v in floats(matrix))
        poses_ok &= valid
    if not mounted_ok:
        issues.append("mounted-identity-incomplete")
    if not poses_ok:
        issues.append("draw-pose-incomplete")

    ends = select("end")
    end = ends[0] if len(ends) == 1 else {}
    if len(ends) != 1 or not rows or rows[-1] is not end:
        issues.append("missing-or-misplaced-footer")
    if end.get("reason") != "bounded-production-complete":
        issues.append("execution-not-completed")
    if end.get("restartRequired") is not False or end.get("movementReplacement") is not False:
        issues.append("unsafe-footer-state")
    resources = all(type(end.get(a)) is int and end[a] >= 0 and end[a] == end.get(b)
                    for a, b in (("created", "destroyed"), ("extracted", "extractionReleased")))
    if not resources:
        issues.append("resource-count-mismatch")

    inputs, results = select("query-input"), select("query-result")
    expected = list(range(48))
    if [r.get("sequence") for r in inputs] != expected or [r.get("sequence") for r in results] != expected or end.get("queries") != len(results):
        issues.append("query-sequence-incomplete")
    if any(not words(r.get("ray"), 20) or r.get("direction") != i // 24 or r.get("kind") != i % 4 for i, r in enumerate(inputs)):
        issues.append("invalid-query-input")
    if any(not trace_valid(r.get("original")) or not trace_valid(r.get("candidate")) or r.get("status") not in (0, 1, 2, 3) for r in results):
        issues.append("invalid-query-result")
    unavailable = sum(r.get("status") != 3 for r in results)
    if end.get("unavailable") != unavailable:
        issues.append("query-status-count-mismatch")

    inventories = select("inventory")
    inventories_ok = len(inventories) == 2 and {r.get("side") for r in inventories} == {0, 1}
    inventories_ok &= all(r.get("completeKinds") == 7 and all(type(r.get(k)) is int and r[k] >= 0
                          for k in ("brushes", "props", "displacementAvailable", "triangles")) for r in inventories)
    if not inventories_ok:
        issues.append("inventory-incomplete")
    snapshots = select("snapshot")
    models = select("model-input")
    snapshots_ok = [r.get("direction") for r in snapshots] == [0, 1] and all(type(r.get("models")) is int and r["models"] > 0 for r in snapshots)
    if not snapshots_ok or sum(r.get("models", 0) for r in snapshots) != len(models) or end.get("created") != len(models):
        issues.append("snapshot-count-mismatch")
    failures = select("collection-failure")
    if failures:
        issues.append("collection-failure-recorded")
    terrain_plans=select('terrain-oracle-plan')
    terrain_inputs=select('terrain-oracle-input')
    terrain_results=select('terrain-oracle-result')
    terrain_present=bool(terrain_plans or terrain_inputs or terrain_results or 'terrainQueries' in end)
    terrain_complete=False
    terrain_unavailable=sum(r.get('status')!=3 for r in terrain_results)
    if terrain_present:
        plans_ok=[r.get('direction') for r in terrain_plans]==[0,1] and all(
            type(r.get('cases')) is int and 0<=r['cases']<=12 and r['cases']%6==0
            and type(r.get('sourceTriangles')) is int and r['sourceTriangles']>=0 for r in terrain_plans)
        count=sum(r['cases'] for r in terrain_plans) if plans_ok else -1
        terrain_complete=plans_ok and [r.get('sequence') for r in terrain_inputs]==list(range(count))
        terrain_complete &= [r.get('sequence') for r in terrain_results]==list(range(count))
        terrain_complete &= end.get('terrainQueries')==len(terrain_results) and end.get('terrainUnavailable')==terrain_unavailable
        terrain_complete &= all(words(r.get('ray'),20) and r.get('direction') in (0,1)
            and r.get('kind') in range(6) and type(r.get('source')) is int and r['source']>=0
            and type(r.get('primitive')) is int and r['primitive']>=0 for r in terrain_inputs)
        terrain_complete &= all(trace_valid(r.get('original')) and trace_valid(r.get('candidate'))
            and r.get('status') in (0,1,2,3) for r in terrain_results)
        if plans_ok:
            terrain_complete &= all(sum(r.get('direction')==p['direction'] for r in terrain_inputs)==p['cases'] for p in terrain_plans)
        if terrain_complete:
            groups={}
            for r in terrain_inputs:
                groups.setdefault((r['direction'],r['source']),[]).append(r)
            terrain_complete=all([r['kind'] for r in group]==list(range(6))
                and len({r['primitive'] for r in group})==1 for group in groups.values())
        if not terrain_complete:
            issues.append('terrain-oracle-incomplete')
    return {"build": header.get("build"), "schema": header.get("schema"), "outcome": end.get("reason"),
            "executionComplete": not issues, "mountedIdentity": bool(mounted_ok), "drawPosesComplete": bool(poses_ok),
            "queryCount": len(results), "completeStaticQueries": len(results) - unavailable,
            "nonemptyTerrainCollected": bool(inventories_ok and any(r["triangles"] > 0 for r in inventories)),
            "inventories": inventories, "resourcesBalanced": resources, "footer": end,
            "failure": failures[-1] if failures else None, "issues": issues,
            "terrainOracle":{"present":terrain_present,"complete":bool(terrain_complete),
                "queryCount":len(terrain_results),"completeStaticQueries":len(terrain_results)-terrain_unavailable,
                "sources":sorted({r['source'] for r in terrain_inputs if type(r.get('source')) is int}),"plans":terrain_plans},
            "recordCounts": dict(Counter(row.get("type", "header") for row in rows)),
            "certifiesGeometryEquivalence": False, "certifiesMovement": False, "certifiesC04": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--build", required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    raw = args.capture.read_bytes()
    records = [json.loads(line) for line in raw.decode("utf-8-sig").splitlines() if line.strip()]
    result = analyze(records, args.build)
    result.update(path=str(args.capture.resolve()), sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw))
    encoded = json.dumps(result, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        args.output.write_text(encoded, encoding="utf-8")
    print(encoded)


if __name__ == "__main__":
    main()
