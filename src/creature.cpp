#include "creature.h"
#include "config.h"
#include "events.h"
#include "game.h"
#include "stealing.h"

#include <algorithm>
#include <cmath>

int spawnCreatureInBase(GameState& state, int ownerId, CreatureSpecies species, Mutation mutation) {
    int slot = findFreeBaseSlot(state, ownerId);
    if (slot < 0) return -1;

    Creature c;
    c.id = state.nextCreatureId++;
    c.species = species;
    c.mutation = mutation;
    c.level = 1;
    c.ownerId = ownerId;
    c.slotIndex = slot;
    c.homePos = state.bases[ownerId].slotPositions[slot];
    c.pos = c.homePos;
    c.animPhase = randFloat(0.f, 6.28f);
    c.shootTimer = randFloat(0.2f, 0.8f);
    state.creatures.push_back(c);
    return c.id;
}

bool isCounteredBy(const CreatureDef& def, CreatureSpecies otherSpecies) {
    if (def.species == CreatureSpecies::The67God) {
        const CreatureDef& otherDef = Config::getCreatureDef(otherSpecies);
        return otherDef.is67Family;
    }
    return def.counterBy == otherSpecies;
}

static void spawnProjectileInstance(GameState& state, const Creature& c, sf::Vector2f dir, ProjectileType pType) {
    Projectile pr;
    pr.pos = c.pos + dir * 22.f;
    pr.type = pType;
    pr.ownerPlayerId = c.ownerId;
    pr.alive = true;

    float speed = 340.f;
    pr.radius = 9.f;
    pr.maxLifetime = 2.4f;
    pr.piercing = false;
    pr.isTrap = false;

    switch (pType) {
        case ProjectileType::BananaPeel:
            speed = 290.f;
            pr.radius = 11.f;
            pr.maxLifetime = 4.2f;
            pr.isTrap = true;
            break;
        case ProjectileType::IceCube:
            speed = 360.f;
            pr.radius = 10.f;
            pr.maxLifetime = 2.2f;
            break;
        case ProjectileType::ExplosiveEgg:
            speed = 310.f;
            pr.radius = 11.f;
            pr.maxLifetime = 2.0f;
            break;
        case ProjectileType::StickySlime:
            speed = 330.f;
            pr.radius = 12.f;
            pr.maxLifetime = 2.5f;
            break;
        case ProjectileType::EspressoShot:
            speed = 460.f;
            pr.radius = 8.f;
            pr.maxLifetime = 1.8f;
            break;
        case ProjectileType::WaterJet:
            speed = 480.f;
            pr.radius = 7.f;
            pr.maxLifetime = 1.6f;
            break;
        case ProjectileType::Giant67:
            speed = 270.f;
            pr.radius = 22.f;
            pr.maxLifetime = 3.0f;
            pr.piercing = true;
            break;
        case ProjectileType::Rain67:
            speed = 240.f;
            pr.radius = 18.f;
            pr.maxLifetime = 4.0f;
            pr.piercing = true;
            break;
        case ProjectileType::BouncingSneaker:
            speed = 385.f;
            pr.radius = 11.f;
            pr.maxLifetime = 3.2f;
            pr.bouncesLeft = 2;
            break;
        case ProjectileType::MiniBomb:
            speed = 370.f;
            pr.radius = 12.f;
            pr.maxLifetime = 1.65f;
            break;
        case ProjectileType::SonicWave:
            speed = 0.f;
            pr.pos = c.pos;
            pr.radius = 22.f;
            pr.maxLifetime = 0.55f;
            pr.piercing = true;
            break;
    }

    pr.vel = dir * speed;
    pr.lifetime = pr.maxLifetime;
    state.projectiles.push_back(pr);
}

void fireCreatureProjectile(GameState& state, Creature& c, sf::Vector2f targetPos) {
    const CreatureDef& def = Config::getCreatureDef(c.species);
    sf::Vector2f dir = vecNormalize(targetPos - c.pos);
    if (vecLength(dir) < 0.01f) dir = {1.f, 0.f};

    spawnProjectileInstance(state, c, dir, def.projectile);
    c.recoilTimer = 0.16f;

    if (def.projectile == ProjectileType::WaterJet) {
        c.burstRemaining = 2;
        c.burstTimer = 0.11f;
    }

    // Only play sound if close to a human player to prevent audio spam
    for (const auto& p : state.players) {
        if (!p.isBot && vecDist(p.pos, c.pos) < 520.f) {
            queueSound(state, SoundId::Shoot);
            break;
        }
    }
}

void updateCreatures(GameState& state, float dt) {
    float counterRangeMult = getEventCounterRangeMultiplier(state.activeEvent);
    float fireRateMult = getEventFireRateMultiplier(state.activeEvent);

    for (auto& c : state.creatures) {
        c.animPhase += dt * (c.distractedTimer > 0.f ? 12.f : 4.2f);
        if (c.recoilTimer > 0.f) c.recoilTimer = std::max(0.f, c.recoilTimer - dt);

        // If carried, follow carrier
        if (c.isBeingCarried) {
            if (c.carrierPlayerId >= 0 && c.carrierPlayerId < static_cast<int>(state.players.size())) {
                c.pos = state.players[c.carrierPlayerId].pos + sf::Vector2f(0.f, -28.f);
            }
            continue;
        }

        // Smoothly stay on home slot
        sf::Vector2f toHome = c.homePos - c.pos;
        if (vecLength(toHome) > 2.f) {
            c.pos += vecNormalize(toHome) * std::min(vecLength(toHome), 360.f * dt);
        } else {
            c.pos = c.homePos;
        }

        const CreatureDef& def = Config::getCreatureDef(c.species);

        // 1. Check Counter-Brainrot triggers (Flex hologram OR enemy carrying counter creature)
        bool triggeredCounter = false;
        int flexTriggerPlayerId = -1;
        float flexRange = Config::FLEX_RADIUS * counterRangeMult;
        for (const auto& p : state.players) {
            if (p.id == c.ownerId) continue;

            if (p.flexActive && vecDist(c.pos, p.flexPos) <= flexRange) {
                if (isCounteredBy(def, p.flexSpecies)) {
                    triggeredCounter = true;
                    flexTriggerPlayerId = p.id;
                    break;
                }
            }
            if (p.carryingCreatureId >= 0 && vecDist(c.pos, p.pos) <= def.detectRange * counterRangeMult) {
                const Creature* carried = findCreatureByIdConst(state, p.carryingCreatureId);
                if (carried && isCounteredBy(def, carried->species)) {
                    triggeredCounter = true;
                    break;
                }
            }
        }

        if (triggeredCounter) {
            bool newlyDistracted = (c.distractedTimer <= 0.f);
            c.distractedTimer = 1.2f;
            if (newlyDistracted) {
                const char* msg = (c.species == CreatureSpecies::The67God) ? "DANCING!!" : "DISTRACTED!";
                spawnFloatingText(state, c.pos + sf::Vector2f(0.f, -26.f), msg, sf::Color(255, 140, 255), 16);
                spawnParticles(state, c.pos, sf::Color(255, 130, 240), 10, 90.f, 5.f);
                if (flexTriggerPlayerId >= 0) {
                    checkContractCompletion(state, flexTriggerPlayerId, ContractType::UseCounterFlex);
                }
            }
        } else if (c.distractedTimer > 0.f) {
            c.distractedTimer = std::max(0.f, c.distractedTimer - dt);
        }

        if (c.distractedTimer > 0.f) {
            c.burstRemaining = 0;
            continue;
        }

        // 2. Find nearest enemy thief in detection range (Ghost Cloak hides you until you start stealing!)
        int targetPlayerId = -1;
        float bestDist = std::min(def.detectRange, 185.f);
        bool beingStolenRightNow = false;

        for (const auto& p : state.players) {
            if (p.id == c.ownerId || p.respawnTimer > 0.f) continue;
            if (isPlayerInSafeZone(state, p.pos)) continue;

            float d = vecDist(c.pos, p.pos);
            if (p.stealingCreatureId == c.id) {
                targetPlayerId = p.id;
                beingStolenRightNow = true;
                break;
            }
            if (p.ghostCloakTimer > 0.f) continue; // Ghost Cloak stealth!
            if (d < bestDist) {
                bool inBase = state.bases[c.ownerId].bounds.contains(p.pos);
                if (inBase && d < 175.f) {
                    bestDist = d;
                    targetPlayerId = p.id;
                }
            }
        }

        if (targetPlayerId < 0) {
            c.burstRemaining = 0;
            continue;
        }

        sf::Vector2f targetPos = state.players[targetPlayerId].pos;

        // Handle Sharkanini rapid water burst
        if (c.burstRemaining > 0) {
            c.burstTimer -= dt;
            if (c.burstTimer <= 0.f) {
                sf::Vector2f dir = vecNormalize(targetPos - c.pos);
                // Slight spread for silly chaos
                float spread = randFloat(-0.12f, 0.12f);
                float ca = std::cos(spread);
                float sa = std::sin(spread);
                sf::Vector2f sDir(dir.x * ca - dir.y * sa, dir.x * sa + dir.y * ca);
                spawnProjectileInstance(state, c, sDir, def.projectile);
                c.burstRemaining--;
                c.burstTimer = 0.11f;
            }
        }

        float levelFireBonus = 1.f + 0.12f * static_cast<float>(c.level - 1);
        float stealPanicMult = beingStolenRightNow ? 1.25f : 0.78f;
        c.shootTimer -= dt * fireRateMult * levelFireBonus * stealPanicMult;
        if (c.shootTimer <= 0.f) {
            fireCreatureProjectile(state, c, targetPos);
            c.shootTimer = def.fireInterval;
        }
    }
}

static void explodeEgg(GameState& state, const Projectile& pr) {
    spawnParticles(state, pr.pos, sf::Color(255, 165, 45), 22, 190.f, 7.f);
    spawnParticles(state, pr.pos, sf::Color(255, 240, 180), 10, 120.f, 5.f);
    triggerScreenShake(state, 0.18f, 6.f);

    for (auto& p : state.players) {
        if (p.id == pr.ownerPlayerId || p.respawnTimer > 0.f) continue;
        if (isPlayerInSafeZone(state, p.pos)) continue;

        float d = vecDist(p.pos, pr.pos);
        if (d < 82.f) {
            sf::Vector2f push = vecNormalize(p.pos - pr.pos);
            if (vecLength(push) < 0.01f) push = {1.f, 0.f};
            p.pos += push * 42.f;
            if (p.invulnTimer <= 0.f) {
                p.hp = std::max(0, p.hp - 22);
                p.invulnTimer = 0.45f;
                if (p.carryingCreatureId >= 0) {
                    p.carryHitsTaken++;
                    if (p.carryHitsTaken >= Config::MAX_CARRY_HITS) {
                        dropCarriedCreature(state, p, true);
                    }
                }
            }
            spawnFloatingText(state, p.pos, "BOOM!", sf::Color(255, 140, 40), 20);
        }
    }

    for (const auto& p : state.players) {
        if (!p.isBot && vecDist(p.pos, pr.pos) < 600.f) {
            queueSound(state, SoundId::Explosion);
            break;
        }
    }
}

void updateProjectiles(GameState& state, float dt) {
    for (auto& pr : state.projectiles) {
        if (!pr.alive) continue;

        pr.lifetime -= dt;
        if (pr.lifetime <= 0.f) {
            if (pr.type == ProjectileType::ExplosiveEgg || pr.type == ProjectileType::MiniBomb) {
                explodeEgg(state, pr);
            }
            pr.alive = false;
            continue;
        }

        // Tung Tung Sahur 360-degree expanding drum shockwave!
        if (pr.type == ProjectileType::SonicWave) {
            pr.radius += 225.f * dt;
        }

        // Banana peel slows down to sit on the ground as a slippery trap!
        if (pr.isTrap) {
            pr.vel *= std::max(0.f, 1.f - 2.6f * dt);
        }

        sf::Vector2f prevPos = pr.pos;
        pr.pos += pr.vel * dt;

        // World boundary check (with bounce for BouncingSneaker!)
        if (pr.pos.x < 6.f || pr.pos.x > state.worldWidth - 6.f ||
            pr.pos.y < 6.f || pr.pos.y > state.worldHeight - 6.f) {
            if (pr.bouncesLeft > 0) {
                if (pr.pos.x < 6.f || pr.pos.x > state.worldWidth - 6.f) pr.vel.x = -pr.vel.x;
                if (pr.pos.y < 6.f || pr.pos.y > state.worldHeight - 6.f) pr.vel.y = -pr.vel.y;
                pr.pos = prevPos;
                pr.bouncesLeft--;
            } else {
                pr.alive = false;
                continue;
            }
        }

        // Safe zone blocks projectiles
        if (pr.type != ProjectileType::Rain67 && pr.type != ProjectileType::SonicWave && state.marketZone.contains(pr.pos)) {
            pr.alive = false;
            spawnParticles(state, pr.pos, sf::Color(150, 230, 255), 5, 70.f, 4.f);
            continue;
        }

        // Obstacle collision (non-piercing; BouncingSneaker ricochets!)
        if (!pr.piercing) {
            bool hitWall = false;
            sf::FloatRect hitRect;
            for (const auto& obs : state.obstacles) {
                if (obs.contains(pr.pos)) {
                    hitWall = true;
                    hitRect = obs;
                    break;
                }
            }
            if (hitWall) {
                if (pr.bouncesLeft > 0) {
                    bool hitFromSide = (prevPos.x < hitRect.left || prevPos.x > hitRect.left + hitRect.width);
                    if (hitFromSide) pr.vel.x = -pr.vel.x;
                    else pr.vel.y = -pr.vel.y;
                    pr.pos = prevPos;
                    pr.bouncesLeft--;
                    spawnParticles(state, pr.pos, sf::Color(90, 215, 255), 6, 95.f, 4.f);
                } else {
                    if (pr.type == ProjectileType::ExplosiveEgg || pr.type == ProjectileType::MiniBomb) {
                        explodeEgg(state, pr);
                    } else {
                        spawnParticles(state, pr.pos, sf::Color(220, 220, 220), 5, 70.f, 4.f);
                    }
                    pr.alive = false;
                    continue;
                }
            }
        }

        // Player collision
        for (auto& p : state.players) {
            if (p.id == pr.ownerPlayerId || p.respawnTimer > 0.f) continue;
            if (isPlayerInSafeZone(state, p.pos)) continue;
            if (p.getawayShieldTimer > 0.f) continue;

            float hitDist = p.radius + pr.radius;
            if (vecDistSq(p.pos, pr.pos) <= hitDist * hitDist) {
                // Iron Shield absorbs hits!
                if (p.ironShieldCharges > 0) {
                    p.ironShieldCharges--;
                    p.invulnTimer = 0.4f;
                    spawnParticles(state, p.pos, sf::Color(95, 225, 255), 16, 150.f, 6.f);
                    spawnFloatingText(state, p.pos, "SHIELD BLOCKED!", sf::Color(115, 235, 255), 17);
                    if (!p.isBot) queueSound(state, SoundId::DoorLock);
                    if (pr.type != ProjectileType::SonicWave) pr.alive = false;
                    break;
                }

                if (pr.type == ProjectileType::ExplosiveEgg || pr.type == ProjectileType::MiniBomb) {
                    explodeEgg(state, pr);
                    pr.alive = false;
                    break;
                }

                sf::Vector2f impactDir = vecNormalize(pr.vel);
                if (vecLength(impactDir) < 0.01f) impactDir = vecNormalize(p.pos - pr.pos);

                int dmg = 12;
                switch (pr.type) {
                    case ProjectileType::BananaPeel:
                        p.slipTimer = 1.5f;
                        p.slipVel = (vecLength(p.vel) > 20.f ? vecNormalize(p.vel) : impactDir) * 340.f;
                        dmg = 8;
                        spawnFloatingText(state, p.pos, "SLIPPED!", sf::Color(255, 235, 70), 17);
                        spawnParticles(state, pr.pos, sf::Color(255, 225, 65), 10, 110.f);
                        break;
                    case ProjectileType::IceCube:
                        p.slowTimer = 2.1f;
                        dmg = 12;
                        spawnFloatingText(state, p.pos, "FROZEN!", sf::Color(140, 225, 255), 17);
                        spawnParticles(state, pr.pos, sf::Color(160, 235, 255), 10, 110.f);
                        break;
                    case ProjectileType::StickySlime:
                        p.slimeTimer = 1.8f;
                        dmg = 10;
                        spawnFloatingText(state, p.pos, "SLIMED!", sf::Color(110, 255, 130), 17);
                        spawnParticles(state, pr.pos, sf::Color(100, 240, 120), 12, 100.f);
                        break;
                    case ProjectileType::EspressoShot:
                        p.dashCooldown = std::max(p.dashCooldown, 2.5f);
                        dmg = 14;
                        spawnFloatingText(state, p.pos, "CAFFEINE HIT!", sf::Color(210, 150, 95), 16);
                        spawnParticles(state, pr.pos, sf::Color(165, 105, 55), 10, 120.f);
                        break;
                    case ProjectileType::WaterJet:
                        p.pos += impactDir * 14.f;
                        dmg = 7;
                        spawnParticles(state, pr.pos, sf::Color(70, 180, 255), 8, 120.f);
                        break;
                    case ProjectileType::BouncingSneaker:
                        p.pos += impactDir * 24.f;
                        dmg = 14;
                        spawnFloatingText(state, p.pos, "TRALALERO KICK!", sf::Color(80, 210, 255), 17);
                        spawnParticles(state, pr.pos, sf::Color(80, 210, 255), 10, 125.f);
                        break;
                    case ProjectileType::SonicWave:
                        p.pos += vecNormalize(p.pos - pr.pos) * 58.f;
                        dmg = 18;
                        triggerScreenShake(state, 0.16f, 6.f);
                        spawnFloatingText(state, p.pos, "TUNG TUNG!!", sf::Color(255, 210, 110), 21);
                        spawnParticles(state, p.pos, sf::Color(255, 215, 120), 14, 155.f, 6.f);
                        break;
                    case ProjectileType::Giant67:
                    case ProjectileType::Rain67:
                        p.pos += impactDir * 52.f;
                        dmg = 24;
                        triggerScreenShake(state, 0.2f, 7.f);
                        spawnFloatingText(state, p.pos, "67 BONK!!", sf::Color(255, 195, 45), 22);
                        spawnParticles(state, pr.pos, sf::Color(255, 200, 50), 18, 170.f, 7.f);
                        break;
                    default:
                        break;
                }

                if (p.invulnTimer <= 0.f) {
                    p.hp = std::max(0, p.hp - dmg);
                    p.invulnTimer = 0.35f;
                    if (!p.isBot) queueSound(state, SoundId::Hit);

                    if (p.carryingCreatureId >= 0) {
                        p.carryHitsTaken++;
                        if (p.carryHitsTaken >= Config::MAX_CARRY_HITS) {
                            dropCarriedCreature(state, p, true);
                        } else {
                            spawnFloatingText(state, p.pos + sf::Vector2f(0.f, -24.f),
                                              std::to_string(Config::MAX_CARRY_HITS - p.carryHitsTaken) + " HIT(S) = DROP!",
                                              sf::Color(255, 100, 100), 15);
                        }
                    }

                    if (p.hp <= 0) {
                        if (p.carryingCreatureId >= 0) {
                            dropCarriedCreature(state, p, true);
                        }
                        p.stealingCreatureId = -1;
                        p.stealProgress = 0.f;
                        p.stealStreak = 0;
                        p.respawnTimer = 2.2f;
                        p.pos = state.bases[p.id].spawnPos;
                        spawnFloatingText(state, p.pos, "KO! Respawning...", sf::Color(255, 90, 90), 18);
                    }
                }

                if (pr.type != ProjectileType::SonicWave) {
                    pr.alive = false;
                    break;
                }
            }
        }
    }

    state.projectiles.erase(
        std::remove_if(state.projectiles.begin(), state.projectiles.end(),
                       [](const Projectile& pr) { return !pr.alive; }),
        state.projectiles.end());
}
