## Fixed

- **AMD and Adreno graphics rule breaks**: compute shaders asked for more shared memory than these GPUs allow, and the game's memory was given to the GPU as one buffer larger than AMD allows. Both now stay within the limits.
- **Controllers from Sunshine / Moonlight**: a virtual Xbox controller that only XInput reports (Sunshine's Xbox 360 emulation, for example when streaming to a Steam Deck) is now used by the game.
- **macOS: blue-tinted scene and black triangles** (#213, #221 by dos-ise).
- **Files the game opened stayed open**, so on Windows a later delete of that file could stop the game; **Restart game crashed on Linux**; and **the Windows version can build its game code under Proton** (#222 by mitch030504).

## New

- **Code mods**: IPS and pchtxt patches in a mod's exefs folder (mods/<Mod name>/exefs/) now work, for the game version they are made for. Switching one on or off rebuilds the patched parts of the game code at the next start. Mods that add their own program to the game (subsdk files) still can't be used.
- **Field of view down to 70%** (#218): Mario bigger on a small screen.
