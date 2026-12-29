# Supersuit RE

**Supersuit RE** is a native, 64-bit port of the 1995 Windows 95 release of **Earthworm Jim: Special Edition**, made by
**statically recompiling** the original `WORM.EXE` into C and running it on top of SDL3.
The name comes from the suit that turned an ordinary earthworm into a hero.

https://github.com/user-attachments/assets/bf6e734a-79bb-4154-a364-2b33018044ae

## What it adds

* **Native 64-bit program for Windows, macOS and Linux**: no compatibility settings, no 256-colour mode, no CD in the drive.
* **Full screen by default**, sharp integer scaling to any size; window mode in the options (Alt+Enter toggles).
* **Widescreen 16:9 and 16:10**: the levels show more to the sides. The title and single-screen scenes stay 4:3.
  <br><img width="755" height="238" alt="The same moment in the original 4:3 picture and in widescreen 16:9" src="https://github.com/user-attachments/assets/82482beb-8c44-443a-8f32-51ddb822b657">
* **Filters**: Sharp, Faithful (MMPX pixel-art smoothing) and CRT (scanlines, curved glass, glow).
* **Console-style menus** in the game's own font: a title menu, a pause menu on Esc / Start, options, level select and
  controls, all usable with keyboard, mouse or controller.
* **Modern controllers** (Xbox, PlayStation, Switch and others through SDL3), remappable.
* **Continue**: progress is saved whenever a level starts; CONTINUE on the title menu takes you back there with your
  lives, energy and shots. Starting a new game keeps the replaced save as `continue-previous.ini`.
* **Six languages**: English, Turkish, German, French, Spanish and Italian for menus, messages, level names, the ending and
  most words that are part of a picture (GAME OVER, the signs in the levels). It starts in your system's language; voices
  stay English.
* **Game speed**: normal (the original's 58.8 Hz) or 70 Hz, about 19% faster.
* **RecompLauncher Easy Setup**: pick your CD image once and press Play.

Not tried yet on a Steam Deck.

**No game data is included.** You need your own copy of the original **Windows 95 CD**. The program reads the game files
and the CD audio tracks from your disc image once, and checks `WORM.EXE` by SHA-256. It was made and tested with the
Australian release; other releases work only if they carry the same `WORM.EXE`.

## How it works

The Windows 95 version is mostly the Mega Drive game's code, hand-converted to x86 assembly, inside a small Visual C++
Windows shell (GDI DIB rendering, Miles Sound System, MCI CD audio, a 17 ms multimedia timer).

* `tools/codemap.py` builds an instruction-level map of `.text` from the entry point and every relocation that points into
  code, separating jump tables, embedded strings and script data from code (58 676 instructions).
* `tools/recompile.py` translates **every** instruction to C (`gen/chunk_*.c`): emulated registers and stack, lazy flags,
  `goto` inside a chunk, a dispatcher for indirect jumps and returns.
* **Hooks** (`tools/hooks.py` → `src/hooks/*.c`): a table maps guest addresses to handwritten C functions. The generated
  code calls `uint32_t fn(uint32_t eip)` just before the instruction at that address; the function sees the emulated
  registers and memory and returns 0 (run the instruction), 1 (skip it) or a guest address to continue at. Widescreen,
  the title menu and the saves are built this way, without changing the game logic.
* `src/runtime/` is the CPU core: guest memory (the EXE is loaded at its original base), flag evaluation, string
  instructions, x87, and thunks that route the game's Win32 imports to the compatibility layer.
* `src/compat/` re-implements the Win32 functions the game uses (KERNEL32, USER32, GDI32, WINMM, ADVAPI32, COMCTL32, the
  Miles `WAIL32.DLL` API) on SDL3. Settings go to an INI file instead of the registry.
* `tests/` is a differential test suite: each instruction form found in the game runs on the real CPU and through the
  recompiler, and the results (registers, flags, memory, x87) are compared: about 4 800 forms, 0 differences.

## Translations

`lang/<code>.txt` holds the short texts (`English = translation`), `lang/<code>-ending.txt` the ending;
`tools/make_lang.py` checks them and writes `src/compat/lang_table.c`. Accented letters are put together at run time from the
game's own letters (`src/compat/glyphs.c`, `src/hooks/text_lang.c`); the big picture words are drawn by
`src/hooks/picture_text.c`, the signs inside the levels by `src/hooks/sprite_text.c`.
The translations have not been reviewed by native speakers of every language: corrections are welcome as an issue or a pull
request.

## Building (Windows)

Requirements: Visual Studio 2022 Build Tools (C, x64), CMake (the one bundled with VS works), Python 3 with `pefile`,
`capstone` and `Pillow`, Git Bash. SDL3 is expected in `third_party/sdl3`.

```sh
py -3 tools/recompile.py <path to your WORM.EXE> gen   # generate gen/ from your own copy
py -3 tools/make_icon.py <path to your WORM.EXE> gen   # program icon from the game's own icon
sh tools/build.sh                                      # → build/Release
sh tests/run.sh --cases 50                             # optional: differential tests (~20 s)
py -3 tools/package.py windows                         # release zip → package/output
```

## Building (Linux)

Requirements: a C compiler, CMake, Python 3 and SDL3 (`libsdl3-dev`). Generate `gen/` with `tools/recompile.py` as above
(`python3` instead of `py -3`), then:

```sh
sh tools/build-linux.sh          # → build-linux
python3 tools/package.py linux   # release zip → package/output
```

## Building (macOS)

Requirements: Xcode command line tools, CMake, Python 3 and the SDL3 source. Generate `gen/` as above, then:

```sh
SDL3_SRC=<SDL source folder> ARCHS="arm64;x86_64" sh tools/build-macos.sh   # → build-macos (macOS 11 and later)
bash tools/package_macos.sh                                                 # release zip → package/output
```

## Running

Start `supersuit-re.exe` (Windows), `Supersuit RE.app` (macOS) or `./supersuit-re` (Linux). The app is not notarized by
Apple: if macOS blocks the first start, open System Settings > Privacy & Security and choose Open Anyway.
On first start it asks for your CD image (`.cue`, `.ccd`, `.iso`, `.img`/`.bin`, or a folder with a copy of the
CD). Use a `.cue/.bin` or `.ccd/.img` image to keep the CD music; an `.iso` or a folder has no audio tracks. Data goes to
`recompdata/` next to the program (macOS: `~/Library/Application Support/Supersuit RE`), or to
`RECOMPLAUNCHER_DATA`.

Default controls: arrow keys move, **W** jump, **E** fire, **Q** whip, **Esc** pause menu, **Alt+Enter** full screen /
window (Option+Enter on a Mac). Controllers: A / Cross jump, B / Circle fire, X / Square whip, Start pause; remappable in Options → Controller.

Settings live in `saves/settings.ini` inside that data folder and can be changed in the game's options or in RecompLauncher:
`language` auto/en/tr/de/fr/es/it, `fullscreen` 0/1, `widescreen` 0/1/2 (4:3, 16:9, 16:10), `filter` sharp/faithful/crt, `side_fill` black/mirror,
`game_speed` normal/70hz, `renderer` auto or an SDL driver such as direct3d12/opengl/software, `menu_style` game/windows
(windows: the original's own dialogs and menu bar).

### Developer switches

| Variable | Effect |
|---|---|
| `RC_AUTO=1` | hidden window, no mouse capture (automated runs) |
| `RC_DURATION=ms` | quit after the given time |
| `RC_CAPTURE=dir`, `RC_CAPTURE_INTERVAL=ms`, `RC_CAPTURE_SCREEN=1`, `RC_CAPTURE_FINAL=1` | save presented frames as BMP |
| `RC_INPUT="ms:Key;ms:-Key;ms:CLICKx,y"` | scripted input (`pad.a` etc. with `RC_TEST_PAD=xbox`) |
| `RC_NO_AUDIO=1` | run without an audio device |
| `RC_START_LEVEL=n`, `RC_START_STAGE=n`, `RC_TOUR=ms` | start at a level / walk through the game's level order |
| `RC_SYSTEM_LANGUAGE=1` | follow the system language in automated runs too (they are English otherwise) |
| `RC_SET_<key>=value` | override a `settings.ini` value for one run |

`supersuit-re <ASSETS folder> [cdaudio folder]` runs directly from extracted files.

## Licenses

* Code in this repository: MIT (see `LICENSE`).
* SDL3: zlib license.
* The dialog font is rasterized from Liberation Sans/Serif (SIL Open Font License 1.1).
* Earthworm Jim © 1995 its owners. This repository contains no game data and no game code: `gen/` is generated locally from
  your own `WORM.EXE`, and graphics, sound, music and levels are always read from your own CD.

## Credits

Recomp, widescreen, menus, controller support: **MiAsimBilir**. Earthworm Jim by Shiny Entertainment. This is a fan project,
not affiliated with the owners of Earthworm Jim.
