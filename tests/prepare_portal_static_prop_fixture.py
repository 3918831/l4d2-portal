"""Preserve one validated capture's native mesh words for isolated prop replay."""
import argparse
import hashlib
import json
import math
from pathlib import Path
from analyze_portal_static_capture import analyze


def select_properties(records, build, side, index):
    report = analyze(records, build)
    if not report["usable"]:
        raise ValueError(report["issues"])
    selected = [r for r in records if r.get("type") == "prop-begin"
                and r.get("side") == side and r.get("index") == index]
    if len(selected) != 1:
        raise ValueError("one selected prop identity required")
    if not report["extensions"]["complete"]:
        return {"known": False, "contents": 0, "surfaceProps": 0}
    rows = [r for r in report["extensions"]["props"] if r["side"] == side and r["index"] == index]
    if len(rows) != 1:
        raise ValueError("one same-capture property record required")
    return {"known": True, "contents": rows[0]["contents"], "surfaceProps": rows[0]["surfaceProps"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--build", required=True)
    parser.add_argument("--side", type=int, required=True)
    parser.add_argument("--prop", type=int, required=True)
    parser.add_argument("--solid", type=int, default=0)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    raw = args.input.read_bytes()
    records = [json.loads(line) for line in raw.splitlines() if line.strip()]
    report = analyze(records, args.build)
    if not report["usable"]:
        raise ValueError(report["issues"])
    def select(kind):
        rows = [r for r in records if r.get("type") == kind and r.get("side") == args.side
                and r.get("index") == args.prop
                and (kind != "prop-solid" or r.get("solidIndex") == args.solid)]
        if len(rows) != 1:
            raise ValueError("one selected " + kind + " required")
        return rows[0]
    prop, solid = select("prop-begin"), select("prop-solid")
    properties = select_properties(records, args.build, args.side, args.prop)
    rotation, origin = prop["rotation"], prop["origin"]
    if len(rotation) != 3 or any(len(row) != 3 for row in rotation) or len(origin) != 3:
        raise ValueError("invalid transform shape")
    if not all(math.isfinite(v) for row in rotation for v in row) or not all(math.isfinite(v) for v in origin):
        raise ValueError("nonfinite transform")
    # This fixture intentionally tests the captured yaw-only placement. Do not
    # invent Euler angles for arbitrary matrices or treat reconstruction as data.
    yaw = math.degrees(math.atan2(rotation[1][0], rotation[0][0]))
    expected = [[math.cos(math.radians(yaw)), -math.sin(math.radians(yaw)), 0],
                [math.sin(math.radians(yaw)), math.cos(math.radians(yaw)), 0], [0, 0, 1]]
    if any(abs(rotation[i][j] - expected[i][j]) > 1e-6 for i in range(3) for j in range(3)):
        raise ValueError("fixture is not a yaw-only rigid transform")
    sha = hashlib.sha256(raw).hexdigest()
    vec = lambda value: "{" + ",".join(map(repr, value)) + "}"
    lines = ["// Generated from validated JSONL. No captured host pointer is consumed.",
             'static const char kInputSha[]="' + sha + '";',
             "static const G::V kPropOrigin=" + vec(origin) + ";",
             "static const G::M kPropRotation={{" + ",".join(vec(row) for row in rotation) + "}};",
             "static const Q::Vec kPropAngles={0," + repr(yaw) + "f,0};",
             "static const unsigned kPropIndex=" + str(args.prop) + ";",
             "static const bool kMetadataKnown=" + str(properties["known"]).lower() + ";",
             "static const unsigned kPropContents=" + str(properties["contents"]) + "u;",
             "static const unsigned kPropSurface=" + str(properties["surfaceProps"]) + "u;",
             "static std::vector<G::Piece> LoadProp() { std::vector<G::Piece> result;"]
    for piece in solid["localPieces"]:
        lines.append("{G::Piece p;p.contents=0; // preserved geometry; properties remain separate")
        for member in ("vertices", "lines", "refs", "polygons"):
            lines.append("{const unsigned w[]={" + ",".join(str(w) + "u" for w in piece[member])
                         + "};CopyWords(p." + member + ",w);}")
        for plane in piece["planes"]:
            lines.append("p.planes.push_back({" + vec(plane["normal"]) + "," + repr(plane["distance"]) + ",{}});")
        lines.append("for(auto v:p.vertices)p.points.push_back({v.x,v.y,v.z});result.push_back(std::move(p));}")
    lines.append("return result;}")
    args.out.mkdir(parents=True, exist_ok=True)
    header = args.out / "static_prop_fixture.h"
    header.write_text("\n".join(lines) + "\n", encoding="utf-8")
    manifest = {"input": str(args.input.resolve()), "sha256": sha, "build": args.build,
                "side": args.side, "prop": args.prop, "solid": args.solid, "pieces": len(solid["localPieces"]),
                "headerSha256": hashlib.sha256(header.read_bytes()).hexdigest(),
                "geometryWordsPreserved": True, "metadataKnown": properties["known"],
                "properties": properties,
                "originalGameTraceOracle": False, "yawDerivedFromCapturedMatrix": yaw}
    (args.out / "fixture-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print("Saved", len(solid["localPieces"]), "native convex payloads; properties:", properties,
          "; no original trace oracle.")


if __name__ == "__main__":
    main()
