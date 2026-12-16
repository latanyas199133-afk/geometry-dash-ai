# AI Level Completer development roadmap

## Implemented in source (prototype)

- Geode PlayLayer adapter observes standard spike objects.
- Corrected object traversal to use the documented `cocos2d::CCArray*` object collection.
- Agent decisions are local and deterministic.
- The live adapter now feeds basic player fields into the decision core for cube and robot.
- The live adapter presses the actual jump button and releases it on the next update.
- Local saved values retain death count and a bounded heuristic timing correction.
- A separate engine-independent decision core defines preliminary policies for cube, robot, spider, UFO, ship, wave, and ball.
- A host-side C++ test run of the decision-core logic passed. This does not verify the Geode adapter or Android package.

## Integration still required

The live adapter currently enables only cube and robot against standard spike objects. Other modes and hazard classes must remain disabled until the adapter supplies reliable observations and correctly translates button semantics. In particular, ship/UFO/wave need vertical corridor sensing, ball/spider need gravity and surface-state handling, and swing needs its own policy. The current death timing feedback is a coarse heuristic, not robust trajectory-based learning.

## Remaining milestones

1. Compile the Android Geode package against the exact 2.2081 SDK/toolchain.
2. Run the committed native unit tests directly from the repository and expand coverage for jump latching and reset behavior.
3. Validate live cube/robot object sensing and jump timing in a controlled test level.
4. Add robust object classification for blocks, spikes, slopes, portals, pads, orbs, and moving hazards.
5. Integrate and validate UFO, ship, wave, ball, spider, and swing policies one mode at a time.
6. Add retry/replay controls, on-screen status, progress tracking, and attempt analytics.
7. Benchmark CPU use and verify all learning data remains on-device.

The repository source is not yet a tested Android release.
