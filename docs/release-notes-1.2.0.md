## Fixed

- **Shaders compiled again after preparing them** (#226 by JIStream): preparing the shaders on the start page and then quitting threw the prepared pipeline cache away, so the next game stuttered on new effects.
- **Builds survive download outages** (#225 by mitch030504): the packages' downloads are retried and checked, so a server outage no longer breaks a build.

## New

- **Online multiplayer with SMOO-Plus** (#223, #224 by mitch030504): other players' Marios in your kingdoms, on the same public servers as Switch and emulator players. Off by default: Mods > Online > Online multiplayer (SMOO-Plus), with a supported SMOO-Plus release in mods/ and game 1.0.0 files. How to set it up: docs/smoo-plus.md. The game code is rebuilt once after this update.
