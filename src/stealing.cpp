#include "stealing.h"
#include "config.h"
#include "game.h"

#include <algorithm>

void tryToggleBaseDoor(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.bases.size())) return;
    Player& p = state.players[playerId];
    Base& b = state.bases[playerId];

    // Must be near own base
    sf::FloatRect expanded = b.bounds;
    expanded.left -= 80.f;
    expanded.top -= 80.f;
    expanded.width += 160.f;
    expanded.height += 160.f;
    if (!expanded.contains(p.pos)) {
        if (!p.isBot) {
            pushToast(state, "Return closer to your base to lock Security Door!", sf::Color(255, 190, 90));
        }
        return;
    }

    if (b.doorLocked) {
        b.doorLocked = false;
        b.doorLockTimer = 0.f;
        if (!p.isBot) pushToast(state, "Security Door unlocked.", sf::Color(180, 220, 255));
        return;
    }

    if (b.doorCooldown > 0.f) {
        if (!p.isBot) {
            pushToast(state, "Security Door cooling down (" + std::to_string(static_cast<int>(b.doorCooldown) + 1) + "s)!", sf::Color(255, 130, 110));
            queueSound(state, SoundId::Error);
        }
        return;
    }

    b.doorLocked = true;
    b.doorLockTimer = Config::DOOR_LOCK_DURATION + static_cast<float>(b.securityLevel - 1) * 2.f;
    b.doorCooldown = Config::DOOR_LOCK_COOLDOWN;
    spawnFloatingText(state, {b.doorRect.left + b.doorRect.width * 0.5f, b.doorRect.top},
                      "DOOR LOCKED!", sf::Color(110, 210, 255), 18);
    if (!p.isBot) queueSound(state, SoundId::DoorLock);
}

void dropCarriedCreature(GameState& state, Player& carrier, bool knockedByHit) {
    if (carrier.carryingCreatureId < 0) return;

    Creature* c = findCreatureById(state, carrier.carryingCreatureId);
    if (c) {
        c->isBeingCarried = false;
        c->carrierPlayerId = -1;
        // Creature zips back to its original owner's base slot
        const CreatureDef& def = Config::getCreatureDef(c->species);
        spawnParticles(state, carrier.pos, sf::Color(255, 100, 100), 18, 150.f, 6.f);
        spawnFloatingText(state, carrier.pos,
                          knockedByHit ? "KNOCKED OUT! Returned!" : "DROPPED!",
                          sf::Color(255, 115, 115), 19);
        if (!carrier.isBot) {
            pushToast(state, std::string(def.shortName) + " was knocked out of your hands!", sf::Color(255, 110, 110));
        }
    }
    carrier.carryingCreatureId = -1;
    carrier.carryHitsTaken = 0;
}

void updateStealing(GameState& state, float dt, const std::vector<bool>& stealHeld) {
    for (size_t i = 0; i < state.players.size(); ++i) {
        Player& p = state.players[i];
        bool holdingE = (i < stealHeld.size()) && stealHeld[i];

        if (p.respawnTimer > 0.f) {
            p.stealingCreatureId = -1;
            p.stealProgress = 0.f;
            p.hackingBaseId = -1;
            p.hackProgress = 0.f;
            continue;
        }

        // 1. If already carrying a stolen creature -> check if reached own base to deposit!
        if (p.carryingCreatureId >= 0) {
            Base& ownBase = state.bases[p.id];
            if (ownBase.bounds.contains(p.pos)) {
                int freeSlot = findFreeBaseSlot(state, p.id);
                Creature* c = findCreatureById(state, p.carryingCreatureId);
                if (c && freeSlot >= 0) {
                    int prevOwner = c->ownerId;
                    if (prevOwner >= 0 && prevOwner < static_cast<int>(state.players.size())) {
                        state.players[prevOwner].timesStolenFrom++;
                    }
                    c->ownerId = p.id;
                    c->slotIndex = freeSlot;
                    c->homePos = ownBase.slotPositions[freeSlot];
                    c->pos = c->homePos;
                    c->isBeingCarried = false;
                    c->carrierPlayerId = -1;
                    c->distractedTimer = 0.f;

                    p.carryingCreatureId = -1;
                    p.carryHitsTaken = 0;
                    p.stealsCompleted++;
                    p.stealStreak++;

                    if (p.stealStreak >= 2) {
                        int streakBonus = p.stealStreak * 75;
                        p.money += streakBonus;
                        p.totalEarned += streakBonus;
                        spawnFloatingText(state, p.pos + sf::Vector2f(0.f, -30.f),
                                          "STREAK x" + std::to_string(p.stealStreak) + "! +$" + std::to_string(streakBonus),
                                          sf::Color(255, 165, 55), 20);
                    }

                    claimBountyIfTarget(state, p.id, prevOwner);
                    checkContractCompletion(state, p.id, ContractType::StealCreature);

                    const CreatureDef& def = Config::getCreatureDef(c->species);
                    spawnParticles(state, c->homePos, sf::Color(110, 255, 140), 28, 180.f, 7.f);
                    spawnFloatingText(state, p.pos, "STOLEN! " + std::string(def.shortName), sf::Color(110, 255, 140), 22);
                    queueSound(state, SoundId::StealSuccess);
                    pushToast(state, p.name + " successfully STOLE " + std::string(def.shortName) + "!", p.color);
                } else if (c && freeSlot < 0) {
                    if (!p.isBot) {
                        pushToast(state, "Your base is FULL! Unlock a slot before depositing!", sf::Color(255, 110, 110));
                    }
                }
            }
            continue;
        }

        // 2. Check locked enemy door hacking (Hold E near locked enemy door)
        bool nearLockedDoor = false;
        if (holdingE && p.stealingCreatureId < 0) {
            for (auto& b : state.bases) {
                if (b.ownerId == p.id || !b.doorLocked) continue;
                sf::Vector2f doorCenter(b.doorRect.left + b.doorRect.width * 0.5f,
                                        b.doorRect.top + b.doorRect.height * 0.5f);
                if (vecDist(p.pos, doorCenter) < 92.f) {
                    nearLockedDoor = true;
                    if (p.hackingBaseId != b.ownerId) {
                        p.hackingBaseId = b.ownerId;
                        p.hackProgress = 0.f;
                    }
                    float req = Config::BASE_HACK_TIME + static_cast<float>(b.securityLevel - 1) * 0.6f;
                    p.hackProgress += dt / req;
                    if (p.hackProgress >= 1.f) {
                        b.doorLocked = false;
                        b.doorLockTimer = 0.f;
                        p.hackingBaseId = -1;
                        p.hackProgress = 0.f;
                        spawnParticles(state, doorCenter, sf::Color(255, 180, 70), 18, 140.f);
                        spawnFloatingText(state, doorCenter, "DOOR HACKED!", sf::Color(255, 195, 70), 19);
                        queueSound(state, SoundId::DoorLock);
                    }
                    break;
                }
            }
        }
        if (!nearLockedDoor) {
            p.hackingBaseId = -1;
            p.hackProgress = 0.f;
        }

        // 3. Stealing enemy creature (Hold E — Tethered Heist with slow decay & Counter-Brainrot 2.6x boost!)
        if (!holdingE) {
            p.stealingCreatureId = -1;
            // Decay steal progress gently instead of instant reset, so quick dashes to dodge shots feel great!
            if (p.stealProgress > 0.f) {
                p.stealProgress = std::max(0.f, p.stealProgress - dt * 0.45f);
                if (p.stealProgress <= 0.f) p.lastStealCreatureId = -1;
            }
            continue;
        }

        // If already stealing a creature, verify generous tether range and availability
        Creature* target = (p.stealingCreatureId >= 0) ? findCreatureById(state, p.stealingCreatureId) : nullptr;
        if (target) {
            if (target->isBeingCarried || target->ownerId == p.id ||
                vecDist(p.pos, target->pos) > Config::STEAL_BREAK_RANGE) {
                p.stealingCreatureId = -1;
                target = nullptr;
            }
        }

        // Find closest enemy creature to start/resume stealing
        if (!target) {
            float bestD = Config::STEAL_RANGE;
            for (auto& c : state.creatures) {
                if (c.ownerId == p.id || c.isBeingCarried) continue;
                float d = vecDist(p.pos, c.pos);
                if (d < bestD) {
                    bestD = d;
                    target = &c;
                }
            }
            if (target) {
                if (findFreeBaseSlot(state, p.id) < 0) {
                    if (!p.isBot) {
                        bool already = false;
                        for (const auto& t : state.toasts) {
                            if (t.text.find("FREE SLOT") != std::string::npos) already = true;
                        }
                        if (!already) {
                            pushToast(state, "No FREE SLOT in your base! Press [X] on a creature to sell or unlock a slot!", sf::Color(255, 110, 110));
                            queueSound(state, SoundId::Error);
                        }
                    }
                    continue;
                }

                // Preserve progress if resuming on the same creature!
                if (p.lastStealCreatureId != target->id) {
                    p.stealProgress = 0.f;
                }
                p.stealingCreatureId = target->id;
                p.lastStealCreatureId = target->id;

                const CreatureDef& def = Config::getCreatureDef(target->species);
                float rarityExtra = static_cast<float>(def.rarity) * 0.38f;
                float secBonus = 1.f + 0.14f * static_cast<float>(state.bases[target->ownerId].securityLevel - 1);
                p.stealRequiredTime = (Config::BASE_STEAL_TIME + rarityExtra) * secBonus;
                if (!p.isBot) queueSound(state, SoundId::StealStart);
            }
        }

        if (target) {
            // HUGE REWARD for Counter-Brainrot: distracted/dancing creatures steal 2.6x faster!
            float counterSpeedMult = (target->distractedTimer > 0.f) ? Config::COUNTER_STEAL_BOOST : 1.f;
            p.stealProgress += (dt * counterSpeedMult) / std::max(0.4f, p.stealRequiredTime);
            if (p.stealProgress >= 1.f) {
                target->isBeingCarried = true;
                target->carrierPlayerId = p.id;
                p.carryingCreatureId = target->id;
                p.carryHitsTaken = 0;
                p.getawayShieldTimer = Config::GETAWAY_SHIELD_TIME; // Brief getaway shield & burst!
                p.stealingCreatureId = -1;
                p.lastStealCreatureId = -1;
                p.stealProgress = 0.f;

                Base& victimBase = state.bases[target->ownerId];
                const CreatureDef& def = Config::getCreatureDef(target->species);
                victimBase.alarmTimer = 5.5f;
                victimBase.alarmMessage = "ALARM! " + p.name + " STOLE YOUR " + std::string(def.shortName) + "!";

                spawnParticles(state, target->pos, sf::Color(115, 255, 175), 22, 160.f, 6.f);
                spawnFloatingText(state, p.pos, "GOT IT! RUN HOME!!", sf::Color(255, 230, 75), 21);
                queueSound(state, SoundId::Alarm);

                if (target->ownerId == state.localPlayerId || (state.settings.mode == GameMode::Local2P && target->ownerId == 1)) {
                    pushToast(state, victimBase.alarmMessage, sf::Color(255, 80, 80));
                }
            }
        }
    }
}
