# huz-c62env

[日本語](./README_jp.md)

Huz on HuC62 chipset Emulation System for development environment

The materials that Huz on HuC62 chipset Emulation System needs to run (ROMs, fonts, configuration templates), and the tool that collects everything into a `huz/` folder.

This is an unofficial project made by fans. It is not affiliated with, endorsed by, or supported by the rights holders of the original hardware and software. Company and product names belong to their respective owners. No original ROM, SDK binary or manual is included.
The ROMs, fonts and pictures here are either made by this project or free to use.

## Repositories
| Repository | Contents | License |
|---|---|---|
| [huz-c62emu](https://github.com/nekonekotaiyaki/huz-c62emu) | The emulator, `huz` | GPLv3 or later |
| [huz-c62manip](https://github.com/nekonekotaiyaki/huz-c62manip) | GUI application for settings and launching | GPLv3 or later |
| **huz-c62env** | ROMs, configuration templates, and `make_huz.sh`, which collects everything | GPLv3 or later |
| [huz-c62dev](https://github.com/nekonekotaiyaki/huz-c62dev) | Development tools (compiler, assembler, linker, debugger) | GPLv3 or later |
| [huz-c62sdk](https://github.com/nekonekotaiyaki/huz-c62sdk) | Libraries, headers and sample games that go into your game | zlib |
| [huz-c62tool](https://github.com/nekonekotaiyaki/huz-c62tool) | Image, audio and movie converters, and the CD image builder | GPLv3 or later |

## Getting started (making the huz folder)
On Windows, type these four lines in the UCRT64 shell of [MSYS2](https://www.msys2.org/).

    pacman -S git
    git clone https://github.com/nekonekotaiyaki/huz-c62env
    cd huz-c62env
    bash tools/setup.sh /c/huz

`setup.sh` installs the packages it needs, fetches the other five repositories next to this one, builds everything, and makes the `huz` folder at `C:\huz`.
The last part, `/c/huz`, is the place (`/c/huz` is `C:\huz`, `/d/game/huz` is `D:\game\huz`). Change it as you like.
If something fails on the way, run the same command again; it continues from where it stopped.

If you build the repositories yourself, `bash tools/make_huz.sh /c/huz` only collects the results.

Start `manip.exe` (the manipulator) in that folder to set up discs and pads and to launch "play" or "develop".
To do without the manipulator, run these in that folder:
```
bin/huz user/play.cfg                 # play (a menu appears)
bin/huz user/dev.cfg                  # develop (waits for huzdb)
```
With `bin` on your PATH, `huzcc game.c` makes an `.ex` in any folder. No other environment variable is needed.
Making the folder again keeps the settings and save data in `user/`.

## Contents
- `docs/rom-design.md` Design notes of the ROM (Japanese)
- `docs/third-party.md` Origins and licenses of things made by others, such as the source data of the fonts (Japanese)
- `src/rom/` Source of the ROM: `startup/` (entry table, startup, reset vector), `bios/` (PIO BIOS), `fsys/` (backup memory file system), `monitor/` (reads and writes memory and runs programs on the host's commands), `font/` (ROM fonts and `font_adrs`), `menu/` (menu, CD player and file maintenance of the BIOS ROM), `logo/` (startup logo), `cd/` (CD-ROM drive), `video/` (screen), `pad/` (pad), `LINKFILE` (segment layout)
- `assets/menu/` Source pictures of the menu (BMP). `bg.bmp` is the background (256x240); `sprite.bmp` holds the stations, the cat's paw and the locomotive (128x128, 16 colours, colour 0 is transparent)
- `assets/logo/` Source of the startup logo. `logo.apng` is a 256x240 animated PNG; its first frame is the same picture as the menu background
- `assets/splash/` The title picture, `splash.bmp` (256x240). It is the waiting screen of the debugger ROM, and also follows the logo when booting a CD
- `assets/user/` Configuration templates: `play.cfg` (play) and `dev.cfg` (develop)
- `tools/setup.sh` Fetches and builds the other repositories and makes the `huz/` folder, for newcomers
- `tools/build_rom.sh` Builds the ROM images
- `tools/make_huz.sh` Collects the output of the repositories into the `huz/` folder
- `tools/mkfont.c` Converts the font sources (BDF) for the ROM. Used by `build_rom.sh`

## Building only the ROMs
```
bash tools/build_rom.sh               # makes rom.bin and bios.bin (1MB each) in build/rom/
```
`huzcp`, `huzc`, `huzas` and `huzlk` must be on your PATH (or set the environment variables `HUZCP`, `HUZC`, `HUZAS`, `HUZLK`).
You also need `gcc` (or set `CC`), and `imageconv` and `movieconv` from huz-c62tool (or set `IMAGECONV`, `MOVIECONV`). `movieconv` calls `ffmpeg` and `imageconv`, so those two must be on the PATH itself. Neither DOSBox nor the original SDK is needed.

- `rom.bin` The debugger ROM. It shows a waiting screen and waits for the host (`huzdb`). The screen goes away when a program starts
- `bios.bin` The BIOS ROM. A menu appears, drawn as a railway map in the night sky. Up and right go to the next station, down and left to the previous one, and I or RUN selects
  - Game: shows the title of a CD that carries the registration block (`REGIST.BIN`), and boots it after the logo and the title picture (2 seconds). When the program ends, the menu comes back. To make a bootable CD, see `cdmake` in the README of huz-c62tool, and `docs/rom-design.md`
  - CD player: I plays and pauses, II stops, left and right change the track, SELECT returns to the menu. The locomotive runs along the rails as the track plays
  - File maintenance: lists, copies and deletes save data, and formats the backup memory. Up and down choose a file, left and right switch between the internal memory and the card. I opens the list of actions; II or SELECT goes back. Format a new card here before using it
  - Programs can also be loaded and run on this ROM by connecting `huzdb`

The `path` of `rom` in the emulator's configuration selects which one to use.

The startup code and the SDK that you link into games are in huz-c62sdk.

## License

GNU General Public License v3.0 or later (GPL-3.0-or-later). You may use this under the terms of version 3, or, at your option, any later version. It comes with no warranty.
See [`LICENSE`](./LICENSE) for the full text.

The origins and licenses of the font sources are in [`docs/third-party.md`](./docs/third-party.md).

(C)2026 Huz Project

---
*This document is an English translation of [README_jp.md](./README_jp.md). In case of any discrepancy, the Japanese version takes precedence.*
