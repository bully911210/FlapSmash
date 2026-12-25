# Phones and tablets

The phone version is the same game with touch controls, bigger buttons and its own quality settings. Nothing in `Config/Android` reaches the PC game.

- Drag anywhere to pull the bird, let go to launch, tap to flap.
- Tap the glowing power icon, then tap the target. Tap the icon again to put the power away.
- The game pauses itself when a call comes in or you switch apps.

## Try it on a PC

`Tools/build_pc.sh` compiles the game into `Play/`. Start `Play/FlapSmash/Binaries/Win64/FlapSmash.exe -Touch` and the mouse becomes a finger. Add `-Notch=90` to see the room kept for a notch.

`Tools/phone_check.sh NAME 2400x1080 -Level=0 "-Plan=30,1,2,500,400" -Snap=1` lets the test player play with a made-up finger and saves pictures in `Saved/phone/NAME`. Add `-WildRun -Random=6` for a Wild Run.

## The app

`Tools/package.sh Android Shipping` makes the version players get, 172 MB on 25 December 2026 with the storybook art. Without `Shipping` it keeps the test tools and is bigger.

The phone app leaves out the Unreal plugins the game never uses, which saves about 39 MB. `FlapSmash.uproject` lists them as not for Android, so the editor and the PC game keep them. `python Tools/phone_plugins.py` writes that list. If the game starts to use a plugin, add its name to `USED` in that file and run it. After an Unreal update, package for Android, run it, then package again.

Google's emulator installs and starts the app on Android 16, but Unreal's graphics do not run there: with the real graphics card the emulator freezes, and with software graphics Unreal finds no usable Vulkan. Test on a real phone.

## Still to do on a real phone

- Check pictures, sound, level data and the shock ripple in a packaged Android build.
- Swipe home, back and notifications in the middle of a pull. The bird must not launch.
- Measure frame rate, memory, heat and download size on a mid-range phone.
- Turn the phone around: the notch must stay clear on both sides.
- Pick the permanent package name, sign the app and switch on App Bundles before any upload. `com.beakwreck.game` is the working name, and it can still change until the first upload.
- A Wild Run in progress is not saved, so it is lost if Android closes the paused game.
