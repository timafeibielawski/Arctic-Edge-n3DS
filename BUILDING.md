# Building your own CIA

The CIA and the generated code are not here: they contain the game's own program, translated. These steps make them from
your own copy (US version, UCUS-98743). Keep the results private.

The scripts grew on one PC and these steps have not been repeated from a fresh clone. Expect to fix paths.

## You need

- Windows with Git Bash, Python 3, CMake and Visual Studio 2022 Build Tools
- devkitARM with libctru and citro3d in `C:/devkitPro`, and [makerom](https://github.com/3DSGuy/Project_CTR)
- Your game as `.iso`, its decrypted `EBOOT.BIN` (PPSSPP can dump it), about 10 GB of space

## 1. Work folder

Use a path without spaces. Replace `WORKDIR` in the files with it, and `PROJECT` with this repository's folder.

| From here | To the work folder |
|---|---|
| `port/`, `speedtest/gfx/` | `port/`, `gfx/` |
| `speedtest/all/` | `all/`, and its `.py`, `.sh` and `fastmem.s` also in the top folder |
| `port/cia/` | `cia/`, and `b3.sh`, `prof.sh`, `mkrace.py`, `races.sh` also in the top folder |
| `port/pc/` | `pc/`, and its `.py`, `.sh` and `sheet.ps1` also in the top folder |
| `port/tools2/`, `port/cia/ciaver.py` | `tools2/` |

- Clone P3P3DS to `ref/p3p`, check out `1298406`, then
  `git apply --ignore-whitespace speedtest/patches/p3p3ds-motorstorm.patch`.
- Clone PSPRecomp-MSAE to `ref/msae`, check out `beb4ee3`; put the decrypted program at
  `ref/msae/profiles/motorstorm/game/EBOOT_DECRYPTED.BIN` and at `port-romfs/eboot.bin`.
- Build the translator: CMake on `ref/p3p/recomp/PSPRecomp`, build folder `fw3ds`, Release.
- Assemble `fastmem.s` to `fastmem.o` with devkitARM (`-march=armv6k -mfloat-abi=hard`).
- Icon: `port/icon/icon.ps1 <folder> <ICON0.PNG of your game>`, results in `port/icon/`.

## 2. Steps

1. Translate the game: `bash regen.sh gen6 none obj6 none`
2. Make the recording version: `python ram.py probe gen6 genp6`. Build the runtime with `pc/CMakeLists.txt` (folder `pc/b`),
   then `pc/prof.bat`.
3. Record races: `bash prof.sh <name> port/steps/races/<race>.steps <last vblank>`. This tells the compiler which code is busy
   and which memory checks can go. Code that was never recorded still works, only slower.
4. Optimise: `bash port/chain.sh w2 runs/*/p.prof`
5. Compile and pack: `bash port/compile.sh w2`. The result is `cia/game.cia`.

`port/README.md` says how to install it and where the game image goes.
