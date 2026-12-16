# AI Level Completer development roadmap

## Target and verified build

- Target: Geometry Dash Android 2.2081, Android 64-bit.
- Geode SDK: 5.11.2; C++23.
- The GitHub Actions workflow runs the engine-independent decision-core tests and builds/uploads an Android64 `.geode` package.
- Build #109 (commit `3dba2539368ad096a3117e5f26b6fd9263b78820`) completed successfully: offline tests passed, Android64 build passed, and the installable package upload passed.
- This is build/logic-test evidence only. No actual Geometry Dash Android runtime test has been completed.

## Implemented in source

### Live adapter and local operation
- Hooks `PlayLayer` updates and player-death callbacks.
- Reads live level objects through the `cocos2d::CCArray` binding.
- Makes deterministic decisions locally; no API key, external AI service, or network connection is required.
- Enables live autonomous input for Cube and Robot only.
- Presses/releases the actual jump button through the player input interface.

### Cube and Robot decision logic
- Explicit known-object classification for a set of spikes, saws, and animated hazards; hazardous slopes and invisible blocks are also recognized.
- Filters passable, no-touch, and decorative objects from the relevant sensing paths.
- Uses player-front-edge approach distance and coarse vertical hazard bounds.
- Detects standard solid blocks as platform candidates, distinguishing higher platforms from same/lower platforms across a real support gap.
- Uses a height-aware approximate landing interval, learned Cube airtime/apex, and platform width to reject some unreachable targets.
- Maintains separate hazard and platform target latches, re-arms for distinct nearby targets, supports close Cube hazard chains, and supports variable-duration Robot holds.
- Resets transient latches after death/retry without discarding learned timing.
- Filters Cube jump-learning samples and persists learned airtime/apex and death/timing values locally.

### Decision-core tests
- Tests cover hazard classification, vertical hazard filtering, approach distance, higher/same/lower platform cases, target re-arming, landing reachability, Cube chaining, Robot holds, retry resets, learning bounds, and preliminary non-Cube mode decisions.
- These are engine-independent logic tests; they do not validate Geode hooks, real collision behavior, or actual gameplay.

## Current limitations and blockers

- Live autonomous control is restricted to Cube and Robot.
- Ball, UFO, Ship, Wave, and Spider have preliminary core logic but no validated live adapter sensors/control path. Swing is not yet implemented.
- Hazard recognition is incomplete: custom and trigger-driven hazards, many moving hazards, pads, orbs, portals, dual mode, and complex sequences are not comprehensively modeled.
- Platform sensing currently relies on standard solid block object ID 1. Landing reachability is an approximation, not a full jump-arc/collision simulation.
- Death-based timing adjustment is heuristic rather than robust trajectory-based learning.
- There is no verified automated Android emulator/gameplay runner in the current workflow, so actual in-game testing remains outstanding.

## Remaining milestones

1. **Runtime validation:** test Cube/Robot in controlled levels, including rapid consecutive jumps, block-to-block routes, higher/lower platform landings, and jump hold/release timing.
2. **Perception:** expand object classification and geometry sensing with explicit handling for unknown/custom objects and moving hazards; avoid false-positive jumps.
3. **Route planning:** improve platform candidate selection and landing prediction with collision-aware trajectories and measured game physics.
4. **Additional modes:** integrate Ball, UFO, Ship, Wave, Spider, and Swing one at a time, only enabling each live mode after its sensors, input semantics, and regression cases are validated.
5. **Learning:** improve death attribution and safe adaptation while keeping learned values bounded, persistent, and isolated by mode.
6. **User experience:** implement reliable Auto-Play/Learning/Human-Like/Extreme settings as appropriate, an on-screen progress/status display, retry/replay controls, and attempt analytics.
7. **Quality and release:** expand integration/regression checks, validate Android runtime stability and CPU use, review settings/persistence, and prepare release documentation.

The project is a working Android64 build prototype, not a verified all-mode level completer. Completion requires successful runtime gameplay tests in addition to CI builds.
