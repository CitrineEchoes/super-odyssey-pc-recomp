# Online multiplayer: SMOO-Plus

*Super Mario Odyssey: Online* is a fan-made mod that adds online co-op: other players' Marios in your kingdoms, their
name tags, and shared progress. The port can run **SMOO-Plus** (its maintained successor) on Windows, Linux and macOS
(Apple Silicon), and play on the same public servers. It is **off by default**: with **Online multiplayer (SMOO-Plus)**
off the port behaves exactly as without this feature - no network, and any SMOO-Plus files in `mods/` are ignored.

## Playing

1. Set up the game as usual, from **version 1.0.0** game files (SMOO-Plus is made for 1.0.0, not 1.4.1).
2. Get a SMOO-Plus release this port knows (below) and put its folder in `mods/` (Mods > Open mods folder), so the
   mod's code is `mods/<folder>/exefs/subsdk4`.
3. **Mods > Online > Online multiplayer (SMOO-Plus): On**, set a **Player name**, and restart the game.
4. The next start builds the game code once more, with the mod's hooks in it (a few minutes, like the first setup).
5. The mod asks for a server the first time. **Mods > Online > Server** lists the public servers from smoo.it; the pick
   fills in the mod's keyboard.

The known builds (others are refused, with the reason in the Mods tab):

| Build | Windows | Linux | macOS |
|---|---|---|---|
| SMOO-Plus SR-1.0.0 (official release) | no - its memory aliases can't be mapped on Windows | yes | no - same reason |
| SMOO-Plus SR-1.0.0, recomp fork build ([mitch030504/SMOO-Plus](https://github.com/mitch030504/SMOO-Plus/releases)) | yes | yes | yes |
| SMOO-Plus 0.6.0-pre (official release) | no - same reason | yes | no - same reason |

The recomp fork build is SR-1.0.0 with two changes: a NULL check (the official build crashes on a first boot without a
save) and LibHakkun mapping its memory aliases at 64 KB-aligned addresses, which Windows requires and macOS' 16 KB pages
accept.

## How it works

- **The mod's code**: a SMOO-Plus release is a Switch plugin (`subsdk4`, built with LibHakkun). The setup lifts it like
  the game's own modules and loads it as a fourth guest module; where the mod hooks the game (its "sites", listed per
  release in `data/mods/smoo-plus/*.json`, made by `tools/mod_sites.py`), the generated code checks the live
  instruction, so the mod's trampolines run as on the console. With the mod the game code is a second library next to
  the vanilla one (`odyssey_game-<hash>`); switching the mod off loads the vanilla one again, without a rebuild.
- **The OS edges LibHakkun needs** (`runtime/rtld.c`, `runtime/codemod.c`): the module list rtld keeps, the svc calls it
  uses to map its RW aliases (Linux: shared pages; Windows: placeholders and section views; macOS: Mach VM remaps of the
  same pages), the SDK functions it calls by name (nifm, swkbd, NVN's bootstrap get the runtime's own bodies). The game's
  own rtld image loads into a 16 MB slot below main's: on Linux and Windows at 0x6FFF000000, but macOS keeps the range
  below main's for itself (0xFC0000000-0x7000000000, which a fixed allocation there can't have), so on macOS the slot is
  reserved at the highest free 16 MB below 0xF00000000 - and when there is none, the mod doesn't run that boot (the
  reason is in the log) and the game starts without it.
- **The network** (`runtime/services/bsd.c`, `sfdnsres.c`): the Switch's socket and DNS services on the host's sockets,
  only while the setting is on (`nn::nifm` reports no network otherwise, as a Switch without a connection).
- **"Restart game"** closes the sockets, stops the mod with the game and loads it again.

## Testing

`make test-bsd`, `test-codemod`, `test-codemod-os`, `test-codemod-sites`, `test-hle-funcs`, `test-smooit`,
`test-win-native` (Windows, or Wine), `test-mac-native` (macOS: the guest window's shared pages and aliases). Two clients
on a local server: `tools/smoo/sync_test.sh` (checkpoint sync between them; the mod's own log comes from
`tools/smoo/modlog.py`). Dev switches: `ODYSSEY_ONLINE=0/1` (this run's setting), `ODYSSEY_SMOO_SERVER=host:port`,
`ODYSSEY_PLAYER_NAME`, `ODYSSEY_TRACE_IPC=1`.

Tested: Linux (Radeon RX 9070 XT, RADV) and Windows under Proton-GE: two clients on a local server and on smoo.it,
Windows + Linux together, checkpoints and regional coins, kingdom changes, Restart game, a server going away and coming
back. Clients with different display settings play together: 120 FPS + 21:9 + 2x resolution against 60 FPS + 16:9 +
handheld + 50% (and swapped), 4:3 - sync, name tags on the right Mario, the mod's menus, and the other player's Mario
moving smoothly at 60 and 120 FPS (the in-between draws included). The Windows-specific runtime parts also run natively
on Windows in CI (`make test-win-native`). macOS: built and its memory code tested on GitHub's Apple Silicon CI
(`make test-mac-native`); not yet played on a Mac. Not yet: a Windows PC's own play-test, frame generation (Windows only;
it can't be judged under Proton), a Steam Deck, playing with Switch or emulator players.
