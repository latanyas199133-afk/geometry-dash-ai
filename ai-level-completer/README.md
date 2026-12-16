# AI Level Completer

Offline Geode mod prototype targeting Geometry Dash Android 2.2081.

## Current implementation

- Hooks the live `PlayLayer` update and death callbacks.
- Reads the actual level object collection through Geode's `CCArray` binding.
- Detects standard spike objects (object ID 8).
- Feeds live player position, horizontal speed, vertical velocity, grounded state, and mode into the engine-independent decision core.
- Uses the core's cube/robot policy to issue real `PlayerObject` jump-button input.
- Releases the jump input on the following update.
- Persists death count and a bounded, heuristic spike-timing correction through Geode saved values.
- Runs locally; no API key, network connection, external AI service, or paid inference is used.

## Deliberate limitations

Only cube and robot are enabled in the live adapter, and only standard spikes are sensed. Ship, UFO, ball, wave, spider, swing, platformer controls, portals, pads, orbs, slopes, blocks, moving hazards, dual mode, and complex sequences are not yet enabled. The decision core contains preliminary policies for some additional modes, but they are not connected to validated live sensors and controls.

The death-based timing adjustment is an early heuristic. It uses the reported collision object and player position as a coarse early/late signal; it is not yet trajectory-based learning or a trained neural network. The mod is not an all-level solver.

## Build

Requires Geode SDK 4.4.0 and a compatible Android NDK/toolchain for the target Geometry Dash Android 2.2081 installation.

```sh
cd ai-level-completer
geode build
```

The current source has not been compiled against the Android Geode SDK or tested inside Geometry Dash. No installable `.geode` package has been produced yet. Do not treat this prototype as a release until that build and in-game verification are complete.


## Automated Android build

The repository includes a GitHub Actions workflow at `.github/workflows/android64.yml`. Pushes affecting this project trigger an Android 64-bit Geode build. When the build succeeds, GitHub Actions publishes an `AI-Level-Completer-Android64` artifact ZIP containing the installable `.geode` package. A source ZIP is not an installable mod.
