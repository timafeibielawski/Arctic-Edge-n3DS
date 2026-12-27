# Arctic Edge port: the whole game

The game's code is translated from the user's own copy; nothing of it belongs in Git (`game/`, `out/`).
Runtime: P3P3DS (GPLv3) at 1298406 plus `../speedtest/patches/p3p3ds-motorstorm.patch`; translator: PSPRecomp-MSAE (MIT).

## Files

| File | What it does |
|---|---|
| `motorstorm*.cpp/.hpp` | System calls, saves and music (Atrac) this game needs on top of the runtime |
| `n3ds_main.cpp` | 3DS program: game on core 0, graphics, files and sound on core 2 |
| `fault.*` | Catches memory accesses outside RAM that the fast game code no longer checks |
| `pc_main.cpp` | Same game on the PC, for tests (`--input`, `--frames`, `--wav`, `--ms0`) |
| `steps.hpp`, `autopilot.hpp` | Scripted input and a simple driver that follows the rivals |
| `steps/races`, `steps/modes`, `steps/x` | Scripts for every track, mode and menu, written by `cia/mkrace.py` |
| `chain.sh`, `compile.sh`, `build3ds.sh` | Recordings -> game code -> objects -> CIA |

Build in a path without spaces.

## On the console

1. Put your own `.iso` in `sdmc:/arctic-edge/`. Sound needs `sdmc:/3ds/dspfirm.cdc`.
2. Install the CIA, start it. If the launcher left a 64 MB limit behind, the program raises it to 124 MB itself, before its heaps are made (works in Azahar, not yet proven on a console).
3. Buttons: A = cross, B = circle, Y = square, X = triangle. START+SELECT quits.
   Saves are in `sdmc:/arctic-edge/ms0`, the log in `log.txt`, a crash report in `crash.txt`.

## Test results (26 December 2026)

PC build, each run recorded with `arctic-prof.exe`:

- 12 tracks x forward, reverse, Time Ticker: 36 of 36 load and run, no hang, no interpreter fallback, all reached the
  finish (6 long ones only when repeated with a longer time limit).
- Time Attack on 3 tracks, Festival race with results, photo mode, restart, quit, second start with a saved
  profile, garage, options, multiplayer without a network.
- Rivals of all 8 classes; as the player's vehicle bike, buggy and truck, the ones a new profile has.

3DS build in Azahar (it does not show cache misses, so the console is slower): Wolfpack Mountain, Gold Rush and
Vertigo at 28-30 fps with the right picture. No sound there.

First console run: menus at 30 fps, then a freeze on every vehicle selection, in the first frame with the bike. Cause not
found yet. The second build runs the first draw of each kind on its own; if the GPU stops it shows the draw, writes it to
`skip.txt` and leaves it out from the next start on (`set_watch`). If nothing moves for 20 s it shows the state of all threads.
`test-hang.txt` with a kind (see `[KIND]` in log.txt when `test.txt` is set) pretends such a stop.

Not tested: races on the console, winning (rewards, unlocked vehicles and events), multiplayer, sound on the 3DS.

## Picture problems found and fixed

- 2D draws with a depth just below 0 vanished on the PICA: the half-size copy of the picture stayed black.
- The game measures its exposure from that copy with the CPU. The GPU now hands it the 24 or so pixels it reads
  (`set_sampled_target`), otherwise everything is twice too bright.
- Sun glare: the game counts visible pixels in a 17x17 block (`read_stencil_block`).

## Missing

Movies (16 PMF files in `FE.PAK`: logos, intro, Festival clips) are skipped.

## Icon

`icon/icon.ps1 <folder> <ICON0.PNG>` makes it from `PSP_GAME/ICON0.PNG` of the user's own game image. The results hold game
artwork: they are not kept here and must not be committed or shared.

## Vehicle selection freeze (passes in version 4, cause not proven)

The real GPU stopped there while Azahar did not. Indexed models are now unrolled into plain triangles (`draw_raw`); a New 3DS
got past it on 2026-12-26, but with a very low frame rate: perhaps in the mode that checks every draw (`skip.txt` holds `00000000`,
which stayed until the next build), and then the fix is not proven.

## Speed (version 5)

The user found races on the console far too slow in version 4. Causes and changes, measured in Azahar (Wolfpack race, 804 MHz):

- The game streams its drawing list in pieces (`sceGeListUpdateStallAddr`); each piece waited for the graphics core to finish, so
  the two cores took turns. Now the pieces are queued (`GeManager::update_stall`): waiting 25 % -> 2 %.
- Sound mixing and music decoding run ahead on core 1, else core 2 (`SasState::mix_ahead`, `decode_ahead`). Same sound sample for
  sample, 1024 samples (23 ms) later: `SOUNDWORKER=1` on the PC build, `tools2/wavcmp.py`.
- The check of each new kind of draw only runs after a freeze.

Game core busy 63 % -> about 35 %. Every two seconds the bottom screen shows idle, graphics, waited and sound. The graphics core
is now the limit in heavy scenes (Gold Rush 53 %). Profile: build with `-DSAMPLE` and marked game code, see `tools2/samp.py`.
The PC build does not notice changed headers: delete `pc/b/core.dir/Release/*.obj` after changing one.

### Version 6: nothing waits in turn any more

Version 5 was still too slow on the console. Two more waits, both hidden by the emulator's fast GPU and cores:

- **Graphics core and GPU took turns.** Building a frame (17 ms) began only after the GPU had drawn the last one (21 ms). Now
  `set_pipeline` and `set_split` overlap them. The command buffer grew to 1 MB. The checks after a freeze still go one at a time.
- **The game waited for its drawing** in `sceGeDrawSync`, then ran game logic while the graphics core had nothing to do. In races
  (`GeManager::sync_at_enqueue`) the wait now happens when the next list is handed over. Checked by hashing everything a frame
  reads and hashing it again at that moment: Gold Rush driving 94,703 pieces, Gold Rush flight 57,040, Chasm start 197,242;
  only two texture offsets (0x09155118, 0x091551D8) change. Repeat with `tools2/rw.py <from> <to>` on a copy of the sources.

Expected frame time is now the slowest of game, graphics core and GPU instead of their sum. Gold Rush makes about 1,450 draws a
frame (60 % of them 12 vertices or fewer) and keeps the graphics core busiest. No single step of a draw dominates.
`test-serial.txt` on the SD card brings the old wait back: with any text the game's wait, with `1` and `test.txt` the GPU's too.

### Version 7: shown at once, and tested at the console's speed

Version 6 was still too slow on the console and had no music. The emulator tests ran Azahar at 300 % (804 MHz), which ignores
cache misses and stalls. `cia/slow.sh 110 <steps> "<test.txt>" <seconds>` runs it at 110 % instead, roughly the console's
speed (75 for worse), and puts the user's settings back. `cia/gdb.sh`, `tools2/gdbsamp.py` and `tools2/pcs.py` sample all
threads through Azahar's debugger port. Sound in Azahar needs any file at `sdmc:/3ds/dspfirm.cdc`; an empty one will do.

- **Finished pictures were thrown away.** They were shown only when the game waited for a vblank, and a late game skips that
  wait. A little too slow became a slide show (2-4 fps at 60 %, up to 16,000 draws per picture shown). Now
  `sceDisplaySetFrameBuf` shows them (`DisplayState::on_flip`).
- **Music lost its turns.** After a slow frame the game's clock jumped by the whole delay at once, which ended the music
  thread's 10 ms naps only once per frame. Now the clock goes from one wait's end to the next (`time_target_`).
- Small models with the same state are put into one draw (`join_quads`): leaves and flakes, each with its own matrix, and
  pieces of one model in the same place.
- Known palettes are recognised by eight words, all of them every 16th time. Textures are fully checked every 64th frame,
  converted eight texels at a time, and 14 MB of them are kept instead of 12.
- Uniforms, draws and list addresses are written without the library's detours; a new material no longer resends the lights.
- File reads come before the graphics on core 2.
- The bottom screen says so if the console lacks `dspfirm.cdc`, and how to make it.

| At 110 % | Before | Version 7 |
|---|---|---|
| Gold Rush, opening flight | 17-18 fps (v6) | 20-30 fps |
| Gold Rush, driving | not measured | 27-30 fps |
| Wolfpack, opening flight (3,000 draws a frame) | 10-19 fps (without the first two) | 19-25 fps |
| Wolfpack flight, music decoded | about a third | 80-90 % |

At 75 %, Gold Rush keeps 15-25 fps with music.
