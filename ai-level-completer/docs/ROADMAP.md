# AI Level Completer development roadmap

## Implemented in source (prototype)

- Geode PlayLayer adapter observes standard spike objects.
- Agent decisions are local and deterministic.
- Local saved values retain death count and timing adjustment.
- A separate engine-independent decision core now defines policies for cube, robot, spider, UFO, ship, wave, and ball.
- Native unit tests cover basic cube decisions, death-learning adjustment, dead-player safety, ship hold decisions, and UFO taps. The standalone decision-core test executable was compiled with `g++ -std=c++17 -Wall -Wextra -Werror` and passed.

## Integration still required

The multi-mode decision core is deliberately not wired into all live game modes yet. The Geode adapter must first provide validated observations for each mode, including vertical safe corridors and hazard classes. It must also translate held-button states and edge-triggered taps correctly. Do not enable a mode in live play until those observations and actions are tested against the target GD/Geode build.

## Remaining milestones

1. Compile the Android Geode package against the exact 2.2081 SDK/toolchain.
2. Run native unit tests and fix all failures.
3. Validate live cube/robot object sensing and jump timing in a test level.
4. Add robust object classification for blocks, spikes, slopes, portals, pads, orbs, and moving hazards.
5. Integrate and validate UFO, ship, wave, ball, spider, and robot policies one mode at a time.
6. Add retry/replay controls, on-screen status, progress tracking, and attempt analytics.
7. Benchmark CPU use and verify all learning data remains on-device.

The repository source is not yet a tested Android release.
