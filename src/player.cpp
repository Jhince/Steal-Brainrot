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
    p.pos.x = std::clamp(p.pos.x, p.radius + 4.f, Config::WORLD_WIDTH - p.radius - 4.f);
    p.pos.y = std::clamp(p.pos.y, p.radius + 4.f, Config::WORLD_HEIGHT - p.radius - 4.f);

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
    p.dashCooldown = std::max(0.9f, Config::BASE_DASH_COOLDOWN - Config::DASH_COOLDOWN_STEP * static_cast<float>(p.dashLevel - 1));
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

    bool landedHit = false;
    for (auto& enemy : state.players) {
        if (enemy.id == p.id || enemy.respawnTimer > 0.f) continue;
        if (isPlayerInSafeZone(state, enemy.pos)) continue;

        float d = vecDist(hitCenter, enemy.pos);
        if (d <= Config::BONK_RANGE) {
            landedHit = true;
            sf::Vector2f push = vecNormalize(enemy.pos - p.pos);
            if (vecLength(push) < 0.01f) push = p.facing;
            enemy.pos += push * 54.f;
            resolvePlayerCollisions(state, enemy);

            // Cancel stealing progress!
            enemy.stealingCreatureId = -1;
            enemy.stealProgress = 0.f;

            // Immediately knock any carried creature right out of the thief's hands!
            if (enemy.carryingCreatureId >= 0) {
                dropCarriedCreature(state, enemy, true);
                pushToast(state, p.name + " BONKED " + enemy.name + " and recovered the creature!", sf::Color(115, 255, 160));
            }

            if (enemy.invulnTimer <= 0.f) {
                enemy.hp = std::max(0, enemy.hp - Config::BONK_DAMAGE);
                enemy.invulnTimer = 0.45f;
                if (enemy.hp <= 0) {
                    enemy.respawnTimer = 2.0f;
                    enemy.pos = state.bases[enemy.id].spawnPos;
                    spawnFloatingText(state, enemy.pos, "BONK KO!", sf::Color(255, 85, 85), 20);
                }
            }

            spawnParticles(state, enemy.pos, sf::Color(255, 120, 65), 18, 175.f, 6.f);
            spawnFloatingText(state, enemy.pos + sf::Vector2f(0.f, -20.f), "BONK!!", sf::Color(255, 210, 60), 22);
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
        if (randInt(0, 2) == 0) {
            spawnParticles(state, p.pos, p.color, 1, 40.f, 6.f);
        }
    } else if (p.slipTimer > 0.f) {
        p.slipVel += normIn * 220.f * dt;
        p.vel = p.slipVel;
    } else {
        float baseSpeed = Config::BASE_PLAYER_SPEED + Config::SPEED_UPGRADE_STEP * static_cast<float>(p.speedLevel - 1);
        float mult = getEventSpeedMultiplier(state.activeEvent);
        if (p.carryingCreatureId >= 0) {
            // Brief adrenaline burst during Getaway Shield, then standard carry weight
            mult *= (p.getawayShieldTimer > 0.f) ? 1.05f : Config::CARRY_SPEED_MULTIPLIER;
        }
        if (p.slimeTimer > 0.f) mult *= 0.35f;
        else if (p.slowTimer > 0.f) mult *= 0.58f;
        p.vel = normIn * (baseSpeed * mult);
    }

    p.pos += p.vel * dt;
    resolvePlayerCollisions(state, p);
}

static sf::Vector2f getBaseDoorEntryOutside(const Base& b) {
    bool isTop = (b.ownerId == 0 || b.ownerId == 1);
    float cx = b.doorRect.left + b.doorRect.width * 0.5f;
    float cy = isTop ? (b.doorRect.top + b.doorRect.height + 42.f) : (b.doorRect.top - 42.f);
    return {cx, cy};
}

static sf::Vector2f getBaseDoorEntryInside(const Base& b) {
    bool isTop = (b.ownerId == 0 || b.ownerId == 1);
    float cx = b.doorRect.left + b.doorRect.width * 0.5f;
    float cy = isTop ? (b.doorRect.top - 48.f) : (b.doorRect.top + b.doorRect.height + 48.f);
    return {cx, cy};
}

static sf::Vector2f computeSmartMoveDir(const GameState& state, const Player& bot, sf::Vector2f goal) {
    sf::Vector2f desired = vecNormalize(goal - bot.pos);
    bool passingThroughDoor = false;

    for (const auto& b : state.bases) {
        // Use a slightly inset inner-floor rect so standing in the doorway counts cleanly
        sf::FloatRect innerBounds(b.bounds.left + 16.f, b.bounds.top + 16.f,
                                  b.bounds.width - 32.f, b.bounds.height - 32.f);
        bool botIn = innerBounds.contains(bot.pos);
        bool goalIn = b.bounds.contains(goal);

        bool isTop = (b.ownerId == 0 || b.ownerId == 1);
        float doorMinX = b.doorRect.left + 22.f;
        float doorMaxX = b.doorRect.left + b.doorRect.width - 22.f;
        bool alignedWithDoorX = (bot.pos.x >= doorMinX && bot.pos.x <= doorMaxX);
        sf::Vector2f outPt = getBaseDoorEntryOutside(b);
        sf::Vector2f inPt = getBaseDoorEntryInside(b);

        if (botIn && !goalIn) {
            // Leaving base: align inside doorway first, then walk straight out
            if (alignedWithDoorX) {
                desired = vecNormalize(outPt - bot.pos);
                passingThroughDoor = true;
            } else {
                desired = vecNormalize(inPt - bot.pos);
            }
            break;
        } else if (!botIn && goalIn) {
            // Entering base: once horizontally aligned with the open doorway on the door's side,
            // walk straight through into the base without ever flipping back to outPt!
            bool onDoorSide = isTop ? (bot.pos.y >= b.doorRect.top - 12.f)
                                    : (bot.pos.y <= b.doorRect.top + b.doorRect.height + 12.f);
            if (alignedWithDoorX && onDoorSide && vecDist(bot.pos, inPt) < 170.f) {
                desired = vecNormalize(inPt - bot.pos);
                passingThroughDoor = true;
            } else {
                desired = vecNormalize(outPt - bot.pos);
            }
            break;
        }
    }

    // Obstacle feeler avoidance (disabled while lined up cleanly through a doorway corridor!)
    if (!passingThroughDoor) {
        sf::Vector2f probe = bot.pos + desired * 36.f;
        for (const auto& obs : state.obstacles) {
            sf::FloatRect padded(obs.left - 16.f, obs.top - 16.f, obs.width + 32.f, obs.height + 32.f);
            if (padded.contains(probe)) {
                sf::Vector2f obsCenter(obs.left + obs.width * 0.5f, obs.top + obs.height * 0.5f);
                sf::Vector2f away = vecNormalize(bot.pos - obsCenter);
                sf::Vector2f perp1(-desired.y, desired.x);
                sf::Vector2f perp2(desired.y, -desired.x);
                float d1 = perp1.x * away.x + perp1.y * away.y;
                sf::Vector2f steer = (d1 >= 0.f) ? perp1 : perp2;
                desired = vecNormalize(desired * 0.35f + steer * 0.95f);
                break;
            }
        }
    }

    return desired;
}

void updateBotAI(GameState& state, Player& bot, float dt, sf::Vector2f& outMove,
                 bool& outSteal, bool& outDash, bool& outFlex, bool& outDoor, bool& outBonk) {
    outMove = {0.f, 0.f};
    outSteal = false;
    outDash = false;
    outFlex = false;
    outDoor = false;
    outBonk = false;

    if (bot.respawnTimer > 0.f) return;

    Base& ownBase = state.bases[bot.id];

    // Anti-stuck detector: if bot wants to move but barely shifted for 0.65s, sidestep!
    if (bot.botUnstickTimer > 0.f) {
        bot.botUnstickTimer -= dt;
        outMove = bot.botUnstickDir;
        return;
    }

    // Lock own door if alarm rings while bot is near base
    if (ownBase.alarmTimer > 0.f && !ownBase.doorLocked && ownBase.doorCooldown <= 0.f &&
        vecDist(bot.pos, ownBase.spawnPos) < 260.f) {
        outDoor = true;
    }

    // ACTIVE DEFENSE: If someone is carrying one of THIS bot's creatures, CHASE & BONK them!
    int thiefId = -1;
    if (bot.carryingCreatureId < 0) {
        for (const auto& other : state.players) {
            if (other.id == bot.id || other.carryingCreatureId < 0) continue;
            const Creature* carried = findCreatureByIdConst(state, other.carryingCreatureId);
            if (carried && carried->ownerId == bot.id) {
                thiefId = other.id;
                break;
            }
        }
    }
    if (thiefId >= 0) {
        const Player& thief = state.players[thiefId];
        float d = vecDist(bot.pos, thief.pos);
        outMove = computeSmartMoveDir(state, bot, thief.pos);
        if (d < Config::BONK_RANGE - 6.f && bot.bonkCooldown <= 0.f) {
            outBonk = true;
        } else if (d > 140.f && bot.dashCooldown <= 0.f) {
            outDash = true;
        }
        return;
    }

    // Also opportunistically bonk any intruder inside bot's own base!
    if (bot.carryingCreatureId < 0 && bot.bonkCooldown <= 0.f && ownBase.bounds.contains(bot.pos)) {
        for (const auto& other : state.players) {
            if (other.id != bot.id && ownBase.bounds.contains(other.pos) && vecDist(bot.pos, other.pos) < Config::BONK_RANGE) {
                outMove = vecNormalize(other.pos - bot.pos);
                outBonk = true;
                return;
            }
        }
    }

    // Incoming projectile dodge
    for (const auto& pr : state.projectiles) {
        if (pr.ownerPlayerId == bot.id) continue;
        float d = vecDist(pr.pos, bot.pos);
        if (d < 95.f) {
            sf::Vector2f toBot = bot.pos - pr.pos;
            float dot = toBot.x * pr.vel.x + toBot.y * pr.vel.y;
            if (dot > 0.f) {
                sf::Vector2f perp(-pr.vel.y, pr.vel.x);
                bot.botDodgeDir = vecNormalize(perp);
                bot.botDodgeTimer = 0.25f;
                if (bot.dashCooldown <= 0.f && d < 65.f) {
                    outDash = true;
                }
                break;
            }
        }
    }

    // 1. Carrying a stolen creature -> sprint home!
    if (bot.carryingCreatureId >= 0) {
        outMove = computeSmartMoveDir(state, bot, ownBase.spawnPos);
        if (bot.dashCooldown <= 0.f && vecDist(bot.pos, ownBase.spawnPos) > 220.f) {
            outDash = true;
        }
    } else {
        // 2. Strategic decision timer
        bot.botDecisionTimer -= dt;
        if (bot.botDecisionTimer <= 0.f) {
            bot.botDecisionTimer = randFloat(1.1f, 2.2f);
            bool hasFreeSlot = (findFreeBaseSlot(state, bot.id) >= 0);

            if (ownBase.storedMoney >= 130.f) {
                bot.botState = 0; // Collect vault
            } else if (hasFreeSlot && bot.money >= 160.0 && randInt(0, 100) < 58) {
                bot.botState = 1; // Market
            } else if (bot.money >= 300.0 && (!hasFreeSlot || randInt(0, 100) < 35)) {
                bot.botState = 4; // Upgrade
            } else if (hasFreeSlot) {
                bot.botState = 2; // Steal
                int bestId = -1;
                double bestScore = -1.0;
                for (const auto& c : state.creatures) {
                    if (c.ownerId == bot.id || c.isBeingCarried) continue;
                    double val = getCreatureMarketValue(c) + randFloat(0.f, 180.f);
                    if (val > bestScore) {
                        bestScore = val;
                        bestId = c.id;
                    }
                }
                bot.botTargetCreatureId = bestId;
            } else {
                // Full slots & can't afford new slot yet -> sell weakest if rich enough to buy better
                if (bot.money >= 400.0) {
                    sellWeakestOwnedCreature(state, bot.id);
                }
                bot.botState = 0;
            }
        }

        if (bot.botState == 0) {
            outMove = computeSmartMoveDir(state, bot, ownBase.vaultPos);
            if (vecDist(bot.pos, ownBase.vaultPos) < 42.f) bot.botDecisionTimer = 0.1f;
        } else if (bot.botState == 1) {
            sf::Vector2f marketCenter(state.marketZone.left + state.marketZone.width * 0.5f,
                                      state.marketZone.top + state.marketZone.height * 0.5f);
            outMove = computeSmartMoveDir(state, bot, marketCenter);
            if (state.marketZone.contains(bot.pos)) {
                int bestIdx = -1;
                int bestPrice = -1;
                for (size_t idx = 0; idx < state.marketOffers.size(); ++idx) {
                    const auto& off = state.marketOffers[idx];
                    if (!off.sold && off.price <= static_cast<int>(bot.money) && off.price > bestPrice) {
                        bestPrice = off.price;
                        bestIdx = static_cast<int>(idx);
                    }
                }
                if (bestIdx >= 0) buyMarketOffer(state, bot.id, bestIdx);
                bot.botState = 2;
                bot.botDecisionTimer = 0.2f;
            }
        } else if (bot.botState == 4) {
            outMove = computeSmartMoveDir(state, bot, ownBase.upgradePos);
            if (vecDist(bot.pos, ownBase.upgradePos) < 55.f) {
                if (findFreeBaseSlot(state, bot.id) < 0) upgradeBaseSlots(state, bot.id);
                else if (bot.speedLevel < 4 && randInt(0, 1) == 0) upgradePlayerSpeed(state, bot.id);
                else if (ownBase.securityLevel < 4 && randInt(0, 1) == 0) upgradeBaseSecurity(state, bot.id);
                else upgradeCreatureLevel(state, bot.id, -1);
                bot.botState = 2;
                bot.botDecisionTimer = 0.2f;
            }
        } else if (bot.botState == 2) {
            Creature* target = findCreatureById(state, bot.botTargetCreatureId);
            if (!target || target->ownerId == bot.id || target->isBeingCarried) {
                bot.botDecisionTimer = 0.05f;
                return;
            }

            Base& enemyBase = state.bases[target->ownerId];
            sf::Vector2f doorCenter(enemyBase.doorRect.left + enemyBase.doorRect.width * 0.5f,
                                    enemyBase.doorRect.top + enemyBase.doorRect.height * 0.5f);
            if (enemyBase.doorLocked && vecDist(bot.pos, doorCenter) < 85.f) {
                outSteal = true;
                return;
            }

            float d = vecDist(bot.pos, target->pos);
            if (d < Config::STEAL_RANGE - 6.f) {
                outSteal = true;
                if (bot.flexCooldown <= 0.f) {
                    const CreatureDef& tDef = Config::getCreatureDef(target->species);
                    for (const auto& owned : state.creatures) {
                        if (owned.ownerId == bot.id && isCounteredBy(tDef, owned.species)) {
                            bot.flexSpecies = owned.species;
                            outFlex = true;
                            break;
                        }
                    }
                }
                if (bot.botDodgeTimer > 0.f) outMove = bot.botDodgeDir;
            } else {
                outMove = computeSmartMoveDir(state, bot, target->pos);
            }
        }
    }

    if (bot.botDodgeTimer > 0.f) {
        bot.botDodgeTimer -= dt;
        outMove = vecNormalize(outMove * 0.45f + bot.botDodgeDir * 0.9f);
    }

    // Update stuck detection only when trying to move (not standing still stealing)
    if (!outSteal && vecLength(outMove) > 0.2f) {
        if (vecDist(bot.pos, bot.botLastPos) < 12.f) {
            bot.botStuckTimer += dt;
            if (bot.botStuckTimer > 0.65f) {
                bot.botStuckTimer = 0.f;
                bot.botUnstickTimer = 0.45f;
                float ang = randFloat(0.f, 6.283185f);
                bot.botUnstickDir = {std::cos(ang), std::sin(ang)};
            }
        } else {
            bot.botStuckTimer = 0.f;
            bot.botLastPos = bot.pos;
        }
    } else {
        bot.botStuckTimer = 0.f;
        bot.botLastPos = bot.pos;
    }
}
