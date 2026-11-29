## New

- **FSR 4 on more AMD cards** (#190): the game now uses FSR 4 on any AMD graphics card AMD's own software offers it on (RX 6000 and 7000 too, not only RX 9000), and falls back to FSR 3.1 where it doesn't. The broken picture in scenes where the game lowers its own resolution, like the opening cutscene (#66), which kept FSR 4 to RX 9000 cards, is fixed. Not tested on those cards yet; please tell us how it looks.

## Fixed

- **Looping videos in the game** (#200): videos meant to repeat, like the one on the wall in Shiveria Town, now play on instead of leaving a blank screen.
- **Long freeze on arriving in some kingdoms on RTX 50-series cards** (#160): the shaders the sun's shadows use are now prepared with the others, and one that isn't ready no longer holds up the picture. In our tests Metro Kingdom no longer compiles anything while playing; not tested on an RTX 50 card yet.

After updating, a short shader pass runs once before the game starts (a few seconds). No game code rebuild.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
