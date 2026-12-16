#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "agent.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace ai_level_completer {
    struct Brain {
        ailc::Agent agent;
        bool enabled = true;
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

            // Only tune timing when the reported collision is a standard spike.
            // This is a coarse signal; later versions will use recorded trajectory
            // and hitbox data to distinguish early and late inputs more reliably.
            if (player && collision && collision->m_objectID == 8) {
                if (player->getPositionX() >= collision->getPositionX()) {
                    agent.learnLateDeath();
                } else {
                    agent.learnEarlyDeath();
                }
            }

            Mod::get()->setSavedValue<int>("learned_deaths", deaths);
            Mod::get()->setSavedValue<float>(
                "jump_timing_correction", agent.timing().correction
            );
            jumpPressedThisFrame = false;
        }
    };

    static Brain g_brain;

    static GameObject* nextSpike(PlayLayer* layer, float playerX) {
        if (!layer || !layer->m_objects) return nullptr;

        GameObject* nearest = nullptr;
        float nearestDistance = 100000.f;
        // GJBaseGameLayer::m_objects is a cocos2d::CCArray*, not a std::vector.
        for (unsigned int i = 0; i < layer->m_objects->count(); ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object || object->m_objectID != 8) continue;

            const float dx = object->getPositionX() - playerX;
            if (dx < -12.f || dx > 220.f) continue;
            if (dx < nearestDistance) {
                nearestDistance = dx;
                nearest = object;
            }
        }
        return nearest;
    }

    static bool isSupportedMode(PlayerObject* player) {
        // This first live integration intentionally supports only cube and robot.
        // Ship, UFO, ball, wave, spider and swing remain disabled until their
        // sensors and control semantics are separately validated.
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

        if (!g_brain.enabled || player->m_isDead || !isSupportedMode(player)) {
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

        auto* spike = nextSpike(this, player->getPositionX());
        ailc::Observation observation;
        observation.mode = player->m_isRobot ? ailc::Mode::Robot : ailc::Mode::Cube;
        observation.hazard = spike ? ailc::Hazard::Spike : ailc::Hazard::None;
        observation.hazardDistance = spike
            ? spike->getPositionX() - player->getPositionX()
            : 10000.f;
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
