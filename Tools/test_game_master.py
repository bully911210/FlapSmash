"""Run: python -m unittest discover -s Tools -p "test_*.py" """
import contextlib, io, json, pathlib, random, shutil, tempfile, unittest

import game_master as gm
import remix_levels as rl
import structures as st
import techniques as tq

PLAN = rl.read_json(rl.PLAN_PATH)
BRIEF = rl.read_json(gm.BRIEF_PATH)
CATALOG = rl.read_json(rl.DATA / "Catalog.json")
SLOTS = {rl.number_of(r["file"]): r for r in PLAN["levels"]}


def quiet(args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        gm.main(args)
    return out.getvalue()


def files(folder):
    return {p.name: p.read_text() for p in sorted(pathlib.Path(folder).glob("*.json"))}


class StructureTest(unittest.TestCase):
    def test_every_archetype_is_stable(self):
        for name, make in {**tq.CASTLES, "throne": st.throne}.items():
            for step in st.STEPS:
                for seed in range(30):
                    blocks, _ = make(1850, "wood", step, random.Random(seed))
                    self.assertEqual([], st.stability_errors(blocks) + rl.support_errors(blocks), (name, step, seed))

    def test_stability_check_catches_bad_blocks(self):
        self.assertTrue(st.stability_errors([st.beam("wood", 2000, 200, 300)]))
        self.assertTrue(st.stability_errors([st.post("wood", 2000, 0), st.beam("wood", 2150, 226, 374)]))

    def test_complexity_rises_with_step(self):
        for world in rl.MATERIAL:
            means = []
            for step in st.STEPS:
                rule, scores = BRIEF["steps"][step], []
                for seed in range(30):
                    rng = random.Random(seed)
                    names = st.compose(step, world, rng, rule)
                    scores.append(st.complexity_score(st.build(names, world, step, rng)[0]))
                means.append(sum(scores) / len(scores))
            self.assertEqual(sorted(means), means, (world, means))


class GameMasterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.mkdtemp()
        quiet(["design", "all", "--out-dir", cls.folder])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.folder)

    def test_designs_are_valid(self):
        recipes = gm.load(self.folder)
        self.assertEqual(21, len(recipes))
        for recipe in recipes.values():
            level = rl.read_json(pathlib.Path(self.folder) / recipe["file"])
            self.assertEqual([], gm.problems(level, CATALOG), recipe["file"])
            self.assertEqual(level, gm.build_level(recipe))
            self.assertTrue(st.weaknesses(level["blocks"]), recipe["file"])
            for idea, material in (("barrels", "barrel"), ("armored", "armored")):
                if idea in SLOTS[recipe["slot"]]["ideas"]:
                    self.assertIn(material, [b["material"] for b in level["blocks"]], recipe["file"])

    def test_the_ladder_climbs(self):
        slots, seen, combos = gm.ladder_slots(), [], set()
        self.assertEqual(list(range(26, 101)), sorted(slots))
        for number, slot in slots.items():
            self.assertLessEqual(set(slot["techniques"]), {*tq.FLIGHT, *tq.TARGET, *tq.LIMIT, "king"})
            combo = (*sorted(slot["techniques"]), "|", *sorted(slot["ideas"]))
            self.assertNotIn(combo, combos, slot["name"])  # no level asks for the same thing twice
            combos.add(combo)
            seen += [t for t in slot["techniques"] if t not in seen and t != "king"]
        self.assertEqual(14, len(seen))
        chapters = rl.read_json(gm.LADDER_PATH)["chapters"]
        for chapter in chapters[:-1]:  # the last chapter only mixes
            self.assertTrue(all(chapter["technique"] in lv["techniques"] for lv in chapter["levels"]), chapter["name"])
        load = [sum(len(set(lv["techniques"]) - {"king"}) for c in act for lv in c["levels"]) for act in (chapters[:5], chapters[5:10], chapters[10:])]
        self.assertEqual(sorted(set(load)), load)
        steps = [sum(st.level_of(lv["step"]) for lv in c["levels"]) for c in chapters]
        self.assertEqual(sorted(steps), steps)

    def test_shipped_ladder_levels(self):
        recipes = gm.load(gm.DRAFTS)
        for number, slot in gm.ladder_slots().items():
            recipe = recipes[str(number)]
            level = rl.read_json(gm.SHIPPED / recipe["file"])
            self.assertEqual(level, gm.build_level(recipe), slot["name"])
            self.assertEqual([], gm.problems(level, CATALOG), slot["name"])
            self.assertEqual((slot["techniques"], slot["hint"], slot["rewardId"]), (recipe["techniques"], level["hint"], level["rewardId"]))
            self.assertTrue(recipe["estimate"]["proof"], slot["name"] + " was never won")
            for technique, rate in recipe["estimate"]["without"].items():
                self.assertLess(rate, recipe["estimate"]["wins"], (slot["name"], technique))

    def test_deterministic(self):
        with tempfile.TemporaryDirectory() as other:
            quiet(["design", "all", "--out-dir", other])
            self.assertEqual(files(self.folder), files(other))

    def test_design_all_again_is_identical(self):
        with tempfile.TemporaryDirectory() as root:
            copy = shutil.copytree(self.folder, pathlib.Path(root) / "again")
            quiet(["design", "all", "--out-dir", str(copy)])
            self.assertEqual(files(self.folder), files(copy))

    def test_no_armour_before_it_is_taught(self):
        for recipe in gm.load(self.folder).values():
            if recipe["chapter"] in ("Skyreach", "Frostfall") or recipe["slot"] == 12:
                blocks = rl.read_json(pathlib.Path(self.folder) / recipe["file"])["blocks"]
                self.assertNotIn("armored", [b["material"] for b in blocks], recipe["file"])

    def test_judge_moves_knobs_the_right_way(self):
        recipe = gm.load(self.folder)["12"]
        for rate, sign in ((0.0, 1), (1.0, -1)):
            new, level, sentence = gm.judge_one(recipe, rate, BRIEF, CATALOG)
            old, now = recipe["knobs"], new["knobs"]
            moved = [sign * (now["birds"] - old["birds"]), sign * (now["gap"] - old["gap"]),
                     sign * (old["shelter"] - now["shelter"]), sign * (old["armour"] - now["armour"])]
            self.assertTrue(any(m > 0 for m in moved) and all(m >= 0 for m in moved), sentence)
            self.assertEqual([], gm.problems(level, CATALOG))
        self.assertIsNone(gm.judge_one(recipe, .55, BRIEF, CATALOG)[1])

    def test_judge_is_deterministic(self):
        with tempfile.TemporaryDirectory() as root:
            results = pathlib.Path(root) / "r.txt"
            results.write_text(json.dumps({"12": {"plain": .99}, "23": {"plain": 0}}))
            outputs = []
            for name in ("a", "b"):
                copy = shutil.copytree(self.folder, pathlib.Path(root) / name)
                outputs.append((quiet(["judge", str(results), "--out-dir", str(copy)]), files(copy)))
            self.assertEqual(outputs[0], outputs[1])

    def test_report_and_guards(self):
        self.assertEqual(101, len(quiet(["report", "--out-dir", self.folder]).splitlines()))
        for bad in (["design", "1", "--out-dir", self.folder], ["design", "2", "--out-dir", str(gm.SHIPPED)]):
            with self.assertRaises(SystemExit):
                quiet(bad)


if __name__ == "__main__":
    unittest.main()
