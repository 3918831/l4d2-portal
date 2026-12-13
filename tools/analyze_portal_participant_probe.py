"""Summarize the finite Task 5 observer; no movement/equivalence pass is inferred."""
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path


def _unsigned(n, limit=0xffffffff):
    return type(n) is int and 0 <= n <= limit


def _studio_input(row, binding):
    """Match SaveInput and the bounded Legacy header reader. None preserves an unresolved raw ID."""
    count, offset, length = row["count"], row["offset"], row["length"]
    bones, pieces = row["bones"], row["pieces"]
    if (not binding or any(not _unsigned(row[k], 0xffffffffffffffff) or not row[k] for k in ("map", "pair"))
            or not _unsigned(row["entry"], 1) or not _unsigned(row["domain"], 1)
            or (row["map"], row["pair"], row["entry"]) != (binding["queryMap"], binding["queryPair"], binding["entry"])
            or not _unsigned(row["entity"], 0xfffffffe) or not _unsigned(row["studio"], 0xfffe)
            or not _unsigned(row["word"], 0xffff) or not (row["word"] & 0x7fff)
            or not _unsigned(count, 4096) or not _unsigned(length, 64 * 1024 * 1024) or length < 0x18e
            or not _unsigned(offset, length) or (count and offset < 0x18e) or offset + count * 0xd8 > length
            or not _unsigned(row["contents"]) or not _unsigned(row["surface"], 0xffff)
            or not isinstance(bones, list) or len(bones) != count or not all(map(_unsigned, bones))
            or not isinstance(pieces, list) or not 1 <= len(pieces) <= 1024):
        raise ValueError("invalid studio header or binding")
    words = [row["contents"], *bones]
    ids = []
    for piece in pieces:
        vertices = piece["verticesBits"]
        if (not _unsigned(piece["id"]) or not isinstance(vertices, list) or not 4 <= len(vertices) <= 256
                or any(not isinstance(v, list) or len(v) != 3
                       or any(not _unsigned(x) or (x & 0x7f800000) == 0x7f800000 for x in v) for v in vertices)):
            raise ValueError("invalid studio convex input")
        ids.append(piece["id"])
    # The writer flushes before resolving the IDs. One invalid ID rejects the entire model.
    return [words[i] for i in ids] if max(ids) <= count else None


def _studio_pose(row):
    origin, m = row.get("studioOrigin"), row.get("studioRotation")
    if (not isinstance(origin, list) or len(origin) != 3 or not isinstance(m, list) or len(m) != 9
            or any(type(x) not in (float, int) or not -1e6 < x < 1e6 for x in origin + m)):
        return False
    # Rounded world rotations must remain orthonormal and right handed.
    for i in range(3):
        for j in range(i, 3):
            if abs(sum(m[3*i+k] * m[3*j+k] for k in range(3)) - int(i == j)) > 1e-5:
                return False
    det = (m[0] * (m[4]*m[8] - m[5]*m[7]) - m[1] * (m[3]*m[8] - m[5]*m[6])
           + m[2] * (m[3]*m[7] - m[4]*m[6]))
    return abs(det - 1) <= 1e-5


def studio_values(rows, binding):
    """Check consistency with earlier saved data. An input record alone cannot prove publication."""
    issues, inputs, requests = [], {}, {}
    saved = unresolved = consistent = 0
    candidates, ready = {}, {}
    latest = matched = 0
    key_fields = ("resource", "domain", "entity", "studio")
    identity_fields = ("studioResource", "studioHandle", "studioOrigin", "studioRotation")
    fields = ("studioValue", "studioPiece", "studioRawContents")
    for index, row in enumerate(rows):
        kind = row.get("type")
        if kind == "studio-input":
            try:
                words = _studio_input(row, binding)
                inputs[row["domain"], row["entity"]] = (index, row, words)
                if "resource" in row:
                    resource = row["resource"]
                    key = tuple(row[k] for k in key_fields)
                    if not _unsigned(resource, 0xffffffffffffffff) or not resource or resource < latest or key in candidates:
                        raise ValueError("invalid studio resource")
                    latest = resource
                    candidates[key] = (index, row, words)
                saved += 1
                unresolved += int(words is None)
            except (KeyError, TypeError, ValueError):
                issues.append(f"invalid-studio-input-{index}")
        elif kind == "studio-preparation":
            try:
                resource = row["resource"]
                if (not binding or (row["map"], row["pair"], row["entry"]) !=
                        (binding["queryMap"], binding["queryPair"], binding["entry"])
                        or not _unsigned(resource, 0xffffffffffffffff) or not resource
                        or not _unsigned(row["status"]) or row["status"] not in (2, 3, 4)
                        or not _unsigned(row["prepareMicros"], 0xffffffffffffffff) or not _unsigned(row["created"])
                        or not _unsigned(row["totalCreated"]) or not _unsigned(row["totalReleased"])
                        or row["created"] > row["totalCreated"] or row["totalCreated"] != row["totalReleased"]):
                    raise ValueError("invalid studio preparation")
                latest = max(latest, resource)
                key = tuple(row[k] for k in key_fields)
                if row["status"] == 2:
                    when, model, words = candidates[key]
                    if (resource != latest or key in ready or when >= index or words is None
                            or row["reason"] != "studio-ready" or not _unsigned(row["pieces"])
                            or row["pieces"] != len(words) or row["created"] != len(words)):
                        raise ValueError("unqualified studio preparation")
                    ready[key] = (index, model, words)
                elif key in ready or row["reason"] == "studio-ready":
                    raise ValueError("conflicting studio preparation")
            except (KeyError, TypeError, ValueError):
                issues.append(f"invalid-studio-preparation-{index}")
        elif kind == "request":
            requests[row["sequence"]] = (index, row.get("mask"))
        elif kind == "dynamic-result" and any(k in row for k in fields + identity_fields):
            seq = row["sequence"]
            used, piece, raw = (row.get(k) for k in fields)
            if type(used) is not bool or not _unsigned(piece) or not _unsigned(raw):
                issues.append(f"invalid-studio-fields-{seq}")
            elif not used:
                if (piece, raw) != (0xffffffff, 0) or any(k in row for k in identity_fields):
                    issues.append(f"invalid-unused-studio-fields-{seq}")
            else:
                # Compare the selected convex against raw contents, and the final trace
                # against the full header, including the surface word and zero flags.
                try:
                    before, mask = requests[seq]
                    modern = bool(latest) or any(k in row for k in identity_fields)
                    if modern:
                        key = (row["studioResource"], row["domain"], row["handle"], row["studioHandle"])
                        when, model, words = ready[key]
                    else:
                        when, model, words = inputs[row["domain"], row["handle"]]
                    trace = row["candidate"]
                    valid = (when < before and row["status"] == 3 and row["source"] == 2 and row["side"] == 1
                             and words is not None and piece < len(words) and words[piece] == raw
                             and _unsigned(mask) and not (mask & 0x40000000) and raw & mask and model["contents"] & mask
                             and row["surface"] == "**studio**" and isinstance(trace, list) and len(trace) == 21
                             and _unsigned(trace[12]) and trace[12] == model["contents"]
                             and _unsigned(trace[16]) and trace[16] == model["surface"])
                    if valid and modern:
                        valid = (_unsigned(key[0], 0xffffffffffffffff) and key[0] == latest
                                 and _unsigned(key[3], 0xfffe) and _studio_pose(row))
                except (KeyError, TypeError):
                    valid = False
                if valid:
                    consistent += 1
                    matched += int(modern)
                else:
                    issues.append(f"inconsistent-studio-selection-{seq}")
    return {"savedInputs": saved, "unresolvableInputs": unresolved, "consistentSelections": consistent,
            "matchedPreparations": len(ready), "matchedSelections": matched,
            "publicationVerified": False, "resourceLifetimeVerified": False}, issues


def physical_values(rows, binding):
    """Check saved-input/preparation/publication order, not geometry equivalence."""
    issues = []
    models, candidates, ready = {}, {}, {}
    preparations = []
    adapted = 0
    frame_jobs = set()
    sampled = {r.get("frame") for r in rows if r.get("type") == "timing"}
    for index, row in enumerate(rows):
        kind = row.get("type")
        if kind == "model-input":
            model = row.get("model")
            if type(model) is int:
                models[model] = row
        if kind in ("bsp-preparation", "physical-value-preparation", "studio-preparation"):
            frame = row.get("frame")
            if (type(frame) is not int or frame in frame_jobs or frame in sampled
                    or row.get("outsideCommand") is not True):
                issues.append("preparation-frame-or-scope")
            frame_jobs.add(frame)
        if kind in ("physical-value-prepared", "physical-value-preparation"):
            model = row.get("model")
            key = (row.get("map"), row.get("pair"), model)
            if (not binding or key[:2] != (binding.get("queryMap"), binding.get("queryPair"))):
                issues.append("physical-preparation-binding")
            if kind == "physical-value-prepared":
                source = models.get(model, {})
                pieces = source.get("pieces", [])
                triangles = source.get("triangles", [])
                vertices = [p.get("vertices", []) for p in pieces]
                geometry = row.get("geometry")
                if geometry == "saved-triangles":
                    valid_input = (not pieces and 1 <= len(triangles) <= 65535 and row.get("pieces") == 0
                                   and row.get("triangles") == len(triangles) and row.get("vertices") == 3 * len(triangles)
                                   and all(len(t.get("points", [])) == 3 and all(len(p) == 3 and all(
                                       type(v) in (int, float) and math.isfinite(v) and abs(v) < 1e6 for v in p)
                                       for p in t["points"]) for t in triangles))
                else:
                    valid_input = (geometry == "saved-vertices" and not triangles and row.get("triangles", 0) == 0
                                   and 1 <= len(pieces) <= 512 and row.get("pieces") == len(pieces)
                                   and all(12 <= len(v) <= 768 and len(v) % 3 == 0 for v in vertices)
                                   and row.get("vertices") == sum(len(v) // 3 for v in vertices))
                if (row.get("candidate") is not True or row.get("status") not in (1, 2) or not valid_input):
                    issues.append("physical-preparation-input")
                if key in candidates:
                    issues.append("duplicate-physical-preparation")
                candidates[key] = row
            else:
                preparations.append(row)
                if type(row.get("prepareMicros")) is not int or row["prepareMicros"] < 0:
                    issues.append("physical-preparation-timing")
                if row.get("status") == 1:
                    candidate = candidates.get(key)
                    if (not candidate or candidate.get("status") != 1 or key in ready
                            or any(row.get(k, 0) != candidate.get(k, 0) for k in ("pieces", "vertices", "triangles"))):
                        issues.append("physical-publication-without-saved-candidate")
                    else:
                        ready[key] = index
        if kind in ("result", "dynamic-result") and "physicalValue" in row:
            used = row["physicalValue"]
            generated = row.get("physicalGeneratedSurface")
            triangle_value = row.get("physicalTriangles", False)
            count_key = "physicalValueQueries" if kind == "result" else "staticPhysicalValueQueries"
            count = row.get(count_key)
            if (type(used) is not bool or type(generated) is not bool or (generated and not used)
                    or type(triangle_value) is not bool or (triangle_value and not used)):
                issues.append("invalid-physical-value-provenance")
            if type(count) is not int or count < 0:
                issues.append("invalid-physical-value-count")
            if used:
                adapted += 1
                model, piece = row.get("physicalModel"), row.get("physicalPiece")
                key = (binding.get("queryMap"), binding.get("queryPair"), model) if binding else None
                source = models.get(model, {})
                primitive_count = len(source.get("triangles" if triangle_value else "pieces", []))
                candidate = candidates.get(key, {})
                if (row.get("status") != 3 or key not in ready or type(count) is not int or count < 1
                        or triangle_value != (candidate.get("geometry") == "saved-triangles")
                        or type(piece) is not int or not 0 <= piece < primitive_count
                        or row.get("physicalFeature") not in (0, 1, 2, 3)
                        or (kind == "dynamic-result" and row.get("source") != 1)):
                    issues.append("unqualified-physical-value-result")
    return {"preparations": preparations, "readyModels": len(ready), "selectedValueResults": adapted,
            "nativeCorrespondenceVerified": False}, issues


def returned_filter(request, result, dynamic, issues):
    """A returned engine filter is an opaque identity. No query may reuse it."""
    seq = request["sequence"]
    token = request.get("actualFilter")
    if type(token) is not int or not 0 <= token <= 0xffffffff:
        issues.append(f"missing-returned-filter-{seq}")
        return True
    missing = "original-filter-decisions-unavailable"
    if not token:
        if (dynamic.get("detail") == missing or dynamic.get("traceType") != 0
                or dynamic.get("propFilters") != 0):
            issues.append(f"invalid-hit-all-default-{seq}")
            return True
        return False
    empty = ("staticQueries", "candidates", "filters", "propFilters", "clips", "source")
    if (dynamic.get("filterKnown") is not False or dynamic.get("staticKnown") is not False
            or dynamic.get("detail") != missing or dynamic.get("reason") != missing
            or result.get("reason") != missing or result.get("queries") != 0
            or result.get("status") != 0 or dynamic.get("status") != 0
            or any(dynamic.get(field) != 0 for field in empty)
            or any(not isinstance(row.get("candidate"), list)
                   or len(row["candidate"]) != 21 or row["candidate"][19]
                   for row in (result, dynamic))):
        issues.append(f"returned-filter-reused-{seq}")
    return True


def analyze(path):
    path = Path(path)
    raw = path.read_bytes()
    rows = [json.loads(line) for line in raw.decode("utf-8-sig").splitlines() if line.strip()]
    headers = [r for r in rows if r.get("type") == "header"]
    summaries = [r for r in rows if r.get("type") == "summary"]
    issues = []
    if len(headers) != 1 or headers[0].get("schema") not in (
            "portal-participant-1", "portal-participant-2", "portal-participant-3", "portal-participant-4"):
        raise ValueError("expected one supported portal-participant header")
    header = headers[0]
    returned = header["schema"] == "portal-participant-4"
    dynamic_mode = returned or header["schema"] == "portal-participant-3"
    policy = "returned-query-no-filter-replay" if returned else "actual-engine-filter-with-canonical-consumer-controls"
    if dynamic_mode and (header.get("nativeDynamicComparison") is not True
                         or header.get("filterPolicy") != policy):
        issues.append("unqualified-dynamic-policy")
    binding = None
    if header["schema"] != "portal-participant-1":
        bindings = [r for r in rows if r.get("type") == "entry-binding"]
        snapshots = [r for r in rows if r.get("type") == "snapshot"]
        if len(bindings) != 1 or len(snapshots) != 1:
            issues.append("missing-or-duplicate-entry-binding")
        else:
            binding, snapshot = bindings[0], snapshots[0]
            if (binding.get("entry") != header.get("entry") or binding.get("entry") not in (0, 1)
                    or binding.get("sourceMap") != header.get("map") or binding.get("sourcePair") != header.get("pair")
                    or not binding.get("sourceMap") or not binding.get("sourcePair") or not binding.get("queryPair")
                    or binding.get("queryMap") != binding.get("sourceMap")
                    or snapshot.get("direction") != binding.get("entry")
                    or snapshot.get("mapGeneration") != binding.get("queryMap") or snapshot.get("pair") != binding.get("queryPair")):
                issues.append("entry-binding-mismatch")
            if rows.index(binding) > rows.index(snapshot):
                issues.append("entry-binding-order")
    if len(summaries) != 1:
        issues.append("missing-or-duplicate-summary")
    summary = summaries[-1] if summaries else {}
    keyed = {}
    for kind in ("request", "result", "canonical-original", "consumer-result", "preservation", "dynamic-result"):
        keyed[kind] = {}
        for row in (r for r in rows if r.get("type") == kind):
            seq = row["sequence"]
            if seq in keyed[kind]:
                issues.append(f"duplicate-{kind}-{seq}")
            keyed[kind][seq] = row
    domains = collections.Counter()
    consumers = collections.Counter()
    reasons = collections.Counter()
    comparisons = []
    dynamic_comparisons = []
    dynamic_handles = set()
    dynamic_complete = collections.Counter()
    dynamic_reasons = collections.Counter()
    dynamic_counts = collections.Counter()
    opaque_filters = collections.Counter()
    if returned and keyed["dynamic-result"].keys() - keyed["request"].keys():
        issues.append("orphan-returned-dynamic-result")
    successful = 0
    for seq, request in keyed["request"].items():
        domains[str(request["domain"])] += 1
        result = keyed["result"].get(seq)
        preservation = keyed["preservation"].get(seq)
        if result is None or preservation is None:
            issues.append(f"incomplete-record-{seq}")
            continue
        if not preservation.get("originalUnchanged"):
            issues.append(f"original-mutated-{seq}")
        consumer = result["consumer"]
        consumers[f'{request["domain"]}:{consumer}'] += 1
        status = result["status"]
        reason = result["reason"]
        dynamic = keyed["dynamic-result"].get(seq)
        if consumer == "actual-filter-static":
            if not dynamic_mode or request.get("kind") not in (9, 13):
                issues.append(f"unqualified-dynamic-scope-{seq}")
            if dynamic is None:
                issues.append(f"missing-dynamic-result-{seq}")
                continue
            opaque = returned and returned_filter(request, result, dynamic, issues)
            if opaque:
                opaque_filters[request["domain"]] += 1
            ok = not opaque and dynamic.get("status") == 3
            reason = dynamic.get("detail", dynamic.get("reason", "unknown"))
            if dynamic.get("restartRequired"):
                issues.append(f"dynamic-native-failure-{seq}")
            if ok:
                if (dynamic.get("filterKnown") is not True or dynamic.get("staticKnown") is not True
                        or dynamic.get("traceType") not in (0, 1, 2, 3) or status != 3):
                    issues.append(f"invalid-dynamic-completion-{seq}")
                if dynamic.get("source") == 2:
                    handle = dynamic.get("handle")
                    if (type(handle) is not int or not 0 <= handle < 0xffffffff
                            or dynamic.get("map") != header.get("map")
                            or dynamic.get("domain") != (1 if request["domain"] == 1 else 0)
                            or dynamic.get("side") not in (0, 1)):
                        issues.append(f"invalid-dynamic-attribution-{seq}")
                    else:
                        dynamic_handles.add(handle)  # retain all serial bits
                elif dynamic.get("source") not in (0, 1):
                    issues.append(f"invalid-dynamic-source-{seq}")
                dynamic_complete[str(request["domain"])] += 1
                candidate, actual = dynamic.get("candidate", []), request["actual"]
                if len(candidate) != 21 or len(actual) != 21:
                    issues.append(f"invalid-dynamic-trace-{seq}")
                else:
                    dynamic_comparisons.append({"sequence": seq, "source": dynamic["source"],
                                                "actualDifferingWords": [i for i in (11, 12, 13, 14, 16, 19, 20)
                                                                         if candidate[i] != actual[i]]})
            else:
                dynamic_reasons[reason] += 1
            for field in ("propFilters", "candidates", "filters", "clips"):
                value = dynamic.get(field)
                if type(value) is not int or value < 0:
                    issues.append(f"invalid-dynamic-count-{seq}-{field}")
                else:
                    dynamic_counts[field] += value
            # Canonical world/props is a separately labelled control. It is
            # never the oracle for an actual-filter dynamic completion.
        elif consumer != "static":
            value = keyed["consumer-result"].get(seq)
            if value is None:
                issues.append(f"missing-value-result-{seq}")
                continue
            ok = value["status"] == 1
            reason = value["reason"]
        else:
            ok = status == 3
            oracle = keyed["canonical-original"].get(seq)
            if not oracle or not oracle.get("ok"):
                issues.append(f"missing-or-failed-oracle-{seq}")
            elif ok:
                # Only numeric diagnostics: portal openings and terrain behavior
                # can legitimately differ. Never count equality as movement proof.
                candidate, original, actual = result["candidate"], oracle["trace"], request["actual"]
                indices = (11, 12, 13, 14, 16, 19, 20)
                comparisons.append({"sequence": seq, "remoteRelevant": result["remoteRelevant"],
                                    "canonicalDifferingWords": [i for i in indices if candidate[i] != original[i]],
                                    "actualVsCanonicalWords": [i for i in indices if actual[i] != original[i]]})
        successful += int(ok)
        if not ok:
            reasons[reason] += 1
        if dynamic is not None and consumer != "actual-filter-static":
            issues.append(f"unexpected-dynamic-result-{seq}")
        if dynamic_mode and request.get("kind") in (9, 13) and consumer != "actual-filter-static":
            issues.append(f"missing-actual-filter-pass-{seq}")
    count = len(keyed["request"])
    if sorted(keyed["request"]) != list(range(count)):
        issues.append("request-sequence-gap")
    for kind, records in keyed.items():
        if kind != "request" and not set(records).issubset(keyed["request"]):
            issues.append(f"orphan-{kind}")
    if summary.get("records") != count:
        issues.append("summary-record-count")
    if summary.get("completeStaticOrValue") != successful:
        issues.append("summary-complete-count")
    if summary.get("unavailable") != count - successful:
        issues.append("summary-unavailable-count")
    if summary.get("originalUnchanged") != sum(bool(r.get("originalUnchanged")) for r in keyed["preservation"].values()):
        issues.append("summary-preservation-count")
    balanced = summary.get("created") == summary.get("destroyed") and "created" in summary
    if not balanced or summary.get("restartRequired"):
        issues.append("native-cleanup-or-restart")
    if not summary.get("complete"):
        issues.append("execution-incomplete")
    timings = [r for r in rows if r.get("type") == "timing"]
    pacing = [r for r in rows if r.get("type") == "pacing-summary"]
    if pacing:
        if len(pacing) != 1 or len(timings) != count or {r["sequence"] for r in timings} != set(keyed["request"]):
            issues.append("timing-coverage")
        if len({r["frame"] for r in timings}) != len(timings):
            issues.append("sampling-frame-burst")
        for before, after in zip(timings, timings[1:]):
            gap = (after["sampleAtMs"] - before["sampleFinishedAtMs"]) & 0xffffffff
            if gap < pacing[-1]["sampleGapMs"]:
                issues.append("sampling-gap")
                break
    gaps = [f"domain-{d}-{consumer}" for d in (1, 2)
            for consumer in (("actual-filter-static" if dynamic_mode else "static"), "ground-value", "position-value")
            if not consumers.get(f"{d}:{consumer}") or
            (returned and consumer == "actual-filter-static" and not dynamic_complete[str(d)])]
    physical, physical_issues = physical_values(rows, binding)
    issues.extend(physical_issues)
    studio, studio_issues = studio_values(rows, binding)
    issues.extend(studio_issues)
    return {"path": str(path.resolve()), "sha256": hashlib.sha256(raw).hexdigest(), "bytes": len(raw),
            "build": header.get("build"), "entry": header.get("entry"), "summary": summary,
            "entryBinding": binding,
            "physicalValues": physical,
            "studioValues": studio,
            "records": count, "domains": dict(domains), "consumers": dict(consumers),
            "unavailableReasons": dict(reasons), "resourcesBalanced": balanced,
            "comparisons": comparisons, "issues": issues, "coverageGaps": gaps,
            "dynamic": {"enabled": dynamic_mode, "completeValues": sum(dynamic_complete.values()),
                        "returnedOpaqueFilters": sum(opaque_filters.values()),
                        "completeByDomain": dict(dynamic_complete), "unavailableReasons": dict(dynamic_reasons),
                        "counts": dict(dynamic_counts), "handles": sorted(dynamic_handles), "comparisons": dynamic_comparisons},
            "timingAvailable": bool(pacing), "pacing": pacing, "timings": timings,
            "executionComplete": not issues, "movementValidated": False,
            "limitations": ["returned engine filters are unavailable without original decisions" if returned
                            else "legacy post-return filter calls cannot prove the original decisions" if dynamic_mode
                            else "canonical static filter differs from saved actual native filter/list",
                            "Ground uses actual initial trace; values are not written back",
                            "C04, dynamic blocking and native movement replacement remain open"]}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    report = analyze(args.capture)
    text = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    print(text)
