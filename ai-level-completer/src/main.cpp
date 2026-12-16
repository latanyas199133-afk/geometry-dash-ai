#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "agent.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace ai_level_completer {
    struct Brain {
        ailc::Agent agent;
        bool jumpPressedThisFrame = false;
        bool jumpButtonHeld = false;
        int deaths = 0;

        void load() {
            ailc::LearnedTiming timing;
            timing.deaths = static_cast<std::uint32_t>(
                std::max(0, Mod::get()->getSavedValue<int>("learned_deaths", 0))
            );
            timing.correction = Mod::get()->getSavedValue<float>("jump_timing_correction", 0.f);
            deaths = static_cast<int>(timing.deaths);
            agent = ailc::Agent(timing);
            jumpPressedThisFrame = false;
            jumpButtonHeld = false;
        }

        void recordDeath(PlayerObject* player, GameObject* collision) {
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
            agent.resetEpisode();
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

    struct PlatformTarget {
        float distance = 100000.f;
        float topY = 0.f;
        float width = 0.f;
        float worldX = 0.f;
        bool valid = false;
    };

    // Find a genuinely different landing route. Same-height and lower
    // platforms count only when there is a measurable gap after the block
    // currently supporting the player. This prevents every ordinary floor
    // block from being mistaken for a reason to jump.
    static PlatformTarget nextPlatform(
        PlayLayer* layer, float playerLeftX, float playerRightX, float playerBottomY
    ) {
        PlatformTarget best;
        float bestScore = 100000.f;
        if (!layer || !layer->m_objects) return best;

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
            if (!ailc::isPlatformJumpTarget(heightDelta, hasSupport, gapAfterSupport)) continue;

            // Prefer close, broad, modest-height-change landing surfaces.
            const float score = ailc::platformRouteScore(dx, heightDelta, rect.size.width);
            if (score < bestScore) {
                bestScore = score;
                best.distance = dx;
                best.topY = top;
                best.width = rect.size.width;
                best.worldX = rect.origin.x;
                best.valid = true;
            }
        }
        return best;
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

    static bool isSupportedMode(PlayerObject* player) {
        // Live control is intentionally restricted to Cube and Robot for now.
        return player && !player->m_isShip && !player->m_isBird &&
            !player->m_isBall && !player->m_isDart && !player->m_isSpider &&
            !player->m_isSwing;
    }
}

class $modify(AILCPlayLayer, PlayLayer) {
    struct Fields {
        bool deathRecorded = false;
    };

    bool init(GJGameLevel* level, bool p1, bool p2) {
        if (!PlayLayer::init(level, p1, p2)) return false;

        ai_level_completer::g_brain.load();
        m_fields->deathRecorded = false;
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
        if (!autoPlay || player->m_isDead || !isSupportedMode(player)) {
            if (g_brain.jumpButtonHeld) {
                player->releaseButton(PlayerButton::Jump);
                g_brain.jumpButtonHeld = false;
            }
            g_brain.jumpPressedThisFrame = false;
            return;
        }

        const auto playerRect = player->getObjectRect();
        const float playerBottomY = playerRect.origin.y;
        const float playerFrontX = playerRect.origin.x + playerRect.size.width;
        const auto target = nextHazard(this, playerFrontX, playerBottomY);
        ailc::Observation observation;
        observation.mode = player->m_isRobot ? ailc::Mode::Robot : ailc::Mode::Cube;
        observation.hazard = target.kind;
        observation.hazardDistance = target.object ? target.distance : 10000.f;
        observation.nextHazardDistance = target.nextDistance;
        observation.hazardGeometryValid = target.object != nullptr;
        observation.hazardWorldX = target.worldX;
        observation.hazardBottomDelta = target.bottomDelta;
        observation.hazardTopDelta = target.topDelta;
        const auto platform = nextPlatform(
            this, playerRect.origin.x, playerRect.origin.x + playerRect.size.width, playerBottomY
        );
        observation.platformValid = platform.valid;
        observation.platformDistance = platform.distance;
        observation.platformHeightDelta = platform.topY - playerBottomY;
        observation.platformWidth = platform.width;
        observation.platformWorldX = platform.worldX;
        observation.platformWorldY = platform.topY;
        observation.horizontalSpeed = player->m_playerSpeed;
        observation.playerY = player->getPositionY();
        observation.verticalVelocity = static_cast<float>(player->m_yVelocity);
        observation.grounded = player->m_isOnGround;
        observation.alive = !player->m_isDead;

        const auto action = g_brain.agent.decide(observation);
        const bool wantsJump = action.button == ailc::Button::Jump;
        if (wantsJump && !g_brain.jumpButtonHeld) {
            player->pushButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = true;
        } else if (!wantsJump && g_brain.jumpButtonHeld) {
            player->releaseButton(PlayerButton::Jump);
            g_brain.jumpButtonHeld = false;
        }
        g_brain.jumpPressedThisFrame = wantsJump;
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
