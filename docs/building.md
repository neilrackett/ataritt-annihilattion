# Building AnnihilaTTion

AnnihilaTTion plays the free Total Annihilation demo's own missions, units and
maps, converted for the TT on a modern computer. The demo is not part of this
repository: you download it, and `build.sh` does the rest.

## What you need

- [atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker),
  for `stcmd`: this fork carries the gcc 13 `m68k-atari-mintelf` cross
  compiler the game is built with. `CROSS=direct ./build.sh` calls
  `m68k-atari-mintelf-gcc` from the PATH instead.
- [STDL](https://github.com/neilrackett/atarist-stdl), the planar library
  for the Atari ST family, which runs the machine for the game: a submodule
  in `extern/stdl`. Clone with `--recursive`, or `build.sh` fetches it
  (`git submodule update --init --recursive`).
- `python3` with numpy and Pillow, for the converter.
- [Hatari](https://www.hatari-emu.org), only to play or test it on the
  computer you build on.

## Get the demo

Download **Total Annihilation.exe** from the Internet Archive:
[archive.org/details/TotalAnnihilation_201405](https://archive.org/details/TotalAnnihilation_201405).
The file is 21,540,864 bytes, and its SHA-256 is:

```text
5e41cf05226c274b4ac9e4398f74f6b321506bd7a4317ee1744ff7aceba34c49
```

Put it in `tmp/ta-demo/` in this folder, or pass its path to `./build.sh`.
`build.sh` checks its size and SHA-256 itself, and nothing in it runs: the
game data is read out of the installer.

## Build

```
./build.sh
```

1. The game data is taken out of the installer and unpacked into
   `tmp/ta-demo/data` (`tools/pe_resource.py`, `tools/hpi_extract.py`),
   the first time only.
2. The demo's data is converted for the TT (`tools/convert.py`, about a
   minute) into `dist/DATA`, with pictures of the converted art in
   `build/previews`. It is converted again whenever the converter changes.
3. `ANNIHILA.TOS` is compiled (`Makefile`, `src/`) through `stcmd` into
   `dist`, beside `DATA`, its objects in `build`, with STDL's archive built
   by the same compiler for the 68030 (`extern/stdl/libstdl-elf.a`). `dist`
   then holds only what the TT needs.

`dist` and `tmp/` are ignored by Git: they hold the demo's data, which is
Cavedog's.

Copy `ANNIHILA.TOS` and the `DATA` folder in `dist` (about 7 MB) to a
folder on the TT's hard disk, for example `C:\ANNIHILA`, and run
`ANNIHILA.TOS` from it. It reads its data from `DATA`.

Each push to `main` also builds `ANNIHILA.TOS` on GitHub and puts it on the
[latest release](https://github.com/neilrackett/ataritt-annihilattion/releases/tag/latest)
(`.github/workflows/release.yml`). That is the program alone: the data it
plays is still converted on your own computer.

## STDL

STDL runs the machine: it sets the 640x480 screen in 16 colours on a TT or a
Falcon, flips its three pages, reads the keyboard and the mouse, and plays
the sound. Its fills, spans, points and copies draw the interface and the
terrain and move the battlefield to the screen, its proportional fonts the
text, and its sprite shapes the tints and the nanolathe frames. The units'
sprites are the engine's own routine, which on a 68030 STDL's sprites, made
for the 68000, would not beat. `src/tt.c` is the game's side of it
(`tt.h`), and `src/gfx.c` draws through STDL's surfaces over each buffer.

The engine ran without STDL before this: on every test script that runs
`fast` from its start, the two left every unit in the same place and took the
same screenshots, byte for byte, in Hatari's TT and Falcon, and with STDL
the drawing takes no longer, and up to a third less where there is much
text. The narration and the effects play as before. This version has not
yet run on a real TT.

## Or in a browser

The [data converter](https://labs.neilrackett.com/ataritt-annihilattion/)
does `build.sh`'s first two steps in a web page: drop the installer on it and
it gives back the converted data, the same files byte for byte, with the
latest `ANNIHILA.TOS` beside them. It runs the same `tools/*.py` in
[Pyodide](https://pyodide.org), Python built for the browser, in about two
minutes, and nothing is uploaded.

It lives in `web/` (Vite and TypeScript, with pnpm). `pnpm install` then
`pnpm run dev` serves it locally, without `ANNIHILA.TOS` in its zip, which
only the published page may fetch; `pnpm test` converts the installer in
`tmp/ta-demo` through Pyodide in Node and checks the result against `dist/DATA`,
skipping that when either is missing. Each push to `main` that changes
`web/` or the converter publishes it to the `gh-pages` branch
(`.github/workflows/pages.yml`), which GitHub Pages serves.

## Make

| Command | What it does |
| --- | --- |
| `stcmd make` | compiles `dist/ANNIHILA.TOS`, and STDL's archive when it is out of date |
| `stcmd make clean` | removes `build`, `dist/ANNIHILA.TOS` and STDL's archive |
| `make play` | builds with `build.sh`, then plays it in a Hatari window as the TT |
| `make test TEST=tests/win2.txt` | builds, then runs one test script headless ([testing](testing.md)) |

`make play` and `make test` run on the computer itself, not through `stcmd`,
as Hatari does; `MACHINE=falcon` runs either as a [Falcon](falcon.md), and
`MONITOR=rgb` or `MONITOR=tv` puts that Falcon on an RGB monitor or a TV.
Hatari needs a TOS image in `tmp/tos`, which Git ignores:

| Machine | Image | Where from |
| --- | --- | --- |
| TT | `TOS 3.06 - UK.img` | Atari's TOS 3.06, read from your own TT's ROMs |
| Falcon | `EmuTOS 1.4 - UK - 512K.img` | `etos512uk.img` from [EmuTOS](https://emutos.sourceforge.io)'s 512K release, renamed |

`TOS` names any other image instead. Without TOS 3.06, the EmuTOS image runs
the TT too: `TOS="$PWD/tmp/tos/EmuTOS 1.4 - UK - 512K.img" make test`.
