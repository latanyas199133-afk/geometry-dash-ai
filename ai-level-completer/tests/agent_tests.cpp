#include "../src/agent.hpp"
#include <cassert>

int main() {
    using namespace ailc;

    // The first orb pass supports only ordinary jump-activated orb IDs.
    assert(isSupportedOrbObjectId(36));
    assert(isSupportedOrbObjectId(141));
    assert(isSupportedOrbObjectId(1332));
    assert(isSupportedOrbObjectId(84));
    assert(isSupportedOrbObjectId(1022));
    assert(isSupportedOrbObjectId(1333));
    assert(!isSupportedOrbObjectId(0));
    assert(!isSupportedOrbObjectId(1704));

    // Orb contact creates exactly one fresh tap per object identity. A new
    // orb can trigger immediately, and retry clears the latch.
    Agent orbAgent;
    Observation orbObservation;
    orbObservation.mode = Mode::Cube;
    orbObservation.orbTouching = true;
    orbObservation.orbIdentity = 101;
    auto firstOrbTap = orbAgent.decide(orbObservation);
    assert(firstOrbTap.button == Button::Jump && firstOrbTap.tap && !firstOrbTap.hold);
    auto duplicateOrbTap = orbAgent.decide(orbObservation);
    assert(duplicateOrbTap.button == Button::None && !duplicateOrbTap.tap);
    orbObservation.orbIdentity = 102;
    auto secondOrbTap = orbAgent.decide(orbObservation);
    assert(secondOrbTap.button == Button::Jump && secondOrbTap.tap);
    orbObservation.orbTouching = false;
    assert(orbAgent.decide(orbObservation).button == Button::None);
    orbObservation.orbTouching = true;
    orbObservation.orbIdentity = 102;
    assert(orbAgent.decide(orbObservation).tap);
    orbAgent.resetEpisode();
    assert(orbAgent.decide(orbObservation).tap);

    Agent robotOrbAgent;
    orbObservation.mode = Mode::Robot;
    assert(robotOrbAgent.decide(orbObservation).tap);
    Agent shipOrbAgent;
    orbObservation.mode = Mode::Ship;
    assert(!shipOrbAgent.decide(orbObservation).tap);

    // Auto-rated levels must remain untouched even when Auto-Play is enabled.
    assert(!shouldRunAgent(true, true));
    assert(!shouldRunAgent(true, false));
    assert(shouldRunAgent(false, true));
    assert(!shouldRunAgent(false, false));

    assert(shouldDeferJumpForPad(true, 20.f, 60.f));
    assert(!shouldDeferJumpForPad(true, 80.f, 60.f));
    assert(!shouldDeferJumpForPad(true, 0.f, 0.f));
    assert(!shouldDeferJumpForPad(false, 20.f, 60.f));
    assert(!shouldDeferJumpForPad(true, -1.f, 60.f));
    // Only pads intersecting the player's vertical route should defer a jump.
    assert(padOverlapsPlayerRoute(0.f, 12.f, 0.f, 30.f));
    assert(!padOverlapsPlayerRoute(80.f, 92.f, 0.f, 30.f));
    assert(!padOverlapsPlayerRoute(-92.f, -80.f, 0.f, 30.f));
    assert(padOverlapsPlayerRoute(30.f, 42.f, 0.f, 30.f));
    assert(padOverlapsPlayerRoute(34.f, 46.f, 0.f, 30.f));
        // Approach distance measures to the obstacle's near face.
    assert(leadingEdgeDistance(100.f, 130.f, 24.f) == 54.f);
    assert(leadingEdgeDistance(100.f, 130.f, -5.f) == 30.f);
    assert(leadingEdgeDistance(100.f, 80.f, 20.f) == 0.f);

    assert(approachDistance(100.f, 130.f) == 30.f);
    assert(approachDistance(100.f, 80.f) == -20.f);

    // Continuous floor blocks are not jump targets. A higher landing is,
    // and same/lower landings require a real gap from the supporting block.
    assert(!isPlatformJumpTarget(0.f, true, 0.f));
    assert(!isPlatformJumpTarget(-20.f, true, 20.f));
    assert(isPlatformJumpTarget(24.f, false, 0.f));
    assert(isPlatformJumpTarget(0.f, true, 40.f));
    assert(isPlatformJumpTarget(-60.f, true, 45.f));
    assert(!isPlatformJumpTarget(-100.f, true, 45.f));
    assert(!isPlatformJumpTarget(0.f, false, 45.f));

    // Filter unreachable candidates before scoring: a closer, taller block
    // beyond the jump apex must not hide a farther reachable landing.
    assert(!isReachablePlatformJumpTarget(
        50.f, 60.f, 48.f, false, 0.f, 300.f, 0.42f, 48.f));
    // Robot's held-jump route filter uses the same 65-unit minimum apex
    // as the Robot jump controller, so taller reachable landings survive.
    assert(isReachablePlatformJumpTarget(
        50.f, 60.f, 48.f, false, 0.f, 300.f, 0.42f, 65.f));
    assert(isReachablePlatformJumpTarget(
        70.f, 24.f, 48.f, false, 0.f, 300.f, 0.42f, 48.f));
    assert(!isReachablePlatformJumpTarget(
        70.f, 24.f, 48.f, false, 0.f, 300.f, 0.42f, 24.f));
    assert(isReachablePlatformJumpTarget(
        90.f, -60.f, 64.f, true, 45.f, 300.f, 0.42f, 48.f));

    // Route scoring prefers a wider landing at equal distance/height and
    // penalizes large vertical changes.
    assert(platformRouteScore(40.f, 0.f, 80.f) < platformRouteScore(40.f, 0.f, 16.f));
    assert(platformRouteScore(40.f, 0.f, 40.f) < platformRouteScore(40.f, -80.f, 40.f));

    // Route learning distinguishes upward, level, and downward transitions.
    assert(platformRouteBucket(40.f, -20.f) == 0);
    assert(platformRouteBucket(100.f, 0.f) == 4);
    assert(platformRouteBucket(180.f, 24.f) == 8);
    assert(platformRouteLearningAdjustment(0, 0) == 0.f);
    assert(platformRouteLearningAdjustment(0, 1) > 0.f);
    assert(platformRouteLearningAdjustment(1, 0) < 0.f);
    assert(platformRouteLearningAdjustment(0, 100) == 36.f);
    const float strongSuccessAdjustment = platformRouteLearningAdjustment(100, 0);
    assert(strongSuccessAdjustment < -11.7f && strongSuccessAdjustment > -12.f);

    // Height-aware jump trajectories: higher landings happen earlier,
    // lower landings later, and platforms at/above the apex are unreachable.
    const float levelTime = estimatedLandingTime(0.f, 0.42f, 48.f);
    const float upperTime = estimatedLandingTime(24.f, 0.42f, 48.f);
    const float lowerTime = estimatedLandingTime(-40.f, 0.42f, 48.f);
    assert(std::abs(levelTime - 0.42f) < 0.001f);
    assert(upperTime < levelTime);
    assert(lowerTime > levelTime);
    assert(estimatedLandingTime(48.f, 0.42f, 48.f) == 0.f);
    assert(estimatedLandingRange(300.f, 24.f, 0.42f, 48.f) <
        estimatedLandingRange(300.f, 0.f, 0.42f, 48.f));
    assert(estimatedLandingRange(300.f, -40.f, 0.42f, 48.f) >
        estimatedLandingRange(300.f, 0.f, 0.42f, 48.f));
    assert(isPlatformLandingReachable(70.f, 24.f, 48.f, 300.f, 0.42f, 48.f));
    assert(!isPlatformLandingReachable(70.f, 52.f, 48.f, 300.f, 0.42f, 48.f));

    // Known lethal object catalogue: alternate spikes, saws and animated hazards.
    assert(classifyHazardObjectId(8) == Hazard::Spike);
    assert(classifyHazardObjectId(103) == Hazard::Spike);
    assert(classifyHazardObjectId(88) == Hazard::Saw);
    assert(classifyHazardObjectId(98) == Hazard::Saw);
    assert(classifyHazardObjectId(918) == Hazard::Animated);
    assert(classifyHazardObjectId(1327) == Hazard::Animated);

    // Invisible spike variants must be detected even though they are not
    // ordinary visible spike sprites.
    assert(classifyHazardObjectId(144) == Hazard::Spike);
    assert(classifyHazardObjectId(145) == Hazard::Spike);
    assert(classifyHazardObjectId(205) == Hazard::Spike);
    assert(classifyHazardObjectId(459) == Hazard::Spike);

    // Explicit 2.0 hazard objects: spiked shapes, saws, spike blades,
    // wide/round hazards, and hazardous slopes/blocks.
    assert(classifyHazardObjectId(1701) == Hazard::Spike);
    assert(classifyHazardObjectId(1702) == Hazard::Spike);
    assert(classifyHazardObjectId(1703) == Hazard::Spike);
    assert(classifyHazardObjectId(363) == Hazard::Slope);
    assert(classifyHazardObjectId(364) == Hazard::Slope);
    assert(classifyHazardObjectId(365) == Hazard::Spike);
    assert(classifyHazardObjectId(366) == Hazard::Slope);
    assert(classifyHazardObjectId(367) == Hazard::Slope);
    assert(classifyHazardObjectId(368) == Hazard::Spike);
    assert(classifyHazardObjectId(1705) == Hazard::Saw);
    assert(classifyHazardObjectId(1706) == Hazard::Saw);
    assert(classifyHazardObjectId(1707) == Hazard::Saw);
    assert(classifyHazardObjectId(1708) == Hazard::Spike);
    assert(classifyHazardObjectId(1709) == Hazard::Spike);
    assert(classifyHazardObjectId(1710) == Hazard::Spike);
    assert(classifyHazardObjectId(1716) == Hazard::Spike);
    assert(classifyHazardObjectId(1717) == Hazard::Slope);
    assert(classifyHazardObjectId(1718) == Hazard::Slope);
    assert(classifyHazardObjectId(1722) == Hazard::Spike);
    assert(classifyHazardObjectId(1723) == Hazard::Slope);
    assert(classifyHazardObjectId(1724) == Hazard::Slope);
    assert(classifyHazardObjectId(1725) == Hazard::Spike);
    assert(classifyHazardObjectId(1726) == Hazard::Spike);
    assert(classifyHazardObjectId(1727) == Hazard::Spike);
    assert(classifyHazardObjectId(1728) == Hazard::Spike);
    assert(classifyHazardObjectId(1729) == Hazard::Spike);
    assert(classifyHazardObjectId(1730) == Hazard::Block);
    assert(classifyHazardObjectId(1731) == Hazard::Block);
    assert(classifyHazardObjectId(1732) == Hazard::Slope);
    assert(classifyHazardObjectId(1733) == Hazard::Slope);
    assert(classifyHazardObjectId(1734) == Hazard::Saw);
    assert(classifyHazardObjectId(1735) == Hazard::Saw);
    assert(classifyHazardObjectId(1736) == Hazard::Saw);

    // Spike-shaped decorations/fakes are not lethal and must stay ignored.
    assert(classifyHazardObjectId(18) == Hazard::None);
    assert(classifyHazardObjectId(191) == Hazard::None);
    assert(classifyHazardObjectId(198) == Hazard::None);
    assert(classifyHazardObjectId(199) == Hazard::None);
    assert(classifyHazardObjectId(393) == Hazard::None);
    assert(classifyHazardObjectId(1) == Hazard::None);
    assert(classifyHazardObjectId(999999) == Hazard::None);

    // Standard level blocks and invisible blocks both use the block policy.
    assert(classifyGroundHazard(true, false, false, false) == Hazard::Spike);
    assert(classifyGroundHazard(false, true, false, false) == Hazard::Slope);
    assert(classifyGroundHazard(false, false, true, false) == Hazard::Block);
    assert(classifyGroundHazard(false, false, false, true) == Hazard::Block);
    assert(classifyGroundHazard(false, false, false, false) == Hazard::None);
    assert(classifyGroundHazard(true, true, true, true) == Hazard::Spike);

    // Faster movement receives a wider reaction window than the base lead.
    LearnedTiming reactionTiming;
    assert(reactionTiming.leadForSpeed(0.f) == 60.f);
    assert(reactionTiming.leadForSpeed(400.f) == 80.f);
    assert(reactionTiming.leadForSpeed(1000.f) == 120.f);

    Observation o;

    // Vertical geometry prevents a distant upper/lower hazard from triggering
    // a ground jump, while hazards intersecting the broad route band remain active.
    Agent verticalHazardAgent;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 180.f;
    o.hazardTopDelta = 220.f;
    assert(verticalHazardAgent.decide(o).button == Button::None);
    o.hazardBottomDelta = -140.f;
    o.hazardTopDelta = -100.f;
    assert(verticalHazardAgent.decide(o).button == Button::None);
    o.hazardBottomDelta = -4.f;
    o.hazardTopDelta = 24.f;
    assert(verticalHazardAgent.decide(o).button == Button::Jump);


    // A platform jump must not launch early when a lethal hazard lies
    // between the player and that landing. Wait until hazard timing says jump.
    assert(lethalHazardBeforePlatformLanding(Hazard::Spike, 40.f, 100.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::Spike, 160.f, 100.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::None, 40.f, 100.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::Spike, -5.f, 100.f, 48.f));
    // Route lookahead measures from the candidate landing's right edge:
    // hazards before or within the successor landing invalidate that route,
    // while hazards beyond its far edge do not.
    assert(lethalHazardBeforePlatformLanding(Hazard::Spike, 20.f, 60.f, 48.f));
    assert(lethalHazardBeforePlatformLanding(Hazard::Saw, 108.f, 60.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::Saw, 120.f, 60.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::Spike, -4.f, 60.f, 48.f));
    assert(!lethalHazardBeforePlatformLanding(Hazard::None, 20.f, 60.f, 48.f));
    Agent hazardPriorityAgent;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 100.f;
    o.platformWidth = 48.f;
    o.platformHeightDelta = 24.f;
    o.horizontalSpeed = 300.f;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 80.f;
    assert(hazardPriorityAgent.decide(o).button == Button::None);
    o.hazardDistance = 40.f;
    assert(hazardPriorityAgent.decide(o).button == Button::Jump);

    // Platforming: jump toward a higher block when it enters the takeoff window.
    Agent platformAgent;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 45.f;
    o.platformWidth = 48.f;
    o.platformHeightDelta = 24.f;
    o.horizontalSpeed = 300.f;
    assert(platformAgent.decide(o).button == Button::Jump);

    // Jump across a real horizontal gap to a same-height platform.
    Agent levelPlatformAgent;
    o.platformHeightDelta = 0.f;
    o.platformDistance = 35.f;
    assert(levelPlatformAgent.decide(o).button == Button::Jump);
    // The same still-visible platform must not trigger another grounded jump.
    assert(levelPlatformAgent.decide(o).button == Button::None);
    // Once the target is adjacent, the latch rearms for the next platform.
    o.platformValid = false;
    o.platformDistance = 4.f;
    assert(levelPlatformAgent.decide(o).button == Button::None);
    o.platformValid = true;
    o.platformDistance = 35.f;
    assert(levelPlatformAgent.decide(o).button == Button::Jump);

    // A distinct next platform must re-arm even if the previous target never
    // produced an empty/invalid observation between the two targets.
    Agent rapidPlatforms;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 35.f;
    o.platformWidth = 48.f;
    o.platformHeightDelta = 0.f;
    o.platformWorldX = 100.f;
    assert(rapidPlatforms.decide(o).button == Button::Jump);
    o.platformWorldX = 180.f;
    assert(rapidPlatforms.decide(o).button == Button::Jump);

    assert(isNewPlatformTarget(true, 100.f, 20.f, true, 100.f, 48.f));
    assert(!isNewPlatformTarget(true, 100.f, 20.f, true, 100.f, 20.f));
    assert(isNewPlatformTarget(true, 100.f, 20.f, true, 180.f, 20.f));
    assert(isNewPlatformTarget(true, 100.f, 20.f, false, 0.f, 0.f));

    // Two vertically stacked landing targets can share the same X.
    // A height change must still re-arm the next platform jump.
    Agent stackedPlatforms;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 35.f;
    o.platformWidth = 48.f;
    o.platformWorldX = 100.f;
    o.platformWorldY = 20.f;
    o.platformHeightDelta = 20.f;
    o.jumpApex = 64.f; // Keep the 48-unit stacked target inside this test's reach.
    assert(stackedPlatforms.decide(o).button == Button::Jump);
    // The player's relative height changes in flight, but the same absolute
    // landing target must not be mistaken for a new platform.
    o.platformHeightDelta = 48.f;
    assert(stackedPlatforms.decide(o).button == Button::None);
    // A genuinely stacked platform at the same X but a different world Y
    // is a new target and must re-arm the next jump.
    o.platformWorldY = 48.f;
    assert(stackedPlatforms.decide(o).button == Button::Jump);

    // Jump across a gap to a lower platform when the drop is reachable.
    Agent lowerGapAgent;
    o.platformHeightDelta = -60.f;
    o.platformDistance = 45.f;
    assert(lowerGapAgent.decide(o).button == Button::Jump);

    // A nearby lower platform can be reached by simply running off and falling.
    Agent lowerDropAgent;
    o.platformDistance = 12.f;
    assert(lowerDropAgent.decide(o).button == Button::None);

    // An excessively low target is not treated as a reachable jump landing.
    Agent deepDropAgent;
    o.platformHeightDelta = -100.f;
    o.platformDistance = 45.f;
    assert(deepDropAgent.decide(o).button == Button::None);

    // Do not jump for a platform immediately adjacent to the player's feet.
    Agent adjacentPlatformAgent;
    o.platformDistance = 4.f;
    assert(adjacentPlatformAgent.decide(o).button == Button::None);

    // A higher platform outside the takeoff window is not jumped at yet.
    Agent distantPlatformAgent;
    o.platformHeightDelta = 24.f;
    o.platformDistance = 150.f;
    assert(distantPlatformAgent.decide(o).button == Button::None);

    // Calibration accepts only ordinary jumps with a near-level landing.
    assert(isUsableCubeJumpSample(0.42f, 126.f, 0.f, false));
    assert(!isUsableCubeJumpSample(0.42f, 126.f, 0.f, true));
    assert(!isUsableCubeJumpSample(0.42f, 126.f, 12.f, false));
    assert(!isUsableCubeJumpSample(0.19f, 126.f, 0.f, false));
    assert(!isUsableCubeJumpSample(0.42f, 30.f, 0.f, false));
    assert(!isUsableCubeJumpSample(0.42f, 250.f, 0.f, false));

    // Two-step route scoring can prefer a slightly longer first landing
    // when it provides a much better reachable continuation.
    const float shortDeadEndRoute = platformRouteScoreWithLookahead(
        50.f, 24.f, 48.f, false, 0.f);
    const float longerConnectedRoute = platformRouteScoreWithLookahead(
        80.f, 24.f, 48.f, true, 40.f);
    assert(longerConnectedRoute < shortDeadEndRoute);
    // A route without a successor stays eligible, with a finite dead-end penalty.
    assert(std::abs(shortDeadEndRoute -
        (platformRouteScore(50.f, 24.f, 48.f) + 48.f)) < 0.01f);

    // Swept jump-arc checks reject hazards intersecting the path, but do
    // not reject hazards clearly above or below it. Lower-platform arcs are
    // checked through their longer descending landing time as well.
    assert(!jumpArcClearsHazard(60.f, 12.f, 40.f, 20.f, 30.f, 30.f, 300.f, 0.42f, 48.f, 0.f));
    assert(jumpArcClearsHazard(60.f, 12.f, 90.f, 12.f, 30.f, 30.f, 300.f, 0.42f, 48.f, 0.f));
    assert(jumpArcClearsHazard(60.f, 12.f, -50.f, 8.f, 30.f, 30.f, 300.f, 0.42f, 48.f, 0.f));
    assert(!jumpArcClearsHazard(60.f, 12.f, 40.f, 20.f, 30.f, 30.f, 300.f, 0.42f, 48.f, -40.f));
    // A lower landing extends beyond the same-height flight time; hazards
    // beneath takeoff height on that descending tail must still be detected.
    assert(!jumpArcClearsHazard(
        138.f, 12.f, -35.f, 15.f, 30.f, 30.f, 300.f, 0.42f, 48.f, -40.f));

    // Route-envelope checks: the target must overlap the predicted landing
    // interval; being close is not enough if the platform is too short or far.
    assert(std::abs(estimatedJumpRange(300.f) - 126.f) < 0.01f);
    assert(std::abs(estimatedJumpRange(300.f, 0.50f) - 150.f) < 0.01f);
    assert(estimatedJumpRange(300.f, 0.50f) > estimatedJumpRange(300.f, 0.35f));
    assert(isPlatformLandingReachable(100.f, 24.f, 48.f, 300.f));
    assert(isPlatformLandingReachable(120.f, 24.f, 48.f, 300.f, 0.50f));
    // A platform that only clips the predicted landing interval is not a
    // dependable target; require a usable overlap rather than a one-unit touch.
    assert(!isPlatformLandingReachable(150.f, 0.f, 12.f, 300.f));
    assert(isPlatformLandingReachable(115.f, 0.f, 48.f, 300.f));
    assert(!isPlatformLandingReachable(150.f, 0.f, 48.f, 300.f));
    assert(isPlatformLandingReachable(90.f, -60.f, 64.f, 300.f));
    assert(!isPlatformLandingReachable(10.f, 24.f, 20.f, 300.f));
    assert(!isPlatformLandingReachable(190.f, 24.f, 12.f, 300.f));
    assert(!isPlatformLandingReachable(80.f, 90.f, 64.f, 300.f));
    assert(!isPlatformLandingReachable(80.f, -100.f, 64.f, 300.f));

    // Robot can sustain a variable-height jump toward a higher platform.
    Agent robotHoldAgent;
    o = {};
    o.mode = Mode::Robot;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 40.f;
    o.platformWidth = 48.f;
    o.platformHeightDelta = 48.f;
    auto robotTakeoff = robotHoldAgent.decide(o);
    assert(robotTakeoff.button == Button::Jump);
    assert(robotTakeoff.hold);
    // The takeoff frame counts as the first held frame. A 48-unit
    // target requests five total held frames, not six.
    int robotHeldFrames = 1;
    bool sawRobotHoldRelease = false;
    for (int i = 0; i < 12; ++i) {
        auto continuing = robotHoldAgent.decide(o);
        if (continuing.button == Button::None) {
            sawRobotHoldRelease = true;
            break;
        }
        assert(continuing.button == Button::Jump);
        assert(continuing.hold);
        ++robotHeldFrames;
    }
    assert(sawRobotHoldRelease);
    assert(robotHeldFrames == 5);

    // Hazard-triggered Robot jumps use the same exact hold-frame accounting.
    Agent robotHazardHoldAgent;
    o.platformValid = false;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.hazardGeometryValid = true;
    o.hazardWorldX = 500.f;
    auto robotHazardTakeoff = robotHazardHoldAgent.decide(o);
    assert(robotHazardTakeoff.button == Button::Jump && robotHazardTakeoff.hold);
    int robotHazardHeldFrames = 1;
    bool sawRobotHazardRelease = false;
    for (int i = 0; i < 12; ++i) {
        auto continuing = robotHazardHoldAgent.decide(o);
        if (continuing.button == Button::None) {
            sawRobotHazardRelease = true;
            break;
        }
        assert(continuing.button == Button::Jump && continuing.hold);
        ++robotHazardHeldFrames;
    }
    assert(sawRobotHazardRelease);
    assert(robotHazardHeldFrames == 5);

    // Cube jump chains hold across a close follow-up obstacle, then release.
    Agent chainedCube;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.nextHazardDistance = 110.f; // 70 units after the first obstacle
    o.hazardGeometryValid = true;
    auto chainTakeoff = chainedCube.decide(o);
    assert(chainTakeoff.button == Button::Jump);
    assert(chainTakeoff.hold);
    o.grounded = false;
    o.hazardDistance = 10.f;
    o.nextHazardDistance = 65.f;
    auto chainContinue = chainedCube.decide(o);
    assert(chainContinue.button == Button::Jump);
    assert(chainContinue.hold);
    o.hazardDistance = -15.f; // follow-up obstacle cleared
    auto chainRelease = chainedCube.decide(o);
    assert(chainRelease.button == Button::None);
    assert(!chainRelease.hold);
    // The live adapter reports no valid hazard once the chain is fully cleared.
    o.hazardGeometryValid = false;
    o.hazardDistance = 10000.f;
    assert(chainedCube.decide(o).button == Button::None);

    // A widely spaced follow-up must not turn an ordinary tap into a hold.
    Agent isolatedCube;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.nextHazardDistance = 180.f;
    auto isolatedTap = isolatedCube.decide(o);
    assert(isolatedTap.button == Button::Jump);
    assert(!isolatedTap.hold);

    // Cube jumps remain one-frame taps rather than inheriting Robot holds.
    Agent cubeTapAgent;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    auto cubeTap = cubeTapAgent.decide(o);
    assert(cubeTap.button == Button::Jump);
    assert(!cubeTap.hold);

    // Cube: react to an approaching spike, but do not jump when it is far away.
    Agent cube;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    assert(cube.decide(o).button == Button::Jump);

    // Hazardous slopes and verified invisible blocks use the ground-jump policy.
    Agent slopeAgent;
    o.hazard = Hazard::Slope;
    o.hazardDistance = 40.f;
    assert(slopeAgent.decide(o).button == Button::Jump);
    Agent invisibleBlockAgent;
    o.hazard = classifyGroundHazard(false, false, true, false);
    assert(invisibleBlockAgent.decide(o).button == Button::Jump);
    o.hazard = Hazard::Spike;

    Agent sawAgent;
    o.hazard = Hazard::Saw;
    o.hazardDistance = 40.f;
    assert(sawAgent.decide(o).button == Button::Jump);
    Agent animatedHazardAgent;
    o.hazard = Hazard::Animated;
    assert(animatedHazardAgent.decide(o).button == Button::Jump);

    Agent safeCube;
    o.hazardDistance = 120.f;
    assert(safeCube.decide(o).button == Button::None);

    // A different nearby hazard must re-arm the jump latch even if there was
    // no empty frame between the old and new hazard targets.
    assert(isNewHazardTarget(true, 100.f, true, 180.f));
    assert(!isNewHazardTarget(true, 100.f, true, 100.f));
    assert(isNewHazardTarget(true, 100.f, false, 0.f));
    Agent rapidHazards;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.hazardGeometryValid = true;
    o.hazardWorldX = 100.f;
    assert(rapidHazards.decide(o).button == Button::Jump);
    o.hazardWorldX = 180.f;
    assert(rapidHazards.decide(o).button == Button::Jump);

    // Death/retry reset clears transient latches but preserves learned timing.
    Agent retryAgent;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    o.hazardGeometryValid = true;
    o.hazardWorldX = 250.f;
    assert(retryAgent.decide(o).button == Button::Jump);
    retryAgent.learnLateDeath();
    const float learnedLeadBeforeReset = retryAgent.timing().lead();
    retryAgent.resetEpisode();
    assert(retryAgent.timing().lead() == learnedLeadBeforeReset);
    assert(retryAgent.timing().deaths == 1);
    // The same world-space obstacle must be actionable on the next attempt.
    assert(retryAgent.decide(o).button == Button::Jump);

    Agent robotRetryAgent;
    o = {};
    o.mode = Mode::Robot;
    o.grounded = true;
    o.platformValid = true;
    o.platformDistance = 40.f;
    o.platformWidth = 48.f;
    o.platformHeightDelta = 48.f;
    auto firstRobotJump = robotRetryAgent.decide(o);
    assert(firstRobotJump.button == Button::Jump && firstRobotJump.hold);
    robotRetryAgent.resetEpisode();
    auto retryRobotJump = robotRetryAgent.decide(o);
    assert(retryRobotJump.button == Button::Jump && retryRobotJump.hold);

    // The same hazard must not trigger repeated jumps while the player is airborne.
    Agent latchedCube;
    o = {};
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 40.f;
    assert(latchedCube.decide(o).button == Button::Jump);
    o.grounded = false;
    assert(latchedCube.decide(o).button == Button::None);
    o.hazardDistance = -20.f; // passed the hazard: clear the latch
    assert(latchedCube.decide(o).button == Button::None);
    o.hazardDistance = 40.f;
    o.grounded = true;
    assert(latchedCube.decide(o).button == Button::Jump);

    // No jump should be issued while airborne or for an unsupported hazard.
    Agent conservativeCube;
    o = {};
    o.mode = Mode::Cube;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 35.f;
    o.grounded = false;
    assert(conservativeCube.decide(o).button == Button::None);
    o.grounded = true;
    o.hazard = Hazard::Unknown;
    assert(conservativeCube.decide(o).button == Button::None);

    // Learning is bounded and records the direction of the timing adjustment.
    Agent learning;
    auto before = learning.timing().lead();
    learning.learnLateDeath();
    assert(learning.timing().lead() > before);
    assert(learning.timing().deaths == 1);
    for (int i = 0; i < 100; ++i) learning.learnLateDeath();
    assert(learning.timing().lead() <= 90.f);
    for (int i = 0; i < 200; ++i) learning.learnEarlyDeath();
    assert(learning.timing().lead() >= 24.f);

    // Dead players must never receive input.
    Agent dead;
    o = {};
    o.alive = false;
    o.mode = Mode::Cube;
    o.grounded = true;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 20.f;
    assert(dead.decide(o).button == Button::None);

    // Preliminary ship corridor policy requests hold when below the safe band.
    Agent ship;
    o = {};
    o.mode = Mode::Ship;
    o.safeHalfHeight = 20.f;
    o.playerY = 10.f;
    o.safeCenterY = 50.f;
    o.verticalVelocity = 0.f;
    o.horizontalSpeed = 300.f;
    o.hazardDistance = 40.f;
    assert(ship.decide(o).hold);
    assert(ship.decide(o).button == Button::Jump);

    // Wave shares vertical-corridor steering: hold to rise and release to fall.
    Agent wave;
    o.mode = Mode::Wave;
    o.playerY = 10.f;
    o.safeCenterY = 50.f;
    o.safeHalfHeight = 20.f;
    o.verticalVelocity = 0.f;
    o.horizontalSpeed = 300.f;
    o.hazardDistance = 40.f;
    auto waveRise = wave.decide(o);
    assert(waveRise.button == Button::Jump && waveRise.hold);
    o.playerY = 50.f;
    auto waveNeutral = wave.decide(o);
    assert(waveNeutral.button == Button::None && !waveNeutral.hold);

    // UFO taps only when outside the safe band and near the boundary.
    Agent ufo;
    o.mode = Mode::Ufo;
    o.playerY = 0.f;
    o.safeCenterY = 50.f;
    o.safeHalfHeight = 20.f;
    o.verticalVelocity = -10.f;
    o.hazardDistance = 30.f;
    assert(ufo.decide(o).button == Button::Jump);
    o.playerY = 50.f;
    assert(ufo.decide(o).button == Button::None);

    // Ball flips gravity to avoid a lethal obstacle intersecting its lane.
    Agent normalGravityBall;
    o = {};
    o.mode = Mode::Ball;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 20.f;
    o.hazardWorldX = 300.f;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 0.f;
    o.hazardTopDelta = 24.f;
    o.playerHeight = 30.f;
    o.grounded = true;
    o.gravityInverted = false;
    assert(normalGravityBall.decide(o).button == Button::Jump);

    // The same physical hazard must not cause repeated gravity flips.
    assert(normalGravityBall.decide(o).button == Button::None);
    // A new hazard target can trigger a new flip.
    o.hazardWorldX = 360.f;
    assert(normalGravityBall.decide(o).button == Button::Jump);

    // Object identity distinguishes same-type hazards sharing the same X.
    assert(sameBallHazardTarget(101, Hazard::Spike, 410.f, 101, Hazard::Spike, 410.f));
    assert(!sameBallHazardTarget(102, Hazard::Spike, 410.f, 101, Hazard::Spike, 410.f));
    assert(!sameBallHazardTarget(0, Hazard::Spike, 410.f, 101, Hazard::Spike, 410.f));
    assert(sameBallHazardTarget(0, Hazard::Spike, 410.f, 0, Hazard::Spike, 410.f));

    Agent sameXSameTypeDifferentObjectBall;
    o = {};
    o.mode = Mode::Ball;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 20.f;
    o.hazardWorldX = 410.f;
    o.hazardIdentity = 101;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 0.f;
    o.hazardTopDelta = 24.f;
    o.grounded = true;
    assert(sameXSameTypeDifferentObjectBall.decide(o).button == Button::Jump);
    o.hazardIdentity = 102;
    assert(sameXSameTypeDifferentObjectBall.decide(o).button == Button::Jump);

    // Two different hazard types can occupy the same X coordinate; the
    // second is a distinct collision target and must not be suppressed.
    Agent sameXDifferentHazardBall;
    o = {};
    o.mode = Mode::Ball;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 20.f;
    o.hazardWorldX = 410.f;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 0.f;
    o.hazardTopDelta = 24.f;
    o.grounded = true;
    assert(sameXDifferentHazardBall.decide(o).button == Button::Jump);
    o.hazard = Hazard::Saw;
    assert(sameXDifferentHazardBall.decide(o).button == Button::Jump);

    // Upside-down Ball uses the same verified collision geometry.
    Agent invertedGravityBall;
    o = {};
    o.mode = Mode::Ball;
    o.hazard = Hazard::Saw;
    o.hazardDistance = 20.f;
    o.hazardWorldX = 420.f;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 26.f;
    o.hazardTopDelta = 54.f;
    o.playerHeight = 30.f;
    o.grounded = true;
    o.gravityInverted = true;
    assert(invertedGravityBall.decide(o).button == Button::Jump);

    // Do not flip for a hazard outside the player's vertical collision lane.
    Agent highHazardBall;
    o.hazardBottomDelta = 80.f;
    o.hazardTopDelta = 110.f;
    assert(highHazardBall.decide(o).button == Button::None);

    // Do not guess when the adapter cannot supply collision geometry.
    Agent unknownGeometryBall;
    o.hazardBottomDelta = 0.f;
    o.hazardTopDelta = 24.f;
    o.hazardGeometryValid = false;
    assert(unknownGeometryBall.decide(o).button == Button::None);

    // Do not flip while airborne or for non-lethal objects.
    Agent airborneBall;
    o.hazardGeometryValid = true;
    o.grounded = false;
    assert(airborneBall.decide(o).button == Button::None);
    Agent harmlessBall;
    o.grounded = true;
    o.hazard = Hazard::None;
    assert(harmlessBall.decide(o).button == Button::None);

    // Leaving the hazard range clears the latch; retry clears it as well.
    Agent returningBall;
    o = {};
    o.mode = Mode::Ball;
    o.hazard = Hazard::Spike;
    o.hazardDistance = 20.f;
    o.hazardWorldX = 500.f;
    o.hazardGeometryValid = true;
    o.hazardBottomDelta = 0.f;
    o.hazardTopDelta = 24.f;
    o.grounded = true;
    assert(returningBall.decide(o).button == Button::Jump);
    o.hazardDistance = 80.f;
    assert(returningBall.decide(o).button == Button::None);
    o.hazardDistance = 20.f;
    assert(returningBall.decide(o).button == Button::Jump);
    returningBall.resetEpisode();
    assert(returningBall.decide(o).button == Button::Jump);
}
