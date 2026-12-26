# Story scenes

Every level opens with a short animated scene. `Content/Data/Scenes/7.json` plays before level 7, `7-end.json` after it is won. A missing file means no scene. `ACutscene` (Source/FlapSmash/Cutscene.cpp) acts them out with the game's own sprites, sounds and effects on the level's own painted set, with the level's pieces hidden.

```
python3 Tools/check_scenes.py 7 9-12            # finds mistakes: run it after every change
python3 Tools/preview_scene.py 7 --sheet a.jpg  # draws the scene without Unreal, one frame every 0.75 s: LOOK at it
Beakwreck.exe -AutoPlay -Stories=7 -Snap=0.5    # plays it in the game and saves pictures
```

`Content/Data/Scenes/1.json` is the model to copy.

## The story

The idea behind each scene is in [STORY.md](STORY.md).

**Every golden egg holds one sunrise.** The King of the Grumblins hates mornings. He steals all the eggs so that he can sleep in for ever. A small orange bird with goggles, who loves mornings, goes after him with a slingshot and wins the sunrises back.

- **The bird** (`bird`): brave, stubborn, small. Acts more than it talks. Never named.
- **The king** (`king`): vain, sleepy, loud, never truly evil. It is ONE king all the way. He escapes each chapter and comes back with a new silly title and hat. He is always tired: he yawns, he wants his pillow, he is woken up at bad moments.
- **The grumblins** (`grumblin`): his bored, bungling helpers. They laugh too early.
- **Nib** (`grumblin`, `high` 165, `hue` -45, id `nib`): the smallest grumblin, green, clumsy. Secretly likes mornings. Levels 1 to 15: on the king's side, always gets it wrong. 16 to 50: curious about the bird, helps by "accident". 51 to 95: helps on purpose, in secret, and is nearly caught. 96 on: stands openly with the bird. Every other grumblin keeps its own colour.

The tone is a warm picture book with slapstick: big poses, clear surprises, a joke at the end. Nobody is hurt, insulted or frightening.

## A scene file

Distances are game units. `x` 0 is the middle of the stage and `z` 0 is the ground, where feet stand. `at` and `secs` are seconds.

```json
{
	"secs": 8.2,
	"actors": [ {"id": "bird", "look": "bird", "x": -600} ],
	"cues":   [ {"at": 0, "act": "cam", "x": 0, "z": 260, "wide": 1300} ]
}
```

**Actors:** `id`, `look` (`bird`, `grumblin`, `king` or any sprite), `x`, `z`, `high`, `face` (`left` or `right`), `pose`, `hat`, `hue`, `turn`, `depth` (above 0 stands further back, below 0 is a dark shape near the camera; these must not speak), `layer`, `bHidden`.
Usual heights: bird 190, grumblin 230, king 400, egg 100, slingshot 420, block 150, beam 45, barrel 150, portal 420, others 260.
Poses: bird `body blink pulled fly hurt win`; grumblin `"" laugh scared hurt fall blink`; king `"" laugh roar hurt scared leap`. (`pulled` on the bird is its determined face.)
Hats: `hat_crown hat_wizard hat_pirate hat_viking hat_tophat hat_aviator helmet`. The king's painting already has a crown: a hat sits over it.
Props: `balloon barrel chest egg feather_ember pad portal ring slingshot star`, and `beam_ block_ pillar_ deco1_ deco2_` plus `meadow frost foundry cosmos`. Read Content/Data/Sprites.json for all names.

**Cues:** every one has `at` and `act`, most have `who`.

| act | what it does |
|---|---|
| `cam` | `x z wide`, `secs` 0 is a cut, more is a smooth move. With `who` it follows them and `x z` are offsets. |
| `say` | `text`, `secs`, `pitch` (Nib 1.4, bird 1.1, grumblin 1, king 0.8), `power` volume |
| `voice` on a `say` or a `title` | plays a recorded line in place of the cry, such as `voice_40end_2` |
| `go` | `how`: `walk run back fly hop slide fall throw`; `x z secs`, `up` is the arc height |
| `do` | `how`: `jump nod shake shiver laugh sleep sad puff spin look flap float roll stomp`; `secs power` |
| `pose` `face` `hat` | `how`; `face` can look at someone with `to` |
| `turn` `size` `fade` | `power` is the goal (degrees, scale, 0 to 1), `secs` |
| `squash` | a quick squeeze, `power` |
| `give` | `who` is carried by `to` at grip `x z`, until it `go`es somewhere |
| `glow` `trail` | `power color`; trail `how`: `star glow feather smoke shard flame dot`, empty stops it |
| `fx` | `how`: `boom puff sparkle feathers impact shatter ring confetti`, at `who` plus `x z`, or at a place |
| `sound` | `how`: `boom card click cry flap hole ice launch lose metal nova power reward ring roar split stone stretch win wood yelp zap`, `power` volume, `pitch` |
| `shake` `flash` | `power` |
| `veil` | tints the whole picture: `color`, `power` 0 to 1, `secs` |
| `title` | `text`, small line in `to`, `secs` |

The font has only A to Z, 0 to 9 and `! ? + '`. No comma, full stop or dash.

## Directing rules

1. **One idea per scene, in three beats:** a wish, a surprise, a joke. Someone wants something, it goes wrong, someone reacts. The reaction is the best shot, so give it its own close-up and at least half a second of quiet.
2. **Show, then tell.** Each scene must make sense with the sound off and the words covered. At most 3 lines in a short scene and 6 in a long one, each at most 6 words. Leave a line up for 1 second plus 0.12 per letter, 1.2 to 2.8 in all. One line at a time.
3. **Cut like a film.** A short scene has at least 3 shots, a long one 6 or more. Change the size clearly between shots. Close on the bird or a grumblin: `wide` 600 to 800. King close: 800 to 1000. Two characters: 1000 to 1400. Whole stage: 1500 to 2100. The picture is about half as high as it is wide, and the top fifth is needed for speech. A character's head must never leave the frame by accident: king `z` about 260 to 300, small ones 130 to 200.
4. **Nobody stands still.** Everyone in frame has a `do`, a `go` or a change of pose at least every 2 seconds. Before a big move, do the opposite first (lean back, crouch, `squash`). After it, settle.
5. **Every hit has five things:** pose change, `fx`, `sound`, `shake`, and a reaction from someone else.
6. **Fill the picture.** Foreground: one dark shape at `depth` about -900, `z` about -330, at the edge. Middle: the actors and one or two props. Back: a pillar or deco at `depth` 200 to 400. Props of the level's own world only. Don't let a prop cover a face.
7. **Light it.** Every scene has a `veil` colour that fits its mood, 0.1 to 0.4. Dark scenes keep faces readable.
8. **Teach the level.** The thing the level is about (pad, wind, barrel, portal, moving gate) is seen working, or failing in a funny way, before the player needs it.
9. **End on the slingshot or on the bird leaving to the right,** mostly. The level starts next. Vary it: never end three scenes in a row the same way.
10. **Don't repeat.** No two scenes share the same opening shot, joke and ending. Vary who opens the scene, where the camera starts, the size of the first shot, and whether anybody talks at all. About one scene in five has no words.

Never use interface pictures (`panel`, `button`) as props.

Lengths: chapter openers 14 to 20 s, king levels 14 to 20 s, the others 6 to 9 s, `-end` scenes of kings 8 to 12 s. `100-end` about 40 s.

Things worth knowing: a hop into the slingshot needs `fly`, because `hop` lands in a dust cloud that hides the bird. Two `go` cues for one actor at the same `at` drop the first. Keep a nearly black picture under 2 seconds. No other grumblin is green (`hue` 25 to 50 is pink, 150 is blue). a bird sitting in the slingshot (420 high, at `z` 0) has `z` 268. A character needs `bHidden` and `fade` to appear from nothing. The king runs badly and hops well (`up` 300). The pictures of the king and grumblins already hold a golden egg, so only add an `egg` when it leaves their hands. To show wind, send feathers, small `deco` pieces or a `trail` of `dot` upwards or downwards. There is no gate sprite: build one from two `pillar_` pieces, or show it with `block_` pieces that move.

## Spoken lines

The kings and the chapter openings are spoken: 254 lines in 60 scenes, made with ElevenLabs `eleven_v4`. The other scenes use the game's own cries.

- A recording is `Art/raw/audio/voice_<scene>_<line>_0.mp3`, one take, without the dash of an ending (`voice_5end_1`). `Tools/build_art.py` levels it and `Tools/import_assets.py` brings it into Unreal.
- The king is LysucvtFmzi1NVAE0rKp, the bird fjgAVa6FpNYGo4UpjqML, Nib o7bn7T3k6h58H9hn9j3y, the grumblins zauh4pbY6h1ZRErsRiAJ and m2FyY53BxwLLDu7VNDFb, the storyteller jToELStcsaVvWElEPTZn.
- New words need a new recording. Without one, take `voice` off the cue and the cry comes back.
- Give a line at least as many `secs` as its recording lasts. Skipping a scene ends the line being said. While somebody speaks, the music and all other sounds are lowered, so a typical line is 13 dB louder than the rest.
