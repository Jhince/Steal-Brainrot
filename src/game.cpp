#include "game.h"
#include "ai.h"
#include "config.h"
#include "creature.h"
#include "economy.h"
#include "events.h"
#include "player.h"
#include "save.h"
#include "stealing.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
    std::mt19937& getRng() {
        static std::mt19937 rng(std::random_device{}());
        return rng;
    }
}

float vecLength(sf::Vector2f v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

sf::Vector2f vecNormalize(sf::Vector2f v) {
    float len = vecLength(v);
    if (len < 0.0001f) return {0.f, 0.f};
    return {v.x / len, v.y / len};
}

float vecDistSq(sf::Vector2f a, sf::Vector2f b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

float vecDist(sf::Vector2f a, sf::Vector2f b) {
    return std::sqrt(vecDistSq(a, b));
}

int randInt(int minVal, int maxVal) {
    if (minVal >= maxVal) return minVal;
    std::uniform_int_distribution<int> dist(minVal, maxVal);
    return dist(getRng());
}

float randFloat(float minVal, float maxVal) {
    if (minVal >= maxVal) return minVal;
    std::uniform_real_distribution<float> dist(minVal, maxVal);
    return dist(getRng());
}

void spawnParticles(GameState& state, sf::Vector2f pos, sf::Color color, int count, float speed, float size) {
    for (int i = 0; i < count; ++i) {
        if (state.particles.size() > 350) break;
        float angle = randFloat(0.f, 6.283185f);
        float spd = randFloat(speed * 0.35f, speed);
        Particle p;
        p.pos = pos;
        p.vel = {std::cos(angle) * spd, std::sin(angle) * spd};
        p.color = color;
        p.size = randFloat(size * 0.6f, size * 1.3f);
        p.maxLife = randFloat(0.25f, 0.65f);
        p.life = p.maxLife;
        state.particles.push_back(p);
    }
}

void spawnFloatingText(GameState& state, sf::Vector2f pos, const std::string& text, sf::Color color, int fontSize) {
    if (state.floatingTexts.size() > 60) {
        state.floatingTexts.erase(state.floatingTexts.begin());
    }
    FloatingText ft;
    ft.pos = pos;
    ft.text = text;
    ft.color = color;
    ft.maxLife = 1.25f;
    ft.life = ft.maxLife;
    ft.fontSize = fontSize;
    state.floatingTexts.push_back(ft);
}

void pushToast(GameState& state, const std::string& text, sf::Color color) {
    ToastMessage tm;
    tm.text = text;
    tm.color = color;
    tm.timer = 3.2f;
    state.toasts.push_back(tm);
    if (state.toasts.size() > 4) {
        state.toasts.erase(state.toasts.begin());
    }
}

void triggerScreenShake(GameState& state, float duration, float intensity) {
    if (duration > state.screenShakeTimer) state.screenShakeTimer = duration;
    if (intensity > state.screenShakeIntensity) state.screenShakeIntensity = intensity;
}

void queueSound(GameState& state, SoundId id) {
    if (state.soundQueue.size() < 24) {
        state.soundQueue.push_back(id);
    }
}

Creature* findCreatureById(GameState& state, int creatureId) {
    for (auto& c : state.creatures) {
        if (c.id == creatureId) return &c;
    }
    return nullptr;
}

const Creature* findCreatureByIdConst(const GameState& state, int creatureId) {
    for (const auto& c : state.creatures) {
        if (c.id == creatureId) return &c;
    }
    return nullptr;
}

int countOwnedCreatures(const GameState& state, int playerId) {
    int count = 0;
    for (const auto& c : state.creatures) {
        if (c.ownerId == playerId) ++count;
    }
    return count;
}

int findFreeBaseSlot(const GameState& state, int playerId) {
    if (playerId < 0 || playerId >= static_cast<int>(state.bases.size())) return -1;
    const Base& base = state.bases[playerId];
    for (int slot = 0; slot < base.maxSlots; ++slot) {
        bool occupied = false;
        for (const auto& c : state.creatures) {
            if (c.ownerId == playerId && c.slotIndex == slot) {
                occupied = true;
                break;
            }
        }
        if (!occupied) return slot;
    }
    return -1;
}

float getCreatureIncomePerSec(const Creature& c, RandomEventType activeEvent) {
    const CreatureDef& def = Config::getCreatureDef(c.species);
    float levelMult = 1.f + 0.30f * static_cast<float>(c.level - 1);
    float mutMult = Config::getMutationMultiplier(c.mutation);
    float eventMult = getEventIncomeMultiplier(activeEvent);
    return def.baseIncome * levelMult * mutMult * eventMult;
}

double getCreatureMarketValue(const Creature& c) {
    const CreatureDef& def = Config::getCreatureDef(c.species);
    double levelMult = 1.0 + 0.35 * static_cast<double>(c.level - 1);
    double mutMult = static_cast<double>(Config::getMutationMultiplier(c.mutation));
    return static_cast<double>(def.baseCost) * levelMult * std::min(mutMult, 15.0);
}

double getPlayerIncomePerSec(const GameState& state, int playerId) {
    double total = 0.0;
    for (const auto& c : state.creatures) {
        if (c.ownerId == playerId && !c.isBeingCarried) {
            total += static_cast<double>(getCreatureIncomePerSec(c, state.activeEvent));
        }
    }
    return total;
}

bool isPlayerInSafeZone(const GameState& state, sf::Vector2f pos) {
    return state.marketZone.contains(pos);
}

void assignNewContract(Player& p) {
    int pick = randInt(0, static_cast<int>(ContractType::Count) - 1);
    p.activeContract.type = static_cast<ContractType>(pick);
    switch (p.activeContract.type) {
        case ContractType::StealCreature:  p.activeContract.reward = 250; break;
        case ContractType::BonkRival:      p.activeContract.reward = 180; break;
        case ContractType::UseCounterFlex: p.activeContract.reward = 200; break;
        case ContractType::BuyFromMarket:  p.activeContract.reward = 150; break;
        case ContractType::FuseCreatures:  p.activeContract.reward = 350; break;
        case ContractType::OpenCrate:      p.activeContract.reward = 220; break;
        default:                           p.activeContract.reward = 200; break;
    }
}

void checkContractCompletion(GameState& state, int playerId, ContractType completedType) {
    if (playerId < 0 || playerId >= static_cast<int>(state.players.size())) return;
    Player& p = state.players[playerId];
    if (p.activeContract.type != completedType) return;

    int rew = p.activeContract.reward;
    p.money += rew;
    p.totalEarned += rew;
    spawnParticles(state, p.pos, sf::Color(255, 225, 65), 20, 150.f, 6.f);
    spawnFloatingText(state, p.pos + sf::Vector2f(0.f, -34.f),
                      "CONTRACT COMPLETE! +$" + std::to_string(rew), sf::Color(115, 255, 160), 19);
    if (!p.isBot && p.id == state.localPlayerId) {
        queueSound(state, SoundId::StealSuccess);
        pushToast(state, "CONTRACT COMPLETE! Earned +$" + std::to_string(rew) + "!", sf::Color(120, 255, 165));
    }

    ContractType prev = p.activeContract.type;
    for (int tries = 0; tries < 5 && p.activeContract.type == prev; ++tries) {
        assignNewContract(p);
    }
}

void claimBountyIfTarget(GameState& state, int hunterId, int victimId) {
    if (state.bountyPlayerId < 0 || victimId != state.bountyPlayerId || hunterId == victimId) return;
    if (hunterId < 0 || hunterId >= static_cast<int>(state.players.size())) return;

    Player& hunter = state.players[hunterId];
    int rew = state.bountyReward;
    hunter.money += rew;
    hunter.totalEarned += rew;
    state.bountyPlayerId = -1;

    spawnParticles(state, hunter.pos, sf::Color(255, 215, 50), 26, 175.f, 7.f);
    spawnFloatingText(state, hunter.pos + sf::Vector2f(0.f, -38.f),
                      "BOUNTY CLAIMED +$" + std::to_string(rew) + "!", sf::Color(255, 220, 65), 21);
    queueSound(state, SoundId::Coin);
    pushToast(state, hunter.name + " claimed the $" + std::to_string(rew) + " LEADER BOUNTY!", sf::Color(255, 215, 65));
}

void initGame(GameState& state) {
    state.screen = GameScreen::MainMenu;
    state.settings.mode = GameMode::SoloVsBots;
    state.settings.totalPlayers = 4;
    state.settings.mapId = MapId::ClassicArena;
    state.settings.matchDurationSeconds = 180;
    state.settings.volume = 65.f;
    state.settings.fullMapCamera = false;
    state.settings.lanIp = "127.0.0.1";
    state.quitRequested = false;

    loadSettings(state.settings);
    loadHighScores(state.highScores);
}

static void addBaseWalls(GameState& state, const Base& base, bool doorOnBottom, bool doorOnRightSide) {
    const float t = 16.f;
    const float x = base.bounds.left;
    const float y = base.bounds.top;
    const float w = base.bounds.width;
    const float h = base.bounds.height;

    // Left and Right full walls
    state.obstacles.push_back({x, y, t, h});
    state.obstacles.push_back({x + w - t, y, t, h});

    float doorX = base.doorRect.left;
    float doorW = base.doorRect.width;

    if (doorOnBottom) {
        // Solid top wall
        state.obstacles.push_back({x, y, w, t});
        // Split bottom wall around door
        if (doorX > x) {
            state.obstacles.push_back({x, y + h - t, doorX - x, t});
        }
        float rightStart = doorX + doorW;
        if (rightStart < x + w) {
            state.obstacles.push_back({rightStart, y + h - t, (x + w) - rightStart, t});
        }
    } else {
        // Solid bottom wall
        state.obstacles.push_back({x, y + h - t, w, t});
        // Split top wall around door
        if (doorX > x) {
            state.obstacles.push_back({x, y, doorX - x, t});
        }
        float rightStart = doorX + doorW;
        if (rightStart < x + w) {
            state.obstacles.push_back({rightStart, y, (x + w) - rightStart, t});
        }
    }
    (void)doorOnRightSide;
}

static void generateMapObstacles(GameState& state) {
    const float W = state.worldWidth;
    const float H = state.worldHeight;
    const float cx = W * 0.5f;
    const float cy = H * 0.5f;

    sf::FloatRect marketClear(state.marketZone.left - 40.f, state.marketZone.top - 40.f,
                              state.marketZone.width + 80.f, state.marketZone.height + 80.f);

    auto addSafeObstacle = [&](sf::FloatRect r) {
        if (r.intersects(marketClear)) return;
        for (const auto& b : state.bases) {
            sf::FloatRect pad(b.bounds.left - 35.f, b.bounds.top - 55.f,
                              b.bounds.width + 70.f, b.bounds.height + 110.f);
            if (r.intersects(pad)) return;
        }
        state.obstacles.push_back(r);
    };

    switch (state.settings.mapId) {
        case MapId::ClassicArena: {
            addSafeObstacle({cx - 285.f, cy - 175.f, 58.f, 58.f});
            addSafeObstacle({cx + 227.f, cy - 175.f, 58.f, 58.f});
            addSafeObstacle({cx - 285.f, cy + 117.f, 58.f, 58.f});
            addSafeObstacle({cx + 227.f, cy + 117.f, 58.f, 58.f});
            if (W >= 1760.f) {
                addSafeObstacle({210.f, cy - 32.f, 64.f, 64.f});
                addSafeObstacle({W - 274.f, cy - 32.f, 64.f, 64.f});
            }
            if (W >= 2100.f) {
                addSafeObstacle({cx - 560.f, cy - 32.f, 64.f, 64.f});
                addSafeObstacle({cx + 496.f, cy - 32.f, 64.f, 64.f});
            }
            break;
        }
        case MapId::FrostFortress: {
            // Long icy bunker walls flanking the Market + side shields
            addSafeObstacle({cx - 455.f, cy - 125.f, 175.f, 28.f});
            addSafeObstacle({cx - 455.f, cy + 97.f,  175.f, 28.f});
            addSafeObstacle({cx + 280.f, cy - 125.f, 175.f, 28.f});
            addSafeObstacle({cx + 280.f, cy + 97.f,  175.f, 28.f});
            addSafeObstacle({cx - 245.f, cy - 38.f,  28.f,  76.f});
            addSafeObstacle({cx + 217.f, cy - 38.f,  28.f,  76.f});
            if (W >= 1850.f) {
                addSafeObstacle({170.f, cy - 14.f, 140.f, 28.f});
                addSafeObstacle({W - 310.f, cy - 14.f, 140.f, 28.f});
            }
            break;
        }
        case MapId::VolcanoVault: {
            // Citadel bastions framing the central market with tight escape lanes
            addSafeObstacle({cx - 110.f, cy - 190.f, 220.f, 26.f});
            addSafeObstacle({cx - 110.f, cy + 164.f, 220.f, 26.f});
            addSafeObstacle({cx - 340.f, cy - 145.f, 74.f, 74.f});
            addSafeObstacle({cx + 266.f, cy - 145.f, 74.f, 74.f});
            addSafeObstacle({cx - 340.f, cy + 71.f,  74.f, 74.f});
            addSafeObstacle({cx + 266.f, cy + 71.f,  74.f, 74.f});
            if (W >= 1760.f) {
                addSafeObstacle({cx - 600.f, cy - 36.f, 72.f, 72.f});
                addSafeObstacle({cx + 528.f, cy - 36.f, 72.f, 72.f});
            }
            break;
        }
        case MapId::NeonGrid67: {
            // Staggered synthwave cyber blocks across the mid-field lanes
            int cols = std::max(4, static_cast<int>(W / 280.f));
            float step = (W - 320.f) / static_cast<float>(cols);
            for (int c = 0; c <= cols; ++c) {
                float x = 160.f + static_cast<float>(c) * step;
                if (c % 2 == 0) {
                    addSafeObstacle({x - 50.f, cy - 155.f, 100.f, 24.f});
                    addSafeObstacle({x - 50.f, cy + 131.f, 100.f, 24.f});
                } else {
                    addSafeObstacle({x - 14.f, cy - 60.f, 28.f, 120.f});
                }
            }
            break;
        }
        default:
            break;
    }
}

static void generateMapZones(GameState& state) {
    state.mapZones.clear();
    const float W = state.worldWidth;
    const float H = state.worldHeight;
    const float cx = W * 0.5f;
    const float cy = H * 0.5f;

    switch (state.settings.mapId) {
        case MapId::ClassicArena:
            // 2 Speed Boost Pads on the left & right highways!
            state.mapZones.push_back({MapZoneType::SpeedPad, {160.f, cy}, 40.f, 0.f, true});
            state.mapZones.push_back({MapZoneType::SpeedPad, {W - 160.f, cy}, 40.f, 0.f, true});
            break;
        case MapId::FrostFortress:
            // 2 Slippery Ice Drift Patches flanking the center!
            state.mapZones.push_back({MapZoneType::IcePatch, {cx - 350.f, cy}, 78.f, 0.f, true});
            state.mapZones.push_back({MapZoneType::IcePatch, {cx + 350.f, cy}, 78.f, 0.f, true});
            break;
        case MapId::VolcanoVault:
            // 4 Pulsating Lava Geysers (warn then erupt!)
            state.mapZones.push_back({MapZoneType::LavaGeyser, {cx - 210.f, cy - 160.f}, 44.f, 0.f, false});
            state.mapZones.push_back({MapZoneType::LavaGeyser, {cx + 210.f, cy - 160.f}, 44.f, 3.f, false});
            state.mapZones.push_back({MapZoneType::LavaGeyser, {cx - 210.f, cy + 160.f}, 44.f, 3.f, false});
            state.mapZones.push_back({MapZoneType::LavaGeyser, {cx + 210.f, cy + 160.f}, 44.f, 0.f, false});
            break;
        case MapId::NeonGrid67:
            // Paired Neon Teleport Portals on left & right sides!
            state.mapZones.push_back({MapZoneType::PortalA, {130.f, cy}, 38.f, 0.f, true});
            state.mapZones.push_back({MapZoneType::PortalB, {W - 130.f, cy}, 38.f, 0.f, true});
            break;
        default:
            break;
    }
}

static sf::Vector2f pickOpenArenaSpot(const GameState& state) {
    for (int tries = 0; tries < 25; ++tries) {
        sf::Vector2f pt(randFloat(140.f, state.worldWidth - 140.f),
                        randFloat(380.f, state.worldHeight - 380.f));
        if (state.marketZone.contains(pt)) continue;
        bool bad = false;
        for (const auto& obs : state.obstacles) {
            sf::FloatRect pad(obs.left - 28.f, obs.top - 28.f, obs.width + 56.f, obs.height + 56.f);
            if (pad.contains(pt)) { bad = true; break; }
        }
        if (!bad) return pt;
    }
    return {state.worldWidth * 0.5f, state.worldHeight * 0.5f - 160.f};
}

static void updateMapZonesAndDrops(GameState& state, float dt, const std::vector<bool>& stealHeld) {
    // 1. Interactive Map Zones
    sf::Vector2f portalAPos{0.f, 0.f}, portalBPos{0.f, 0.f};
    bool hasPortals = false;
    for (const auto& z : state.mapZones) {
        if (z.type == MapZoneType::PortalA) { portalAPos = z.pos; hasPortals = true; }
        if (z.type == MapZoneType::PortalB) { portalBPos = z.pos; }
    }

    for (auto& z : state.mapZones) {
        if (z.type == MapZoneType::LavaGeyser) {
            z.timer = std::fmod(z.timer + dt, 6.0f);
            z.active = (z.timer >= 4.0f); // 0..2.5 calm, 2.5..4.0 warning, 4.0..6.0 ERUPTING!
            if (z.active) {
                for (auto& p : state.players) {
                    if (p.respawnTimer > 0.f || p.dashTimer > 0.f || p.invulnTimer > 0.f) continue;
                    if (vecDist(p.pos, z.pos) <= z.radius + p.radius * 0.6f) {
                        p.hp = std::max(1, p.hp - 15);
                        p.invulnTimer = 0.6f;
                        sf::Vector2f push = vecNormalize(p.pos - z.pos);
                        if (vecLength(push) < 0.01f) push = {1.f, 0.f};
                        p.pos += push * 45.f;
                        resolvePlayerCollisions(state, p);
                        spawnParticles(state, p.pos, sf::Color(255, 110, 35), 14, 150.f, 6.f);
                        spawnFloatingText(state, p.pos, "LAVA BURN!", sf::Color(255, 115, 45), 17);
                        if (!p.isBot) queueSound(state, SoundId::Hit);
                    }
                }
            }
        } else if (z.type == MapZoneType::SpeedPad) {
            for (auto& p : state.players) {
                if (p.respawnTimer > 0.f) continue;
                if (vecDist(p.pos, z.pos) <= z.radius) {
                    if (p.speedPadTimer < 0.5f) {
                        spawnParticles(state, z.pos, sf::Color(90, 255, 145), 10, 120.f);
                        spawnFloatingText(state, p.pos, "SPEED BOOST!", sf::Color(110, 255, 160), 15);
                        if (!p.isBot) queueSound(state, SoundId::Dash);
                    }
                    p.speedPadTimer = 2.5f;
                }
            }
        } else if (hasPortals && (z.type == MapZoneType::PortalA || z.type == MapZoneType::PortalB)) {
            for (auto& p : state.players) {
                if (p.respawnTimer > 0.f || p.portalCooldown > 0.f) continue;
                if (vecDist(p.pos, z.pos) <= z.radius - 4.f) {
                    sf::Vector2f dest = (z.type == MapZoneType::PortalA) ? portalBPos : portalAPos;
                    p.pos = dest;
                    p.portalCooldown = 3.2f;
                    spawnParticles(state, z.pos, sf::Color(80, 240, 255), 16, 150.f, 6.f);
                    spawnParticles(state, dest, sf::Color(255, 85, 235), 18, 150.f, 6.f);
                    spawnFloatingText(state, dest, "WARPED!", sf::Color(120, 245, 255), 18);
                    if (!p.isBot) queueSound(state, SoundId::Flex);
                }
            }
        }
    }

    // 2. Arena Power-Ups spawning & pickup
    state.powerUpSpawnTimer -= dt;
    if (state.powerUpSpawnTimer <= 0.f && state.powerUps.size() < 2) {
        state.powerUpSpawnTimer = 15.f;
        ArenaPowerUp pu;
        pu.type = static_cast<PowerUpType>(randInt(0, static_cast<int>(PowerUpType::Count) - 1));
        pu.pos = pickOpenArenaSpot(state);
        pu.lifetime = 22.f;
        pu.active = true;
        state.powerUps.push_back(pu);
    }

    for (auto& pu : state.powerUps) {
        pu.lifetime -= dt;
        if (pu.lifetime <= 0.f) { pu.active = false; continue; }
        for (auto& p : state.players) {
            if (p.respawnTimer > 0.f) continue;
            if (vecDist(p.pos, pu.pos) <= p.radius + 22.f) {
                pu.active = false;
                switch (pu.type) {
                    case PowerUpType::SigmaSpeed: p.sigmaSpeedTimer = 8.f; break;
                    case PowerUpType::GhostCloak: p.ghostCloakTimer = 6.5f; break;
                    case PowerUpType::IronShield: p.ironShieldCharges = 2; p.ironShieldTimer = 9.f; break;
                    case PowerUpType::CashMagnet: p.cashMagnetTimer = 10.f; break;
                    case PowerUpType::MegaBonk:   p.megaBonkTimer = 10.f; break;
                    default: break;
                }
                sf::Color c = Config::getPowerUpColor(pu.type);
                spawnParticles(state, pu.pos, c, 20, 160.f, 6.f);
                spawnFloatingText(state, p.pos, std::string(Config::getPowerUpName(pu.type)) + "!", c, 19);
                if (!p.isBot) {
                    queueSound(state, SoundId::Buy);
                    pushToast(state, std::string("Power-Up: ") + Config::getPowerUpName(pu.type) + " activated!", c);
                }
                break;
            }
        }
    }
    state.powerUps.erase(
        std::remove_if(state.powerUps.begin(), state.powerUps.end(),
                       [](const ArenaPowerUp& a) { return !a.active; }),
        state.powerUps.end());

    // 3. Mystery Brainrot Crate
    MysteryCrate& cr = state.mysteryCrate;
    if (!cr.active) {
        cr.spawnTimer -= dt;
        if (cr.spawnTimer <= 0.f) {
            cr.active = true;
            cr.pos = pickOpenArenaSpot(state);
            cr.openerPlayerId = -1;
            cr.openProgress = 0.f;
            spawnParticles(state, cr.pos, sf::Color(255, 220, 65), 24, 150.f, 6.f);
            pushToast(state, "MYSTERY BRAINROT CRATE dropped in the arena! Hold [E] to open!", sf::Color(255, 220, 75));
            queueSound(state, SoundId::EventStart);
        }
    } else {
        bool beingOpened = false;
        for (size_t i = 0; i < state.players.size(); ++i) {
            Player& p = state.players[i];
            bool holdE = (i < stealHeld.size()) && stealHeld[i];
            if (!holdE || p.respawnTimer > 0.f) continue;
            if (vecDist(p.pos, cr.pos) <= 72.f) {
                beingOpened = true;
                cr.openerPlayerId = p.id;
                cr.openProgress += dt / 1.2f;
                if (cr.openProgress >= 1.f) {
                    cr.active = false;
                    cr.spawnTimer = 48.f;
                    int roll = randInt(0, 2);
                    if (roll == 0 && findFreeBaseSlot(state, p.id) >= 0) {
                        CreatureSpecies sp = (randInt(0, 1) == 0) ? CreatureSpecies::TralaleroTralala : CreatureSpecies::BombardiroCrocodilo;
                        spawnCreatureInBase(state, p.id, sp, Mutation::Golden);
                        spawnFloatingText(state, cr.pos, "CRATE: GOLDEN BRAINROT!", sf::Color(255, 225, 70), 21);
                        pushToast(state, p.name + " opened Mystery Crate and won a GOLDEN Brainrot!", sf::Color(255, 225, 75));
                    } else if (roll == 1) {
                        p.money += 350.0;
                        p.totalEarned += 350.0;
                        spawnFloatingText(state, cr.pos, "CRATE: +$350 JACKPOT!", sf::Color(115, 255, 145), 21);
                        pushToast(state, p.name + " opened Mystery Crate: +$350 JACKPOT!", sf::Color(115, 255, 145));
                    } else {
                        for (auto& other : state.players) {
                            if (other.id != p.id) {
                                other.slipTimer = 2.0f;
                                other.slipVel = {randFloat(-240.f, 240.f), randFloat(-240.f, 240.f)};
                            }
                        }
                        spawnFloatingText(state, cr.pos, "CRATE: BANANA CURSE!!", sf::Color(255, 235, 65), 21);
                        pushToast(state, p.name + " unleashed the BANANA CURSE on all rivals!", sf::Color(255, 235, 65));
                    }
                    spawnParticles(state, cr.pos, sf::Color(255, 220, 70), 30, 190.f, 7.f);
                    queueSound(state, SoundId::StealSuccess);
                    checkContractCompletion(state, p.id, ContractType::OpenCrate);
                }
                break;
            }
        }
        if (!beingOpened) {
            cr.openerPlayerId = -1;
            cr.openProgress = std::max(0.f, cr.openProgress - dt * 0.6f);
        }
    }

    // 4. Leader Bounty tracking
    if (state.bountyPlayerId < 0 && state.elapsedTime > 25.f) {
        int leaderId = -1;
        double bestInc = 55.0;
        for (const auto& p : state.players) {
            double inc = getPlayerIncomePerSec(state, p.id);
            if (inc > bestInc) {
                bestInc = inc;
                leaderId = p.id;
            }
        }
        if (leaderId >= 0) {
            state.bountyPlayerId = leaderId;
            state.bountyReward = 250;
            pushToast(state, "BOUNTY ON LEADER: " + state.players[leaderId].name + " (+$250 for BONK or Steal!)", sf::Color(255, 200, 65));
        }
    }
}

void startNewMatch(GameState& state) {
    state.screen = GameScreen::Playing;
    state.activeModal = ActiveModal::None;
    state.modalPlayerId = state.localPlayerId;
    state.scoreSavedThisMatch = false;

    state.elapsedTime = 0.f;
    state.matchTimeRemaining = static_cast<float>(state.settings.matchDurationSeconds);
    state.nextCreatureId = 1;

    state.players.clear();
    state.bases.clear();
    state.creatures.clear();
    state.projectiles.clear();
    state.obstacles.clear();
    state.particles.clear();
    state.dashGhosts.clear();
    state.floatingTexts.clear();
    state.toasts.clear();
    state.scoreboard.clear();
    state.soundQueue.clear();
    state.mapZones.clear();
    state.powerUps.clear();
    state.powerUpSpawnTimer = 10.f;
    state.mysteryCrate = MysteryCrate{};
    state.mysteryCrate.spawnTimer = 28.f;
    state.bountyPlayerId = -1;
    state.bountyReward = 250;

    state.activeEvent = RandomEventType::None;
    state.upcomingEvent = RandomEventType::None;
    state.eventWarningTimer = 0.f;
    state.eventDurationTimer = 0.f;
    state.eventCooldownTimer = (state.settings.matchDurationSeconds <= 200) ? 35.f : 75.f;
    state.rainSpawnTimer = 0.f;
    state.screenShakeTimer = 0.f;
    state.screenShakeIntensity = 0.f;

    int numPlayers = std::clamp(state.settings.totalPlayers, Config::MIN_PLAYERS, Config::MAX_PLAYERS);
    int topCount = (numPlayers + 1) / 2;
    int botCount = numPlayers / 2;

    // Scale arena size cleanly so 2..10 bases fit with generous spacing & combat lanes
    if (topCount <= 2) {
        state.worldWidth = 1600.f;
        state.worldHeight = 1200.f;
    } else if (topCount == 3) {
        state.worldWidth = 1760.f;
        state.worldHeight = 1240.f;
    } else if (topCount == 4) {
        state.worldWidth = 1980.f;
        state.worldHeight = 1280.f;
    } else {
        state.worldWidth = 2320.f;
        state.worldHeight = 1320.f;
    }

    // Central Market Safe Zone (always centered!)
    state.marketZone = sf::FloatRect(state.worldWidth * 0.5f - 140.f,
                                     state.worldHeight * 0.5f - 110.f,
                                     280.f, 220.f);

    // 10 Distinct Team Colors & Fun Bot Names
    const sf::Color teamColors[10] = {
        sf::Color(70, 150, 255),   // 0 Blue (P1)
        sf::Color(245, 85, 85),    // 1 Red (P2 / Bot)
        sf::Color(75, 215, 115),   // 2 Green
        sf::Color(250, 200, 65),   // 3 Yellow
        sf::Color(190, 95, 255),   // 4 Purple
        sf::Color(65, 225, 235),   // 5 Cyan
        sf::Color(255, 135, 55),   // 6 Orange
        sf::Color(255, 105, 180),  // 7 Pink
        sf::Color(165, 240, 75),   // 8 Lime
        sf::Color(255, 130, 130)   // 9 Coral
    };
    const char* botNames[10] = {
        "You (P1)", "RizzBot", "SigmaBot", "OhioBot", "SkibidiBot",
        "MewingBot", "AuraBot", "GyattBot", "FanumBot", "GrimaceBot"
    };

    auto computeRowX = [&](int idxInRow, int countInRow) -> float {
        if (countInRow <= 1) {
            return state.worldWidth * 0.5f - Config::BASE_WIDTH * 0.5f;
        }
        float usable = state.worldWidth - 2.f * Config::BASE_MARGIN - static_cast<float>(countInRow) * Config::BASE_WIDTH;
        float gap = usable / static_cast<float>(countInRow - 1);
        return Config::BASE_MARGIN + static_cast<float>(idxInRow) * (Config::BASE_WIDTH + gap);
    };

    for (int i = 0; i < numPlayers; ++i) {
        bool isTop = (i < topCount);
        int idxInRow = isTop ? i : (i - topCount);
        int countInRow = isTop ? topCount : botCount;

        float bx = computeRowX(idxInRow, countInRow);
        float by = isTop ? Config::BASE_MARGIN : (state.worldHeight - Config::BASE_MARGIN - Config::BASE_HEIGHT);

        Base b;
        b.ownerId = i;
        b.doorOnBottom = isTop;
        b.color = teamColors[i % 10];
        b.bounds = sf::FloatRect(bx, by, Config::BASE_WIDTH, Config::BASE_HEIGHT);
        b.maxSlots = Config::INITIAL_SLOTS;
        b.securityLevel = 1;

        float doorW = 122.f;
        float doorX = b.bounds.left + b.bounds.width - doorW - 26.f;
        float doorY = isTop ? (b.bounds.top + b.bounds.height - 16.f) : b.bounds.top;
        b.doorRect = sf::FloatRect(doorX, doorY, doorW, 16.f);

        if (isTop) {
            b.vaultPos = {b.bounds.left + 68.f, b.bounds.top + b.bounds.height - 54.f};
            b.upgradePos = {b.bounds.left + 154.f, b.bounds.top + b.bounds.height - 54.f};
            b.spawnPos = {doorX + doorW * 0.5f, b.bounds.top + b.bounds.height - 62.f};
        } else {
            b.vaultPos = {b.bounds.left + 68.f, b.bounds.top + 54.f};
            b.upgradePos = {b.bounds.left + 154.f, b.bounds.top + 54.f};
            b.spawnPos = {doorX + doorW * 0.5f, b.bounds.top + 62.f};
        }

        // 10 slot positions (2 rows of 5 inside 380x300 base)
        float row0Y = isTop ? (b.bounds.top + 68.f) : (b.bounds.top + 148.f);
        float row1Y = isTop ? (b.bounds.top + 150.f) : (b.bounds.top + 232.f);
        for (int s = 0; s < Config::MAX_SLOTS; ++s) {
            int col = s % 5;
            int row = s / 5;
            float sx = b.bounds.left + 58.f + static_cast<float>(col) * 66.f;
            float sy = (row == 0) ? row0Y : row1Y;
            b.slotPositions.push_back({sx, sy});
        }

        addBaseWalls(state, b, isTop, false);
        state.bases.push_back(b);

        Player p;
        p.id = i;
        p.color = teamColors[i % 10];
        p.pos = b.spawnPos;
        p.money = Config::STARTING_MONEY;
        p.totalEarned = Config::STARTING_MONEY;
        p.isBot = (i >= 1);
        if (state.settings.mode == GameMode::Local2P && i == 1) {
            p.isBot = false;
            p.name = "Player 2";
        } else {
            p.name = botNames[i % 10];
        }
        p.botArchetype = static_cast<BotArchetype>(i % 4);
        p.botOrbitSign = (i % 2 == 0) ? 1.f : -1.f;
        p.botDecisionTimer = randFloat(0.2f, 0.7f);
        assignNewContract(p);
        state.players.push_back(p);
    }

    // Generate themed map obstacles, interactive map zones, and A* Navigation Grid
    generateMapObstacles(state);
    generateMapZones(state);
    buildNavGrid(state);

    // Give each player 2 starter creatures so income & stealing begin immediately!
    for (int i = 0; i < numPlayers; ++i) {
        spawnCreatureInBase(state, i, CreatureSpecies::BananiniCriminalini, Mutation::None);
        CreatureSpecies second = (i % 2 == 0) ? CreatureSpecies::Fridgerino : CreatureSpecies::PigeonioMafia;
        spawnCreatureInBase(state, i, second, Mutation::None);
        state.players[i].flexSpecies = second;
    }

    refreshMarket(state, false);
    const MapDef& mDef = Config::getMapDef(state.settings.mapId);
    pushToast(state, std::string("MAP: ") + mDef.name + " (" + std::to_string(numPlayers) + " Players) - Let the Heists begin!", sf::Color(255, 230, 90));
}

void updateGame(GameState& state, float dt,
                const std::vector<sf::Vector2f>& moveInputs,
                const std::vector<bool>& stealHeld,
                const std::vector<bool>& dashPressed,
                const std::vector<bool>& flexPressed,
                const std::vector<bool>& doorPressed,
                const std::vector<bool>& bonkPressed,
                const std::vector<bool>& sellPressed) {
    if (state.screen != GameScreen::Playing) return;

    state.elapsedTime += dt;
    state.matchTimeRemaining -= dt;
    if (state.matchTimeRemaining <= 0.f) {
        state.matchTimeRemaining = 0.f;
        calculateScoreboard(state);
        recordMatchHighScore(state);
        state.screen = GameScreen::GameOver;
        state.activeModal = ActiveModal::None;
        queueSound(state, SoundId::Victory);
        return;
    }

    // Gather combined inputs (human + remote + bot AI)
    std::vector<bool> allStealHeld(state.players.size(), false);

    for (size_t i = 0; i < state.players.size(); ++i) {
        Player& p = state.players[i];
        sf::Vector2f moveIn{0.f, 0.f};
        bool stealIn = false;
        bool dashIn = false;
        bool flexIn = false;
        bool doorIn = false;
        bool bonkIn = false;
        bool sellIn = false;

        if (p.isBot) {
            updateBotAI(state, p, dt, moveIn, stealIn, dashIn, flexIn, doorIn, bonkIn);
        } else {
            if (i < moveInputs.size()) moveIn = moveInputs[i];
            if (i < stealHeld.size()) stealIn = stealHeld[i];
            if (i < dashPressed.size()) dashIn = dashPressed[i];
            if (i < flexPressed.size()) flexIn = flexPressed[i];
            if (i < doorPressed.size()) doorIn = doorPressed[i];
            if (i < bonkPressed.size()) bonkIn = bonkPressed[i];
            if (i < sellPressed.size()) sellIn = sellPressed[i];
        }

        allStealHeld[i] = stealIn;
        updatePlayerPhysics(state, p, dt, moveIn, dashIn, flexIn, doorIn, bonkIn);
        if (sellIn) {
            sellNearestOwnedCreature(state, p.id);
        }
    }

    // Update systems
    updateEconomy(state, dt);
    updateCreatures(state, dt);
    updateProjectiles(state, dt);
    updateStealing(state, dt, allStealHeld);
    updateRandomEvents(state, dt);
    updateMapZonesAndDrops(state, dt, allStealHeld);

    // Update particles & Dash afterimages
    for (auto& dg : state.dashGhosts) {
        dg.life -= dt;
    }
    state.dashGhosts.erase(
        std::remove_if(state.dashGhosts.begin(), state.dashGhosts.end(),
                       [](const DashGhost& dg) { return dg.life <= 0.f; }),
        state.dashGhosts.end());

    for (auto& pt : state.particles) {
        pt.pos += pt.vel * dt;
        pt.vel *= (1.f - 2.5f * dt);
        pt.life -= dt;
    }
    state.particles.erase(
        std::remove_if(state.particles.begin(), state.particles.end(),
                       [](const Particle& pt) { return pt.life <= 0.f; }),
        state.particles.end());

    // Update floating texts
    for (auto& ft : state.floatingTexts) {
        ft.pos.y -= 38.f * dt;
        ft.life -= dt;
    }
    state.floatingTexts.erase(
        std::remove_if(state.floatingTexts.begin(), state.floatingTexts.end(),
                       [](const FloatingText& ft) { return ft.life <= 0.f; }),
        state.floatingTexts.end());

    // Update toasts
    for (auto& tm : state.toasts) {
        tm.timer -= dt;
    }
    state.toasts.erase(
        std::remove_if(state.toasts.begin(), state.toasts.end(),
                       [](const ToastMessage& tm) { return tm.timer <= 0.f; }),
        state.toasts.end());

    // Screen shake decay
    if (state.screenShakeTimer > 0.f) {
        state.screenShakeTimer = std::max(0.f, state.screenShakeTimer - dt);
        if (state.screenShakeTimer <= 0.f) state.screenShakeIntensity = 0.f;
    }
}

void calculateScoreboard(GameState& state) {
    state.scoreboard.clear();
    for (const auto& p : state.players) {
        PlayerScore ps;
        ps.playerId = p.id;
        ps.name = p.name;
        ps.color = p.color;
        ps.moneyEarned = p.totalEarned;
        ps.steals = p.stealsCompleted;
        ps.rarestRarity = Rarity::Common;
        ps.rarestName = "None";

        int bestRarityRank = -1;
        double bestSingleVal = 0.0;

        for (const auto& c : state.creatures) {
            if (c.ownerId == p.id) {
                double val = getCreatureMarketValue(c);
                ps.creatureValue += val;
                const CreatureDef& def = Config::getCreatureDef(c.species);
                int rank = static_cast<int>(def.rarity);
                if (rank > bestRarityRank || (rank == bestRarityRank && val > bestSingleVal)) {
                    bestRarityRank = rank;
                    bestSingleVal = val;
                    ps.rarestRarity = def.rarity;
                    std::string mutPrefix = Config::getMutationName(c.mutation);
                    ps.rarestName = mutPrefix.empty() ? def.shortName : (mutPrefix + " " + def.shortName);
                }
            }
        }

        int rarityBonus = 0;
        if (bestRarityRank == 0) rarityBonus = 50;
        else if (bestRarityRank == 1) rarityBonus = 150;
        else if (bestRarityRank == 2) rarityBonus = 400;
        else if (bestRarityRank == 3) rarityBonus = 1000;

        ps.totalScore = static_cast<int>(ps.creatureValue / 10.0)
                      + static_cast<int>(ps.moneyEarned / 20.0)
                      + ps.steals * 250
                      + rarityBonus;

        state.scoreboard.push_back(ps);
    }

    std::sort(state.scoreboard.begin(), state.scoreboard.end(),
              [](const PlayerScore& a, const PlayerScore& b) {
                  return a.totalScore > b.totalScore;
              });
}
