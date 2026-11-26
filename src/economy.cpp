#include "economy.h"
#include "config.h"
#include "creature.h"
#include "game.h"

#include <cmath>

Mutation rollMutation(bool boosted67) {
    float r = randFloat(0.f, 100.f);
    if (boosted67) {
        if (r < 6.0f) return Mutation::Mutation67;
        if (r < 14.0f) return Mutation::Rainbow;
        if (r < 28.0f) return Mutation::Diamond;
        if (r < 52.0f) return Mutation::Golden;
        return Mutation::None;
    }
    if (r < 0.8f) return Mutation::Mutation67;
    if (r < 3.0f) return Mutation::Rainbow;
    if (r < 8.5f) return Mutation::Diamond;
    if (r < 22.0f) return Mutation::Golden;
    return Mutation::None;
}

static CreatureSpecies rollMarketSpecies(bool guaranteedHighTier) {
    float r = randFloat(0.f, 100.f);
    if (guaranteedHighTier) {
        if (r < 22.f) return CreatureSpecies::The67God;
        if (r < 42.f) return CreatureSpecies::TungTungSahur;
        if (r < 74.f) return CreatureSpecies::Sharkanini67;
        return CreatureSpecies::BombardiroCrocodilo;
    }
    if (r < 19.f) return CreatureSpecies::BananiniCriminalini;
    if (r < 37.f) return CreatureSpecies::Fridgerino;
    if (r < 50.f) return CreatureSpecies::PigeonioMafia;
    if (r < 62.f) return CreatureSpecies::FrogginiRizzini;
    if (r < 73.f) return CreatureSpecies::TralaleroTralala;
    if (r < 81.f) return CreatureSpecies::CappuccinioAssassino;
    if (r < 88.f) return CreatureSpecies::BombardiroCrocodilo;
    if (r < 94.f) return CreatureSpecies::Sharkanini67;
    if (r < 97.5f) return CreatureSpecies::The67God;
    return CreatureSpecies::TungTungSahur;
}

void refreshMarket(GameState& state, bool guaranteedRare67) {
    state.marketOffers.clear();
    state.marketRefreshTimer = Config::MARKET_REFRESH_INTERVAL;

    bool boosted = guaranteedRare67 || (state.activeEvent == RandomEventType::Rain67);
    for (int i = 0; i < Config::MARKET_OFFER_COUNT; ++i) {
        MarketOffer offer;
        bool forceHigh = (guaranteedRare67 && i == 0);
        offer.species = rollMarketSpecies(forceHigh);
        offer.mutation = rollMutation(boosted || forceHigh);
        if (forceHigh && offer.mutation == Mutation::None) {
            offer.mutation = Mutation::Golden;
        }
        const CreatureDef& def = Config::getCreatureDef(offer.species);
        float mutPriceScale = 1.f;
        switch (offer.mutation) {
            case Mutation::Golden:     mutPriceScale = 1.6f; break;
            case Mutation::Diamond:    mutPriceScale = 2.6f; break;
            case Mutation::Rainbow:    mutPriceScale = 4.0f; break;
            case Mutation::Mutation67: mutPriceScale = 6.7f; break;
            default: break;
        }
        offer.price = static_cast<int>(std::round(static_cast<float>(def.baseCost) * mutPriceScale));
        offer.sold = false;

        // Place 5 physical pedestals cleanly inside the Central Market zone
        // Top row of 3, bottom row of 2
        if (i < 3) {
            offer.pedestalPos = {
                state.marketZone.left + 58.f + static_cast<float>(i) * 82.f,
                state.marketZone.top + 66.f
            };
        } else {
            offer.pedestalPos = {
                state.marketZone.left + 98.f + static_cast<float>(i - 3) * 84.f,
                state.marketZone.top + 158.f
            };
        }

        state.marketOffers.push_back(offer);
    }
}

bool isPlayerNearMarket(const GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    sf::FloatRect expanded = state.marketZone;
    expanded.left -= 35.f;
    expanded.top -= 35.f;
    expanded.width += 70.f;
    expanded.height += 70.f;
    return expanded.contains(state.players[playerId].pos);
}

bool isPlayerNearOwnUpgrade(const GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.bases.size())) return false;
    const Player& p = state.players[playerId];
    const Base& b = state.bases[playerId];
    return b.bounds.contains(p.pos) || vecDist(p.pos, b.upgradePos) < 120.f;
}

bool tryBuyNearestMarketPedestal(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    const Player& p = state.players[playerId];
    int bestIdx = -1;
    float bestD = 52.f;
    for (size_t i = 0; i < state.marketOffers.size(); ++i) {
        if (state.marketOffers[i].sold) continue;
        float d = vecDist(p.pos, state.marketOffers[i].pedestalPos);
        if (d < bestD) {
            bestD = d;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx >= 0) {
        return buyMarketOffer(state, playerId, bestIdx);
    }
    return false;
}

static bool sellCreatureByIndex(GameState& state, int playerId, size_t creatureIdx) {
    Player& p = state.players[playerId];
    Creature c = state.creatures[creatureIdx];
    const CreatureDef& def = Config::getCreatureDef(c.species);
    int refund = static_cast<int>(std::round(getCreatureMarketValue(c) * Config::SELL_REFUND_RATIO));

    // Cancel anyone trying to steal this creature
    for (auto& pl : state.players) {
        if (pl.stealingCreatureId == c.id) {
            pl.stealingCreatureId = -1;
            pl.stealProgress = 0.f;
        }
    }

    state.creatures.erase(state.creatures.begin() + static_cast<ptrdiff_t>(creatureIdx));
    p.money += static_cast<double>(refund);
    spawnParticles(state, c.pos, sf::Color(255, 225, 80), 16, 130.f, 6.f);
    spawnFloatingText(state, c.pos, "SOLD +$" + std::to_string(refund), sf::Color(255, 230, 85), 18);
    if (!p.isBot) {
        queueSound(state, SoundId::Coin);
        pushToast(state, "Sold " + std::string(def.shortName) + " for $" + std::to_string(refund) + " (slot freed)!", sf::Color(255, 225, 100));
    }
    return true;
}

bool sellNearestOwnedCreature(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    const Player& p = state.players[playerId];
    if (p.carryingCreatureId >= 0) {
        if (!p.isBot) pushToast(state, "Deposit your stolen creature before selling!", sf::Color(255, 175, 90));
        return false;
    }

    int bestIdx = -1;
    float bestD = 72.f;
    for (size_t i = 0; i < state.creatures.size(); ++i) {
        const auto& c = state.creatures[i];
        if (c.ownerId != playerId || c.isBeingCarried) continue;
        float d = vecDist(p.pos, c.pos);
        if (d < bestD) {
            bestD = d;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx < 0) {
        if (!p.isBot) {
            pushToast(state, "Stand close to one of YOUR creatures and press [X] to sell it!", sf::Color(255, 190, 95));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    return sellCreatureByIndex(state, playerId, static_cast<size_t>(bestIdx));
}

bool sellWeakestOwnedCreature(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    int bestIdx = -1;
    double lowestVal = 1e18;
    for (size_t i = 0; i < state.creatures.size(); ++i) {
        const auto& c = state.creatures[i];
        if (c.ownerId != playerId || c.isBeingCarried) continue;
        double v = getCreatureMarketValue(c);
        if (v < lowestVal) {
            lowestVal = v;
            bestIdx = static_cast<int>(i);
        }
    }
    if (bestIdx < 0) {
        if (!state.players[playerId].isBot) {
            pushToast(state, "You have no creatures in your base to sell!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    return sellCreatureByIndex(state, playerId, static_cast<size_t>(bestIdx));
}

static bool findFusionPair(const GameState& state, int playerId, size_t& outIdxA, size_t& outIdxB) {
    for (size_t i = 0; i < state.creatures.size(); ++i) {
        const auto& a = state.creatures[i];
        if (a.ownerId != playerId || a.isBeingCarried || a.mutation == Mutation::Mutation67) continue;
        for (size_t j = i + 1; j < state.creatures.size(); ++j) {
            const auto& b = state.creatures[j];
            if (b.ownerId == playerId && !b.isBeingCarried &&
                a.species == b.species && a.mutation == b.mutation) {
                outIdxA = i;
                outIdxB = j;
                return true;
            }
        }
    }
    return false;
}

bool canFuseAnyCreatures(const GameState& state, int playerId, std::string* outPreview) {
    size_t idxA = 0, idxB = 0;
    if (!findFusionPair(state, playerId, idxA, idxB)) return false;
    if (outPreview) {
        const Creature& a = state.creatures[idxA];
        const CreatureDef& def = Config::getCreatureDef(a.species);
        Mutation nextM = static_cast<Mutation>(static_cast<int>(a.mutation) + 1);
        *outPreview = "2x " + std::string(def.shortName) + " -> " + Config::getMutationName(nextM) + "!";
    }
    return true;
}

bool fuseDuplicateCreatures(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    size_t idxA = 0, idxB = 0;
    if (!findFusionPair(state, playerId, idxA, idxB)) {
        if (!p.isBot) {
            pushToast(state, "Need 2 identical Brainrots (same species & mutation) to Fuse!", sf::Color(255, 165, 95));
            queueSound(state, SoundId::Error);
        }
        return false;
    }

    int removedId = state.creatures[idxB].id;
    int keepLevel = std::max(state.creatures[idxA].level, state.creatures[idxB].level);
    Creature& kept = state.creatures[idxA];
    kept.mutation = static_cast<Mutation>(static_cast<int>(kept.mutation) + 1);
    kept.level = keepLevel;

    const CreatureDef& def = Config::getCreatureDef(kept.species);
    std::string newName = std::string(Config::getMutationName(kept.mutation)) + " " + def.shortName;
    sf::Vector2f fusePos = kept.pos;

    // Cancel any thief currently targeting the consumed duplicate
    for (auto& pl : state.players) {
        if (pl.stealingCreatureId == removedId) {
            pl.stealingCreatureId = -1;
            pl.stealProgress = 0.f;
        }
    }
    state.creatures.erase(state.creatures.begin() + static_cast<ptrdiff_t>(idxB));

    spawnParticles(state, fusePos, sf::Color(255, 120, 255), 30, 190.f, 7.f);
    spawnFloatingText(state, fusePos, "FUSED: " + newName + "!", sf::Color(255, 225, 75), 21);
    if (!p.isBot) {
        queueSound(state, SoundId::StealSuccess);
        pushToast(state, "FUSION LAB: Created " + newName + " (1 slot freed)!", sf::Color(255, 165, 255));
    }
    checkContractCompletion(state, playerId, ContractType::FuseCreatures);
    return true;
}

bool rerollMarket(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    if (p.money < Config::MARKET_REROLL_COST) {
        if (!p.isBot) {
            pushToast(state, "Not enough money to Reroll ($" + std::to_string(Config::MARKET_REROLL_COST) + " needed)!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    p.money -= Config::MARKET_REROLL_COST;
    refreshMarket(state, false);
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, "Market refreshed with fresh brainrots!", sf::Color(130, 230, 255));
    }
    return true;
}

bool buyMarketOffer(GameState& state, int playerId, int offerIndex) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    if (offerIndex < 0 || offerIndex >= static_cast<int>(state.marketOffers.size())) return false;

    Player& p = state.players[playerId];
    MarketOffer& offer = state.marketOffers[offerIndex];

    if (offer.sold) {
        if (!p.isBot) {
            pushToast(state, "That creature was already sold!", sf::Color(255, 180, 90));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    if (findFreeBaseSlot(state, playerId) < 0) {
        if (!p.isBot) {
            pushToast(state, "Base is FULL! Unlock more slots at your Upgrade Station!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    if (p.money < static_cast<double>(offer.price)) {
        if (!p.isBot) {
            pushToast(state, "Not enough cash! Need $" + std::to_string(offer.price) + ".", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }

    p.money -= static_cast<double>(offer.price);
    offer.sold = true;
    int newId = spawnCreatureInBase(state, playerId, offer.species, offer.mutation);
    if (newId > 0) {
        const CreatureDef& def = Config::getCreatureDef(offer.species);
        std::string mut = Config::getMutationName(offer.mutation);
        std::string fullName = mut.empty() ? def.shortName : (mut + " " + def.shortName);
        if (!p.isBot) {
            queueSound(state, SoundId::Buy);
            pushToast(state, "Bought " + fullName + "! Sent to your base.", sf::Color(110, 255, 150));
        }
        if (Creature* c = findCreatureById(state, newId)) {
            spawnParticles(state, c->pos, Config::getRarityColor(def.rarity), 18, 130.f, 6.f);
            spawnFloatingText(state, c->pos, "NEW! " + fullName, Config::getRarityColor(def.rarity), 16);
        }
        checkContractCompletion(state, playerId, ContractType::BuyFromMarket);
        return true;
    }
    return false;
}

bool upgradeBaseSlots(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    Base& b = state.bases[playerId];
    int purchased = b.maxSlots - Config::INITIAL_SLOTS;
    if (purchased >= 4 || b.maxSlots >= Config::MAX_SLOTS) {
        if (!p.isBot) {
            pushToast(state, "Base slots are already MAXED (10/10)!", sf::Color(255, 220, 100));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    int cost = Config::SLOT_UPGRADE_COSTS[purchased];
    if (p.money < cost) {
        if (!p.isBot) {
            pushToast(state, "Need $" + std::to_string(cost) + " to unlock another slot!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    p.money -= cost;
    b.maxSlots++;
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, "Unlocked slot #" + std::to_string(b.maxSlots) + "!", sf::Color(120, 255, 160));
    }
    spawnParticles(state, b.upgradePos, sf::Color(120, 255, 160), 16, 120.f);
    return true;
}

bool upgradePlayerSpeed(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    if (p.speedLevel >= 5) {
        if (!p.isBot) {
            pushToast(state, "Speed is already MAX level!", sf::Color(255, 220, 100));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    int cost = Config::SPEED_UPGRADE_COSTS[p.speedLevel - 1];
    if (p.money < cost) {
        if (!p.isBot) {
            pushToast(state, "Need $" + std::to_string(cost) + " for Speed upgrade!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    p.money -= cost;
    p.speedLevel++;
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, "Movement Speed upgraded to Lvl " + std::to_string(p.speedLevel) + "!", sf::Color(100, 220, 255));
    }
    spawnParticles(state, p.pos, sf::Color(100, 220, 255), 14, 120.f);
    return true;
}

bool upgradePlayerDash(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    if (p.dashLevel >= 5) {
        if (!p.isBot) {
            pushToast(state, "Dash cooldown is already MAX level!", sf::Color(255, 220, 100));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    int cost = Config::DASH_UPGRADE_COSTS[p.dashLevel - 1];
    if (p.money < cost) {
        if (!p.isBot) {
            pushToast(state, "Need $" + std::to_string(cost) + " for Dash upgrade!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    p.money -= cost;
    p.dashLevel++;
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, "Dash Cooldown upgraded to Lvl " + std::to_string(p.dashLevel) + "!", sf::Color(255, 180, 80));
    }
    return true;
}

bool upgradeBaseSecurity(GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];
    Base& b = state.bases[playerId];
    if (b.securityLevel >= 5) {
        if (!p.isBot) {
            pushToast(state, "Base Security is already MAX level!", sf::Color(255, 220, 100));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    int cost = Config::SECURITY_UPGRADE_COSTS[b.securityLevel - 1];
    if (p.money < cost) {
        if (!p.isBot) {
            pushToast(state, "Need $" + std::to_string(cost) + " for Security upgrade!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }
    p.money -= cost;
    b.securityLevel++;
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, "Base Security upgraded to Lvl " + std::to_string(b.securityLevel) + "! Thieves steal slower.", sf::Color(180, 140, 255));
    }
    return true;
}

bool upgradeCreatureLevel(GameState& state, int playerId, int creatureId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return false;
    Player& p = state.players[playerId];

    Creature* target = nullptr;
    if (creatureId >= 0) {
        target = findCreatureById(state, creatureId);
        if (target && target->ownerId != playerId) target = nullptr;
    } else {
        // Pick highest-income owned creature under level 3
        float bestInc = -1.f;
        for (auto& c : state.creatures) {
            if (c.ownerId == playerId && !c.isBeingCarried && c.level < 3) {
                float inc = getCreatureIncomePerSec(c, state.activeEvent);
                if (inc > bestInc) {
                    bestInc = inc;
                    target = &c;
                }
            }
        }
    }

    if (!target || target->level >= 3) {
        if (!p.isBot) {
            pushToast(state, "No upgradeable creature found (Max Level is 3)!", sf::Color(255, 200, 90));
            queueSound(state, SoundId::Error);
        }
        return false;
    }

    const CreatureDef& def = Config::getCreatureDef(target->species);
    int cost = static_cast<int>(def.baseCost * (target->level == 1 ? 0.75f : 1.35f));
    if (p.money < cost) {
        if (!p.isBot) {
            pushToast(state, "Need $" + std::to_string(cost) + " to level up " + std::string(def.shortName) + "!", sf::Color(255, 110, 110));
            queueSound(state, SoundId::Error);
        }
        return false;
    }

    p.money -= cost;
    target->level++;
    spawnParticles(state, target->pos, sf::Color(255, 225, 80), 20, 130.f, 6.f);
    spawnFloatingText(state, target->pos, "LVL " + std::to_string(target->level) + "!", sf::Color(255, 230, 80), 20);
    if (!p.isBot) {
        queueSound(state, SoundId::Buy);
        pushToast(state, std::string(def.shortName) + " leveled up to Lvl " + std::to_string(target->level) + "!", sf::Color(255, 230, 90));
    }
    return true;
}

void updateEconomy(GameState& state, float dt) {
    // 1. Passive income accumulates into each base's vault
    for (const auto& c : state.creatures) {
        if (c.isBeingCarried || c.ownerId < 0 || c.ownerId >= static_cast<int>(state.bases.size())) continue;
        float inc = getCreatureIncomePerSec(c, state.activeEvent);
        state.bases[c.ownerId].storedMoney += inc * dt;
    }

    // 2. Collect vault money when owner steps onto their vault pad
    for (size_t i = 0; i < state.bases.size(); ++i) {
        Base& b = state.bases[i];
        Player& owner = state.players[i];

        if (b.doorLocked) {
            b.doorLockTimer -= dt;
            if (b.doorLockTimer <= 0.f) {
                b.doorLocked = false;
                b.doorLockTimer = 0.f;
            }
        }
        if (b.doorCooldown > 0.f) {
            b.doorCooldown = std::max(0.f, b.doorCooldown - dt);
        }
        if (b.alarmTimer > 0.f) {
            b.alarmTimer = std::max(0.f, b.alarmTimer - dt);
        }

        bool onVault = (vecDist(owner.pos, b.vaultPos) < 52.f) || (owner.cashMagnetTimer > 0.f);
        if (!onVault) {
            // Reset timer when stepping off so the next visit collects immediately
            b.vaultCollectTimer = 0.f;
        } else {
            if (b.vaultCollectTimer > 0.f) {
                b.vaultCollectTimer = std::max(0.f, b.vaultCollectTimer - dt);
            }
            if (b.storedMoney >= 1.f && b.vaultCollectTimer <= 0.f) {
                double collected = std::floor(b.storedMoney);
                b.storedMoney -= static_cast<float>(collected);
                if (owner.cashMagnetTimer > 0.f) {
                    collected = std::floor(collected * 1.5);
                }
                owner.money += collected;
                owner.totalEarned += collected;
                b.vaultCollectTimer = 0.65f;

                sf::Vector2f popPos = (owner.cashMagnetTimer > 0.f) ? owner.pos : b.vaultPos;
                spawnParticles(state, popPos, sf::Color(255, 225, 70), 12, 110.f, 5.f);
                spawnFloatingText(state, popPos + sf::Vector2f(0.f, -20.f),
                                  "+$" + std::to_string(static_cast<int>(collected)),
                                  sf::Color(110, 255, 120), 20);
                if (!owner.isBot) {
                    queueSound(state, SoundId::Coin);
                }
            }
        }
    }

    // 3. Auto-refresh central market
    state.marketRefreshTimer -= dt;
    if (state.marketRefreshTimer <= 0.f) {
        refreshMarket(state, false);
        pushToast(state, "Central Market restocked with new brainrots!", sf::Color(125, 225, 255));
    }
}
