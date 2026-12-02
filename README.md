# CozyRecomp

**A static recompilation of *Cozy Grove* (Nintendo Switch) for Android.** Not an emulator: the game's ARM64 code is
translated to C ahead of time and compiled for the phone; a runtime replaces the Switch's operating system (Horizon)
and its graphics API (NVN, drawn with Vulkan).

> [!IMPORTANT]
> **No game files are included, and none ever will be.** CozyRecomp needs your own legally obtained copy of
> *Cozy Grove* (Switch, base version 1.0.0, title `01003370136EA000`) and the `prod.keys` of your own console.
> Instructions on how to obtain them will **not** be provided. See [LEGAL.md](LEGAL.md).

![The camp, running on an AYN Thor](docs/screenshots/world-fullscreen.jpg)

## Status

Playable start to finish in the parts tested so far: new game, loading an existing save, camp, quests, menus, saving
(including "Return to Main Menu"), audio, touch overlay and controller.

| | |
|---|---|
| Device tested | AYN Thor (Snapdragon 8 Gen 2, Adreno 740, Android 13), Turnip driver |
| Performance | camp about 50 fps, fullscreen 1920x1080 |
| Loading | about 60 s from "Continue" to the world (guest CPU bound) |
| Controls | on-screen touch controls, controllers (Nintendo layout by printed label) |
| Not done | other devices untested, no macOS/Linux/Windows target for this game, no dual-screen panel yet |

## Time Flow (optional)

Cozy Grove moves on at the pace of the real calendar: one new day each real day. Time Flow, in the in-game menu
(Game tab), lets new days come sooner, so the camp, the spirits and the quests refresh more often. It adds whole days,
so the time of day, the light and the clock on screen stay real. Two settings, each optional and usable together:
"While playing" gives a new day after so many minutes of play, and "While away" gives one for every so many hours
the game was closed, added when you start it again. "Merge away days" can cap those, for example to one new day per
24 hours away. A small "Day N" badge can sit next to the clock, with the time left until the next new day while playing. Time Flow is off by default. It moves your save ahead
in time, and turning it off keeps the days already added, so that save will not move on normally on a Switch until
the real calendar catches up.

## How it works

- **Recompiler** (`tools/`, Python): reads the ExeFS modules (`main`, `subsdk0`, `sdk`), finds every function, resolves
  jump tables, and emits C. `tools/patches.py` holds the few code patches (each one checks the original instruction
  word first, so a different game build fails loudly).
- **Runtime** (`runtime/`, C): a small Horizon kernel, IPC services the game uses (file system, input, audio renderer,
  time, applet...), HLE of a few hot libc functions, and NVN on top of Vulkan (Maxwell shaders translated to GLSL at
  run time).
- **Android** (`android/`): the app, touch overlay, setup from your own files, Turnip through libadrenotools.

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains the pipeline (written for the project this one is based on).

## Building

You build it yourself, from your own game files, on your computer:

```
export JAVA_HOME=<jdk 21> ANDROID_HOME=<android sdk>
(cd android && ./gradlew assembleDebug)          # the app
bash tools/android/build_game.sh <folder with exefs/> --apk   # generates + compiles the game code, ~10 min cold
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

Then put your `.nsp` and `prod.keys` in one folder on the device (for example `Download/Cozy`) and pick it in the app.
The result contains code made from the game: **keep it to yourself, never share it.** Notes on the Android build:
[docs/BUILD-android.md](docs/BUILD-android.md) (inherited from the base project, partly Zelda-era).

## Credits

CozyRecomp is a fork of **[EoWRecomp](https://github.com/Nycolazs/EoWRecomp)**, which is built on
**[LAS Recomp](https://github.com/peiikai/LASRecomp)** by Peiikai and contributors (the recompiler, the Horizon
runtime, the NVN implementation, the Maxwell shader translator and the Vulkan renderer all started there) and on
**[LASRecomp-Android-Plus](https://github.com/Nycolazs/LASRecomp-Android-Plus)** (the Android layer). The Turnip driver
is built by the Mesa project (prebuilt packages by K11MCH1/AdrenoToolsDrivers). Full list of third-party components and
licenses: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Behaviour of the Switch OS and GPU was worked out with the help of [Switchbrew](https://switchbrew.org),
[envytools](https://github.com/envytools/envytools) and the instruction decoders of Ryujinx (MIT) as references.

This project is developed with AI assistance (Anthropic's Claude, through Claude Code), directed and tested by a human.

## License

CozyRecomp's own code is MIT licensed ([LICENSE](LICENSE), which keeps the upstream copyright notices). Third-party
components keep their own licenses. The license covers this repository's code only and grants nothing for the game.
