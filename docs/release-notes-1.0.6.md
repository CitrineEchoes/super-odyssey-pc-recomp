## New

- **Walk modifier** (#196, thanks to @GiovanniBorrelli): hold Left Shift, or a controller button you choose, to walk in small steps. Walk speed and a "Hold to run" mode are in Controls.
- **Shader preparation covers your settings**: the versions of shaders that Soft shadow edges, HUD quality High, Bloom quality High and HDR use are now prepared with the others, so raising those settings should no longer cause hitches while playing.

## Fixed

- **Long black screens on RTX 50-series cards** at the start and when loading some areas or old saves (#188): the game's one very large shader no longer holds up the picture while the graphics driver compiles it. Not tested on an RTX 50 card yet; please tell us if it still happens.
- **Soft shadow edges** work again (1.0.5 turned them off by mistake).
- **Radeon 660M / 680M on Linux** (#139): the game no longer needs a launch command to get past the opening.
- **Linux with RecompLauncher** (thanks to @Xarishark): the launcher's Logs button now finds the game's log.

After updating, a short shader pass runs once before the game starts (about 10 seconds on our test PC, about a minute on the Steam Deck). No game code rebuild.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
