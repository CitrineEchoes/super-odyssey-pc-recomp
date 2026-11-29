## Fixed

- **Spin throw button and Shake button** (#204, #145): they now flick the controller sideways the way the game reads a spin throw, and the real controller's tilt no longer mixes in. In our keyboard test every press gave a spin throw (before, often a plain throw, more so at 120 FPS). Not tested with every gyro controller yet.
- **Sound stuttering during the travel cutscenes on busy CPUs** (#209): the game's sound step no longer gets paused by Windows while the mixer waits for it. In our test with only two CPU cores, the sound no longer cut out.

No game code rebuild or shader preparation after updating from 1.0.9.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
