#include "events.h"
#include "config.h"
#include "economy.h"
#include "game.h"

#include <cmath>

float getEventSpeedMultiplier(RandomEventType e) {
    return (e == RandomEventType::SpeedMode) ? 1.5f : 1.f;
}

float getEventFireRateMultiplier(RandomEventType e) {
    return (e == RandomEventType::BrainrotRevolution) ? 2.0f : 1.f;
}

float getEventIncomeMultiplier(RandomEventType e) {
    return (e == RandomEventType::GoldenHour) ? 2.0f : 1.f;
}

float getEventCounterRangeMultiplier(RandomEventType e) {
    return (e == RandomEventType::CounterDay) ? 2.0f : 1.f;
}

void triggerRandomEvent(GameState& state, RandomEventType type) {
    state.activeEvent = type;
    state.upcomingEvent = RandomEventType::None;
    state.eventDurationTimer = Config::EVENT_DURATION;
    state.rainSpawnTimer = 0.25f;

    queueSound(state, SoundId::EventStart);
    triggerScreenShake(state, 0.35f, 6.f);
    pushToast(state, std::string("EVENT: ") + Config::getEventName(type) + " - " + Config::getEventDesc(type),
              sf::Color(255, 210, 60));

    if (type == RandomEventType::Rain67) {
        // Boost market immediately with rare 67 creatures!
        refreshMarket(state, true);
    }
}

void updateRandomEvents(GameState& state, float dt) {
    // 1. Active event ticking
    if (state.activeEvent != RandomEventType::None) {
        state.eventDurationTimer -= dt;

        // 67 RAIN spawns falling glowing 67 projectiles across the map!
        if (state.activeEvent == RandomEventType::Rain67) {
            state.rainSpawnTimer -= dt;
            if (state.rainSpawnTimer <= 0.f) {
                state.rainSpawnTimer = 0.42f;
                Projectile pr;
                pr.pos = {randFloat(80.f, Config::WORLD_WIDTH - 80.f), 10.f};
                pr.vel = {randFloat(-70.f, 70.f), randFloat(220.f, 320.f)};
                pr.type = ProjectileType::Rain67;
                pr.ownerPlayerId = -1;
                pr.radius = 18.f;
                pr.maxLifetime = 5.5f;
                pr.lifetime = pr.maxLifetime;
                pr.piercing = true;
                pr.alive = true;
                state.projectiles.push_back(pr);
            }
        }

        if (state.eventDurationTimer <= 0.f) {
            state.activeEvent = RandomEventType::None;
            state.eventCooldownTimer = (state.settings.matchDurationSeconds <= 200) ? 34.f : 72.f;
            pushToast(state, "Random Event ended. Back to normal chaos!", sf::Color(180, 210, 255));
        }
        return;
    }

    // 2. Warning countdown before event starts
    if (state.upcomingEvent != RandomEventType::None) {
        state.eventWarningTimer -= dt;
        if (state.eventWarningTimer <= 0.f) {
            triggerRandomEvent(state, state.upcomingEvent);
        }
        return;
    }

    // 3. Wait until next event
    state.eventCooldownTimer -= dt;
    if (state.eventCooldownTimer <= 0.f) {
        int pick = randInt(1, 5);
        state.upcomingEvent = static_cast<RandomEventType>(pick);
        state.eventWarningTimer = Config::EVENT_WARNING_DURATION;
    }
}
