## Fixed

- **Long freezes when a new area loads on RTX 50-series cards** (#210): shaders the graphics driver hasn't seen yet are now built in the background instead of stopping the picture, and a frame waits at most 0.3 s for them. Before, the opening cutscene could stand still for 40 s and the camera froze in the Cascade Kingdom. Not tested on an RTX 50-series card yet.
- **Crash at the start of play on Intel UHD / HD Graphics 620** (#163, #199): the game drew into a picture format these Intel drivers can't draw into; such pictures now use one they can. Not tested on Intel graphics yet.

## New

- **Up throw button** (#145): Controls > Up throw throws Cappy straight up, as flicking the controller upward does. No key or button by default.

No game code rebuild or shader preparation after updating from 1.0.10.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
