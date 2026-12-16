#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace ai_level_completer {
    struct Brain {
        bool enabled = true;
        bool holdingJump = false;
        float jumpReleaseAtX = -1.f;
        float lastPlayerX = 0.f;
        float estimatedSpeed = 0.f;
        int deaths = 0;
        float leadAdjustment = 0.f;

        void resetAttempt() {
            holdingJump = false;
            jumpReleaseAtX = -1.f;
            lastPlayerX = 0.f;
            estimatedSpeed = 0.f;
        }
        float jumpLead() const {
            return std::clamp(48.f + leadAdjustment, 28.f, 82.f);
        }
    };

    static Brain g_brain;

    static bool isBasicHazard(GameObject* object) {
        return object && object->m_objectID == 8; // Standard spike object.
    }

    static GameObject* nextSpike(PlayLayer* layer, float playerX) {
        GameObject* nearest = nullptr;
        float nearestDistance = 100000.f;
        for (auto* object : layer->m_objects) {
            if (!isBasicHazard(object)) continue;
            const float dx = object->getPositionX() - playerX;
            if (dx < -8.f || dx > 180.f) continue;
            if (dx < nearestDistance) {
                nearestDistance = dx;
                nearest = object;
            }
        }
        return nearest;
    }

    static void observeDeath() {
        ++g_brain.deaths;
        // Small bounded correction: a death nudges the next attempt's
        // takeoff earlier. More precise credit assignment comes later.
        g_brain.leadAdjustment = std::clamp(g_brain.leadAdjustment + 2.f, -18.f, 24.f);
        Mod::get()->setSavedValue<int>("learned_deaths", g_brain.deaths);
        Mod::get()->setSavedValue<float>("jump_lead_adjustment", g_brain.leadAdjustment);
        g_brain.resetAttempt();
    }
}

class $modify(AILCPlayLayer, PlayLayer) {
    struct Fields { bool deathRecorded = false; };

    bool init(GJGameLevel* level, bool p1, bool p2) {
        if (!PlayLayer::init(level, p1, p2)) return false;
        using namespace ai_level_completer;
        g_brain.deaths = Mod::get()->getSavedValue<int>("learned_deaths", 0);
        g_brain.leadAdjustment = Mod::get()->getSavedValue<float>("jump_lead_adjustment", 0.f);
        g_brain.resetAttempt();
        m_fields->deathRecorded = false;
        log::info("AI Level Completer loaded offline. Saved deaths: {}", g_brain.deaths);
        return true;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        using namespace ai_level_completer;
        if (!g_brain.enabled || !m_player1 || m_player1->m_isDead) return;

        auto* player = m_player1;
        const float x = player->getPositionX();
        if (g_brain.lastPlayerX > 0.f && dt > 0.f) {
            const float speed = (x - g_brain.lastPlayerX) / dt;
            if (speed > 0.f && speed < 2500.f) {
                g_brain.estimatedSpeed = g_brain.estimatedSpeed == 0.f
                    ? speed : g_brain.estimatedSpeed * 0.8f + speed * 0.2f;
            }
        }
        g_brain.lastPlayerX = x;

        // First controller milestone: ground-based cube/robot spike jumps.
        // Other modes are deliberately left untouched until separately tested.
        if (player->m_isShip || player->m_isBird || player->m_isBall ||
            player->m_isDart || !player->m_isOnGround) {
            if (g_brain.holdingJump) {
                player->releaseButton(PlayerButton::Jump);
                g_brain.holdingJump = false;
            }
            return;
        }

        auto* spike = nextSpike(this, x);
        if (!spike) {
            if (g_brain.holdingJump) {
                player->releaseButton(PlayerButton::Jump);
                g_brain.holdingJump = false;
            }
            return;
        }

        const float distance = spike->getPositionX() - x;
        if (!g_brain.holdingJump && distance <= g_brain.jumpLead() && distance >= 0.f) {
            player->pushButton(PlayerButton::Jump);
            g_brain.holdingJump = true;
            g_brain.jumpReleaseAtX = x + 1.5f;
        } else if (g_brain.holdingJump && x >= g_brain.jumpReleaseAtX) {
            player->releaseButton(PlayerButton::Jump);
            g_brain.holdingJump = false;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (player && player->m_isDead && !m_fields->deathRecorded) {
            m_fields->deathRecorded = true;
            ai_level_completer::observeDeath();
        }
    }
};
