# Legal notes

CozyRecomp is an independent, non-commercial fan project. This file says what it is, what it is not, and what you are
responsible for. It is not legal advice.

## Affiliation and trademarks

CozyRecomp is **not affiliated with, endorsed by or sponsored by** Spry Fox LLC, the developers and publishers of
*Cozy Grove*, or by Nintendo Co., Ltd. *Cozy Grove* is a trademark of its owners; *Nintendo Switch* is a trademark of
Nintendo. All other names belong to their owners and are used only to say what this software works with.

## What this repository contains, and does not

- **Contains:** original source code (a recompiler, a runtime that reimplements parts of the Switch's system software
  and graphics API, an Android app), build scripts and documentation, under the MIT license plus the third-party
  licenses in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- **Does not contain, now or ever:** game executables, assets, textures, audio, text, fonts, extracted or generated
  code, save files, encryption keys, firmware or any other file owned by Nintendo, Spry Fox or other rights holders.
  Pull requests and issues that include such files are rejected and removed (see [CONTRIBUTING.md](CONTRIBUTING.md)).
- Screenshots in `docs/screenshots/` are captures of the running program, shown to document progress.

## What you must provide

- **Your own legally obtained copy of the game** (and of the console keys needed to read it). This project does not
  help you obtain either and will not answer questions about it.
- The code the app generates from your copy (the game library, `libcozygame.so`, and anything under `out/` or
  `generated/`) is derived from the game. **It stays on your device. Do not share, upload or distribute it**, or APKs
  that contain it.

## Your responsibility

Laws on reverse engineering, interoperability, copyright and the circumvention of technical protection measures vary by
country. Using this software with game files you do not own, or distributing anything derived from the game, may be
illegal where you live. You are responsible for how you use it. The software is provided "as is", without warranty (see
the MIT license).

## Clean-room approach

The code here was written from public documentation (Switchbrew, envytools, vendor specifications), observation of the
running game and inspection of the user's own copy, with other open-source projects used as references for behaviour
(see the credits in [README.md](README.md)). Where code from a GPL-licensed project is ever copied, it must be marked
in the source and its license applied; none is known to be included today.

## Rights-holder contact

If you are a rights holder and believe something here infringes your rights, open an issue or contact the maintainers
through the repository; it will be looked at promptly and removed if it is not ours to publish.
