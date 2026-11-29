## Fixed

- **A second "Super Odyssey PC Recomp" holding gigabytes of memory** (#206): after the start page prepares shaders, the game starts again in a new process and the first one waits in the background (so launchers still see the game). It no longer loads shaders it never uses first, and gives its memory back while it waits: about 14 MB instead of 1-3 GB in our test.
- **Shake button with a motion controller** (#204, #168): its shake now always keeps the steady rhythm the game needs for a spin or roll, also when the controller has a gyro. Not tested with every controller; please tell us if it still misses.
- **Crash on older Intel graphics (HD / UHD 620)** (#163, #199): a graphics feature the Intel driver crashed with is no longer turned on at all. Not tested on Intel hardware; please tell us if it still crashes.
- **Korean menu** (#171): about 140 texts of the F1 menu and the start page that still showed in English are now translated.

No game code rebuild or shader preparation after updating from 1.0.8.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
