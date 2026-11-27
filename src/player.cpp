#include "player.h"
#include "config.h"
#include "creature.h"
#include "economy.h"
#include "events.h"
#include "game.h"
#include "stealing.h"

#include <algorithm>
#include <cmath>

static void resolveCircleRect(sf::Vector2f& pos, float radius, const sf::FloatRect& rect) {
    float closestX = std::clamp(pos.x, rect.left, rect.left + rect.width);
    float closestY = std::clamp(pos.y, rect.top, rect.top + rect.height);
    float dx = pos.x - closestX;
    float dy = pos.y - closestY;
    float distSqVal = dx * dx + dy * dy;

    if (distSqVal < radius * radius) {
        float d = std::sqrt(distSqVal);
        if (d > 0.0001f) {
            float overlap = radius - d;
            pos.x += (dx / d) * overlap;
            pos.y += (dy / d) * overlap;
        } else {
            float leftPen = pos.x - rect.left;
            float rightPen = (rect.left + rect.width) - pos.x;
            float topPen = pos.y - rect.top;
            float bottomPen = (rect.top + rect.height) - pos.y;
            float minPen = std::min({leftPen, rightPen, topPen, bottomPen});
            if (minPen == leftPen) pos.x = rect.left - radius;
            else if (minPen == rightPen) pos.x = rect.left + rect.width + radius;
            else if (minPen == topPen) pos.y = rect.top - radius;
            else pos.y = rect.top + rect.height + radius;
        }
    }
}

void resolvePlayerCollisions(GameState& state, Player& p) {
    p.pos.x = std::clamp(p.pos.x, p.radius + 4.f, state.worldWidth - p.radius - 4.f);
    p.pos.y = std::clamp(p.pos.y, p.radius + 4.f, state.worldHeight - p.radius - 4.f);

    for (const auto& obs : state.obstacles) {
        resolveCircleRect(p.pos, p.radius, obs);
    }

    for (const auto& b : state.bases) {
        if (b.doorLocked && b.ownerId != p.id) {
            resolveCircleRect(p.pos, p.radius, b.doorRect);
        }
    }
}

void triggerDash(GameState& state, Player& p, sf::Vector2f dir) {
    if (p.dashCooldown > 0.f || p.dashTimer > 0.f || p.respawnTimer > 0.f) return;

    sf::Vector2f d = vecNormalize(dir);
    if (vecLength(d) < 0.01f) d = p.facing;
    if (vecLength(d) < 0.01f) d = {1.f, 0.f};

    p.dashDir = d;
    p.dashTimer = Config::DASH_DURATION;
    float baseCd = std::max(0.9f, Config::BASE_DASH_COOLDOWN - Config::DASH_COOLDOWN_STEP * static_cast<float>(p.dashLevel - 1));
    p.dashCooldown = (p.sigmaSpeedTimer > 0.f) ? (baseCd * 0.5f) : baseCd;
    p.slipTimer = 0.f;

    spawnParticles(state, p.pos, p.color, 12, 130.f, 5.f);
    if (!p.isBot) queueSound(state, SoundId::Dash);
}

void triggerBonk(GameState& state, Player& p) {
    if (p.respawnTimer > 0.f || p.bonkCooldown > 0.f) return;
    if (p.carryingCreatureId >= 0) {
        if (!p.isBot) pushToast(state, "Cannot Bonk while carrying a creature!", sf::Color(255, 175, 90));
        return;
    }
    if (isPlayerInSafeZone(state, p.pos)) {
        if (!p.isBot) pushToast(state, "No Bonking inside the Market Safe Zone!", sf::Color(150, 225, 255));
        return;
    }

    p.bonkCooldown = Config::BONK_COOLDOWN;
    p.bonkAnimTimer = Config::BONK_ANIM_DURATION;

    sf::Vector2f hitCenter = p.pos + p.facing * 26.f;
    spawnParticles(state, hitCenter, sf::Color(255, 215, 85), 14, 155.f, 6.f);
    if (!p.isBot) queueSound(state, SoundId::Bonk);

    bool mega = (p.megaBonkTimer > 0.f);
    float range = mega ? (Config::BONK_RANGE * 1.6f) : Config::BONK_RANGE;
    float pushDist = mega ? 95.f : 54.f;

    bool landedHit = false;
    for (auto& enemy : state.players) {
        if (enemy.id == p.id || enemy.respawnTimer > 0.f) continue;
        if (isPlayerInSafeZone(state, enemy.pos)) continue;

        float d = vecDist(hitCenter, enemy.pos);
        if (d <= range) {
            landedHit = true;
            sf::Vector2f push = vecNormalize(enemy.pos - p.pos);
            if (vecLength(push) < 0.01f) push = p.facing;
            enemy.pos += push * pushDist;
            resolvePlayerCollisions(state, enemy);

            enemy.stealingCreatureId = -1;
            enemy.stealProgress = 0.f;

            if (enemy.carryingCreatureId >= 0) {
                dropCarriedCreature(state, enemy, true);
                pushToast(state, p.name + " BONKED " + enemy.name + " and recovered the creature!", sf::Color(115, 255, 160));
            }

            claimBountyIfTarget(state, p.id, enemy.id);
            checkContractCompletion(state, p.id, ContractType::BonkRival);

            if (enemy.invulnTimer <= 0.f) {
                enemy.hp = std::max(0, enemy.hp - (mega ? Config::BONK_DAMAGE + 12 : Config::BONK_DAMAGE));
                enemy.invulnTimer = 0.45f;
                if (enemy.hp <= 0) {
                    enemy.stealStreak = 0;
                    enemy.respawnTimer = 2.0f;
                    enemy.pos = state.bases[enemy.id].spawnPos;
                    spawnFloatingText(state, enemy.pos, "BONK KO!", sf::Color(255, 85, 85), 20);
                }
            }

            spawnParticles(state, enemy.pos, sf::Color(255, 120, 65), 18, 175.f, 6.f);
            spawnFloatingText(state, enemy.pos + sf::Vector2f(0.f, -20.f),
                              mega ? "MEGA BONK!!" : "BONK!!", sf::Color(255, 210, 60), mega ? 25 : 22);
        }
    }

    if (landedHit) {
        triggerScreenShake(state, 0.16f, 6.f);
        queueSound(state, SoundId::Bonk);
    }
}

void cycleFlexSpecies(GameState& state, Player& p) {
    std::vector<CreatureSpecies> owned;
    for (const auto& c : state.creatures) {
        if (c.ownerId == p.id) {
            if (std::find(owned.begin(), owned.end(), c.species) == owned.end()) {
                owned.push_back(c.species);
            }
        }
    }
    if (owned.empty()) return;

    auto it = std::find(owned.begin(), owned.end(), p.flexSpecies);
    if (it == owned.end() || (it + 1) == owned.end()) {
        p.flexSpecies = owned.front();
    } else {
        p.flexSpecies = *(it + 1);
    }
    const CreatureDef& def = Config::getCreatureDef(p.flexSpecies);
    if (!p.isBot && p.id == state.localPlayerId) {
        pushToast(state, "Counter-Flex selected: " + std::string(def.shortName), def.primaryColor);
    }
}

void triggerFlex(GameState& state, Player& p) {
    if (p.respawnTimer > 0.f) return;
    if (p.carryingCreatureId >= 0) {
        if (!p.isBot) pushToast(state, "Cannot Flex while carrying a creature!", sf::Color(255, 175, 90));
        return;
    }
    if (p.flexCooldown > 0.f) {
        if (!p.isBot) queueSound(state, SoundId::Error);
        return;
    }

    bool ownsIt = false;
    CreatureSpecies fallback = CreatureSpecies::BananiniCriminalini;
    bool hasAny = false;
    for (const auto& c : state.creatures) {
        if (c.ownerId == p.id) {
            hasAny = true;
            fallback = c.species;
            if (c.species == p.flexSpecies) {
                ownsIt = true;
                break;
            }
        }
    }
    if (!hasAny) {
        if (!p.isBot) pushToast(state, "You need at least 1 creature to use Counter-Flex!", sf::Color(255, 110, 110));
        return;
    }
    if (!ownsIt) p.flexSpecies = fallback;

    p.flexActive = true;
    p.flexPos = p.pos + p.facing * 28.f;
    p.flexTimer = Config::FLEX_DURATION;
    float cdScale = (state.activeEvent == RandomEventType::CounterDay) ? 0.5f : 1.f;
    p.flexCooldown = Config::FLEX_COOLDOWN * cdScale;

    const CreatureDef& def = Config::getCreatureDef(p.flexSpecies);
    spawnParticles(state, p.flexPos, sf::Color(255, 130, 255), 18, 140.f, 6.f);
    spawnFloatingText(state, p.flexPos, "FLEX: " + std::string(def.shortName) + "!", sf::Color(255, 160, 255), 17);
    if (!p.isBot) queueSound(state, SoundId::Flex);
}

void updatePlayerPhysics(GameState& state, Player& p, float dt, sf::Vector2f moveInput,
                         bool dashPressed, bool flexPressed, bool doorPressed, bool bonkPressed) {
    if (p.respawnTimer > 0.f) {
        p.respawnTimer -= dt;
        if (p.respawnTimer <= 0.f) {
            p.respawnTimer = 0.f;
            p.hp = p.maxHp;
            p.invulnTimer = 1.5f;
        }
        return;
    }

    if (p.invulnTimer > 0.f) p.invulnTimer = std::max(0.f, p.invulnTimer - dt);
    if (p.getawayShieldTimer > 0.f) p.getawayShieldTimer = std::max(0.f, p.getawayShieldTimer - dt);
    if (p.dashCooldown > 0.f) p.dashCooldown = std::max(0.f, p.dashCooldown - dt);
    if (p.bonkCooldown > 0.f) p.bonkCooldown = std::max(0.f, p.bonkCooldown - dt);
    if (p.bonkAnimTimer > 0.f) p.bonkAnimTimer = std::max(0.f, p.bonkAnimTimer - dt);
    if (p.slipTimer > 0.f) p.slipTimer = std::max(0.f, p.slipTimer - dt);
    if (p.slowTimer > 0.f) p.slowTimer = std::max(0.f, p.slowTimer - dt);
    if (p.slimeTimer > 0.f) p.slimeTimer = std::max(0.f, p.slimeTimer - dt);
    if (p.speedPadTimer > 0.f) p.speedPadTimer = std::max(0.f, p.speedPadTimer - dt);
    if (p.portalCooldown > 0.f) p.portalCooldown = std::max(0.f, p.portalCooldown - dt);
    if (p.sigmaSpeedTimer > 0.f) p.sigmaSpeedTimer = std::max(0.f, p.sigmaSpeedTimer - dt);
    if (p.ghostCloakTimer > 0.f) p.ghostCloakTimer = std::max(0.f, p.ghostCloakTimer - dt);
    if (p.cashMagnetTimer > 0.f) p.cashMagnetTimer = std::max(0.f, p.cashMagnetTimer - dt);
    if (p.megaBonkTimer > 0.f) p.megaBonkTimer = std::max(0.f, p.megaBonkTimer - dt);
    if (p.ironShieldTimer > 0.f) {
        p.ironShieldTimer = std::max(0.f, p.ironShieldTimer - dt);
        if (p.ironShieldTimer <= 0.f) p.ironShieldCharges = 0;
    }
    if (p.flexCooldown > 0.f) p.flexCooldown = std::max(0.f, p.flexCooldown - dt);
    if (p.flexActive) {
        p.flexTimer -= dt;
        if (p.flexTimer <= 0.f) {
            p.flexActive = false;
            p.flexTimer = 0.f;
        }
    }

    if (p.hp < p.maxHp && (state.bases[p.id].bounds.contains(p.pos) || isPlayerInSafeZone(state, p.pos))) {
        p.hp = std::min(p.maxHp, p.hp + static_cast<int>(std::ceil(22.f * dt)));
    }

    if (dashPressed) triggerDash(state, p, moveInput);
    if (flexPressed) triggerFlex(state, p);
    if (doorPressed) tryToggleBaseDoor(state, p.id);
    if (bonkPressed) triggerBonk(state, p);

    sf::Vector2f normIn = vecNormalize(moveInput);
    if (vecLength(normIn) > 0.01f) {
        p.facing = normIn;
    }

    if (p.dashTimer > 0.f) {
        p.dashTimer -= dt;
        float carryDashScale = (p.carryingCreatureId >= 0) ? 0.72f : 1.f;
        p.vel = p.dashDir * (Config::DASH_SPEED * carryDashScale);
        // Leave crisp translucent Dash afterimages!
        if (state.dashGhosts.size() < 48) {
            state.dashGhosts.push_back({p.pos, p.color, p.radius, 0.24f, 0.24f});
        }
        if (randInt(0, 2) == 0) {
            spawnParticles(state, p.pos, p.color, 1, 40.f, 6.f);
        }
    } else if (p.slipTimer > 0.f) {
        p.slipVel += normIn * 220.f * dt;
        p.vel = p.slipVel;
    } else {
        float baseSpeed = Config::BASE_PLAYER_SPEED + Config::SPEED_UPGRADE_STEP * static_cast<float>(p.speedLevel - 1);
        float mult = getEventSpeedMultiplier(state.activeEvent);
        if (p.speedPadTimer > 0.f) mult *= 1.45f;
        if (p.sigmaSpeedTimer > 0.f) mult *= 1.40f;
        if (p.carryingCreatureId >= 0) {
            mult *= (p.getawayShieldTimer > 0.f) ? 1.05f : Config::CARRY_SPEED_MULTIPLIER;
        }
        if (p.slimeTimer > 0.f) mult *= 0.35f;
        else if (p.slowTimer > 0.f) mult *= 0.58f;

        // Check if standing on an Ice Patch (Frost Fortress) -> fun low-friction drift!
        bool onIce = false;
        for (const auto& z : state.mapZones) {
            if (z.type == MapZoneType::IcePatch && vecDist(p.pos, z.pos) <= z.radius) {
                onIce = true;
                break;
            }
        }
        sf::Vector2f targetVel = normIn * (baseSpeed * mult * (onIce ? 1.18f : 1.f));
        if (onIce) {
            p.vel += (targetVel - p.vel) * std::min(1.f, 3.2f * dt);
        } else {
            p.vel = targetVel;
        }
    }

    p.pos += p.vel * dt;
    resolvePlayerCollisions(state, p);
}

