"""Run: python -m unittest discover -s Tools -p "test_*.py" """
import contextlib, io, json, pathlib, shutil, tempfile, unittest

import finish_levels
import game_master as gm
import remix_levels as rl
import view_from_data as view

BRIEF = rl.read_json(gm.BRIEF_PATH)
CATALOG = rl.read_json(rl.DATA / "Catalog.json")
FILES = sorted((rl.DATA / "Levels").glob("*.json"))


class ViewTest(unittest.TestCase):
    def test_every_villain_is_in_view_and_uncovered(self):
        self.assertEqual([], [(f.stem, e) for f in FILES for e in view.errors(rl.read_json(f))])

    def test_it_notices_villains_that_are_not(self):
        level = rl.read_json(FILES[0])
        def with_villain(x, z):
            return {**level, "blocks": level["blocks"] + [{"material": "target", "x": x, "z": z, "width": 146, "height": 146}]}
        self.assertTrue(any("out of view" in e for e in view.errors(with_villain(1900, 2600))))
        self.assertTrue(any("power" in e for e in view.errors(with_villain(-150, 900))))


class TuningTest(unittest.TestCase):
    def tune(self, slots, measure, rounds=3):
        with tempfile.TemporaryDirectory() as tmp, contextlib.redirect_stdout(io.StringIO()):
            drafts, shipped = pathlib.Path(tmp) / "drafts", pathlib.Path(tmp) / "shipped"
            shutil.copytree(gm.DRAFTS, drafts)
            shipped.mkdir()
            left = finish_levels.tune(slots, measure, drafts, shipped, BRIEF, CATALOG, rounds)
            recipes = gm.load(drafts)
            for f in shipped.glob("*.json"):
                self.assertEqual(rl.read_json(f), rl.read_json(drafts / f.name))
                self.assertEqual(rl.read_json(f), gm.build_level(recipes[str(rl.number_of(f.name))]))
            return left, recipes, sorted(rl.number_of(f.name) for f in shipped.glob("*.json"))

    def test_levels_in_band_ship_as_they_are(self):
        before = gm.load(gm.DRAFTS)["26"]
        left, recipes, shipped = self.tune([26], lambda slots: {n: .7 for n in slots})
        self.assertEqual(({26: 0}, [26]), (left, shipped))
        self.assertEqual({**before, "measured": 70}, recipes["26"])

    def test_the_best_played_version_ships(self):
        rates = iter([.2, .44, .1])
        left, recipes, _ = self.tune([27], lambda slots: {27: next(rates)})
        self.assertEqual({27: 1}, left)
        self.assertEqual(44, recipes["27"]["measured"])

    def test_a_level_nobody_played_stays(self):
        left, _, shipped = self.tune([28], lambda slots: {})
        self.assertEqual(({28: None}, []), (left, shipped))


if __name__ == "__main__":
    unittest.main()
