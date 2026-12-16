# AI Level Completer

An offline Geometry Dash Geode mod that autonomously controls the player. The current target is **Geometry Dash Android 2.2081**, **Geode SDK 5.11.2**, Android 64-bit.

## Current live implementation

- Hooks the live `PlayLayer` update and player-death callbacks.
- Reads level objects from the live `cocos2d::CCArray` collection.
- Runs an engine-independent, deterministic decision core locally. No API key, network service, paid inference, or external AI is required.
- Live autonomous input is currently enabled for **Cube and Robot only**.
- Cube/Robot sensing includes an explicit allowlist of known spike, saw, and animated-hazard object IDs, hazardous slopes, and invisible blocks. Unknown object IDs are not guessed to be lethal.
- Scans ordinary solid blocks to identify higher platforms and same-height/lower platforms across a real gap.
- Estimates platform landing windows using horizontal speed, learned Cube airtime, and learned Cube jump apex. This is a heuristic envelope, not exact Geometry Dash physics simulation.
- Avoids repeating the same jump for one hazard/platform target, re-arms for distinct nearby targets, and resets transient control state after death/retry.
- Supports rapid Cube hazard chaining and a variable-duration Robot jump hold.
- Learns Cube jump airtime and apex from filtered, ordinary near-level landings and persists those estimates locally.
- Persists death count and bounded heuristic timing feedback through Geode saved values.

## Important limitations

The live adapter deliberately enables only Cube and Robot. Although the decision core contains preliminary logic for Ball, UFO, Ship, Wave, and Spider, those policies are **not yet connected to validated live sensors and input behavior**. Swing is not implemented in the decision core. Do not assume support for all modes.

Object sensing is incomplete: custom hazards, trigger-driven hazards, many moving hazards, pads, orbs, portals, dual-mode interactions, and complex sequences are not comprehensively modeled. Platform detection currently relies on standard solid block object ID 1. Landing estimates are approximations and need controlled in-game validation.

Death-based timing feedback is a coarse heuristic, not a trained neural network or robust trajectory-based learning. This prototype is not yet an all-level solver. Android CI success proves that the configured target compiles and packages; it does **not** prove the mod plays correctly in Geometry Dash.

## Build and verification

The GitHub Actions workflow `.github/workflows/android64.yml` runs the offline decision-core C++ tests and builds an Android64 Geode package with SDK 5.11.2. A successful run uploads an artifact ZIP containing the installable `.geode` file.

For local builds, install a compatible Geode CLI/SDK and Android toolchain, then run:

```sh
cd ai-level-completer
geode build
```

The latest recorded successful Android64 build is **Build #109**, commit `3dba2539368ad096a3117e5f26b6fd9263b78820`. Its offline decision-core tests, Android64 build, and package upload all passed. Actual in-game/device behavior has not yet been verified.

## Development priorities

1. Validate Cube and Robot movement in controlled Geometry Dash test levels, especially rapid jumps, jump holds/releases, and jumps to lower platforms.
2. Improve hazard/object classification and collision-aware route selection.
3. Connect and validate additional game modes one at a time, starting with reliable live sensors and correct input semantics.
4. Add visible status/progress, retry/replay controls, and attempt analytics.
5. Expand regression coverage, then verify CPU use, persistence, and Android runtime stability.
