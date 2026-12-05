# AI handoff: how to work on Captain Toad PC Recomp

This is the brief for any AI model working on this project. Read it fully before changing anything, then read
[CAPTAIN-TOAD.md](CAPTAIN-TOAD.md): the owner's decisions, where the port stands and the plan. The owner provides the
hardware (a Linux PC with an NVIDIA laptop GPU, a Steam Deck) and does the hands-on play testing; your job is to make
measurable progress and to prove it with numbers or screenshots.

Last updated 2026-12-05, branch `captain-toad`.

---

## 1. The goals

| # | Goal | Measurable target |
|---|------|-------------------|
| G1 | **No stutters** | No frame over 2x the target frame time in a play session (the `[hitch]` log line, `CTOAD_HITCH_MS`), including a level's first visit (shader compiles). |
| G2 | **1:1 with the Switch version** | Picture, timing, audio and behaviour match the console. Enhancements are optional and off by default unless invisible (e.g. resolution). |
| G3 | **PC controls that feel native** | Mouse camera, left click as the touch screen, rebindable keys and controllers, gyro on controllers that have one. |
| G4 | **Runs on modest hardware and the Steam Deck** | 60 FPS on the Deck; low-end PCs supported without paying for high-end features. |
| G5 | **A simple install** | The installer takes the player's own extracted 1.4 folders and does the rest (copy, game code build, shaders). |

---

## 2. What the project is

- A **static recompilation** of the Switch game's ARM64 code into C (tools/gen.py, tools/lifter.py), built into a game
  library (`ctoad_game.so` / `.dll`) that the program (`CaptainToadRecomp`) loads, with the Switch OS emulated at a
  high level (runtime/services, runtime/kernel.c) and the **NVN graphics API on Vulkan** (runtime/nvn/vulkan).
- Game version: **1.4 only** (64-bit). The Captain Toad specific hooks are in runtime/hle/captain_toad.c.
- Platforms: Linux / Steam Deck (AppImage) is where it is tested; Windows builds but is still to be checked; the
  macOS (Metal) code is kept but neither built nor tested here.
- Threads: the game's emulated cores (gated in kernel.c), a render thread (runtime/nvn/rqueue.c) that turns NVN
  commands into Vulkan, a submit thread and a presenter thread (Linux), shader workers, a translator.
- The base: this code began as Super Odyssey PC Recomp (a Super Mario Odyssey port). Odyssey support has been removed;
  many comments in the renderer still describe how Odyssey drew things, because that is why the code is there. Those
  notes are history, not a sign the code is Odyssey-only.

---

## 3. How to work: build, test, measure

### Linux PC (the main loop)
- The program is built in a container: image `localhost/captaintoadrecomp-build:amd64` (podman; SELinux needs
  `--security-opt label=disable`). The generator and the Python tests run in the distrobox **dev-box**
  (`tools/venv`). Details and commands: [CAPTAIN-TOAD.md](CAPTAIN-TOAD.md) and [linux.md](linux.md).
- Runtime only (seconds): `PODMAN_RUN_OPTS="--security-opt label=disable" bash tools/linux/dev_quick.sh`.
- A change to the generator, the lifter or any game library source (GAMELIB_SRCS in the Makefile) changes the game
  library's id: build the game library again and copy it into the test data root.
- Scripted runs need `CTOAD_NO_CONFIG=1` (otherwise the start page waits for input), and use a test data root
  (`CTOAD_DATA_ROOT=$PWD/build/ct-run`), never the owner's install.

### Windows
- Build: [BUILD-windows.md](BUILD-windows.md). From Git Bash, put the msys tools on PATH **only for make, in a
  subshell**: `(M=<msys root>; PATH=$M/ucrt64/bin:$M/usr/bin:$PATH make ...)`.
- The game library binds to `CaptainToadRecomp.exe` by name: a renamed test exe can't load it.

### Steam Deck
- `tools/deck_dev.sh` copies the changed sources to the Deck and rebuilds only the runtime there (`full` for an
  AppImage). Its `bench` mode and the scripts in tools/linux/deck still follow the Odyssey base's paths and scenes:
  update them before trusting their numbers for Captain Toad.
- On the Deck: no sudo, no installs, no system setting changes. Start long jobs with `setsid nohup ... < /dev/null &`
  or `systemd-run --user`. Never use the owner's real Deck install.

### Debug switches
Environment variables `CTOAD_*`, each documented where the code reads it. The ones used most:
`CTOAD_INPUT` (scripted presses), `CTOAD_WINDOW_SHOT` / `CTOAD_WINDOW_SHOT_PATH` / `CTOAD_EXIT_AFTER_SHOT`
(a screenshot at a frame, then quit), `CTOAD_MENU_AT` / `CTOAD_MENU_TAB` (open the menu on a page),
`CTOAD_HITCH_MS`, `CTOAD_HOST_INPUT`.

### What to read in a log (`CaptainToadRecomp.log` in the data root)
- `[gamelib] extracted/ctoad_game.so (id ...)`: which game library was loaded.
- `[vk] t=... frame N  X fps max Y ms ...` every 2 s: FPS, worst frame, draws, GPU ms.
- `[hitch]` lines (`CTOAD_HITCH_MS=<ms>`): a slow frame broken into wait / acquire / present.
- `[display] 10s: N shown, D dropped, H held ...` (Linux): what the screen actually showed. Held = an image shown for
  a second refresh (a visible stutter).
- Thread names (Linux): `g<id> c<core> p<prio>` for game threads, `render`, `shader worker`, `translator`.

---

## 4. Rules (non-negotiable)

- **Everything stays local.** No git push, no release, no issue or PR comments unless the owner says so in that
  conversation. Never push to the `odyssey-upstream` remote. Commit locally on `captain-toad`.
- Never touch the owner's real game install or saves (PC or Deck), nor the game dump backup; use test copies.
- Never print or log secrets from the owner's files. Keep the owner's personal details out of commits and outside
  services.
- Don't change system or security settings on any machine.
- Never put game files, game code or anything built from them (`extracted/`, `generated/`, `ctoad_game.*`) in git.
- Defaults that differ by platform must stay switchable by an environment variable, so a regression can be confirmed
  or ruled out in one run.
- Report results honestly: numbers or screenshots from a run, which build, which place in the game.

---

## 5. Definition of done

1. Built and run: a scripted run reaches the place the change is about, and a screenshot or the log shows it working.
2. Before/after numbers for a performance change (same place, same settings).
3. No new `[hitch]` frames and no visual difference from the Switch where the change wasn't meant to change the picture.
4. Committed locally, with a message saying what was checked.
