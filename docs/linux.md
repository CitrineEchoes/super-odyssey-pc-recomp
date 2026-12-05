# Captain Toad PC Recomp on Linux and Steam Deck (experimental)

> **Experimental.** Work in progress: expect rough edges, and please report what you find (see the end of this page).

The Linux version is an AppImage: one file that runs on SteamOS and on desktop distributions (glibc 2.35 or newer:
Ubuntu 22.04, Debian 12, Fedora 36, Arch, SteamOS, ...). It's built with `make appimage` (`tools/linux/appimage.sh`,
in Ubuntu 22.04 containers).

You need a Vulkan 1.3 driver (Mesa RADV / ANV / NVK, or NVIDIA's), a 64-bit x86 CPU (AVX2 recommended; older ones
work, slower), a few GB of free space, and the extracted **`exefs`** and **`romfs`** folders of your own copy of
Captain Toad: Treasure Tracker, version 1.4 (the update already applied).

## Installing

    chmod +x "Captain Toad PC Recomp-<version>-linux-x86_64.AppImage"
    "./Captain Toad PC Recomp-<version>-linux-x86_64.AppImage"

The installer asks for the folder that holds your game's extracted `exefs` and `romfs` folders, and where to install.
Then it builds the game code for your PC (a few minutes on a desktop, longer on a Steam Deck) and prepares the
shaders, once.

If the AppImage won't start with a FUSE error, install your distribution's `fuse3` package, or run it with
`APPIMAGE_EXTRACT_AND_RUN=1`.

## Steam Deck

Not checked on a Deck yet. The intended way: do the install once in **Desktop Mode** (the file pickers need it), then
play from **Gaming Mode**.

1. Put the AppImage on the SD card and make it executable (Properties > Permissions > *Is executable*, or `chmod +x`
   in Konsole).
2. Start it. At **Install the game to**, choose a folder on the SD card: the game data, the compiled shaders and your
   saves go there. The choice is remembered in `~/.config/captain-toad-pc-recomp/data-folder.txt`.
3. Close Steam, then press **Add to Steam** on the installer's completion screen (also in **F1 > Updates**). Start
   Steam again and play from Gaming Mode. The shortcut remembers both the AppImage and the selected data folder.
   With several Steam accounts, it uses the one marked most recently signed in.

The action is optional. Other shortcuts, their tags, icons and controller settings are preserved. Adding the same
install again updates its existing entry rather than making duplicates. **Undo Steam shortcut change** restores the
previous file only while it still matches the change this app made. No shortcut is created without pressing the
button.

The game runs one gameplay step per frame, so don't use the Deck's frame limit below 60: a 30 or 40 FPS limit slows
the game itself down.

## Where things are

The install folder you chose (default `~/.local/share/captain-toad-pc-recomp`, or `$XDG_DATA_HOME/...`):

- `extracted/` - your game data and the game code built from it (`ctoad_game.so`)
- `save/` - your saves, `cache/` - compiled shaders, `settings.ini` - settings

The log, `CaptainToadRecomp.log`, is always in `~/.local/share/captain-toad-pc-recomp` (on the internal drive,
wherever the game is installed); started from a terminal, it prints there instead.

`CTOAD_DATA_ROOT=<dir>` uses another folder for one start.

## Reporting a problem

Open an issue with your distribution or SteamOS version, GPU and driver version, what happened, and the log file.
Never attach game files.
