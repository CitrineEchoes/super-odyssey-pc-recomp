# Captain Toad PC Recomp

**Captain Toad PC Recomp** is a native PC port of *Captain Toad: Treasure Tracker* (Nintendo Switch, versions 1.4 and
1.4.2)
for Linux and Windows. It is made by static recompilation and built on your PC from your own copy of
the game.

> [!IMPORTANT]
> **You must bring your own game.** This project contains **no game files, no game code and no assets**: only the
> installer and the source code. To play, you need the **`exefs` and `romfs` folders of your own copy of Captain
> Toad: Treasure Tracker 1.4 or 1.4.2**, already extracted (the update applied). Instructions for getting game files are not
> provided.

> [!NOTE]
> Work in progress. Versions 1.4 and 1.4.2 boot, and the title screen and the levels run at 60 FPS on Linux. Windows
> still has to be checked. What is done and what comes next: [docs/CAPTAIN-TOAD.md](docs/CAPTAIN-TOAD.md).

## Install

1. Start `CaptainToadRecomp` (Linux: the AppImage; Windows: `CaptainToadRecomp.exe` from the zip, extracted to a folder
   you own, not Program Files).
2. The installer asks for:
   1. **Your game**: the folder that holds the extracted **`exefs`** and **`romfs`** folders of your own Captain Toad:
      Treasure Tracker 1.4 or 1.4.2. `exefs` holds `main`, `main.npdm` and `sdk`; `romfs` holds folders such as `StageData`
      and `SystemData`.
   2. **Install the game to**: where the game data, saves and shaders go.
3. Press **Install**. It copies the game data, recompiles the game code for your PC (a few minutes) and prepares the
   shaders.
4. Press **Play**.

Only folder installs are supported: no NSP / XCI packages and no mods.

## What you need

- Linux (x86-64) or Windows 10 / 11 (x64)
- A 64-bit CPU (AVX2 recommended; CPUs without it work, slower), a GPU with Vulkan 1.3 and an up-to-date driver
- 8 GB RAM (16 GB recommended)
- The extracted `exefs` and `romfs` folders of your own Captain Toad: Treasure Tracker 1.4 or 1.4.2

## Settings

Open the menu with **F1** or **Esc** (controller: Create + Options, View + Menu or - and +, pressed together). It looks like the game's
course book: the categories are coloured dividers along the top (L / R or Q / E switch them), the options are on the
left page, and the right page shows the game itself and what the selected option does.

- **Display**: windowed, borderless or exclusive fullscreen, display resolution, VSync (the game always runs as docked
  to a TV: the mode its cursor, the mouse and the touchpad are made for)
- **Graphics**: internal resolution, anti-aliasing, upscaling (AMD FSR 1), texture filtering and detail, shadow
  quality, smooth gradients
- **Performance**, **Overlay** (FPS counter, performance overlay), **Audio**, **Controls**, **Language**, **Updates**

## Controls

| Switch | Keyboard and mouse | Controller |
|---|---|---|
| Touch screen | left click | - |
| Camera | right-drag, or Num 8 / 4 / 5 / 6 | right stick |
| Left stick | W A S D | left stick |
| A / B / X / Y | K / J / L / I | by position (east = A, south = B) |
| L / R, ZL / ZR | Q / E, 1 / 3 | shoulder buttons / triggers |
| + / - | Enter / Backspace | Start / Back |
| D-pad | arrow keys | d-pad |

Fullscreen: F11 or Alt+Enter. Everything can be rebound in the menu (Controls). Controllers with a gyro (PlayStation,
Switch Pro, Joy-Con) give the game its motion controls.

## Files

The install folder holds:

- `extracted/`: your game data as the installer wrote it and the game code built from it (`ctoad_game.so` / `.dll`)
- `save/` (your saves), `cache/` (compiled shaders), `settings.ini`, and the log, `CaptainToadRecomp.log`

Never share `extracted/` or anything built from it: it's Nintendo's game.

## Building from source

- Linux: [docs/linux.md](docs/linux.md). The program is built in a container (`tools/linux/appimage.sh`, then
  `tools/linux/dev_quick.sh` for quick runtime-only rebuilds); the game code generator runs from `tools/venv`.
- Windows: [docs/BUILD-windows.md](docs/BUILD-windows.md).

With the game in `extracted/exefs` and `extracted/romfs`:

    make gen        # recompile the game from extracted/exefs into generated/
    make -j16       # build/CaptainToadRecomp and the game code library, build/ctoad_game.so (.dll on Windows)

## How it works

- `tools/`: the recompiler (Python). `gen.py` lifts every function of the game's NSO modules to C (`lifter.py`).
- `runtime/`: the program. A module loader, a small Horizon kernel, IPC services, HLE of SDK functions, NVN on Vulkan
  with a Maxwell shader translator (`runtime/nvn`), the menu (Dear ImGui), the installer (`runtime/ui/setup.mm`), the
  game code build (`runtime/gamebuild.c`) and the updater (`runtime/updater.c`). The Captain Toad specific hooks
  (mouse camera, touch, title menu) are in `runtime/hle/captain_toad.c`.
- Debugging switches are environment variables (`CTOAD_*`), documented where they're read.

## Credits

This port is built on **Super Odyssey PC Recomp**, the *Super Mario Odyssey* PC port by Simon3Sarkis and its
contributors (MIT license), and on what that project credits:

- **Power Moon Recomp** by its contributors (MIT license).
- **[LAS Recomp](https://github.com/peiikai/LASRecomp)** by Peiikai and its contributors: the static recompiler,
  runtime and renderer, and the frame interpolation (MIT license).
- **[Odyssey Recomp](https://github.com/rwwo8/OdysseyRecomp)** by its contributors: the approach of compiling the drawn
  shaders before the first start (MIT license).
- **[PrimeRecomp](https://github.com/gminustwo/primerecomp)** by its contributors: the GPU ASTC texture decoder
  (`runtime/nvn/vulkan/astc_gpu.c`) and its GPU scratch memory (MIT license).
- **[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp)** by Revivedx and its contributors: how the motion
  sensor's orientation is handed to the game (MIT license).
- **[mkw-recomp](https://github.com/adriadam10/mkw-recomp)** by Adrià: the Switch 2 controller support over Bluetooth LE
  (`runtime/switch2*.c`, `switch2*.h`; MIT license). The Pro Controller 2's motion axes follow SDL's Switch 2 driver
  (zlib).
- [Switchbrew](https://switchbrew.org) and [envytools](https://github.com/envytools/envytools): documentation of the
  Switch's system interfaces and the Maxwell GPU.
- An MIT-licensed open-source project's audio renderer and shader instruction decoders (`third_party/ryujinx/LICENSE.txt`).
- Libraries: [SDL 3](https://libsdl.org) (zlib), [Dear ImGui](https://github.com/ocornut/imgui) (MIT),
  [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) (MIT),
  [shaderc](https://github.com/google/shaderc) (Apache 2.0), [SMAA](https://github.com/iryoku/smaa) (MIT),
  [AMD FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) (MIT), the [Roboto](https://github.com/googlefonts/roboto)
  font (Apache 2.0), [FFmpeg](https://ffmpeg.org) (LGPL, linked dynamically).
- In the release, to build the game code on your PC: [Zig](https://ziglang.org) (MIT) with LLVM / Clang / LLD (Apache
  2.0 with LLVM exception) and MinGW-w64 headers; the generator runs on [Python](https://www.python.org) (PSF license)
  with [Capstone](https://www.capstone-engine.org) (BSD), [Unicorn](https://www.unicorn-engine.org) (GPL 2.0) and
  [LZ4](https://github.com/python-lz4/python-lz4) (BSD). The release carries every licence in `licenses/`.

The code of this port was written by AI (Claude, through Claude Code), directed and tested by the maintainer.

## Legal

This is a fan project. It is not affiliated with, endorsed by or sponsored by Nintendo. *Captain Toad: Treasure
Tracker* and *Nintendo Switch* are trademarks of Nintendo. No game files, game code, assets or fonts are included in
this repository or its releases, and nothing built from your game files (`extracted/`, `generated/`, `ctoad_game.*`)
may be shared. You must provide the extracted files of your own legally obtained copy of the game.

## License

The code of this repository is under the [MIT License](LICENSE) (it keeps LAS Recomp's, Power Moon Recomp's and Super
Odyssey PC Recomp's copyright notices). Third-party components keep their own licenses (above, and in `third_party/`).
The license covers this project's code only: it grants nothing for Nintendo's game.
