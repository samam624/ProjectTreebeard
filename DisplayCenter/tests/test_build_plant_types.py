"""The rules in build_plant_types.py, on made-up sources with a known answer.  python DisplayCenter/tests/test_build_plant_types.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build_plant_types as b  # noqa: E402


def source(group, low, high, metric="container_capacity_pct", **more):
    return {"group": group, "low": low, "high": high, "metric": metric, "setting": "container", "capacity_vwc_pct": None, **more}


class Rules(unittest.TestCase):
    def test_three_labs_that_agree_are_well_supported(self):
        got = b.judge([source("A", 50, 60), source("B", 45, 60), source("C", 55, 70)])
        self.assertEqual((got["sure"], got["range"]), (True, (45, 70)), "everything the three cover")
        self.assertEqual(got["why"], "3 independent sources agree")

    def test_three_papers_from_one_lab_are_one_source(self):
        got = b.judge([source("A", 50, 60), source("A", 50, 60), source("A", 50, 60)])
        self.assertFalse(got["sure"])
        self.assertEqual(got["groups"], 1)

    def test_two_that_agree_are_enough_and_one_is_not(self):
        self.assertEqual(b.judge([source("A", 50, 60), source("B", 50, 60)])["why"], "2 independent sources agree")
        self.assertTrue(b.judge([source("A", 50, 60), source("B", 50, 60)])["sure"])
        self.assertFalse(b.judge([source("A", 50, 60)])["sure"])
        self.assertFalse(b.judge([source("A", 40, 50), source("B", 65, 70)])["sure"], "15 points apart is not agreement")

    def test_a_source_in_the_middle_cannot_side_with_both(self):
        got = b.judge([source("A", 50, 50), source("B", 60, 60), source("C", 70, 70)])
        self.assertEqual((got["sure"], got["range"]), (False, (50, 70)))

    def test_disagreement_is_uncertain_and_shows_everything_the_sources_cover(self):
        got = b.judge([source("A", 20, 30), source("B", 50, 60), source("C", 80, 90)])
        self.assertEqual((got["sure"], got["range"]), (False, (20, 90)))
        self.assertIn("3 independent sources disagree", got["why"])

    def test_an_outlier_is_named_and_left_out(self):
        got = b.judge([source("A", 80, 80), source("B", 90, 90), source("C", 35, 35)])
        self.assertEqual((got["sure"], got["range"], got["why"]), (True, (80, 90), "2 of 3 independent sources agree"))
        got = b.judge([source("A", 50, 60), source("B", 50, 60), source("C", 50, 60), source("D", 90, 95)])
        self.assertEqual((got["sure"], got["range"], got["why"]), (True, (50, 60), "3 of 4 independent sources agree"))
        self.assertFalse(b.judge([source("A", 50, 60), source("B", 50, 60), source("C", 50, 60), source("D", 90, 95), source("E", 5, 10)])["sure"])

    def test_water_by_volume_is_divided_by_what_the_mix_holds(self):
        self.assertEqual(b.soak_range(source("A", 25, 30, "vwc_pct", capacity_vwc_pct=50)), (50, 60))
        self.assertAlmostEqual(b.soak_range(source("A", 27.5, 27.5, "vwc_pct"))[0], 50)

    def test_units_that_cannot_be_compared_never_make_a_range(self):
        for metric in ("tension_kpa", "depletion_pct", "qualitative"):
            self.assertIsNone(b.soak_range(source("A", 30, 40, metric)))
        self.assertIsNone(b.soak_range({**source("A", 60, 70), "setting": "field"}))
        self.assertIsNone(b.soak_range(source("A", 60, 70, leave_out="refill level")))
        self.assertIsNone(b.judge([source("A", 30, 40, "tension_kpa")])["range"])

    def test_advice_in_words_follows_the_same_rule(self):
        said = lambda *spans: b.judge_words([{"group": g, "wait": w} for g, w in spans])
        got = said(("A", [3, 4]), ("B", [3, 3]), ("C", [2, 3]))
        self.assertEqual((got["sure"], got["text"]), (True, b.WAIT[3]))
        self.assertTrue(said(("A", [3, 4]), ("B", [3, 3]))["sure"])
        self.assertFalse(said(("A", [3, 4]))["sure"], "one is not several")
        near = said(("A", [1, 1]), ("B", [2, 2]))
        self.assertEqual((near["sure"], near["text"], near["why"]), (True, b.WAIT_BETWEEN[1], "2 independent sources say nearly the same"))
        self.assertEqual(said(("A", [1, 1]), ("B", [2, 2]), ("C", [1, 2]))["text"], b.WAIT_BETWEEN[1], "a tie falls between the two")
        self.assertEqual(said(("A", [1, 1]), ("B", [1, 1]), ("C", [2, 2]))["text"], b.WAIT[1], "the same advice comes before nearly the same")
        self.assertFalse(said(("A", [1, 1]), ("B", [2, 2]), ("C", [3, 3]))["sure"], "from moist to nearly dry is no agreement")
        self.assertFalse(said(("A", [3, 3]), ("A", [3, 3]), ("A", [3, 3]))["sure"], "one institution is one voice")
        self.assertFalse(said(("A", [1, 1]), ("B", [1, 1]), ("C", [1, 1]), ("D", [4, 4]), ("E", [4, 4]))["sure"], "3 of 5 is not enough")
        self.assertEqual(said(("A", [1, 1]), ("A", [2, 2]), ("B", [2, 2]), ("C", [2, 2]))["text"], b.WAIT[2], "a source with two answers allows both")
        self.assertIn("disagree", said(("A", [1, 1]), ("B", [4, 4]))["why"])
        self.assertIsNone(b.judge_words([{"group": "A"}]), "a trial that names no watering point gives no advice")

    def test_trials_that_guides_speak_against_are_not_well_supported(self):
        self.assertTrue(b.contradicts((60, 75), 4), "aloe grown for its gel")
        self.assertTrue(b.contradicts((10, 25), 1))
        for found, step in (((80, 90), 2), ((25, 35), 3), ((40, 45), 1)):
            self.assertFalse(b.contradicts(found, step), f"{found} and step {step}")

    def test_a_group_needs_most_of_its_plants_to_be_alike(self):
        plants = lambda *steps: [((s, s), True) for s in steps]
        judge = lambda found, members: b.judge_group(found, b.NEAR_WORDS, members, "advice")
        self.assertEqual(judge(plants(1, 1.5, 2, 4), 5)[1:], (True, "3 of its 4 plants with advice need nearly the same"))
        self.assertFalse(judge(plants(1, 2, 3, 4), 4)[1], "plants that differ")
        self.assertFalse(judge(plants(1, 1, 1), 10)[1], "3 of 10 do not speak for the group")
        self.assertFalse(judge([((1, 1), True), ((1, 1), False)], 2)[1], "it cannot be surer than its plants")
        self.assertTrue(judge(plants(2.5, 3.5, 3.5, 3.5, 3.5, 4), 10)[1], "two choices with one answer")

    def test_every_span_of_steps_has_words(self):
        for low in range(5):
            for high in range(low, 5):
                self.assertTrue(b.wait_words(low, high))
        self.assertEqual(b.wait_words(1, 3), "never let the soil dry out completely")

    def test_checks_need_a_valid_interval_and_matching_source(self):
        row = dict(plants=["p"], record="guide", days=[5, 7], scope="Indoor", note="Check first.")
        sources = [dict(id="guide", plants=["p"], authors="A", year=2026, url="https://example.org")]
        self.assertEqual(b.check_intervals([row], {"p"}, sources)["p"]["days"], [5, 7])
        for invalid in (dict(days=[0, 7]), dict(days=[7, 5]), dict(days=[1, 61]), dict(record="other"), dict(plants=["q"])):
            with self.assertRaises(SystemExit):
                b.check_intervals([{**row, **invalid}], {"p", "q"}, sources)
        with self.assertRaises(SystemExit):
            b.check_intervals([row, row], {"p"}, sources)


if __name__ == "__main__":
    unittest.main()
