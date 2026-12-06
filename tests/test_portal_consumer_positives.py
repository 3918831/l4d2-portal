import pathlib
import sys
import json
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import analyze_portal_consumer_positives as a


class PositiveConsumerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        base=ROOT/'docs/research/portal-official-rebuild/evidence/c02-outer-2026-10-25'
        cls.bundle=json.loads((base/'group-input.json').read_text(encoding='utf-8'))
        cls.native=a.e.v.read(base/'native.jsonl')

    def test_actual_native_fixtures_support_distinct_consumer_contracts(self):
        result=a.evaluate(self.bundle,self.native)
        self.assertTrue(result['passed'])
        counts=result['counts']
        self.assertEqual(counts['blocked-center-remote'],4)
        self.assertGreater(counts['asymmetric-remote'],0)
        self.assertGreater(counts['hole-outside'],0)
        self.assertEqual(counts['ground-positive'],1)
        self.assertEqual(counts['hold-position-mismatch'],8)
        self.assertGreater(counts['native-overlap-position'],0)
        self.assertFalse(result['replacementApproved'])

    def test_all_clear_fabrication_cannot_validate_positive_consumers(self):
        with self.assertRaisesRegex(ValueError,'native scenarios failed'):
            a.evaluate(self.bundle,a.e.empty_rows(self.bundle))

if __name__=='__main__':unittest.main()
