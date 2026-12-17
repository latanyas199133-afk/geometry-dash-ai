#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ailc {

// Engine-independent decision core. The Geode adapter supplies observations;
// this layer never calls an online service and is deterministic for a given
// observation and learned parameter set.
enum class Mode : std::uint8_t { Cube, Ship, Ball, Ufo, Wave, Robot, Spider };
enum class Hazard : std::uint8_t { None, Spike, Saw, Animated, Block, Slope, Ceiling, Floor, Gap, Unknown };
enum class Button : std::uint8_t { None, Jump };

struct Observation {
    Mode mode = Mode::Cube;
    Hazard hazard = Hazard::None;
    float hazardDistance = 10000.f;
    // Distance to the next distinct ground hazard after the nearest one.
    float nextHazardDistance = 10000.f;
    // Hazard vertical bounds relative to the player's feet (world units).
    float hazardBottomDelta = 0.f;
    float hazardTopDelta = 0.f;
    bool hazardGeometryValid = false;
    // Stable identity of the live GameObject; zero means unavailable.
    std::uintptr_t hazardIdentity = 0;
    // Stable world-space X coordinate identifies the current hazard target.
    float hazardWorldX = 0.f;
    float playerY = 0.f;
    float safeCenterY = 0.f;
    float safeHalfHeight = 0.f;
    float verticalVelocity = 0.f;
    float horizontalSpeed = 0.f;
    // Estimated Cube jump flight duration, refined by successful landings.
    float jumpFlightTime = 0.42f;
    float jumpApex = 48.f;
    bool grounded = false;
    // Ball gravity direction comes from PlayerObject::m_isUpsideDown.
    bool gravityInverted = false;
    float playerHeight = 30.f;
    bool alive = true;
    // A recognized ordinary orb whose live rectangle currently overlaps the player.
    bool orbTouching = false;
    // Stable GameObject identity; zero means no orb target is available.
    std::uintptr_t orbIdentity = 0;
    // Optional next-platform geometry supplied by the live game adapter.
    bool platformValid = false;
    float platformDistance = 10000.f;
    // Distance to the next automatic jump/gravity pad ahead of the player.
    float jumpPadDistance = 10000.f;
    float platformHeightDelta = 0.f;
    float platformWidth = 0.f;
    float platformWorldX = 0.f;
    float platformWorldY = 0.f;
};

struct Action {
    Button button = Button::None;
    bool hold = false;
    // Request a fresh one-update press edge rather than a sustained input.
    bool tap = false;
    // True only when this action initiates a planned platform-to-platform jump.
    bool routeJump = false;
};

// Coarse route classes let the offline agent remember which transition types
// have actually worked, without binding its memory to transient object pointers.
inline int platformRouteBucket(float distance, float heightDelta) {
    const int heightClass = heightDelta < -8.f ? 0 : (heightDelta > 8.f ? 2 : 1);
    const int distanceClass = distance < 80.f ? 0 : (distance < 150.f ? 1 : 2);
    return heightClass * 3 + distanceClass;
}

inline float platformRouteLearningAdjustment(int successes, int failures) {
    const int safeSuccesses = std::max(0, successes);
    const int safeFailures = std::max(0, failures);
    const float evidence = static_cast<float>(safeSuccesses + safeFailures + 2);
    return std::clamp((safeFailures * 48.f - safeSuccesses * 12.f) / evidence,
        -12.f, 36.f);
}

// Distance from the player's X coordinate to the near face of an obstacle.
// This is the correct approach distance for deciding when to take off.
// Auto-rated levels are designed to complete without player input.
// Never let the autonomous controller interfere with them.
inline bool shouldRunAgent(bool autoLevel, bool autoPlayEnabled) {
    return autoPlayEnabled && !autoLevel;
}

// Defer manual takeoff when an automatic pad is encountered before the
// hazard/platform that would otherwise trigger a jump.
inline bool padOverlapsPlayerRoute(float padBottom, float padTop,
                                  float playerBottom, float playerTop,
                                  float tolerance = 4.f) {
    return padTop + tolerance >= playerBottom &&
        padBottom - tolerance <= playerTop;
}

inline bool shouldDeferJumpForPad(bool padValid, float padDistance, float targetDistance) {
    return padValid && padDistance >= 0.f && padDistance < targetDistance;
}

inline float approachDistance(float playerX, float rectLeft) {
    return rectLeft - playerX;
}

// Retained for geometry tests and callers that need the far edge.
inline float leadingEdgeDistance(float playerX, float rectLeft, float rectWidth) {
    return rectLeft + std::max(0.f, rectWidth) - playerX;
}

// Deterministic route heuristic: favor nearer, broader landing surfaces and
// avoid large vertical changes. It ranks candidates; it does not simulate arcs.
inline float platformRouteScore(float distance, float heightDelta, float width) {
    const float widthBonus = std::min(80.f, std::max(0.f, width)) * 0.15f;
    return distance + std::abs(heightDelta) * 0.5f - widthBonus;
}

// Two-step route cost: favor a reachable continuation, but keep terminal
// platforms selectable by applying a finite dead-end penalty instead of
// rejecting them. The successor cost is discounted because it is one jump
// farther into the future.
inline float platformRouteScoreWithLookahead(float distance, float heightDelta,
        float width, bool hasReachableSuccessor, float successorScore) {
    const float immediateScore = platformRouteScore(distance, heightDelta, width);
    if (!hasReachableSuccessor) return immediateScore + 48.f;
    return immediateScore + 0.35f * std::max(0.f, successorScore);
}

// A platform jump must not pre-empt hazard avoidance when a recognized
// lethal object lies between the player and the selected landing surface.
inline bool lethalHazardBeforePlatformLanding(Hazard hazard, float hazardDistance,
        float platformDistance, float platformWidth) {
    const bool lethal = hazard == Hazard::Spike || hazard == Hazard::Saw ||
        hazard == Hazard::Animated || hazard == Hazard::Block ||
        hazard == Hazard::Slope;
    return lethal && hazardDistance >= 0.f &&
        hazardDistance <= platformDistance + std::max(0.f, platformWidth);
}

// Conservative cube-route envelope. Geometry Dash's live horizontal speed is
// supplied by the adapter; 0.42 seconds is an initial flight-time estimate,
// not a claim of exact physics. The landing interval must overlap the range
// the player is expected to travel while airborne.
inline float estimatedJumpRange(float horizontalSpeed, float flightTime = 0.42f) {
    const float duration = std::clamp(flightTime, 0.20f, 0.80f);
    return std::clamp(std::max(0.f, horizontalSpeed) * duration, 72.f, 240.f);
}

inline bool isUsableCubeJumpSample(float duration, float horizontalTravel,
        float landingHeightDelta, bool held) {
    return !held && duration >= 0.20f && duration <= 0.80f &&
        horizontalTravel >= 40.f && horizontalTravel <= 240.f &&
        std::abs(landingHeightDelta) <= 8.f;
}

inline float estimatedLandingTime(float heightDelta, float flightTime, float jumpApex) {
    const float duration = std::clamp(flightTime, 0.20f, 0.80f);
    const float apex = std::clamp(jumpApex, 12.f, 160.f);
    if (heightDelta >= apex) return 0.f;
    const float normalized = std::max(0.f, 1.f - heightDelta / apex);
    return duration * 0.5f * (1.f + std::sqrt(normalized));
}

inline float estimatedLandingRange(float horizontalSpeed, float heightDelta,
        float flightTime, float jumpApex) {
    if (heightDelta >= std::clamp(jumpApex, 12.f, 160.f)) return 0.f;
    const float time = estimatedLandingTime(heightDelta, flightTime, jumpApex);
    return std::clamp(std::max(0.f, horizontalSpeed) * time, 48.f, 320.f);
}

// Conservative sampled sweep of the player's rectangle along an estimated
// parabolic jump. Distances are relative to the player's front edge and
// vertical bounds are relative to the takeoff floor. This is a route filter,
// not a replacement for the game's exact collision physics.
inline bool jumpArcClearsHazard(float hazardDistance, float hazardWidth,
        float hazardBottomDelta, float hazardHeight, float playerWidth,
        float playerHeight, float horizontalSpeed, float flightTime,
        float jumpApex, float landingHeightDelta) {
    if (hazardWidth <= 0.f || hazardHeight <= 0.f) return true;
    const float baseDuration = std::clamp(flightTime, 0.20f, 0.80f);
    const float apex = std::clamp(jumpApex, 12.f, 160.f);
    if (landingHeightDelta >= apex) return false;
    const float landingTime = estimatedLandingTime(landingHeightDelta, baseDuration, apex);
    if (landingTime <= 0.f) return false;
    constexpr int samples = 32;
    const float safePlayerWidth = std::max(0.f, playerWidth);
    const float safePlayerHeight = std::max(0.f, playerHeight);
    const float hazardRight = hazardDistance + hazardWidth;
    const float hazardTop = hazardBottomDelta + hazardHeight;
    for (int i = 0; i <= samples; ++i) {
        const float t = landingTime * (static_cast<float>(i) / samples);
        const float progress = std::max(0.f, horizontalSpeed) * t;
        const float normalizedTime = t / baseDuration;
        const float verticalOffset = 4.f * apex * normalizedTime * (1.f - normalizedTime);
        const float playerLeft = progress - safePlayerWidth;
        const float playerRight = progress;
        const float playerBottom = verticalOffset;
        const float playerTop = playerBottom + safePlayerHeight;
        const bool horizontalOverlap = playerRight > hazardDistance && playerLeft < hazardRight;
        const bool verticalOverlap = playerTop > hazardBottomDelta && playerBottom < hazardTop;
        if (horizontalOverlap && verticalOverlap) return false;
    }
    return true;
}

inline bool isPlatformLandingReachable(float distance, float heightDelta,
        float width, float horizontalSpeed, float flightTime = 0.42f,
        float jumpApex = 48.f) {
    if (distance < 0.f || width < 12.f || heightDelta > 64.f || heightDelta < -80.f ||
        heightDelta >= std::clamp(jumpApex, 12.f, 160.f)) return false;
    const float range = estimatedLandingRange(horizontalSpeed, heightDelta, flightTime, jumpApex);
    const float landingMin = range * 0.55f;
    const float landingMax = range * 1.20f;
    const float platformNear = distance;
    const float platformFar = distance + width;
    const float overlap = std::max(0.f,
        std::min(platformFar, landingMax) - std::max(platformNear, landingMin));
    const float requiredOverlap = std::min(width,
        std::max(6.f, std::min(12.f, width * 0.25f)));
    return overlap >= requiredOverlap;
}

// Standard block object ID 1 is the ordinary cube block used as a physical
// obstacle in early official levels. Invisible blocks are separately flagged
// by the 2.2081 GameObject binding.
// Detect a new hazard target so consecutive obstacles can each trigger a jump.
inline bool isNewHazardTarget(bool latched, float latchedX, bool currentValid, float currentX) {
    return latched && (!currentValid || std::abs(currentX - latchedX) > 0.5f);
}

// Prefer the live object's identity so stacked/same-X hazards of the same
// type remain distinct. Fall back to type + world X when no identity exists.
inline bool sameBallHazardTarget(std::uintptr_t currentIdentity, Hazard currentType,
        float currentX, std::uintptr_t latchedIdentity, Hazard latchedType,
        float latchedX) {
    if (currentIdentity != 0 || latchedIdentity != 0)
        return currentIdentity != 0 && currentIdentity == latchedIdentity;
    return currentType == latchedType && std::abs(currentX - latchedX) <= 0.5f;
}

inline bool isNewPlatformTarget(bool latched, float latchedX, float latchedY,
        bool currentValid, float currentX, float currentY) {
    return latched && (!currentValid || std::abs(currentX - latchedX) > 0.5f ||
        std::abs(currentY - latchedY) > 0.5f);
}

// A platform route is useful only when it is a higher landing or a
// same/lower landing across a real gap from the current support block.
inline bool isPlatformJumpTarget(float heightDelta, bool hasSupport, float gapAfterSupport) {
    if (heightDelta > 8.f && heightDelta <= 64.f) return true;
    return hasSupport && gapAfterSupport > 24.f &&
        heightDelta >= -80.f && heightDelta <= 8.f;
}

// A candidate must be both a valid route transition and reachable under the
// current approximate jump envelope before it is allowed into route ranking.
inline bool isReachablePlatformJumpTarget(float distance, float heightDelta,
        float width, bool hasSupport, float gapAfterSupport, float horizontalSpeed,
        float flightTime, float jumpApex) {
    return isPlatformJumpTarget(heightDelta, hasSupport, gapAfterSupport) &&
        isPlatformLandingReachable(distance, heightDelta, width, horizontalSpeed,
            flightTime, jumpApex);
}

// Known lethal object IDs from Geometry Dash's object catalogue. This is an
// explicit allowlist: unknown IDs are deliberately not guessed to be deadly.
inline constexpr Hazard classifyHazardObjectId(int id) {
    switch (id) {
        // Standard and alternate ground spikes / pit hazards.
        case 8: case 9: case 39: case 61: case 103: case 135:
        case 177: case 178: case 179: case 216: case 217: case 218:
        case 243: case 244: case 392: case 397: case 398: case 399:
        case 421: case 422: case 446: case 447: case 458: case 459:
        case 144: case 145: case 205: case 365: case 368:
        case 667: case 720:
        case 1701: case 1702: case 1703:
        case 1708: case 1709: case 1710:
        case 1711: case 1712: case 1713: case 1714: case 1715: case 1716:
        case 1719: case 1720: case 1721: case 1722:
        case 1725: case 1726: case 1727: case 1728: case 1729:
            return Hazard::Spike;
        // Rotating saw blades, including the newer gear-blade variants.
        case 88: case 89: case 98:
        case 1705: case 1706: case 1707:
        case 1734: case 1735: case 1736:
            return Hazard::Saw;
        // Explicit slope hazards must not depend on an auxiliary runtime flag.
        case 363: case 364: case 366: case 367:
        case 1717: case 1718: case 1723: case 1724: case 1732: case 1733:
            return Hazard::Slope;
        // Square black hazards use the block collision policy.
        case 1730: case 1731:
            return Hazard::Block;
        // Animated monster / beast hazards and animated pit.
        case 918: case 919: case 1327: case 1328:
            return Hazard::Animated;
        default:
            return Hazard::None;
    }
}

// First-pass allowlist for ordinary, jump-activated orbs. Special/dash/teleport
// objects are intentionally excluded until their activation rules are modeled.
inline constexpr bool isSupportedOrbObjectId(int id) {
    switch (id) {
        case 36:   // Yellow
        case 141:  // Pink
        case 1332: // Red
        case 84:   // Blue
        case 1022: // Green
        case 1333: // Black
            return true;
        default:
            return false;
    }
}

// Only ordinary solid blocks define the floor and ceiling of a flying
// corridor. Lethal objects must never be mistaken for safe surfaces.
inline constexpr bool isVerticalCorridorBoundary(int objectId) {
    return objectId == 1;
}
static_assert(isVerticalCorridorBoundary(1));
static_assert(!isVerticalCorridorBoundary(8));
static_assert(!isVerticalCorridorBoundary(88));
static_assert(!isVerticalCorridorBoundary(363));

inline Hazard classifyGroundHazard(bool spike, bool hazardousSlope, bool invisibleBlock, bool standardBlock) {
    if (spike) return Hazard::Spike;
    if (hazardousSlope) return Hazard::Slope;
    if (invisibleBlock || standardBlock) return Hazard::Block;
    return Hazard::None;
}

struct LearnedTiming {
    float takeoffLead = 60.f;
    float correction = 0.f;
    std::uint32_t deaths = 0;

    void recordLateDeath() {
        ++deaths;
        correction = std::clamp(correction + 1.5f, -16.f, 20.f);
    }
    void recordEarlyDeath() {
        ++deaths;
        correction = std::clamp(correction - 1.0f, -16.f, 20.f);
    }
    float lead() const {
        return std::clamp(takeoffLead + correction, 30.f, 100.f);
    }

    // Increase the reaction window at higher game speeds so the agent has
    // enough frames to issue its tap before reaching the obstacle.
    float leadForSpeed(float horizontalSpeed) const {
        const float speedLead = std::max(60.f, std::max(0.f, horizontalSpeed) * 0.20f);
        return std::clamp(std::max(lead(), speedLead), 60.f, 120.f);
    }
};

class Agent {
public:
    explicit Agent(LearnedTiming timing = {}) : m_timing(timing) {}

    Action decide(Observation const& o) {
        if (!o.alive) return {};
        // Orbs are activated with a fresh jump edge while the player overlaps
        // their hitbox. Restrict this first pass to tap/hold ground modes.
        if (o.mode == Mode::Cube || o.mode == Mode::Robot) {
            if (!o.orbTouching || o.orbIdentity == 0) {
                m_orbLatched = false;
                m_latchedOrbIdentity = 0;
            } else if (!m_orbLatched || m_latchedOrbIdentity != o.orbIdentity) {
                m_orbLatched = true;
                m_latchedOrbIdentity = o.orbIdentity;
                return {Button::Jump, false, true};
            }
        } else {
            m_orbLatched = false;
            m_latchedOrbIdentity = 0;
        }
        switch (o.mode) {
            case Mode::Cube:
            case Mode::Robot:
            case Mode::Spider:
                return groundJump(o);
            case Mode::Ufo:
                return ufoTap(o);
            case Mode::Ship:
                return verticalCorridor(o);
            case Mode::Wave:
                return verticalCorridor(o);
            case Mode::Ball:
                return ballFlip(o);
        }
        return {};
    }

    // Clear per-attempt control state after death/retry without discarding
    // learned timing or the persistent death counter.
    void resetEpisode() {
        m_jumpLatched = false;
        m_latchedHazardX = 0.f;
        m_platformLatched = false;
        m_latchedPlatformX = 0.f;
        m_latchedPlatformWorldY = 0.f;
        m_robotHoldFramesRemaining = 0;
        m_cubeChainActive = false;
        m_ballFlipLatched = false;
        m_latchedBallSurfaceX = 0.f;
        m_latchedBallSurface = Hazard::None;
        m_latchedBallHazardIdentity = 0;
        m_orbLatched = false;
        m_latchedOrbIdentity = 0;
    }

    LearnedTiming const& timing() const { return m_timing; }
    void learnLateDeath() { m_timing.recordLateDeath(); }
    void learnEarlyDeath() { m_timing.recordEarlyDeath(); }

private:
    LearnedTiming m_timing;
    bool m_jumpLatched = false;
    float m_latchedHazardX = 0.f;
    bool m_platformLatched = false;
    float m_latchedPlatformX = 0.f;
    float m_latchedPlatformWorldY = 0.f;
    int m_robotHoldFramesRemaining = 0;
    bool m_cubeChainActive = false;
    bool m_ballFlipLatched = false;
    float m_latchedBallSurfaceX = 0.f;
    Hazard m_latchedBallSurface = Hazard::None;
    std::uintptr_t m_latchedBallHazardIdentity = 0;
    bool m_orbLatched = false;
    std::uintptr_t m_latchedOrbIdentity = 0;

    Action groundJump(Observation const& o) {
        // Continue an intentional Robot hold across updates. Cube remains
        // tap-driven; Robot jump height is controlled by hold duration.
        if (o.mode == Mode::Robot && m_robotHoldFramesRemaining > 0) {
            --m_robotHoldFramesRemaining;
            return {Button::Jump, true};
        }
        // Hold Cube jump only across one deliberately identified tight
        // obstacle pair. Release as soon as the follow-up hazard is cleared.
        if (o.mode == Mode::Cube && m_cubeChainActive) {
            // The adapter drops hazards after they pass the player's trailing
            // edge. If no valid target remains, the chain is over and jump must
            // be released; otherwise a held input could persist indefinitely.
            if (!o.hazardGeometryValid || o.hazardDistance < -12.f) {
                m_cubeChainActive = false;
                m_jumpLatched = false;
                return {};
            }
            return {Button::Jump, true};
        }
        // Platforming is planned separately from hazard avoidance. A higher
        // block is a landing target: jump toward its top, rather than treating
        // every ordinary block as a wall to hop over.
        // Keep a separate latch for landing-target jumps. Hazard state can
        // disappear while the platform is still ahead, so it must not re-arm
        // the same platform jump every grounded frame.
        if (isNewPlatformTarget(m_platformLatched, m_latchedPlatformX,
                m_latchedPlatformWorldY, o.platformValid,
                o.platformWorldX, o.platformWorldY)) {
            m_platformLatched = false;
        }
        if (!o.platformValid || o.platformDistance <= 8.f) {
            m_platformLatched = false;
        }
        // A lower platform can still require a jump when there is a real
        // horizontal gap. Small/adjacent drops are handled by running off and
        // falling; larger gaps use a jump, provided the vertical drop is
        // within a conservative landing window.
        const bool lowerGapJump = o.platformHeightDelta < -8.f &&
            o.platformHeightDelta >= -80.f && o.platformDistance > 24.f;
        // Robot can extend its jump by holding; do not constrain its route
        // envelope with the separately learned Cube apex.
        const float platformJumpApex = o.mode == Mode::Robot
            ? std::max(o.jumpApex, 65.f) : o.jumpApex;
        const float jumpRange = estimatedLandingRange(o.horizontalSpeed,
            o.platformHeightDelta, o.jumpFlightTime, platformJumpApex);
        const float platformTakeoffWindow = std::max(
            m_timing.leadForSpeed(o.horizontalSpeed), jumpRange);
        const bool hazardBeforeLanding = o.platformValid &&
            lethalHazardBeforePlatformLanding(o.hazard, o.hazardDistance,
                o.platformDistance, o.platformWidth);
        const bool deferForPad = shouldDeferJumpForPad(
            o.jumpPadDistance < 10000.f, o.jumpPadDistance,
            std::min(o.platformValid ? o.platformDistance : 10000.f,
                o.hazardGeometryValid ? o.hazardDistance : 10000.f));
        const bool platformJump = !deferForPad && o.platformValid && !hazardBeforeLanding &&
            (o.platformHeightDelta > 8.f || o.platformDistance > 8.f) &&
            (o.platformHeightDelta >= -8.f || lowerGapJump) &&
            o.platformDistance >= 0.f &&
            o.platformDistance <= platformTakeoffWindow &&
            isPlatformLandingReachable(o.platformDistance, o.platformHeightDelta,
                o.platformWidth, o.horizontalSpeed, o.jumpFlightTime, platformJumpApex);
        if (platformJump && o.grounded && !m_platformLatched) {
            m_platformLatched = true;
            m_latchedPlatformX = o.platformWorldX;
            m_latchedPlatformWorldY = o.platformWorldY;
            if (o.mode == Mode::Robot) {
                const int holdFrames = o.platformHeightDelta > 8.f
                    ? std::clamp(static_cast<int>(std::ceil((o.platformHeightDelta - 8.f) / 8.f)), 1, 10)
                    : 0;
                m_robotHoldFramesRemaining = std::max(0, holdFrames - 1);
                return {Button::Jump, holdFrames > 0, false, true};
            }
            return {Button::Jump, false, false, true};
        }

        if (isNewHazardTarget(m_jumpLatched, m_latchedHazardX,
                o.hazardGeometryValid, o.hazardWorldX)) {
            m_jumpLatched = false;
        }
        const bool relevant = o.hazard == Hazard::Spike || o.hazard == Hazard::Saw ||
            o.hazard == Hazard::Animated || o.hazard == Hazard::Block ||
            o.hazard == Hazard::Slope;
        // Ignore hazards whose vertical bounds are clearly outside the broad
        // reachable band around the player's feet. The band deliberately
        // includes room for a jump and a modest drop; it is a coarse gate,
        // not a substitute for swept collision / jump-arc simulation.
        const bool verticalRoute = !o.hazardGeometryValid ||
            (o.hazardTopDelta >= -80.f && o.hazardBottomDelta <= 120.f);
        const bool approaching = relevant && verticalRoute && o.hazardDistance >= 0.f &&
            o.hazardDistance <= m_timing.leadForSpeed(o.horizontalSpeed);
        if (!relevant || o.hazardDistance < -12.f) m_jumpLatched = false;
        if (approaching && !shouldDeferJumpForPad(
                o.jumpPadDistance < 10000.f, o.jumpPadDistance, o.hazardDistance) &&
            o.grounded && !m_jumpLatched) {
            m_jumpLatched = true;
            m_latchedHazardX = o.hazardWorldX;
            const float obstacleGap = o.nextHazardDistance - o.hazardDistance;
            if (o.mode == Mode::Cube && o.nextHazardDistance > o.hazardDistance &&
                obstacleGap >= 0.f && obstacleGap <= 100.f) {
                m_cubeChainActive = true;
                return {Button::Jump, true};
            }
            if (o.mode == Mode::Robot && o.platformHeightDelta > 8.f) {
                const int holdFrames = std::clamp(
                    static_cast<int>(std::ceil((o.platformHeightDelta - 8.f) / 8.f)), 1, 10
                );
                m_robotHoldFramesRemaining = std::max(0, holdFrames - 1);
                return {Button::Jump, true};
            }
            return {Button::Jump, false};
        }
        return {};
    }

    Action ufoTap(Observation const& o) {
        // UFO is tap-driven; trigger on an approaching floor/ceiling/gap
        // boundary only when the vertical position is outside the safe band.
        if (o.safeHalfHeight <= 0.f || o.hazardDistance < 0.f ||
            o.hazardDistance > std::max(30.f, o.horizontalSpeed * 0.12f)) return {};
        const float low = o.safeCenterY - o.safeHalfHeight;
        const float high = o.safeCenterY + o.safeHalfHeight;
        if (o.playerY < low && o.verticalVelocity <= 0.f) return {Button::Jump, false};
        if (o.playerY > high && o.verticalVelocity >= 0.f) return {Button::Jump, false};
        return {};
    }

    Action verticalCorridor(Observation const& o) {
        if (o.safeHalfHeight <= 0.f) return {};
        const float low = o.safeCenterY - o.safeHalfHeight;
        const float high = o.safeCenterY + o.safeHalfHeight;
        const float predictedY = o.playerY + o.verticalVelocity *
            std::clamp(o.hazardDistance / std::max(1.f, o.horizontalSpeed), 0.f, 0.25f);
        const bool needRise = predictedY < low;
        const bool needFall = predictedY > high;
        // A missing button with hold=false means release. Both ship and wave
        // ascend while held and descend while released; wave needs edge-aware
        // translation in the game adapter.
        if (needRise) return {Button::Jump, true};
        if (needFall) return {Button::None, false};
        return {Button::None, false};
    }

    Action ballFlip(Observation const& o) {
        const bool nearHazard = o.hazardDistance >= 0.f && o.hazardDistance <=
            std::max(36.f, o.horizontalSpeed * 0.10f);
        if (!nearHazard) {
            m_ballFlipLatched = false;
            m_latchedBallSurface = Hazard::None;
            return {};
        }

        const bool lethal = o.hazard == Hazard::Spike || o.hazard == Hazard::Saw ||
            o.hazard == Hazard::Animated || o.hazard == Hazard::Block ||
            o.hazard == Hazard::Slope;
        // Ball must have actual collision geometry. Do not guess when the
        // adapter cannot tell whether the obstacle intersects the player's
        // vertical lane (including a small collision tolerance).
        const float collisionMargin = 12.f;
        const bool overlapsPlayer = o.hazardGeometryValid &&
            o.hazardBottomDelta <= std::max(12.f, o.playerHeight + collisionMargin) &&
            o.hazardTopDelta >= -collisionMargin;
        const bool sameLatchedHazard = sameBallHazardTarget(
            o.hazardIdentity, o.hazard, o.hazardWorldX,
            m_latchedBallHazardIdentity, m_latchedBallSurface, m_latchedBallSurfaceX
        );
        if (!lethal || !overlapsPlayer || !o.grounded) {
            if (m_ballFlipLatched && (!lethal || !o.hazardGeometryValid ||
                    !sameLatchedHazard)) {
                m_ballFlipLatched = false;
                m_latchedBallSurface = Hazard::None;
            }
            return {};
        }

        // Ball input reverses gravity. Latch the physical hazard target so
        // holding the same collision in the scan cannot flip gravity twice.
        const bool sameHazard = m_ballFlipLatched && sameLatchedHazard;
        if (sameHazard) return {};

        m_ballFlipLatched = true;
        m_latchedBallSurface = o.hazard;
        m_latchedBallSurfaceX = o.hazardWorldX;
        m_latchedBallHazardIdentity = o.hazardIdentity;
        return {Button::Jump, false};
    }
};

} // namespace ailc
