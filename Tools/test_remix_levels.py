"""Run: python -m unittest discover -s Tools -p "test_*.py" """
import contextlib, io, json, pathlib, shutil, tempfile, unittest

import remix_levels as rl

PLAN = rl.read_json(rl.PLAN_PATH)
CATALOG = rl.read_json(rl.DATA / "Catalog.json")


def built():
    return [(r["file"], rl.make_level(r)) for r in PLAN["levels"]]


class RemixLevelsTest(unittest.TestCase):
    def test_all_25_valid_with_unique_rewards(self):
        levels = built()
        originals = {r["file"] for r in PLAN["levels"] if "base" in r}
        self.assertEqual(25, len(levels))
        self.assertEqual([], rl.validate_all(levels, CATALOG, originals))
        self.assertEqual(25, len({lv["rewardId"] for _, lv in levels}))

    def test_deterministic_and_shipped_files_match_plan(self):
        for file, level in built():
            self.assertEqual(json.dumps(level), json.dumps(dict(built())[file]))
            if file not in rl.kept_levels():
                self.assertEqual(level, rl.read_json(rl.DATA / "Levels" / file))

    def test_the_game_masters_levels_are_in_the_game(self):
        drafts = pathlib.Path(rl.__file__).parent / "gm_drafts"
        self.assertEqual(20, len(rl.kept_levels()))
        for file in rl.kept_levels():
            self.assertEqual(rl.read_json(drafts / file), rl.read_json(rl.DATA / "Levels" / file), file)

    def test_originals_keep_their_gameplay(self):
        for recipe in PLAN["levels"]:
            if "base" in recipe:
                level = rl.make_level(recipe)
                for key, value in recipe["base"].items():
                    self.assertEqual(value, level[key], key)

    def test_validation_catches_bad_levels(self):
        good = built()[1][1]
        for bad in ({"flaps": -1}, {"world": "moon"}, {"rewardId": "nope"}, {"blocks": []}, {"hint": "no, commas."},
                    {"gates": [{"x": 900, "gapZ": 100, "gapSize": 400}]}):
            self.assertTrue(rl.validate_level({**good, **bad}, CATALOG), bad)

    def test_support_check_catches_floating_block(self):
        floating = rl.block("wood", 2000, 300, 100, 100)
        self.assertTrue(rl.support_errors([floating]))
        self.assertEqual([], rl.support_errors([rl.block("wood", 2000, 0, 100, 300), floating]))

    def test_tune_and_remix_update_a_copied_plan(self):
        with tempfile.TemporaryDirectory() as tmp:
            plan = pathlib.Path(tmp) / "plan.json"
            shutil.copy(rl.PLAN_PATH, plan)
            levels = pathlib.Path(tmp) / "levels"
            with contextlib.redirect_stdout(io.StringIO()):
                rl.main(["build"], plan, levels)
                for number in (r["file"][:2] for r in PLAN["levels"] if "base" not in r):
                    before = rl.find(rl.read_json(plan), number)[1]["file"]
                    old = rl.read_json(levels / before)["gates"]
                    rl.main(["tune", number, "+0.1" if int(number) < 24 else "-0.1"], plan, levels)
                    self.assertNotEqual(old, rl.read_json(levels / before)["gates"], number)
                self.assertEqual(0, rl.main(["check"], plan, levels))
                rl.main(["remix", "7", "--landscape", "dusk", "--seed", "9"], plan, levels)
                with self.assertRaises(SystemExit):
                    rl.main(["tune", "1", "+0.1"], plan, levels)


if __name__ == "__main__":
    unittest.main()
