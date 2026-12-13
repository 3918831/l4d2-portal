import copy
import unittest
from prepare_portal_static_prop_fixture import select_properties
from test_analyze_portal_static_capture import complete_prop, extended_capture


class PropMetadataFixtureTests(unittest.TestCase):
    def test_captured_properties_join_by_side_and_prop_without_editing_geometry(self):
        rows = extended_capture()
        before = copy.deepcopy(rows)
        self.assertEqual(select_properties(rows, "test-candidate", 0, 7),
                         {"known": True, "contents": 1, "surfaceProps": 19})
        self.assertEqual(rows, before)
        self.assertFalse(next(r for r in rows if r.get("type") == "prop-solid")["metadataComplete"])

    def test_legacy_properties_stay_unknown(self):
        self.assertEqual(select_properties(complete_prop(), "test-candidate", 0, 7),
                         {"known": False, "contents": 0, "surfaceProps": 0})

    def test_known_zero_does_not_turn_into_unknown(self):
        rows = extended_capture()
        next(r for r in rows if r.get("type") == "prop-studio").update(contents=0, surfaceProps=0)
        self.assertEqual(select_properties(rows, "test-candidate", 0, 7),
                         {"known": True, "contents": 0, "surfaceProps": 0})

    def test_mismatched_candidate_or_selected_identity_is_rejected(self):
        for build, side, index in (("old", 0, 7), ("test-candidate", 1, 7), ("test-candidate", 0, 8)):
            with self.subTest(build=build, side=side, index=index), self.assertRaises(ValueError):
                select_properties(extended_capture(), build, side, index)

    def test_missing_or_duplicate_or_foreign_properties_are_rejected(self):
        for bad in ("missing", "duplicate", "wrong-side", "wrong-index"):
            rows = extended_capture()
            row = next(r for r in rows if r.get("type") == "prop-studio")
            if bad == "missing": rows.remove(row)
            if bad == "duplicate": rows.insert(-1, row.copy())
            if bad == "wrong-side": row["side"] = 1
            if bad == "wrong-index": row["index"] = 8
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                select_properties(rows, "test-candidate", 0, 7)


if __name__ == "__main__":
    unittest.main()
