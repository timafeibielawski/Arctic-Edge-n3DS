# Speed test

Replays 10 recorded race frames of the game's own code on a New 3DS and times them.
System calls are not run; their recorded results are applied with the clock stopped.
The built `.3dsx` files contain game code: never share or commit them.

- `main.cpp`: the 3DS app. `cc3ds.sh`, `link.sh`: build it. `emu.sh`: run it in Azahar.
- `race.sh`: records the frames on Windows. `pack.py`: converts the recording.
- `vt/`: tests for the fast vector operations (`build.sh`) and the slow memory path (`slow.sh`).
- `patches/msae-recorder.patch`, `replay_recorder.hpp` (goes in `src/`): PSPRecomp-MSAE at `beb4ee3`.
- `patches/p3p3ds-motorstorm.patch`: P3P3DS at `1298406`. Apply with `git apply --ignore-whitespace`.
  Adds scratchpad memory, `ll`/`sc`, `vi2us`/`vi2s`, a Visual Studio build fix, fast vector
  operations, guest memory at its original PSP address and the graphics changes below.

The scripts expect the clones in `ref/msae` and `ref/p3p`, in a path without spaces.

## Build

    G=gen bash cc3ds.sh obj 24 -O2 -fno-schedule-insns -fno-schedule-insns2
    FIXED=1 FINAL=1 bash link.sh fast obj

`FIXED=1` is required: `cc3ds.sh` compiles for guest memory at a fixed address. Without
`FINAL=1` the app skips its clock check, which takes over a minute in Azahar.
`"-DPASSES=1"` as a third argument runs the frames once.

## Results

Azahar at 804 MHz. It ignores cache misses and stalls, so a console will be slower.

| Game code | ms per frame |
|---|---|
| Before | 29.2 |
| Fast vector operations | 14.4 |
| Guest memory at its PSP address | 10.9 |

After changing the recompiler, a one-pass run must still log `hash 5A122072`,
763/763 calls and 84 differences. The hash covers every register at every call and
all 32 MB of memory at the end.

## Graphics test (`gfx/`)

Draws the same 10 frames on the PICA200: recorded display lists, the game's memory and
video memory, through P3P3DS's list processor and `GpuRenderer`.

1. `link.sh` with `"-DGEDUMP"` makes the game code app write the captures to the SD card;
   `gfx/mkromfs.py` packs them. A packed copy is in `out/speedtest/gfx-romfs`.
2. `bash gfx/build.sh gfx` builds the app, `bash emu.sh gfx 60` runs it.
3. `cmp.py out.png 0 9` compares its pictures with the original's (`out/speedtest/gfx-ref`).

`build.sh` links the runtime objects `link.sh` leaves in `st/rtf`.

`gecap/` runs the captures through the software renderer on Windows. After changing the list
processor its output must not change.

What the renderer needed for this game:

- The scene is drawn at 512x296 and shrunk in place to 480x272. It is now drawn at the final
  size and the shrink skipped.
- Fog, doubled source alpha (the full-screen brightening), stencil shadows, line strips, mipmaps.
- Vertices are copied in the PSP's own format and strips drawn as strips; only registers whose
  value changed update the GPU state.

| Graphics, Azahar at 804 MHz | CPU ms per frame | Mean difference (0-255) |
|---|---|---|
| P3P3DS as it was | 92 | 42 |
| Scale, fog, blending, bigger texture cache | 40 | 14 |
| PSP vertex format, change tracking, mipmaps | 15.9 | 13 |

Azahar does not time the GPU. On a console the `RESULT` line shows it.

## CIA files (`cia/`)

`cia/pack.sh` packs a built `.elf` with makerom 0.19.0 (3DSGuy/Project_CTR). `app.rsf` asks for
804 MHz, L2 cache and 124 MB. Do not pass `-desc`: its templates silently drop those settings.
`flags.py file.cxi` shows them. Build the graphics test with `-DFINAL=1` for its clock check.

Title IDs: `000400000FF3A100` (graphics), `000400000FF3A200` (game code). Results are written to
`sdmc:/arctic-speedtest-ciagfx.txt` and `sdmc:/arctic-speedtest-fast.txt`.

### First console run (26 December 2026)

- Graphics test froze the console. Likely cause: 8 of the 19 vertex types used by the recorded race
  have padding after the last attribute. The PICA can freeze when the stride is larger than the
  attributes (3dbrew, GPU/Pitfalls); Azahar accepts it. The padding is now read as part of the last
  attribute, and NaN/infinite uniforms are replaced by 0. The first frame now runs one draw at a
  time and names the draw if the GPU stops. Not yet confirmed on a console.
- Game code test stopped with `std::bad_alloc`. A 64 MB build gives the same error in Azahar: the
  test needs 17 MB besides the game's 32 MB, and 64 MB leaves 6.5 MB. `SystemMode: 96MB` is now the
  fallback should `SystemModeExt: 124MB` not apply. Why the console would give 64 MB is not known.

### Second console run (26 December 2026)

- Graphics: works, picture matches the reference by eye. **CPU 32.5 ms, GPU 20.8 ms per frame**
  (30 frames, no waiting for the GPU). Azahar said 16.2 ms CPU, so the console is 2.0x slower.
- Game code: no result yet. 804 MHz + L2 was on, but the console gave 64 MB although the CIA asks
  for 124 MB with a 96 MB fallback. Other projects see the same and get 124 MB back after a full power-off;
  the cause is unknown (github.com/tinaut1986/legend-of-doom-3ds/issues/27).
- The full game needs the 124 MB, so it must check for it at start and say what to do.

### Third console run (26 December 2026)

- After a full power-off the console gave the full 124 MB.
- Game code: **30.1 ms per frame** (three runs: 30.2, 30.1, 30.1), 763/763 calls and the same 84 differences
  as Azahar. Azahar said 10.9 ms, so the console is 2.8x slower; probably cache misses, not yet measured.
- With graphics (32.5 ms) that is about 63 ms on one core, 16 fps. Split over two cores the slower
  half is 32.5 ms, about 30 fps with nothing left for sound, system calls and shared-cache slowdown.

## Test 2: one program for both halves (`all/`)

`all/build.sh <name> <objects> hot` links game code, graphics and `fastmem.s`; needs the scratch layout of
the other scripts. Results: `sdmc:/arctic-test.txt`, title ID `000400000FF3A300`. Changes since the first console run:

- `cold.py` marks blocks and functions the recorded race never ran as cold; `hot.ld` puts the rest together.
  Only 10 frames were recorded, so the profile must be widened once the game runs.
- `fastmem.s` replaces newlib's word-by-word `memcpy`. Vertices are copied and adjusted in blocks of 64.
- Known textures are checked by 16 words, and in full every 16th frame. A small change to a texture
  can therefore show up to 15 frames late.
- Azahar: graphics 16.2 -> 12.0 ms with the same picture difference; game code unchanged at 10.9 ms, same hash.
- `bench.hpp` reads the ARM11 counters (Azahar shows 0) and the summary shows them per frame in thousands.

### Test 2 on the console (26 December 2026)

Per frame, counters in thousands. Game code **30.1 -> 29.2 ms**, graphics **32.5 -> 24.9 ms**, GPU 20.7 ms.

| | instr | Imiss | Istall | Dstall | LSUfull | DRmiss | DWmiss | BRmiss | TLB |
|---|---|---|---|---|---|---|---|---|---|
| Game code | 8024 | 211 | 4672 | 3942 | 460 | 46 | 13 | 26 | 4 |
| Graphics | 8023 | 95 | 1742 | 4082 | 2143 | 111 | 52 | 110 | 0 |

- Load latency: L1 5 ns, L2 (up to 1 MB) 34 ns, memory 197 ns. `memcpy` to linear memory: 210 MB/s.
- Game code runs 23.5M cycles for 8.0M instructions. Waiting for instructions is the largest measured loss (small
  16 KB cache), then waiting for data results. TLB misses hardly matter, so grouping the code gave little.
- We build game code with `-fno-schedule-insns*`, chosen in Azahar, which has no data stalls. Test it again on the console.
- The game's RAM was one physical block at 0x22000000 in this run, so the GPU might read vertices without a copy.
- The first start crashed: with 64 MB our heap check called svcBreak before main. Now it shows the message (not in
  the CIA of this run yet).

### Test 3 (round two)

Graphics 12.0 -> 8.3 ms per frame in Azahar, same picture. In `patches/p3p3ds-motorstorm.patch`:

- Two-target morphing (1,356 of 45,000 vertices) went through the general decoder at about 1.8 us per vertex. It is now
  blended with integers in the PSP's own vertex format.
- citro3d looked through 192 uniform slots at every draw. Uniforms now go straight into the command list, and
  `C3D_UpdateUniforms` and `GPUCMD_Add` are replaced with `--wrap`.
- Two thirds of the register writes in the display list repeat the value; those are skipped early.

Four builds of the game code in one program (`all/stub.py`, `all/ccv.sh`, `all/vary.sh`), all with the same result
(5A122072). GCC has no timing model for `-mtune=mpcore`; `arm1136jf-s` has one, and the ARM11 cores are close.

| Build | Options | Azahar |
|---|---|---|
| A old | `-O2`, no scheduling, mpcore | 10.8 ms |
| B ordered | `-O2 -fno-schedule-insns`, arm1136jf-s | 10.8 ms |
| C small | `-Os -fno-schedule-insns`, arm1136jf-s | 13.2 ms |
| D reordered | `-O2 -fschedule-insns -fsched-pressure`, arm1136jf-s | 10.8 ms |

With only 64 MB the test now shows a message (checked in Azahar by asking for 64 MB). It has the title ID of test 2, which it replaces.

Console results (26 December 2026), all four builds with the same result as Azahar:

| | ms per frame | Istall (k) | Dstall (k) |
|---|---|---|---|
| A old | 29.4 | 4762 | 3976 |
| **B ordered (kept)** | **28.5** | 4846 | 3648 |
| C small | 33.7 | 5756 | 4312 |
| D reordered | 28.5 | 4829 | 3606 |

B and D tie; B is the smaller one. Smaller code (C) does not help the instruction cache.

Graphics: **24.9 -> 19.0 ms** CPU, GPU 20.8 ms, no waiting. Instructions 8023k -> 5522k, Dstall 3647k, LSUfull 1990k,
DRmiss 104k, BRmiss 93k. One core: 28.5 + 19.0 = 47.5 ms (21 fps). Two cores: 28.5 ms at best, before sound,
system calls and the cores slowing each other down.

`GSPGPU_FlushDataCache` refuses the game's RAM at 0x08000000 (it is not linear memory). Letting the GPU read it directly
would need another way to write the caches back, for example `svcFlushProcessDataCache` (not tried).

## Test 4: game code, graphics and sound on separate cores

`all/together.hpp`: the game code replays on core 0 while the graphics of the frame before are drawn on core 2. Sound
runs on core 2 above the graphics: one ATRAC3+ song from the disc (`all/music.py` cuts it out of your own image) and
16 looping sample voices. **The 16 voices are an assumption**; the recording shows the calls, not how many voices sound.
It is played if the console has `sdmc:/3ds/dspfirm.cdc`, otherwise it is only computed at the same pace.
System calls, controls and loading are still missing, and each frame starts with both cores idle.

| Azahar, ms per frame | Test 3 | Test 4 |
|---|---|---|
| Game code | 10.8 | 10.2 |
| Graphics CPU | 8.3 | 7.3 |
| Sound, per 33 ms | - | 3.3 |
| All three together | - | 10.3, worst 11.2 |

The game's results (5A122072) and the picture are unchanged, also when everything runs at once.

- `all/localize.py` (gen9 -> gen11) keeps the PSP registers in C++ locals in every function the race runs, and writes
  them back only where something else can see them. `all/verify.py` checks its output on its own, path by path. It found
  the one bug the first version had (code after a tail call inside an `if`).
- Vertices that stay the same are kept in linear memory instead of being copied every frame (about 810 -> 55 KB per
  frame). Two of their words are looked at in every frame and all of them in every 16th, so a small change can show up
  to 15 frames late. Copies are written back with one flush per submission; one per copy cost 2.5 ms.
- The sound mixer has a short path for voices at a constant level (sound 5.1 -> 3.3 ms). The test compares it with the
  general path at the start. The decoded music matches FFmpeg.

### Test 4 on the console (26 December 2026)

Results identical to Azahar (763/84, 5A122072) alone and with everything running; the sound was played, 0 late.

| ms per frame | Test 3 | Test 4 alone | Test 4 together |
|---|---|---|---|
| Game code (core 0) | 28.5 | 26.4 | **32.0** |
| Graphics CPU (core 2) | 19.0 | 14.8 | 17.4, with sound on the same core |
| Sound, per 33 ms (core 2) | - | - | 6.0, longest block 6.7 |
| GPU | 20.8 | 20.7 | - |

Whole frame: **32.0 ms average, 35.8 worst, 6 of 40 over 33 ms.** The game code is the limit, and it loses 5.6 ms
when the other core works, probably because the cores share the L2 cache and memory. Core 2 has about 15 ms left.

Counters (k per frame): game Istall 4778, Dstall 2897 (was 3648). Graphics Imiss 107, Istall 1920, Dstall 2843,
LSUfull 461 (was 1990), DuTLB 18, TLB 0.1, ext 81.9, DRmiss 58.7 (was 104), DWmiss 16.2, instr 4904, BRmiss 47.6.

## Test 5: the game code again (round four)

| Azahar, ms per frame | Test 4 | No RAM checks | Split | Tidy |
|---|---|---|---|---|
| Game code | 10.2 | 8.8 | 8.5 | 8.2 |
| All three together | 10.3 | - | - | 8.7, worst 10.8 |

Results stay the same. The compare flag now lives in a register, so its bit is left out of the hash: the new
reference is **65F42137** (made with a build that still gave 5A122072).

Order: gen9 -> `ram.py apply` -> `tidy.py` -> `split.py` -> `localize.py`, then `verify.py` with `SRC` and `GEN` set.

- `all/ram.py`: every guest load and store used to test whether its address is in RAM. A probe build recorded where
  each of the 74,176 accesses went: 13,650 only ever went to RAM (97% of all accesses made), 331 only ever
  elsewhere, none to both, 60,195 never ran. The first group loses the test. **This rests on ten recorded frames.**
  The finished game needs a wider recording and a safety net that catches a wrong access; `all/fault.hpp` tries on
  the console whether a program can catch one and go on (Azahar has no such faults, so it proves nothing there).
- `all/split.py`: the big functions keep only the blocks the race ran (5,591 of 55,944); other paths go on in a
  complete copy of the function. Code size falls from 13.3 to 4.4 MB with the copies left out, as in the tests.
- `all/tidy.py`: drops 1,424 tests for leftover vector prefixes and keeps 3,595 compare flags out of memory. Both
  follow from the game's code itself, not from the recording.
- Tried without gain: `-Os` (11.8 ms), `-fno-gcse`, `-fno-tree-pre`, `-fira-region=all` (8.2 ms).
- The probe's record is kept in `out/speedtest/race10-ram-sites.bin` (not in Git). Site numbers follow gen9.

### Test 5 on the console (26 December 2026)

Results identical to Azahar (763/84, 65F42137) alone and with everything running; the sound was played, 0 late.

| ms per frame | Test 4 | Test 5 |
|---|---|---|
| Game code alone | 26.4 | 21.0 |
| Game code, everything running | 32.0 | 25.5 |
| Graphics CPU, with sound on the same core | 17.4 | 17.2 |
| Sound, per 33 ms | 6.0 | 6.0, longest block 7.0 |
| GPU | 20.7 | 20.8 |
| **Whole frame** | **32.0, worst 35.8, 6 of 40 late** | **25.5, worst 27.7, 0 of 40 late** |

Game counters (k per frame): Istall 3161 (was 4778), Dstall 2197 (was 2897).

Fault test: 100 of 100 wrong accesses caught, the program went on with the right value each time, 2.3 us each, and the
reported pc is the faulting instruction itself. So a fault handler can be the safety net for the accesses `ram.py` leaves
unchecked. Only an integer load was tried; stores, vector registers and pages that are mapped by mistake were not.
