import copy
import importlib.util
import pathlib
import json
import unittest

SPEC = importlib.util.spec_from_file_location('experiment', pathlib.Path(__file__).resolve().parents[1] / 'tools/portal_group_experiment.py')
e = importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(e)


class ExperimentTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.bundle = e.prepare()

    def test_actual_model_jobs_cover_orientations_hulls_and_different_build_paths(self):
        self.assertEqual(len(self.bundle['scenes']), 9)
        self.assertEqual(len(self.bundle['models']), 63)
        self.assertEqual(len(self.bundle['queries']), 157)
        for scene in self.bundle['scenes']:
            remote = self.bundle['models'][scene['models']['remote']]
            baked = self.bundle['models'][scene['models']['remote-baked']]
            self.assertNotEqual(remote['pieces'], baked['pieces'])
            self.assertEqual(baked['origin'], [0, 0, 0])
            self.assertTrue(any(len(self.bundle['models'][i]['pieces']) > 1 for i in scene['models'].values()))
        self.assertTrue(any(q['ray'][10] != 0 for q in self.bundle['queries']))
        self.assertEqual(e.emit_header(self.bundle), e.emit_header(copy.deepcopy(self.bundle)))

    def test_result_validator_rejects_partial_duplicate_wrong_identity_and_guard(self):
        rows = e.empty_rows(self.bundle)  # shape-valid misses for parser tests, not native proof
        result = e.evaluate(self.bundle, rows)
        self.assertFalse(result['passed'])  # original wall/rim/exit support can't all be empty
        variants = [rows[:-2] + rows[-1:], rows[:2] + rows[1:]]
        for field, value in [('guards', False), ('rayUnchanged', False), ('model', -1), ('trace', [0])]:
            bad = copy.deepcopy(rows); bad[1][field] = value; variants.append(bad)
        bad = copy.deepcopy(rows); bad[-1]['destroyed'] -= 1; variants.append(bad)
        bad = copy.deepcopy(rows); bad[0]['schema'] = 'wrong'; variants.append(bad)
        for bad in variants:
            with self.subTest(), self.assertRaises(ValueError): e.evaluate(self.bundle, bad)

    def test_bad_generation_inputs_rejected_before_emission(self):
        bad = copy.deepcopy(self.bundle); bad['queries'][0]['ray'][16] = 1
        e.seal(bad)
        with self.assertRaises(ValueError): e.emit_header(bad)
        bad = copy.deepcopy(self.bundle); bad['models'][0]['pieces'][0]['planes'][0][0] = float('nan')
        with self.assertRaises(ValueError): e.seal(bad)
        bad = copy.deepcopy(self.bundle); bad['digest'] = 'wrong'
        with self.assertRaises(ValueError): e.emit_header(bad)

    def test_world_aligned_extents_not_rotated_between_remote_paths(self):
        for q in self.bundle['queries']:
            if q['label'] in ('center', 'hold', 'withdraw'):
                self.assertEqual(e.decode_ray(q['ray'])['extents'], [16, 16, 36])
        scene = self.bundle['scenes'][6]
        self.assertEqual(scene['label'], 'oblique-open')
        self.assertNotEqual(self.bundle['models'][scene['models']['remote']]['angles'], [0, 0, 0])

    def test_remote_samples_discriminate_horizontal_and_vertical_mirroring(self):
        labels = {q['label'] for q in self.bundle['queries']}
        self.assertTrue({'remote-left','remote-right','remote-upper','remote-lower'} <= labels)

    def test_native_thin_tube_regression_retains_failed_constructor(self):
        root = pathlib.Path(__file__).resolve().parents[1] / 'docs/research/portal-official-rebuild/evidence/c02-groups-2026-10-24'
        for run, expected in [('run01',False),('polyhedron01',True)]:
            folder=root/run
            result=e.evaluate(json.loads((folder/'group-input.json').read_text()),e.v.read(folder/'native.jsonl'))
            checks=[c for c in result['checks'] if c['check']=='tube-front-normal']
            self.assertEqual(len(checks),32)
            self.assertEqual(all(c['passed'] for c in checks),expected)


if __name__ == '__main__': unittest.main()
