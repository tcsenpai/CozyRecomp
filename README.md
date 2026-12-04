# CozyRecomp

**Play *Cozy Grove* (Nintendo Switch) natively on an Android handheld or phone, from your own copy of the game.**

![The camp, running on an AYN Thor](docs/screenshots/world-fullscreen.jpg)

> [!IMPORTANT]
> **This repository contains no game files, and it never will.** You need your own legally obtained copy of
> *Cozy Grove* for Switch (base version 1.0.0) and the `prod.keys` of your own console. We don't help with getting
> either. More in [LEGAL.md](LEGAL.md).

## What is this?

CozyRecomp is **not an emulator**. An emulator pretends to be a Switch and runs the game's code while the game plays.
CozyRecomp does the translation ahead of time: a tool reads the game's program from *your* copy, turns it into
ordinary C code, and compiles that for your phone. A small runtime replaces what the Switch's system and graphics chip
would have done (files, input, sound, time, and the Vulkan drawing). The result is the game running as a normal Android
app, with no emulation layer in the middle.

It is a fan project, made for fun and learning. It started from other open-source projects (see [Credits](#credits)).

## What works today

Tested on one device, the **AYN Thor** (Snapdragon 8 Gen 2, Android 13). Other phones are untested.

| | |
|---|---|
| Playing | New game, loading an existing save, camp, quests, menus, saving (including "Return to Main Menu") |
| Picture | Full 1920x1080 on the Thor, no black bars |
| Speed | About 50 to 58 frames per second in the camp |
| Loading | About one minute from "Continue" to the world (this is the slowest part and it is the game's own work on the CPU) |
| Controls | On-screen touch controls, or a controller with the Nintendo button layout (A, B, X, Y by the printed label) |
| Sound | Works. If it feels quiet, raise `volume` in the settings file (see below) |

Known limits: only the Thor has been tested, and loading is slower than on a real Switch. In busy places the camp runs
just under 60 frames per second, so a few frames stay on screen for two refreshes instead of one.

## What you need

- A computer with Linux or macOS (to build the app once), Java 21, and the Android SDK with NDK 27.2.
- An Android device with Vulkan 1.3 (Android 11 or newer), ideally a Snapdragon 8 Gen 2 or similar. Adreno GPUs run on
  the bundled Turnip driver.
- Your own copy of the game (`.nsp` or `.xci`, base version 1.0.0, title `01003370136EA000`) and your `prod.keys`.

There is **no download** of a ready-made APK: the game code made from your copy is derived from the game, so it can't be
shared. Everyone builds their own. It takes a while the first time, but you only do it once.

## How to get it running

1. **Get the code and the tools.** Clone this repository and set up the recompiler's Python as described in
   [docs/BUILD-macos.md](docs/BUILD-macos.md) (macOS) or [docs/linux.md](docs/linux.md) (Linux).
2. **Build the app** (about 15 minutes the first time, for the libraries it needs):
   ```
   tools/android/build_deps.sh
   (cd android && ./gradlew assembleDebug)
   ```
3. **Build the game code from your copy** and pack a personal APK. Point it at the folder that holds your game's
   `exefs/` (the files extracted from your own copy):
   ```
   tools/android/build_game.sh <folder with exefs/> --apk
   ```
   This takes several minutes. The APK ends up in `android/app/build/outputs/apk/debug/app-debug.apk`.
4. **Install it** (`adb install -r app-debug.apk`) and **keep it to yourself**: it contains code made from the game.
5. **Put your game on the phone.** Copy your `.nsp` and your `prod.keys` into one folder, for example `Download/Cozy`.
6. **Open the app**, choose **Game files folder**, pick that folder, then **Set up game files**. The keys are copied
   into the app; the game package stays where it is and is read from there.
7. **Press Play.**

More detail, and what each step does, in [docs/BUILD-android.md](docs/BUILD-android.md). That page was written for
the project this one grew out of, so a few names and screenshots in it refer to another game; the steps are the same.

## Using it

- **Menu:** the button at the top centre of the screen (or Android's Back) opens the settings.
- **Controls:** the on-screen buttons hide while a controller is in use and come back when you touch the screen.
- **Where things live:** `Android/data/com.cozyrecomp.android/files/` on the device. Saves are in `save/`, the log in
  `eowrecomp.log`, and the settings file is `eowrecomp.ini` in the same place.
- **Frame rate limit** (Video tab, or `fps_cap` in `eowrecomp.ini`): **Off** (the default) lets the game run as fast as
  it can. **60** never draws more than one picture per screen refresh: the same smoothness, with less heat and battery
  where the game could go faster (the title screen runs at over 400 frames per second without it). **30** shows every
  picture for exactly two refreshes: the steadiest motion when the game can't hold 60, and the least battery. With
  "Internal resolution: Dynamic", 30 also lets the picture stay sharper, because each frame has twice the time.
- **Louder sound:** set `volume = 1.5` (up to 2.0) in `eowrecomp.ini`. Higher values can distort loud sounds.
- **Bringing a save from another emulator:** copy the save file to `files/import/cozygrove` before the first launch.
  Always keep a backup of your save before trying anything new.

## Time Flow

*Cozy Grove* is built around "come back tomorrow": resources grow back, spirits ask for new things, and the story
moves one day at a time. **Time Flow** is an optional feature that lets days pass faster so you can play more in the
same sitting. It is off by default.

- Two settings, each optional and usable together: **While playing** gives a new day after so many minutes of play, and
  **While away** gives one for every so many hours the game is closed (added when you start it again; closed time
  adds up over several closes). **Merge away days** caps those, for example to one new day per 24 hours away, or at
  most one however long you were gone. When a day comes you get the game's usual "new day" scene and the camp refreshes.
- Every new day, whatever brought it (either setting, "New day now" or a real midnight), starts both counts again from
  zero, so a new day never comes right after another.
- The clock and the lighting stay on real time, and so does the calendar (holidays and seasons follow the real date).
  Only the things that run on game days move ahead.
- A small "Day N" badge next to the game's clock (with the play time left, a clock, and the closed time left, a moon,
  until the next new day) and a "Time Flow" page in the settings show what is going on. A
  "New day now" button skips ahead once when you want.
- **One thing to know:** the days it adds are written into your save. Turning Time Flow off keeps them, it does not
  take them back. A save that is far ahead of the real calendar will wait for the real date to catch up if you open
  it on a real Switch. Back up your save first.

## Questions

**Is this legal?** The code in this repository is ours and is MIT-licensed. It contains nothing from the game. What
you do with your own copy is your responsibility; see [LEGAL.md](LEGAL.md).

**Why is there no APK to download?** Because the APK has to contain the game's code, and sharing that would be
sharing the game. Building it yourself keeps everything on your side.

**Will it run on my phone?** It was only tested on an AYN Thor. A recent Snapdragon with Vulkan 1.3 is the best bet.
Other GPUs may need fixes; bug reports are welcome (without game files, please).

**Can it run on a PC?** Not for this game: this project only targets Android.

**Can I bring my save from Eden, Ryujinx or a real Switch?** A save from Eden worked for us. Others haven't been
tried. Keep a backup.

## Under the hood

Short version of how it is put together (the longer one is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)):

- **`tools/`**: the recompiler (Python). It reads the game's program, finds every function, and writes C. A few code
  patches live in `tools/patches.py`, each one checking the original instruction first so a different game version
  fails loudly instead of misbehaving.
- **`runtime/`**: the part that replaces the Switch: a small kernel, the system services the game uses (files, input,
  audio, time, the applet), a few hand-tuned replacements for hot library functions, and the graphics layer that turns
  the Switch's GPU commands into Vulkan.
- **`android/`**: the app, the touch controls and the setup screen.

Third-party licenses are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Contributing: [CONTRIBUTING.md](CONTRIBUTING.md)
(the one hard rule: no files that belong to Nintendo or the game's makers, ever).

## Credits

CozyRecomp is a fork of **[EoWRecomp](https://github.com/Nycolazs/EoWRecomp)**, which is built on
**[LAS Recomp](https://github.com/peiikai/LASRecomp)** by Peiikai and contributors. The recompiler, the Horizon runtime,
the graphics layer and the Vulkan renderer all started there. The Android layer comes from
**[LASRecomp-Android-Plus](https://github.com/Nycolazs/LASRecomp-Android-Plus)**. The Turnip graphics driver is built by
the Mesa project (prebuilt packages by K11MCH1). The behaviour of the Switch's system and GPU was worked out with
[Switchbrew](https://switchbrew.org), [envytools](https://github.com/envytools/envytools) and, as references, other
open-source emulators.

This project is developed with AI assistance (Anthropic's Claude, through Claude Code), directed and tested by a human.

## License

The code in this repository is MIT licensed ([LICENSE](LICENSE), which keeps the original authors' notices). Third-party
components keep their own licenses. The license covers this repository's code only and grants nothing for the game.
