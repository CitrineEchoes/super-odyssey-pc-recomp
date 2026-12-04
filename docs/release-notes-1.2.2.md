## Fixed

- **Intel HD / UHD graphics crash at the start of play** (#163, #199, #214, #220, #234): three things the game did that Vulkan doesn't allow on these drivers are fixed - the 1.0.11 fix that never took effect there, depth clamp in pipelines built ahead of time, and ASTC textures. We have no Intel graphics to test on: please tell us if it still crashes.
- **No text in the game** (#235): the game's font could be handed out empty when two parts of the game asked for it at once.
- **A crash right before Mario can move** (#217): a texture could be read while it was being freed.
- **Linux crash reports** named crashes inside the graphics driver as the port's own code (#217, #238).
- **Mods**: a file a mod removes on purpose no longer comes back from the game (#124).
- **Motion from a DSU server**: servers that send no timestamps work.
- **Starting with code mods**: switching an IPS / pchtxt mod after using online play's library could stop the start.

## New

- **80 FPS** (#239): a third of a 240 Hz display.
