## Fixed

- **Crash when travelling from one kingdom to another** (#205): when a kingdom unloaded, the game's texture memory could be freed while our code still checked a texture that used it. It now keeps what it needs from when the texture was made. The crash was rare and random, so tell us if it still happens.

No game code rebuild or shader preparation after updating from 1.0.7.

Updates will be released weekly to maintain the project. Thank you for the reports and logs!
