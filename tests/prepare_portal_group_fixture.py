"""Generate C++ regression values from the preserved C02 numeric fixture, not binaries."""
import importlib.util
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('experiment', ROOT/'tools/portal_group_experiment.py')
e = importlib.util.module_from_spec(spec)
spec.loader.exec_module(e)
bundle = json.loads((ROOT/'docs/research/portal-official-rebuild/evidence/c02-groups-2026-10-24/polyhedron02/group-input.json').read_text())
out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
(out/'group_inputs.h').write_text(e.emit_header(bundle), encoding='utf-8')
(out/'group-input.json').write_text(e.canonical(bundle), encoding='utf-8')
frames = ['static const PortalGroupGeometry::Frame kFrames[] = {']
for s in bundle['scenes']:
    f = s['entry']
    frames.append('{{%s},{%s}},' % (','.join(map(str,f['center'])), ','.join(map(str,f['angles']))))
frames.append('};')
(out/'group_frames.h').write_text('\n'.join(frames), encoding='utf-8')
