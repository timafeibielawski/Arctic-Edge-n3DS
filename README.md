# Arctic Edge n3DS (test)

An experiment: can *MotorStorm: Arctic Edge* (PSP, US version UCUS-98743) run natively on a **New Nintendo 3DS**?
It is a test, not a finished port, and work on it has stopped.

## How it works

The game's PSP code is translated ahead of time into C++ (static recompilation) and built for the 3DS together with a
runtime that replaces the PSP's system, graphics and sound. It is not an emulator.

- `port/`: the whole game: 3DS and PC front ends, game-specific fixes, music, test tools, notes
- `speedtest/`: the speed tests that came first, and the patch for the runtime (P3P3DS commit 1298406)

## Result

- It boots, and menus, races and saving work. All 12 tracks were run on the PC test build, some races in the Azahar emulator.
- On a real New 3DS the menus ran at 30 fps, but races were too slow and had no music (version 6).
- Version 7 tries to fix both. In Azahar, slowed to roughly the console's speed, Gold Rush drove at 27-30 fps with music.
  **It has not been confirmed on a console.**

**Why it is so hard:** in the speed tests, game code took 21-26 ms and the GPU about 21 ms of the 33 ms a frame may take
at 30 fps. Every core has to work at the same time, and heavy scenes with thousands of small draws still do not fit.

Missing: movies, multiplayer, 3DS button icons and use of the bottom screen.

## No game files

Everything written for this port is here. The CIA and the generated code are not: they are the game's own program, translated
by a tool, so they still belong to its owner. `BUILDING.md` explains how to make them from your own copy.

## Credits and license

Built on [PSPRecomp-MSAE](https://github.com/coole42-pixel/PSPRecomp-MSAE) (MIT) and
[P3P3DS](https://github.com/endercodezz/P3P3DS) (GPLv3). Licensed under the GPLv3, see `LICENSE`.

Not affiliated with or endorsed by Sony or Nintendo. MotorStorm is a trademark of its owner.
