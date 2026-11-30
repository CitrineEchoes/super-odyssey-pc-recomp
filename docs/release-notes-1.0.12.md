## Fixed

- **Graphics rule breaks found with Vulkan's own checker**: the game could build some shaders from pieces made for a different layout, which some graphics drivers may handle badly; and DLSS's images now allow being cleared. Found by running the game under the Vulkan validation layer.

## New

- **Motion from a DSU server** (#156): Controls > Motion from a DSU server takes gyro and motion from DS4Windows, BetterJoy, SteamDeckGyroDSU, Handheld Companion and similar tools - for controllers whose gyro the game can't read itself, such as with Steam Input on, the Steam Controller or a PC handheld. Not tested with every server yet; if a motion goes the wrong way, use Invert gyro.
- **Down throw and Controller type** (#145): the down throw is a move the game allows only with two Joy-Cons. Controls > Controller type > Two Joy-Cons lets any controller do it (a downward flick, or the new Down throw button), and the game's hints then show Joy-Cons.
- **Restore defaults in the game's menu**: Quit > Settings > Restore defaults puts every setting back as on the Switch (your controls, languages, graphics card and volume stay; the old settings are kept as a backup file), then Restart now applies the ones that need a restart.
