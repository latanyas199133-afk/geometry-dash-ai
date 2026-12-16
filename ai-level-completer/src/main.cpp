#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "agent.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace ai_level_completer {
    struct Brain {
        ailc::Agent agent;
        bool jumpPressedThisFrame = false;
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
        }

        void recordDeath(PlayerObject* player, GameObject* collision) {
            ++deaths;

            // Death totals are always retained. Timing adaptation is optional.
            if (Mod::get()->getSettingValue<bool>("learn-from-deaths") &&
                player && collision &&
                (collision->m_objectID == 8 || collision->m_slopeIsHazard ||
                    collision->m_isInvisibleBlock)) {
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
        }
    };

    static Brain g_brain;

    struct HazardTarget {
        GameObject* object = nullptr;
        ailc::Hazard kind = ailc::Hazard::None;
        float distance = 100000.f;
    };

    struct PlatformTarget {
        float distance = 100000.f;
        float topY = 0.f;
        float width = 0.f;
        bool valid = false;
    };

    // Find the next ordinary solid block as a landing surface. This is kept
    // separate from lethal hazards: a platform is something to land ON, not
    // something the agent should automatically jump over.
    static PlatformTarget nextPlatform(PlayLayer* layer, float playerRightX, float playerBottomY) {
        PlatformTarget nearest;
        if (!layer || !layer->m_objects) return nearest;
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_objectID != 1 || object->m_isNoTouch ||
                object->m_isPassable || object->m_isDecoration || object->m_isDecoration2) continue;
            const auto rect = object->getObjectRect();
            const float dx = ailc::approachDistance(playerRightX, rect.origin.x);
            const float top = rect.origin.y + rect.size.height;
            // Include nearby lower surfaces as drop/landing candidates too.
            // The decision core deliberately does not jump toward these: it
            // allows a natural fall when the route descends.
            const float heightDelta = top - playerBottomY;
            const bool reachableHeight = heightDelta >= -120.f && heightDelta <= 64.f;
            const bool requiresJump = heightDelta >= -8.f &&
                (dx > 8.f || heightDelta > 8.f);
            if (dx < -12.f || dx > 220.f || !reachableHeight || !requiresJump) continue;
            if (dx < nearest.distance) {
                nearest.distance = dx;
                nearest.topY = top;
                nearest.width = rect.size.width;
                nearest.valid = true;
            }
        }
        return nearest;
    }

    static HazardTarget nextHazard(PlayLayer* layer, float playerX) {
        HazardTarget nearest;
        if (!layer || !layer->m_objects) return nearest;

        // Detect standard spikes, hazardous slopes, invisible blocks, and the
        // standard physical block (object ID 1) used in early main levels.
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object) continue;

            const auto kind = ailc::classifyGroundHazard(
                object->m_objectID == 8,
                object->m_slopeIsHazard,
                object->m_isInvisibleBlock,
                false
            );
            if (kind == ailc::Hazard::None) continue;
            if (object->m_isNoTouch || object->m_isPassable ||
                object->m_isDecoration || object->m_isDecoration2) continue;

            const auto rect = object->getObjectRect();
            // Trigger from the near face, not the far edge; using the far edge
            // delays takeoff by an entire block width and caused missed jumps.
            const float dx = ailc::approachDistance(playerX, rect.origin.x);
            if (dx < -12.f || dx > 220.f) continue;
            if (dx < nearest.distance) {
                nearest.distance = dx;
                nearest.object = object;
                nearest.kind = kind;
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
            if (g_brain.jumpPressedThisFrame) {
                player->releaseButton(PlayerButton::Jump);
                g_brain.jumpPressedThisFrame = false;
            }
            return;
        }

        // Keep the jump to a one-frame tap. The decision core latches the
        // approaching hazard so it cannot repeatedly press during the same jump.
        if (g_brain.jumpPressedThisFrame) {
            player->releaseButton(PlayerButton::Jump);
            g_brain.jumpPressedThisFrame = false;
        }

        const auto target = nextHazard(this, player->getPositionX());
        ailc::Observation observation;
        observation.mode = player->m_isRobot ? ailc::Mode::Robot : ailc::Mode::Cube;
        observation.hazard = target.kind;
        observation.hazardDistance = target.object ? target.distance : 10000.f;
        const auto playerRect = player->getObjectRect();
        const float playerBottomY = playerRect.origin.y;
        const auto platform = nextPlatform(
            this, playerRect.origin.x + playerRect.size.width, playerBottomY
        );
        observation.platformValid = platform.valid;
        observation.platformDistance = platform.distance;
        observation.platformHeightDelta = platform.topY - playerBottomY;
        observation.platformWidth = platform.width;
        observation.horizontalSpeed = player->m_playerSpeed;
        observation.playerY = player->getPositionY();
        observation.verticalVelocity = static_cast<float>(player->m_yVelocity);
        observation.grounded = player->m_isOnGround;
        observation.alive = !player->m_isDead;

        const auto action = g_brain.agent.decide(observation);
        if (action.button == ailc::Button::Jump) {
            player->pushButton(PlayerButton::Jump);
            g_brain.jumpPressedThisFrame = true;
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
