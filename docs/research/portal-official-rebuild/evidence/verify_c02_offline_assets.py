"""Verify this research batch without touching Git state or deploying the product."""
import hashlib
import json
import pathlib
import re
import subprocess
import urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[4]
OUT = pathlib.Path(__file__).with_name('c02-offline-2026-10-24')


def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def git(*args): return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()


def main():
    frozen = json.loads((ROOT / '.superpowers/artifacts/c02-coverage-snapshot-2026-10-24/manifest.json').read_text(encoding='utf-8'))
    mismatch = [r['path'] for r in frozen['inputs'] if sha(ROOT / r['path']) != r['sha256']]
    branch, head, bsp = git('branch', '--show-current'), git('rev-parse', 'HEAD'), git('rev-parse', 'codex/bsp-portal-traversal')
    assert branch == frozen['branch'] and head == frozen['head'] and bsp == frozen['bspBranchUnchanged']
    assert not mismatch, mismatch
    native_receipt = json.loads((OUT / 'native-receipt.json').read_text(encoding='utf-8-sig'))
    for row in native_receipt['artifacts'] + native_receipt['modules']:
        assert sha(pathlib.Path(row['path'])) == row['sha256'], row['path']
    comparison = json.loads((OUT / 'native-comparison.json').read_text(encoding='utf-8'))
    assert comparison['byteExact'] and comparison['nativeQueries'] == 6546 and comparison['models'] == 19
    broken, links = [], 0
    for name in ('c02-offline-replay-and-contract.zh-CN.md', 'c02-frozen-engine-rea.zh-CN.md'):
        doc = OUT.parent.parent / name
        for link in re.findall(r'\]\(([^)]+)\)', doc.read_text(encoding='utf-8')):
            if '://' in link or link.startswith('#'): continue
            path = doc.parent / urllib.parse.unquote(link.split('#')[0])
            links += 1
            if not path.exists(): broken.append(str(path))
    assert not broken, broken
    suite = subprocess.run(['C:/Python314/python.exe', '-m', 'unittest', 'discover', '-s', 'tests', '-p', 'test_*.py'],
                           cwd=ROOT, text=True, capture_output=True)
    (OUT / 'python-tests.txt').write_text(suite.stdout + suite.stderr, encoding='utf-8')
    assert suite.returncode == 0, suite.stdout + suite.stderr
    sources = ['tools/portal_c02_replay.py', 'tools/portal_trace_contract.py', 'tests/test_portal_c02_replay.py',
               'tests/test_portal_trace_contract.py', 'docs/research/portal-official-rebuild/evidence/collect_c02_offline_results.py',
               'docs/research/portal-official-rebuild/evidence/verify_c02_offline_assets.py']
    result = dict(branch=branch, head=head, bsp=bsp, frozenInputs=len(frozen['inputs']), frozenMismatches=mismatch,
                  nativeByteExact=True, nativeQueries=6546, nativeModels=19, localReportLinks=links,
                  pythonExit=suite.returncode, sourceHashes=[dict(path=p, sha256=sha(ROOT / p)) for p in sources])
    (OUT / 'verification.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(result, ensure_ascii=False))


if __name__ == '__main__': main()
