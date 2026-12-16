# AI Level Completer

Offline Geode mod prototype targeting Geometry Dash Android 2.2081.

## Milestone 0.1.0

- Hooks the live PlayLayer and controls the real PlayerObject.
- Reads level objects directly from game memory (no screenshots or cloud service).
- Detects standard spike objects and decides when to jump based on distance.
- Releases jump input after a short tap.
- Saves death count and a bounded timing adjustment locally through Geode saved values.
- No API key, internet connection, external AI service, or paid inference.

## Current limitations

This is the first gameplay-agent foundation, not a finished all-level solver. The sensor/controller currently handles standard spikes and ground-based cube/robot jumps only. Ship, UFO, ball, wave, spider, portals, pads, orbs, moving hazards, and complex sequences need separately validated state/action logic. The timing adjustment is a basic online learning signal, not a trained neural network.

## Build

Requires Geode SDK 4.4.0 and an Android NDK/toolchain suitable for the target device.

```sh
cd ai-level-completer
geode build
```

This source snapshot has not yet been compiled or tested in a live Android Geometry Dash installation. It is not an installable .geode release until that verification is complete.
