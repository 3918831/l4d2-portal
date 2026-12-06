"""Offline capture replay must reject incomplete evidence, never bless replacement."""
import copy
import importlib.util
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('replay', ROOT / 'tools/portal_c02_replay.py')
replay = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(replay)


class ReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.paths = sorted((ROOT / 'TestLog/官方原理复刻测试/C02/2').glob('*.c02.jsonl'))
        cls.bundle = replay.prepare(cls.paths)
        cls.rows = [dict(type='header', schema='c02-native-replay-1', bundleSha=cls.bundle['digest'],
                         rayBytes=80, traceBytes=84, fpControl=0, mxcsr=0)]
        for ci, capture in enumerate(cls.bundle['captures']):
            for query in capture['queries']:
                for model in query['models']:
                    cls.rows.append(dict(type='trace', capture=ci, seq=query['seq'], brush=model['brush'],
                                         guards=True, rayUnchanged=True, trace=model['trace']))
        cls.rows.append(dict(type='footer', complete=True, created=19, destroyed=19, queries=6546))

    def test_all_saved_inputs_and_stable_numeric_header(self):
        self.assertEqual([len(c['queries']) for c in self.bundle['captures']], [346, 355])
        self.assertEqual([len(c['geometry']) for c in self.bundle['captures']], [7, 12])
        self.assertEqual(self.bundle['nativeQueries'], 6546)
        header = replay.emit_header(self.bundle)
        self.assertEqual(header, replay.emit_header(copy.deepcopy(self.bundle)))
        self.assertIn(self.bundle['digest'], header)
        self.assertIn('ReplayCapture', header)

    def test_exact_recorded_output_is_complete_not_replacement_approval(self):
        result = replay.compare(self.bundle, self.rows)
        self.assertTrue(result['byteExact'])
        self.assertEqual(result['nativeQueries'], 6546)
        self.assertFalse(result['replacementApproved'])

    def test_missing_duplicate_reordered_and_wrong_identity_refused(self):
        variants = [self.rows[:-2] + self.rows[-1:], self.rows[:2] + self.rows[1:],
                    self.rows[:1] + [self.rows[2], self.rows[1]] + self.rows[3:]]
        bad = copy.deepcopy(self.rows); bad[1]['brush'] = -1; variants.append(bad)
        bad = copy.deepcopy(self.rows); bad[0]['bundleSha'] = 'other'; variants.append(bad)
        for rows in variants:
            with self.subTest(), self.assertRaises(ValueError):
                replay.compare(self.bundle, rows)

    def test_guard_ray_balance_and_malformed_trace_refused(self):
        for field, value in [('guards', False), ('rayUnchanged', False), ('trace', [0])]:
            rows = copy.deepcopy(self.rows); rows[1][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                replay.compare(self.bundle, rows)
        rows = copy.deepcopy(self.rows); rows[-1]['destroyed'] = 18
        with self.assertRaises(ValueError): replay.compare(self.bundle, rows)

    def test_raw_difference_is_preserved_even_below_reporting_threshold(self):
        rows = copy.deepcopy(self.rows)
        rows[1]['trace'][11] = 0x3f7fffff  # one ULP below a miss is a hit
        result = replay.compare(self.bundle, rows)
        self.assertFalse(result['byteExact'])
        self.assertEqual(result['differences'][0]['wordIndices'], [11])
        self.assertEqual(result['differences'][0]['actual'], rows[1]['trace'])
        self.assertFalse(result['replacementApproved'])

    def test_bad_pairing_geometry_and_schema_refused(self):
        raw = [(replay.validator.read(p), replay.validator.read(p.with_name(
            pathlib.PureWindowsPath(replay.validator.read(p)[0]['movementFile']).name))) for p in self.paths]
        for change in ('pair', 'geometry', 'schema'):
            rows, movement = copy.deepcopy(raw[0])
            if change == 'pair': movement[0]['epoch'] += 1
            elif change == 'geometry': rows[1]['nativePlanes'][3] += 1
            else: rows[0]['schema'] = 'c02-live-query-1'
            with self.subTest(change=change), self.assertRaises(ValueError):
                replay.validate_capture(rows, movement)


if __name__ == '__main__': unittest.main()
