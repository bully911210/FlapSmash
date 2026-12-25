# Phones and tablets

The phone version is the same game with touch controls, bigger buttons and its own quality settings. Nothing in `Config/Android` reaches the PC game.

- Drag anywhere to pull the bird, let go to launch, tap to flap.
- Tap the glowing power icon, then tap the target. Tap the icon again to put the power away.
- The game pauses itself when a call comes in or you switch apps.

## Try it on a PC

`Tools/build_pc.sh` compiles the game into `Play/`. Start `Play/FlapSmash/Binaries/Win64/FlapSmash.exe -Touch` and the mouse becomes a finger. Add `-Notch=90` to see the room kept for a notch.

`Tools/phone_check.sh NAME 2400x1080 -Level=0 "-Plan=30,1,2,500,400" -Snap=1` lets the test player play with a made-up finger and saves pictures in `Saved/phone/NAME`. Add `-WildRun -Random=6` for a Wild Run.

## Still to do on a real phone

- Check pictures, sound, level data and the shock ripple in a packaged Android build.
- Swipe home, back and notifications in the middle of a pull. The bird must not launch.
- Measure frame rate, memory, heat and download size on a mid-range phone.
- Turn the phone around: the notch must stay clear on both sides.
- Pick the permanent package name, sign the app and switch on App Bundles before any upload. `com.example.flapsmashtest` is only a placeholder.
- A Wild Run in progress is not saved, so it is lost if Android closes the paused game.
