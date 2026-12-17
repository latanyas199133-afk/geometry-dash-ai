#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "agent.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace ai_level_completer {
    struct Brain {
        ailc::Agent agent;
        bool jumpPressedThisFrame = false;
        bool jumpButtonHeld = false;
        // 0=idle, 1=release completed/press next update, 2=release next update.
        int orbTapPhase = 0;
        int deaths = 0;
        float learnedJumpFlightTime = 0.42f;
        float learnedJumpApex = 48.f;
        std::array<int, 3> routeSuccesses{};
        std::array<int, 3> routeFailures{};
        int pendingRoute = -1;
        bool pendingRouteAirborne = false;
        float pendingRouteX = 0.f;
        float pendingRouteY = 0.f;
        float pendingRouteWidth = 0.f;
        float pendingRouteWaitTime = 0.f;

        bool cubeJumpPending = false;
        bool measuringCubeJump = false;
        float cubeJumpElapsed = 0.f;
        float cubeJumpStartX = 0.f;
        int cubeJumpPendingFrames = 0;
        bool cubeJumpPendingHeld = false;
        float cubeJumpStartY = 0.f;
        float cubeJumpMaxY = 0.f;

        void load() {
            ailc::LearnedTiming timing;
            timing.deaths = static_cast<std::uint32_t>(
                std::max(0, Mod::get()->getSavedValue<int>("learned_deaths", 0))
            );
            timing.correction = Mod::get()->getSavedValue<float>("jump_timing_correction", 0.f);
            deaths = static_cast<int>(timing.deaths);
            learnedJumpFlightTime = std::clamp(
                Mod::get()->getSavedValue<float>("cube_jump_flight_time", 0.42f), 0.20f, 0.80f
            );
            learnedJumpApex = std::clamp(
                Mod::get()->getSavedValue<float>("cube_jump_apex", 48.f), 12.f, 160.f
            );
            for (int i = 0; i < 3; ++i) {
                const auto suffix = std::to_string(i);
                routeSuccesses[i] = std::clamp(
                    Mod::get()->getSavedValue<int>("route_success_" + suffix, 0), 0, 100000
                );
                routeFailures[i] = std::clamp(
                    Mod::get()->getSavedValue<int>("route_failure_" + suffix, 0), 0, 100000
                );
            }
            pendingRoute = -1;
            pendingRouteAirborne = false;
            pendingRouteX = pendingRouteY = pendingRouteWidth = 0.f;
            pendingRouteWaitTime = 0.f;
            cubeJumpPending = false;
            measuringCubeJump = false;
            cubeJumpElapsed = 0.f;
            cubeJumpPendingFrames = 0;
            cubeJumpPendingHeld = false;
            cubeJumpStartY = 0.f;
            agent = ailc::Agent(timing);
            jumpPressedThisFrame = false;
            jumpButtonHeld = false;
            orbTapPhase = 0;
        }

        static int routeClass(float heightDelta) {
            return heightDelta > 8.f ? 0 : (heightDelta < -8.f ? 2 : 1);
        }

        float routeScoreAdjustment(float heightDelta) const {
            const int index = routeClass(heightDelta);
            const float successes = static_cast<float>(routeSuccesses[index]);
            const float failures = static_cast<float>(routeFailures[index]);
            const float confidence = (successes + 1.f) / (successes + failures + 2.f);
            return std::clamp((0.5f - confidence) * 24.f, -12.f, 12.f);
        }

        void beginPlatformRoute(float targetX, float targetY, float width, float heightDelta) {
            pendingRoute = routeClass(heightDelta);
            pendingRouteAirborne = false;
            pendingRouteX = targetX;
            pendingRouteY = targetY;
            pendingRouteWidth = std::max(0.f, width);
        }

        void finishPlatformRoute(bool success) {
            if (pendingRoute < 0 || pendingRoute >= 3) return;
            auto& count = success ? routeSuccesses[pendingRoute] : routeFailures[pendingRoute];
            count = std::min(100000, count + 1);
            const auto suffix = std::to_string(pendingRoute);
            Mod::get()->setSavedValue<int>(
                (success ? "route_success_" : "route_failure_") + suffix, count
            );
            pendingRoute = -1;
            pendingRouteAirborne = false;
            pendingRouteWaitTime = 0.f;
        }

        void observePlatformRoute(bool grounded, float playerLeftX,
                float playerRightX, float playerBottomY, float dt) {
            if (pendingRoute < 0) return;
            if (!pendingRouteAirborne) {
                if (!grounded) {
                    pendingRouteAirborne = true;
                    pendingRouteWaitTime = 0.f;
                    return;
                }
                pendingRouteWaitTime += std::clamp(dt, 0.f, 0.10f);
                if (ailc::platformRouteTakeoffExpired(pendingRouteWaitTime)) {
                    // No takeoff was observed: cancel rather than attributing
                    // a later hazard jump or death to this stale platform.
                    pendingRoute = -1;
                    pendingRouteAirborne = false;
                    pendingRouteWaitTime = 0.f;
                    pendingRouteX = pendingRouteY = pendingRouteWidth = 0.f;
                }
                return;
            }
            if (!grounded) return;
            const bool horizontalOverlap = playerRightX > pendingRouteX &&
                playerLeftX < pendingRouteX + pendingRouteWidth;
            const bool verticalMatch = std::abs(playerBottomY - pendingRouteY) <= 10.f;
            finishPlatformRoute(horizontalOverlap && verticalMatch);
        }

        void recordDeath(PlayerObject* player, GameObject* collision) {
            if (pendingRoute >= 0) {
                if (pendingRouteAirborne) {
                    finishPlatformRoute(false);
                } else {
                    // A death before observed takeoff is not evidence that
                    // the selected landing route itself failed.
                    pendingRoute = -1;
                    pendingRouteAirborne = false;
                    pendingRouteWaitTime = 0.f;
                }
            }
            cubeJumpPending = false;
            measuringCubeJump = false;
            cubeJumpElapsed = 0.f;
            cubeJumpPendingFrames = 0;
            cubeJumpPendingHeld = false;
            ++deaths;

            // Death totals are always retained. Timing adaptation is optional.
            if (Mod::get()->getSettingValue<bool>("learn-from-deaths") &&
                player && collision &&
                (ailc::classifyHazardObjectId(collision->m_objectID) != ailc::Hazard::None ||
                    collision->m_slopeIsHazard || collision->m_isInvisibleBlock)) {
                if (player->getPositionX() >= collision->getPositionX()) {
                    agent.learnLateDeath();
                } else {
                    agent.learnEarlyDeath();
                }
                Mod::get()->setSavedValue<float>(
                    "jump_timing_correction", agent.timing().correction
                );
            }

            Mod::get()->setSavedValue<int>("learned_deaths", deaths);
            jumpPressedThisFrame = false;
            jumpButtonHeld = false;
            orbTapPhase = 0;
            agent.resetEpisode();
        }

        void cancelCubeJumpMeasurement() {
            cubeJumpPending = false;
            measuringCubeJump = false;
            cubeJumpElapsed = 0.f;
            cubeJumpPendingFrames = 0;
            cubeJumpPendingHeld = false;
        }

        // Learn Cube airtime only from completed, non-death landings. This
        // replaces the fixed flight-time guess gradually rather than treating
        // one unusual jump as authoritative.
        void observeCubeJump(bool grounded, float playerX, float playerY, float dt) {
            const float safeDt = std::clamp(dt, 0.f, 0.10f);
            if (cubeJumpPending) {
                if (!grounded) {
                    cubeJumpPending = false;
                    if (!cubeJumpPendingHeld) {
                        measuringCubeJump = true;
                        // Count the interval that contains the takeoff transition.
                        cubeJumpElapsed = safeDt;
                        cubeJumpStartX = playerX;
                        cubeJumpStartY = playerY;
                        cubeJumpMaxY = playerY;
                    }
                    cubeJumpPendingHeld = false;
                    cubeJumpPendingFrames = 0;
                } else if (++cubeJumpPendingFrames > 12) {
                    cubeJumpPending = false;
                    cubeJumpPendingFrames = 0;
                    cubeJumpPendingHeld = false;
                }
                return;
            }
            if (!measuringCubeJump) return;
            // Count the final airborne-to-grounded interval as well; dt is
            // the elapsed time since the previous observation.
            cubeJumpElapsed += safeDt;
            cubeJumpMaxY = std::max(cubeJumpMaxY, playerY);
            if (!grounded) return;
            const float horizontalTravel = playerX - cubeJumpStartX;
            if (ailc::isUsableCubeJumpSample(
                    cubeJumpElapsed, horizontalTravel, playerY - cubeJumpStartY, false)) {
                learnedJumpFlightTime = std::clamp(
                    learnedJumpFlightTime * 0.8f + cubeJumpElapsed * 0.2f, 0.20f, 0.80f
                );
                Mod::get()->setSavedValue<float>("cube_jump_flight_time", learnedJumpFlightTime);
                const float measuredApex = cubeJumpMaxY - cubeJumpStartY;
                if (measuredApex >= 12.f && measuredApex <= 160.f) {
                    learnedJumpApex = std::clamp(learnedJumpApex * 0.8f + measuredApex * 0.2f, 12.f, 160.f);
                    Mod::get()->setSavedValue<float>("cube_jump_apex", learnedJumpApex);
                }
            }
            measuringCubeJump = false;
            cubeJumpElapsed = 0.f;
        }
    };

    static Brain g_brain;

    struct HazardTarget {
        GameObject* object = nullptr;
        ailc::Hazard kind = ailc::Hazard::None;
        float distance = 100000.f;
        float nextDistance = 100000.f;
        float bottomDelta = 0.f;
        float topDelta = 0.f;
        float worldX = 0.f;
    };

    static GameObject* nextTouchingOrb(PlayLayer* layer, const CCRect& playerRect) {
        if (!layer || !layer->m_objects) return nullptr;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || !ailc::isSupportedOrbObjectId(object->m_objectID) ||
                object->m_isNoTouch || object->m_isDecoration || object->m_isDecoration2)
                continue;
            if (playerRect.intersectsRect(object->getObjectRect())) return object;
        }
        return nullptr;
    }

    struct PlatformTarget {
        float distance = 100000.f;
        float topY = 0.f;
        float width = 0.f;
        float worldX = 0.f;
        bool valid = false;
    };

    static bool jumpArcClearOfLethalObjects(PlayLayer* layer,
            float startFrontX, float startBottomY, float playerWidth,
            float playerHeight, float horizontalSpeed, float flightTime,
            float jumpApex, float landingHeightDelta) {
        if (!layer || !layer->m_objects) return true;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_isNoTouch || object->m_isPassable ||
                object->m_isDecoration || object->m_isDecoration2) continue;
            auto kind = ailc::classifyHazardObjectId(object->m_objectID);
            if (kind == ailc::Hazard::None && object->m_slopeIsHazard)
                kind = ailc::Hazard::Slope;
            if (kind == ailc::Hazard::None && object->m_isInvisibleBlock)
                kind = ailc::Hazard::Block;
            if (kind == ailc::Hazard::None) continue;
            const auto rect = object->getObjectRect();
            if (!ailc::jumpArcClearsHazard(
                    rect.origin.x - startFrontX, rect.size.width,
                    rect.origin.y - startBottomY, rect.size.height,
                    playerWidth, playerHeight, horizontalSpeed, flightTime,
                    jumpApex, landingHeightDelta)) return false;
        }
        return true;
    }

    // Find a genuinely different landing route. Same-height and lower
    // platforms count only when there is a measurable gap after the block
    // currently supporting the player. This prevents every ordinary floor
    // block from being mistaken for a reason to jump.
    static PlatformTarget nextPlatform(
        PlayLayer* layer, float playerLeftX, float playerRightX, float playerBottomY
    ) {
        PlatformTarget best;
        if (!layer || !layer->m_objects) return best;

        auto* player = layer->m_player1;
        const float horizontalSpeed = player ? player->m_playerSpeed : 0.f;
        const float jumpFlightTime = player && player->m_isRobot
            ? 0.42f : g_brain.learnedJumpFlightTime;
        const float jumpApex = player && player->m_isRobot
            ? 65.f : g_brain.learnedJumpApex;

        float supportRight = -100000.f;
        bool hasSupport = false;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_objectID != 1 || object->m_isNoTouch ||
                object->m_isPassable || object->m_isDecoration || object->m_isDecoration2) continue;
            const auto rect = object->getObjectRect();
            const float top = rect.origin.y + rect.size.height;
            const bool supportsPlayer = std::abs(top - playerBottomY) <= 8.f &&
                rect.origin.x <= playerRightX + 2.f &&
                rect.origin.x + rect.size.width >= playerLeftX - 2.f;
            if (supportsPlayer) {
                supportRight = std::max(supportRight, rect.origin.x + rect.size.width);
                hasSupport = true;
            }
        }

        struct Candidate {
            float distance = 0.f;
            float topY = 0.f;
            float width = 0.f;
            float worldX = 0.f;
            float immediateScore = 0.f;
        };
        std::vector<Candidate> candidates;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_objectID != 1 || object->m_isNoTouch ||
                object->m_isPassable || object->m_isDecoration || object->m_isDecoration2) continue;
            const auto rect = object->getObjectRect();
            const float dx = ailc::approachDistance(playerRightX, rect.origin.x);
            const float top = rect.origin.y + rect.size.height;
            const float heightDelta = top - playerBottomY;
            if (dx < -12.f || dx > 220.f || heightDelta < -80.f || heightDelta > 64.f) continue;

            const float gapAfterSupport = hasSupport
                ? rect.origin.x - supportRight
                : -100000.f;
            if (!ailc::isReachablePlatformJumpTarget(
                    dx, heightDelta, rect.size.width, hasSupport, gapAfterSupport,
                    horizontalSpeed, jumpFlightTime, jumpApex)) continue;
            const float playerWidth = std::max(0.f, playerRightX - playerLeftX);
            const float playerHeight = player
                ? player->getObjectRect().size.height : 30.f;
            if (!jumpArcClearOfLethalObjects(layer, playerRightX, playerBottomY,
                    playerWidth, playerHeight, horizontalSpeed, jumpFlightTime,
                    jumpApex, heightDelta)) continue;

            candidates.push_back({
                dx, top, rect.size.width, rect.origin.x,
                ailc::platformRouteScore(dx, heightDelta, rect.size.width)
            });
        }

        // Evaluate only the eight best immediate candidates. This bounds the
        // extra scan cost while still allowing downstream route quality to
        // change the choice between plausible first landings.
        std::sort(candidates.begin(), candidates.end(),
            [](Candidate const& a, Candidate const& b) {
                return a.immediateScore < b.immediateScore;
            });
        if (candidates.size() > 8) candidates.resize(8);

        float bestScore = 100000.f;
        for (auto const& candidate : candidates) {
            bool hasReachableSuccessor = false;
            float bestSuccessorScore = 100000.f;
            const float candidateRight = candidate.worldX + candidate.width;

            for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
                auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
                if (!object || object->m_objectID != 1 || object->m_isNoTouch ||
                    object->m_isPassable || object->m_isDecoration || object->m_isDecoration2) continue;
                const auto rect = object->getObjectRect();
                const float successorDistance =
                    ailc::approachDistance(candidateRight, rect.origin.x);
                if (successorDistance <= 8.f || successorDistance > 220.f) continue;

                const float successorTop = rect.origin.y + rect.size.height;
                const float successorHeightDelta = successorTop - candidate.topY;

                // Check the estimated swept jump path from this landing
                // to the successor, not just horizontal rectangle overlap.
                const float playerWidth = std::max(0.f, playerRightX - playerLeftX);
                const float playerHeight = player
                    ? player->getObjectRect().size.height : 30.f;
                if (!jumpArcClearOfLethalObjects(layer, candidateRight,
                        candidate.topY, playerWidth, playerHeight, horizontalSpeed,
                        jumpFlightTime, jumpApex, successorHeightDelta)) continue;

                if (!ailc::isReachablePlatformJumpTarget(
                        successorDistance, successorHeightDelta, rect.size.width,
                        true, successorDistance, horizontalSpeed, jumpFlightTime, jumpApex)) continue;

                hasReachableSuccessor = true;
                bestSuccessorScore = std::min(bestSuccessorScore,
                    ailc::platformRouteScore(successorDistance, successorHeightDelta,
                        rect.size.width));
            }

            const float heightDelta = candidate.topY - playerBottomY;
            const float routeScore = ailc::platformRouteScoreWithLookahead(
                candidate.distance,
                heightDelta,
                candidate.width,
                hasReachableSuccessor,
                bestSuccessorScore
            ) + g_brain.routeScoreAdjustment(heightDelta);
            if (routeScore < bestScore) {
                bestScore = routeScore;
                best.distance = candidate.distance;
                best.topY = candidate.topY;
                best.width = candidate.width;
                best.worldX = candidate.worldX;
                best.valid = true;
            }
        }
        return best;
    }

    static float nextJumpPadDistance(PlayLayer* layer, float playerX, const CCRect& playerRect) {
        if (!layer || !layer->m_objects) return 10000.f;
        float nearest = 10000.f;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_isNoTouch || object->m_isPassable ||
                object->m_isDecoration || object->m_isDecoration2) continue;
            // Yellow, blue-gravity, pink, and red automatic pads.
            const int id = object->m_objectID;
            if (id != 35 && id != 67 && id != 140 && id != 1332) continue;
            const auto rect = object->getObjectRect();
            const float padBottom = rect.origin.y;
            const float padTop = padBottom + rect.size.height;
            const float playerBottom = playerRect.origin.y;
            const float playerTop = playerBottom + playerRect.size.height;
            if (!ailc::padOverlapsPlayerRoute(padBottom, padTop,
                    playerBottom, playerTop)) continue;
            const float distance = ailc::approachDistance(playerX, rect.origin.x);
            if (distance >= 0.f && distance < nearest) nearest = distance;
        }
        return nearest;
    }

    static HazardTarget nextHazard(PlayLayer* layer, float playerX, float playerBottomY) {
        HazardTarget nearest;
        if (!layer || !layer->m_objects) return nearest;

        // Detect known lethal spike, pit, saw, animated-hazard, slope, and
        // invisible-block IDs. Ordinary solid blocks remain platform targets.
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object) continue;

            auto kind = ailc::classifyHazardObjectId(object->m_objectID);
            if (kind == ailc::Hazard::None && object->m_slopeIsHazard)
                kind = ailc::Hazard::Slope;
            if (kind == ailc::Hazard::None && object->m_isInvisibleBlock)
                kind = ailc::Hazard::Block;
            if (kind == ailc::Hazard::None) continue;
            if (object->m_isNoTouch || object->m_isPassable ||
                object->m_isDecoration || object->m_isDecoration2) continue;

            const auto rect = object->getObjectRect();
            // Trigger from the near face, not the far edge; using the far edge
            // delays takeoff by an entire block width and caused missed jumps.
            const float dx = ailc::approachDistance(playerX, rect.origin.x);
            if (dx < -12.f || dx > 220.f) continue;
            const float bottomDelta = rect.origin.y - playerBottomY;
            const float topDelta = bottomDelta + rect.size.height;
            // Discard objects far above or below the player's broad reachable
            // vertical band before they can become the nearest hazard target.
            if (topDelta < -80.f || bottomDelta > 120.f) continue;
            if (dx < nearest.distance) {
                nearest.nextDistance = nearest.distance;
                nearest.distance = dx;
                nearest.object = object;
                nearest.kind = kind;
                nearest.bottomDelta = bottomDelta;
                nearest.topDelta = topDelta;
                nearest.worldX = rect.origin.x;
            } else if (dx < nearest.nextDistance) {
                nearest.nextDistance = dx;
            }
        }
        return nearest;
    }

    struct VerticalCorridor {
        float centerY = 0.f;
        float halfHeight = 0.f;
        float lookaheadDistance = 0.f;
        bool valid = false;
    };

    // Find a conservative vertical lane through ordinary solid blocks. We
    // intersect three short look-ahead slices so a narrow opening is not
    // mistaken for a corridor that remains open across the player's approach.
    // If either boundary is unknown, the flying controller stays inactive.
    static VerticalCorridor nextVerticalCorridor(
        PlayLayer* layer, float playerFrontX, float playerCenterY, float playerHeight
    ) {
        VerticalCorridor result;
        if (!layer || !layer->m_objects) return result;

        const auto* player = layer->m_player1;
        const float speed = player ? std::max(0.f, player->m_playerSpeed) : 0.f;
        const float lookahead = std::clamp(speed * 0.12f, 48.f, 120.f);
        float tightestFloor = -100000.f;
        float tightestCeiling = 100000.f;

        for (int sample = 1; sample <= 3; ++sample) {
            const float sampleX = playerFrontX + lookahead * (sample / 3.f);
            float floorTop = -100000.f;
            float ceilingBottom = 100000.f;

            for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
                auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
                if (!object || !ailc::isVerticalCorridorBoundary(object->m_objectID) ||
                    object->m_isNoTouch || object->m_isPassable ||
                    object->m_isDecoration || object->m_isDecoration2)
                    continue;

                const auto rect = object->getObjectRect();
                if (sampleX < rect.origin.x || sampleX > rect.origin.x + rect.size.width)
                    continue;

                const float bottom = rect.origin.y;
                const float top = bottom + rect.size.height;
                // A block intersecting the player's center is ambiguous geometry.
                if (bottom < playerCenterY && top > playerCenterY) continue;
                if (top <= playerCenterY) floorTop = std::max(floorTop, top);
                if (bottom >= playerCenterY) ceilingBottom = std::min(ceilingBottom, bottom);
            }

            if (floorTop <= -99999.f || ceilingBottom >= 99999.f ||
                ceilingBottom <= floorTop) return result;

            // A lethal hitbox is not a corridor wall. If its collision box,
            // expanded by the player's half-height and a small margin, enters
            // this opening at the sampled X, the lane is ambiguous and we
            // fail closed instead of steering toward the hazard's edge.
            const float playerHalfHeight = std::max(0.f, playerHeight) * 0.5f;
            const float hazardMargin = playerHalfHeight + 8.f;
            for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
                auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
                if (!object || object->m_isNoTouch || object->m_isPassable ||
                    object->m_isDecoration || object->m_isDecoration2)
                    continue;
                auto kind = ailc::classifyHazardObjectId(object->m_objectID);
                if (kind == ailc::Hazard::None && object->m_slopeIsHazard)
                    kind = ailc::Hazard::Slope;
                if (kind == ailc::Hazard::None && object->m_isInvisibleBlock)
                    kind = ailc::Hazard::Block;
                if (kind == ailc::Hazard::None) continue;

                const auto hazardRect = object->getObjectRect();
                const float hazardLeft = hazardRect.origin.x - 8.f;
                const float hazardRight = hazardRect.origin.x + hazardRect.size.width + 8.f;
                if (sampleX < hazardLeft || sampleX > hazardRight) continue;
                const float expandedBottom = hazardRect.origin.y - hazardMargin;
                const float expandedTop = hazardRect.origin.y +
                    hazardRect.size.height + hazardMargin;
                if (expandedBottom < ceilingBottom && expandedTop > floorTop)
                    return result;
            }

            tightestFloor = std::max(tightestFloor, floorTop);
            tightestCeiling = std::min(tightestCeiling, ceilingBottom);
        }

        const float halfHeight = (tightestCeiling - tightestFloor) * 0.5f -
            std::max(0.f, playerHeight) * 0.5f - 8.f;
        if (halfHeight <= 4.f) return result;

        result.centerY = (tightestFloor + tightestCeiling) * 0.5f;
        result.halfHeight = halfHeight;
        result.lookaheadDistance = lookahead;
        result.valid = true;
        return result;
    }

    static bool isSupportedMode(PlayerObject* player) {
        // Spider and Swing remain disabled until they have dedicated movement
        // controllers. Ship, UFO (Bird), and Wave (Dart) use corridor control.
        return player && !player->m_isSpider && !player->m_isSwing;
    }
}

class $modify(AILCPlayLayer, PlayLayer) {
    struct Fields {
        bool deathRecorded = false;
        bool autoLevel = false;
    };

    bool init(GJGameLevel* level, bool p1, bool p2) {
        if (!PlayLayer::init(level, p1, p2)) return false;

        ai_level_completer::g_brain.load();
        m_fields->deathRecorded = false;
        m_fields->autoLevel = level && level->m_autoLevel;
        log::info(
            "AI Level Completer loaded offline. Saved deaths: {}",
            ai_level_completer::g_brain.deaths
        );
        return true;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        using namespace ai_level_completer;
        auto* player = m_player1;
        if (!player) return;

        if (m_fields->deathRecorded && !player->m_isDead) {
            m_fields->deathRecorded = false;
        }

        const bool autoPlay = Mod::get()->getSettingValue<bool>("auto-play");
        if (!ailc::shouldRunAgent(m_fields->autoLevel, autoPlay) ||
            player->m_isDead || !isSupportedMode(player)) {
            g_brain.cancelCubeJumpMeasurement();
            if (g_brain.jumpButtonHeld) {
                player->releaseButton(PlayerButton::Jump);
                g_brain.jumpButtonHeld = false;
            }
            g_brain.jumpPressedThisFrame = false;
            g_brain.orbTapPhase = 0;
            return;
        }

        const auto playerRect = player->getObjectRect();
        g_brain.observePlatformRoute(player->m_isOnGround,
            playerRect.origin.x, playerRect.origin.x + playerRect.size.width,
            playerRect.origin.y, dt);
        if (!player->m_isRobot && !player->m_isBall) {
            g_brain.observeCubeJump(player->m_isOnGround, player->getPositionX(), player->getPositionY(), dt);
        }
        const float playerBottomY = playerRect.origin.y;
        const float playerFrontX = playerRect.origin.x + playerRect.size.width;
        const auto target = nextHazard(this, playerFrontX, playerBottomY);
        ailc::Observation observation;
        observation.mode = player->m_isBall ? ailc::Mode::Ball :
            (player->m_isRobot ? ailc::Mode::Robot :
            (player->m_isShip ? ailc::Mode::Ship :
            (player->m_isBird ? ailc::Mode::Ufo :
            (player->m_isDart ? ailc::Mode::Wave : ailc::Mode::Cube))));
        observation.hazard = target.kind;
        observation.hazardDistance = target.object ? target.distance : 10000.f;
        observation.nextHazardDistance = target.nextDistance;
        observation.hazardGeometryValid = target.object != nullptr;
        observation.hazardIdentity = reinterpret_cast<std::uintptr_t>(target.object);
        observation.hazardWorldX = target.worldX;
        observation.hazardBottomDelta = target.bottomDelta;
        observation.hazardTopDelta = target.topDelta;
        observation.playerHeight = playerRect.size.height;
        observation.gravityInverted = player->m_isUpsideDown;
        const auto platform = nextPlatform(
            this, playerRect.origin.x, playerRect.origin.x + playerRect.size.width, playerBottomY
        );
        observation.platformValid = platform.valid;
        observation.platformDistance = platform.distance;
        observation.platformHeightDelta = platform.topY - playerBottomY;
        observation.platformWidth = platform.width;
        observation.platformWorldX = platform.worldX;
        observation.platformWorldY = platform.topY;
        observation.jumpPadDistance = nextJumpPadDistance(this, playerFrontX, playerRect);
        observation.horizontalSpeed = player->m_playerSpeed;
        observation.jumpFlightTime = player->m_isRobot ? 0.42f : g_brain.learnedJumpFlightTime;
        observation.jumpApex = player->m_isRobot ? 48.f : g_brain.learnedJumpApex;
        observation.playerY = playerRect.origin.y + playerRect.size.height * 0.5f;
        observation.verticalVelocity = static_cast<float>(player->m_yVelocity);
        if (player->m_isShip || player->m_isBird || player->m_isDart) {
            const auto corridor = nextVerticalCorridor(
                this, playerFrontX, observation.playerY, playerRect.size.height
            );
            if (corridor.valid) {
                observation.safeCenterY = corridor.centerY;
                observation.safeHalfHeight = corridor.halfHeight;
                // Flying-mode policies use this distance as their prediction horizon.
                observation.hazardDistance = corridor.lookaheadDistance;
            }
        }
        observation.grounded = player->m_isOnGround;
        observation.alive = !player->m_isDead;
        auto* touchingOrb = nextTouchingOrb(this, playerRect);
        observation.orbTouching = touchingOrb != nullptr;
        observation.orbIdentity = reinterpret_cast<std::uintptr_t>(touchingOrb);

        const auto action = g_brain.agent.decide(observation);
        if (action.platformJump) {
            g_brain.beginPlatformRoute(platform.worldX, platform.topY,
                platform.width, platform.topY - playerBottomY);
        }
        bool wantsJump = action.button == ailc::Button::Jump;
        bool orbTapActive = g_brain.orbTapPhase != 0 || action.tap;
        if (g_brain.orbTapPhase == 1) {
            player->pushButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = true;
            g_brain.orbTapPhase = 2;
            wantsJump = true;
        } else if (g_brain.orbTapPhase == 2) {
            player->releaseButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = false;
            g_brain.orbTapPhase = 0;
            wantsJump = false;
        } else if (action.tap) {
            // Force a release update before the press so this remains a fresh
            // edge even if Robot/Cube control was holding Jump beforehand.
            player->releaseButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = false;
            g_brain.orbTapPhase = 1;
            wantsJump = false;
        } else if (wantsJump && !g_brain.jumpButtonHeld) {
            player->pushButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = true;
        } else if (!wantsJump && g_brain.jumpButtonHeld) {
            player->releaseButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = false;
        }
        g_brain.jumpPressedThisFrame = wantsJump;
        if (!orbTapActive && !player->m_isRobot && !player->m_isBall && wantsJump && player->m_isOnGround &&
            !g_brain.measuringCubeJump && !g_brain.cubeJumpPending) {
            g_brain.cubeJumpPending = true;
            g_brain.cubeJumpPendingFrames = 0;
            g_brain.cubeJumpPendingHeld = action.hold;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        using namespace ai_level_completer;
        if (player && player == m_player1 && !m_fields->deathRecorded) {
            m_fields->deathRecorded = true;
            g_brain.recordDeath(player, object);
        }
        PlayLayer::destroyPlayer(player, object);
    }
};
