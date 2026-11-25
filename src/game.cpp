#include "game.h"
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

void initGame(GameState& state) {
    state.screen = GameScreen::MainMenu;
    state.settings.mode = GameMode::SoloVsBots;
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
    state.floatingTexts.clear();
    state.toasts.clear();
    state.scoreboard.clear();
    state.soundQueue.clear();

    state.activeEvent = RandomEventType::None;
    state.upcomingEvent = RandomEventType::None;
    state.eventWarningTimer = 0.f;
    state.eventDurationTimer = 0.f;
    state.eventCooldownTimer = (state.settings.matchDurationSeconds <= 200) ? 35.f : 75.f;
    state.rainSpawnTimer = 0.f;
    state.screenShakeTimer = 0.f;
    state.screenShakeIntensity = 0.f;

    // Central Market Safe Zone
    state.marketZone = sf::FloatRect(660.f, 490.f, 280.f, 220.f);

    // 4 Corner Bases
    const sf::Color teamColors[4] = {
        sf::Color(70, 150, 255),   // Blue (P1)
        sf::Color(245, 85, 85),    // Red (P2 / Bot)
        sf::Color(75, 215, 115),   // Green (Bot)
        sf::Color(250, 200, 65)    // Yellow (Bot)
    };
    const char* botNames[4] = { "You (P1)", "RizzBot", "SigmaBot", "OhioBot" };

    const sf::Vector2f baseOrigins[4] = {
        {Config::BASE_MARGIN, Config::BASE_MARGIN},
        {Config::WORLD_WIDTH - Config::BASE_MARGIN - Config::BASE_WIDTH, Config::BASE_MARGIN},
        {Config::BASE_MARGIN, Config::WORLD_HEIGHT - Config::BASE_MARGIN - Config::BASE_HEIGHT},
        {Config::WORLD_WIDTH - Config::BASE_MARGIN - Config::BASE_WIDTH, Config::WORLD_HEIGHT - Config::BASE_MARGIN - Config::BASE_HEIGHT}
    };

    for (int i = 0; i < 4; ++i) {
        Base b;
        b.ownerId = i;
        b.color = teamColors[i];
        b.bounds = sf::FloatRect(baseOrigins[i].x, baseOrigins[i].y, Config::BASE_WIDTH, Config::BASE_HEIGHT);
        b.maxSlots = Config::INITIAL_SLOTS;
        b.securityLevel = 1;

        bool isTop = (i == 0 || i == 1);
        bool isLeft = (i == 0 || i == 2);

        float doorW = 130.f;
        float doorX = isLeft ? (b.bounds.left + 245.f) : (b.bounds.left + 45.f);
        float doorY = isTop ? (b.bounds.top + b.bounds.height - 16.f) : b.bounds.top;
        b.doorRect = sf::FloatRect(doorX, doorY, doorW, 16.f);

        if (isTop) {
            b.vaultPos = {b.bounds.left + 75.f, b.bounds.top + b.bounds.height - 58.f};
            b.upgradePos = {b.bounds.left + 165.f, b.bounds.top + b.bounds.height - 58.f};
            b.spawnPos = {doorX + doorW * 0.5f, b.bounds.top + b.bounds.height - 65.f};
        } else {
            b.vaultPos = {b.bounds.left + 75.f, b.bounds.top + 58.f};
            b.upgradePos = {b.bounds.left + 165.f, b.bounds.top + 58.f};
            b.spawnPos = {doorX + doorW * 0.5f, b.bounds.top + 65.f};
        }

        // 10 slot positions (2 rows of 5)
        float row0Y = isTop ? (b.bounds.top + 72.f) : (b.bounds.top + 162.f);
        float row1Y = isTop ? (b.bounds.top + 162.f) : (b.bounds.top + 252.f);
        for (int s = 0; s < Config::MAX_SLOTS; ++s) {
            int col = s % 5;
            int row = s / 5;
            float sx = b.bounds.left + 66.f + static_cast<float>(col) * 72.f;
            float sy = (row == 0) ? row0Y : row1Y;
            b.slotPositions.push_back({sx, sy});
        }

        addBaseWalls(state, b, isTop, isLeft);
        state.bases.push_back(b);

        // Player
        Player p;
        p.id = i;
        p.color = teamColors[i];
        p.pos = b.spawnPos;
        p.money = Config::STARTING_MONEY;
        p.totalEarned = Config::STARTING_MONEY;
        p.isBot = (i >= 1);
        if (state.settings.mode == GameMode::Local2P && i == 1) {
            p.isBot = false;
            p.name = "Player 2";
        } else {
            p.name = botNames[i];
        }
        p.botDecisionTimer = randFloat(0.4f, 1.4f);
        state.players.push_back(p);
    }

    // 4 Symmetric Mid-field Cover Pillars
    state.obstacles.push_back({530.f, 410.f, 56.f, 56.f});
    state.obstacles.push_back({1014.f, 410.f, 56.f, 56.f});
    state.obstacles.push_back({530.f, 734.f, 56.f, 56.f});
    state.obstacles.push_back({1014.f, 734.f, 56.f, 56.f});

    // Give each player 2 starter creatures so income & stealing begin immediately!
    for (int i = 0; i < 4; ++i) {
        spawnCreatureInBase(state, i, CreatureSpecies::BananiniCriminalini, Mutation::None);
        CreatureSpecies second = (i % 2 == 0) ? CreatureSpecies::Fridgerino : CreatureSpecies::PigeonioMafia;
        spawnCreatureInBase(state, i, second, Mutation::None);
        state.players[i].flexSpecies = second;
    }

    refreshMarket(state, false);
    pushToast(state, "STEAL MY BRAINROT! Collect Vault cash, buy in Market, raid enemy bases (Hold E)!", sf::Color(255, 230, 90));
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

    // Update particles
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
