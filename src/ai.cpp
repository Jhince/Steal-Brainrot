#include "ai.h"
#include "config.h"
#include "creature.h"
#include "economy.h"
#include "game.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace {
    struct DiffParams {
        float repathInterval;     // How often A* refreshes for moving targets
        float dodgeChance;        // Probability of dodging incoming projectiles
        float flexChance;         // Probability of using Counter-Brainrot Flex
        float chaseRange;         // How far bot chases a thief carrying its creature
        float orbitSpeedFactor;   // How actively bot weaves around target while stealing
        float retreatHpThreshold; // HP below which bot retreats to heal
        bool useDashForTravel;
    };

    DiffParams getDiffParams(BotDifficulty d) {
        switch (d) {
            case BotDifficulty::Easy:
                return {0.85f, 0.42f, 0.35f, 360.f, 0.45f, 22.f, false};
            case BotDifficulty::Hard:
                return {0.25f, 0.96f, 1.00f, 1600.f, 1.00f, 38.f, true};
            case BotDifficulty::Normal:
            default:
                return {0.45f, 0.75f, 0.78f, 900.f, 0.80f, 30.f, true};
        }
    }

    inline int cellIdx(const NavGrid& g, int col, int row) {
        return row * g.cols + col;
    }

    inline bool isCellValid(const NavGrid& g, int col, int row) {
        return col >= 0 && col < g.cols && row >= 0 && row < g.rows;
    }

    inline bool isWalkable(const NavGrid& g, int col, int row) {
        if (!isCellValid(g, col, row)) return false;
        return g.blocked[cellIdx(g, col, row)] == 0;
    }

    sf::Vector2i worldToCell(const NavGrid& g, sf::Vector2f p) {
        int c = std::clamp(static_cast<int>(p.x / g.cellSize), 0, std::max(0, g.cols - 1));
        int r = std::clamp(static_cast<int>(p.y / g.cellSize), 0, std::max(0, g.rows - 1));
        return {c, r};
    }

    sf::Vector2f cellToWorld(const NavGrid& g, int col, int row) {
        return {(static_cast<float>(col) + 0.5f) * g.cellSize,
                (static_cast<float>(row) + 0.5f) * g.cellSize};
    }

    sf::Vector2i findNearestWalkable(const NavGrid& g, sf::Vector2i c) {
        if (isWalkable(g, c.x, c.y)) return c;
        for (int rad = 1; rad <= 5; ++rad) {
            for (int dy = -rad; dy <= rad; ++dy) {
                for (int dx = -rad; dx <= rad; ++dx) {
                    if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
                    if (isWalkable(g, c.x + dx, c.y + dy)) {
                        return {c.x + dx, c.y + dy};
                    }
                }
            }
        }
        return c;
    }

    bool isPointClearOfWalls(const GameState& state, sf::Vector2f pt, float radius) {
        if (pt.x < radius + 8.f || pt.x > state.worldWidth - radius - 8.f ||
            pt.y < radius + 8.f || pt.y > state.worldHeight - radius - 8.f) {
            return false;
        }
        for (const auto& obs : state.obstacles) {
            sf::FloatRect pad(obs.left - radius, obs.top - radius, obs.width + radius * 2.f, obs.height + radius * 2.f);
            if (pad.contains(pt)) return false;
        }
        return true;
    }

    int findBestAffordableOffer(const GameState& state, const Player& bot) {
        if (findFreeBaseSlot(state, bot.id) < 0) return -1;
        int bestIdx = -1;
        float bestVal = -1.f;
        for (size_t i = 0; i < state.marketOffers.size(); ++i) {
            const auto& off = state.marketOffers[i];
            if (off.sold || static_cast<double>(off.price) > bot.money) continue;
            const CreatureDef& def = Config::getCreatureDef(off.species);
            float inc = def.baseIncome * Config::getMutationMultiplier(off.mutation);
            // Prefer higher-income & mutated creatures
            float score = inc * 2.0f + static_cast<float>(off.price) * 0.1f;
            if (score > bestVal) {
                bestVal = score;
                bestIdx = static_cast<int>(i);
            }
        }
        return bestIdx;
    }

    bool canAffordAnyUpgrade(const GameState& state, const Player& bot) {
        const Base& b = state.bases[bot.id];
        int slotPurch = b.maxSlots - Config::INITIAL_SLOTS;
        if (slotPurch < 4 && bot.money >= Config::SLOT_UPGRADE_COSTS[slotPurch]) return true;
        if (bot.speedLevel < 5 && bot.money >= Config::SPEED_UPGRADE_COSTS[bot.speedLevel - 1]) return true;
        if (bot.dashLevel < 5 && bot.money >= Config::DASH_UPGRADE_COSTS[bot.dashLevel - 1]) return true;
        if (b.securityLevel < 5 && bot.money >= Config::SECURITY_UPGRADE_COSTS[b.securityLevel - 1]) return true;
        for (const auto& c : state.creatures) {
            if (c.ownerId == bot.id && !c.isBeingCarried && c.level < 3) {
                const CreatureDef& d = Config::getCreatureDef(c.species);
                int cost = static_cast<int>(d.baseCost * (c.level == 1 ? 0.75f : 1.35f));
                if (bot.money >= cost) return true;
            }
        }
        return false;
    }

    bool botOwnsCounterFor(const GameState& state, int botId, CreatureSpecies targetSpecies, CreatureSpecies& outFlexSp) {
        const CreatureDef& tDef = Config::getCreatureDef(targetSpecies);
        for (const auto& c : state.creatures) {
            if (c.ownerId == botId && isCounteredBy(tDef, c.species)) {
                outFlexSp = c.species;
                return true;
            }
        }
        return false;
    }

    int pickBestStealTarget(const GameState& state, const Player& bot) {
        if (findFreeBaseSlot(state, bot.id) < 0) return -1;

        int bestId = -1;
        double bestScore = -1e9;
        bool hard = (state.settings.botDifficulty == BotDifficulty::Hard);

        for (const auto& c : state.creatures) {
            if (c.ownerId == bot.id || c.isBeingCarried || c.ownerId < 0) continue;

            double val = getCreatureMarketValue(c);
            float d = vecDist(bot.pos, c.pos);
            const Base& enemyBase = state.bases[c.ownerId];
            const Player& enemyOwner = state.players[c.ownerId];

            double score = val * 1.4 - static_cast<double>(d) * 0.22;

            // Bonus if bot owns the Counter-Brainrot for this creature!
            CreatureSpecies dummy = CreatureSpecies::BananiniCriminalini;
            if (botOwnsCounterFor(state, bot.id, c.species, dummy)) {
                score += (state.activeEvent == RandomEventType::CounterDay) ? 320.0 : 180.0;
            }

            // Opportunist / Hard bots strongly prefer bases where the owner is currently AWAY!
            bool ownerHome = enemyBase.bounds.contains(enemyOwner.pos);
            if (!ownerHome) {
                score += (bot.botArchetype == BotArchetype::Opportunist || hard) ? 240.0 : 95.0;
            } else {
                score -= 80.0;
            }

            // Avoid locked doors slightly
            if (enemyBase.doorLocked) score -= 180.0;
            score -= static_cast<double>(enemyBase.securityLevel - 1) * 40.0;

            // Small personality randomness so all bots don't mob the exact same creature
            score += static_cast<double>(randFloat(-45.f, 45.f));

            if (score > bestScore) {
                bestScore = score;
                bestId = c.id;
            }
        }
        return bestId;
    }

    void setBotGoalAndPath(const GameState& state, Player& bot, BotGoal goal, sf::Vector2f targetPos) {
        bot.botGoal = goal;
        bot.botGoalPos = targetPos;
        bot.botPath.clear();
        findPathAStar(state.navGrid, bot.pos, targetPos, bot.botPath);
        bot.botPathTimer = getDiffParams(state.settings.botDifficulty).repathInterval;
    }

    void chooseBotGoal(GameState& state, Player& bot) {
        const Base& ownBase = state.bases[bot.id];
        const DiffParams dp = getDiffParams(state.settings.botDifficulty);
        bool hasSlot = (findFreeBaseSlot(state, bot.id) >= 0);

        // 1. Urgent: Low HP -> retreat to safe zone or own base to heal
        if (static_cast<float>(bot.hp) < dp.retreatHpThreshold && !ownBase.bounds.contains(bot.pos) && !isPlayerInSafeZone(state, bot.pos)) {
            sf::Vector2f mktCenter(state.marketZone.left + state.marketZone.width * 0.5f,
                                   state.marketZone.top + state.marketZone.height * 0.5f);
            sf::Vector2f safeGoal = (vecDist(bot.pos, mktCenter) < vecDist(bot.pos, ownBase.spawnPos))
                                    ? mktCenter : ownBase.spawnPos;
            setBotGoalAndPath(state, bot, BotGoal::RetreatHeal, safeGoal);
            return;
        }

        // Utility scores for each strategic option
        double scoreCollect = 0.0;
        double scoreMarket = -1000.0;
        double scoreUpgrade = -1000.0;
        double scoreSteal = -1000.0;

        // A. Collect Vault
        if (ownBase.storedMoney >= 40.f) {
            scoreCollect = static_cast<double>(ownBase.storedMoney) * 0.95;
            if (state.activeEvent == RandomEventType::GoldenHour) scoreCollect *= 1.35;
            if (bot.botArchetype == BotArchetype::Tycoon) scoreCollect *= 1.30;
            if (bot.botArchetype == BotArchetype::Guardian) scoreCollect *= 1.15;
            scoreCollect -= static_cast<double>(vecDist(bot.pos, ownBase.vaultPos)) * 0.06;
        }

        // B. Buy from Market (ONLY if an affordable unsold offer actually exists!)
        int offerIdx = findBestAffordableOffer(state, bot);
        if (offerIdx >= 0) {
            const auto& off = state.marketOffers[offerIdx];
            const CreatureDef& def = Config::getCreatureDef(off.species);
            scoreMarket = 130.0 + static_cast<double>(def.baseIncome * Config::getMutationMultiplier(off.mutation)) * 2.4;
            if (state.activeEvent == RandomEventType::Rain67) scoreMarket += 220.0;
            if (bot.botArchetype == BotArchetype::Tycoon) scoreMarket += 110.0;
            scoreMarket -= static_cast<double>(vecDist(bot.pos, off.pedestalPos)) * 0.08;
        }

        // C. Upgrade Base / Stats / Level Up Creature
        if (canAffordAnyUpgrade(state, bot)) {
            scoreUpgrade = 115.0 + (!hasSlot ? 280.0 : 0.0);
            if (bot.botArchetype == BotArchetype::Tycoon) scoreUpgrade += 95.0;
            if (bot.botArchetype == BotArchetype::Guardian && ownBase.securityLevel < 4) scoreUpgrade += 120.0;
            scoreUpgrade -= static_cast<double>(vecDist(bot.pos, ownBase.upgradePos)) * 0.07;
        }

        // D. Steal Enemy Creature (ONLY if valid target exists & has free slot!)
        int stealTargetId = pickBestStealTarget(state, bot);
        if (stealTargetId >= 0) {
            const Creature* tc = findCreatureByIdConst(state, stealTargetId);
            if (tc) {
                scoreSteal = 140.0 + getCreatureMarketValue(*tc) * 0.45
                           - static_cast<double>(vecDist(bot.pos, tc->pos)) * 0.09;
                if (bot.botArchetype == BotArchetype::Raider) scoreSteal += 140.0;
                if (bot.botArchetype == BotArchetype::Opportunist) scoreSteal += 85.0;
                if (state.activeEvent == RandomEventType::CounterDay) scoreSteal += 110.0;
                if (state.activeEvent == RandomEventType::BrainrotRevolution && bot.hp < 75) scoreSteal -= 120.0;
            }
        } else if (!hasSlot && bot.money >= 360.0) {
            // Slots full and can't afford new slot yet -> sell weakest to keep growing!
            sellWeakestOwnedCreature(state, bot.id);
        }

        // Pick highest utility goal (guaranteed never Idle/AFK!)
        if (scoreSteal >= scoreCollect && scoreSteal >= scoreMarket && scoreSteal >= scoreUpgrade && stealTargetId >= 0) {
            const Creature* tc = findCreatureByIdConst(state, stealTargetId);
            bot.botTargetCreatureId = stealTargetId;
            setBotGoalAndPath(state, bot, BotGoal::StealCreature, tc->pos);
        } else if (scoreMarket >= scoreCollect && scoreMarket >= scoreUpgrade && offerIdx >= 0) {
            bot.botTargetOfferIdx = offerIdx;
            setBotGoalAndPath(state, bot, BotGoal::BuyMarket, state.marketOffers[offerIdx].pedestalPos);
        } else if (scoreUpgrade >= scoreCollect && scoreUpgrade > 0.0) {
            setBotGoalAndPath(state, bot, BotGoal::UpgradeBase, ownBase.upgradePos);
        } else {
            // Fallback: collect vault or patrol own base
            setBotGoalAndPath(state, bot, BotGoal::CollectVault, ownBase.vaultPos);
        }
    }

    sf::Vector2f followBotPath(const GameState& state, Player& bot, sf::Vector2f finalGoal) {
        while (!bot.botPath.empty() && vecDist(bot.pos, bot.botPath.front()) < 26.f) {
            bot.botPath.erase(bot.botPath.begin());
        }
        sf::Vector2f nextWp = bot.botPath.empty() ? finalGoal : bot.botPath.front();
        sf::Vector2f dir = vecNormalize(nextWp - bot.pos);
        (void)state;
        return dir;
    }
}

const char* getDifficultyName(BotDifficulty diff) {
    switch (diff) {
        case BotDifficulty::Easy:   return "EASY";
        case BotDifficulty::Hard:   return "HARD";
        case BotDifficulty::Normal:
        default:                    return "NORMAL";
    }
}

const char* getArchetypeName(BotArchetype arch) {
    switch (arch) {
        case BotArchetype::Raider:      return "Raider";
        case BotArchetype::Tycoon:      return "Tycoon";
        case BotArchetype::Guardian:    return "Guardian";
        case BotArchetype::Opportunist: return "Opportunist";
    }
    return "Raider";
}

void buildNavGrid(GameState& state) {
    NavGrid& g = state.navGrid;
    g.cellSize = 40.f;
    g.cols = std::max(1, static_cast<int>(std::ceil(state.worldWidth / g.cellSize)));
    g.rows = std::max(1, static_cast<int>(std::ceil(state.worldHeight / g.cellSize)));
    g.blocked.assign(static_cast<size_t>(g.cols * g.rows), 0);

    // Mark cells colliding with padded obstacles/walls as blocked
    const float pad = 11.f;
    for (int r = 0; r < g.rows; ++r) {
        for (int c = 0; c < g.cols; ++c) {
            sf::Vector2f center = cellToWorld(g, c, r);
            if (center.x < 18.f || center.x > state.worldWidth - 18.f ||
                center.y < 18.f || center.y > state.worldHeight - 18.f) {
                g.blocked[cellIdx(g, c, r)] = 1;
                continue;
            }
            for (const auto& obs : state.obstacles) {
                sf::FloatRect exp(obs.left - pad, obs.top - pad, obs.width + pad * 2.f, obs.height + pad * 2.f);
                if (exp.contains(center)) {
                    g.blocked[cellIdx(g, c, r)] = 1;
                    break;
                }
            }
        }
    }

    // Explicitly guarantee every base's doorway corridor is walkable!
    for (const auto& b : state.bases) {
        sf::FloatRect corridor(b.doorRect.left + 16.f, b.doorRect.top - 36.f,
                               b.doorRect.width - 32.f, b.doorRect.height + 72.f);
        for (int r = 0; r < g.rows; ++r) {
            for (int c = 0; c < g.cols; ++c) {
                if (corridor.contains(cellToWorld(g, c, r))) {
                    g.blocked[cellIdx(g, c, r)] = 0;
                }
            }
        }
    }
}

bool findPathAStar(const NavGrid& grid, sf::Vector2f start, sf::Vector2f goal, std::vector<sf::Vector2f>& outPath) {
    outPath.clear();
    if (grid.cols <= 0 || grid.rows <= 0) return false;

    sf::Vector2i s = findNearestWalkable(grid, worldToCell(grid, start));
    sf::Vector2i e = findNearestWalkable(grid, worldToCell(grid, goal));
    if (s == e) {
        outPath.push_back(goal);
        return true;
    }

    const int total = grid.cols * grid.rows;
    std::vector<float> gScore(static_cast<size_t>(total), std::numeric_limits<float>::infinity());
    std::vector<int> cameFrom(static_cast<size_t>(total), -1);
    std::vector<uint8_t> closed(static_cast<size_t>(total), 0);

    struct Node {
        float f;
        int idx;
        bool operator>(const Node& o) const { return f > o.f; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    int startIdx = cellIdx(grid, s.x, s.y);
    int goalIdx = cellIdx(grid, e.x, e.y);

    auto heuristic = [&](int c, int r) -> float {
        float dx = static_cast<float>(std::abs(c - e.x));
        float dy = static_cast<float>(std::abs(r - e.y));
        return (dx + dy) + (1.414f - 2.f) * std::min(dx, dy);
    };

    gScore[startIdx] = 0.f;
    open.push({heuristic(s.x, s.y), startIdx});

    const int dirs[8][2] = {
        {1,0}, {-1,0}, {0,1}, {0,-1},
        {1,1}, {1,-1}, {-1,1}, {-1,-1}
    };

    bool found = false;
    int expansions = 0;
    while (!open.empty() && expansions < 1600) {
        Node cur = open.top();
        open.pop();
        if (closed[cur.idx]) continue;
        closed[cur.idx] = 1;
        ++expansions;

        if (cur.idx == goalIdx) {
            found = true;
            break;
        }

        int cc = cur.idx % grid.cols;
        int cr = cur.idx / grid.cols;

        for (int d = 0; d < 8; ++d) {
            int nc = cc + dirs[d][0];
            int nr = cr + dirs[d][1];
            if (!isWalkable(grid, nc, nr)) continue;

            // Prevent diagonal corner cutting through wall edges
            if (d >= 4) {
                if (!isWalkable(grid, cc + dirs[d][0], cr) || !isWalkable(grid, cc, cr + dirs[d][1])) {
                    continue;
                }
            }

            int nIdx = cellIdx(grid, nc, nr);
            if (closed[nIdx]) continue;

            float stepCost = (d >= 4) ? 1.414f : 1.0f;
            float tentative = gScore[cur.idx] + stepCost;
            if (tentative < gScore[nIdx]) {
                cameFrom[nIdx] = cur.idx;
                gScore[nIdx] = tentative;
                open.push({tentative + heuristic(nc, nr), nIdx});
            }
        }
    }

    if (!found) {
        outPath.push_back(goal);
        return false;
    }

    // Reconstruct path from goal back to start
    std::vector<sf::Vector2f> rev;
    int trace = goalIdx;
    while (trace != -1 && trace != startIdx) {
        int c = trace % grid.cols;
        int r = trace / grid.cols;
        rev.push_back(cellToWorld(grid, c, r));
        trace = cameFrom[trace];
    }
    std::reverse(rev.begin(), rev.end());

    // Lightweight waypoint thinning: skip redundant colinear intermediate points
    for (size_t i = 0; i < rev.size(); ++i) {
        if (i == 0 || i + 1 == rev.size()) {
            outPath.push_back(rev[i]);
        } else {
            sf::Vector2f d1 = vecNormalize(rev[i] - rev[i - 1]);
            sf::Vector2f d2 = vecNormalize(rev[i + 1] - rev[i]);
            if (d1.x * d2.x + d1.y * d2.y < 0.99f) {
                outPath.push_back(rev[i]);
            }
        }
    }
    outPath.push_back(goal);
    return true;
}

void updateBotAI(GameState& state, Player& bot, float dt, sf::Vector2f& outMove,
                 bool& outSteal, bool& outDash, bool& outFlex, bool& outDoor, bool& outBonk) {
    outMove = {0.f, 0.f};
    outSteal = false;
    outDash = false;
    outFlex = false;
    outDoor = false;
    outBonk = false;

    if (bot.respawnTimer > 0.f) {
        bot.botGoal = BotGoal::Idle;
        bot.botPath.clear();
        return;
    }

    const DiffParams dp = getDiffParams(state.settings.botDifficulty);
    Base& ownBase = state.bases[bot.id];

    // Unstick burst if temporarily wedged
    if (bot.botUnstickTimer > 0.f) {
        bot.botUnstickTimer -= dt;
        outMove = bot.botUnstickDir;
        return;
    }

    // 1. Smart Door Defense: lock own door when alarm rings or Guardian spots intruder near door
    if (!ownBase.doorLocked && ownBase.doorCooldown <= 0.f) {
        bool alarmNear = (ownBase.alarmTimer > 0.f && vecDist(bot.pos, ownBase.spawnPos) < 280.f);
        bool guardianAlert = (bot.botArchetype == BotArchetype::Guardian && ownBase.bounds.contains(bot.pos) && ownBase.storedMoney > 120.f);
        if (alarmNear || (guardianAlert && state.settings.botDifficulty == BotDifficulty::Hard)) {
            outDoor = true;
        }
    }

    // 2. Opportunistic BONK against any intruder inside own base!
    if (bot.carryingCreatureId < 0 && bot.bonkCooldown <= 0.f && ownBase.bounds.contains(bot.pos)) {
        for (const auto& other : state.players) {
            if (other.id != bot.id && other.respawnTimer <= 0.f &&
                ownBase.bounds.contains(other.pos) && vecDist(bot.pos, other.pos) < Config::BONK_RANGE) {
                outMove = vecNormalize(other.pos - bot.pos);
                outBonk = true;
                return;
            }
        }
    }

    // 3. Priority Override A: Carrying stolen creature -> sprint straight home via A*!
    if (bot.carryingCreatureId >= 0) {
        if (bot.botGoal != BotGoal::ReturnStolen) {
            setBotGoalAndPath(state, bot, BotGoal::ReturnStolen, ownBase.spawnPos);
        }
        bot.botPathTimer -= dt;
        if (bot.botPathTimer <= 0.f) {
            findPathAStar(state.navGrid, bot.pos, ownBase.spawnPos, bot.botPath);
            bot.botPathTimer = dp.repathInterval;
        }
        outMove = followBotPath(state, bot, ownBase.spawnPos);
        if (dp.useDashForTravel && bot.dashCooldown <= 0.f && vecDist(bot.pos, ownBase.spawnPos) > 190.f) {
            outDash = true;
        }
    } else {
        // 4. Priority Override B: Thief carrying ONE OF THIS BOT'S creatures -> Chase & BONK!
        int thiefId = -1;
        for (const auto& other : state.players) {
            if (other.id == bot.id || other.carryingCreatureId < 0) continue;
            const Creature* carried = findCreatureByIdConst(state, other.carryingCreatureId);
            if (carried && carried->ownerId == bot.id && vecDist(bot.pos, other.pos) <= dp.chaseRange) {
                thiefId = other.id;
                break;
            }
        }

        if (thiefId >= 0) {
            const Player& thief = state.players[thiefId];
            if (bot.botGoal != BotGoal::ChaseThief || bot.botChasePlayerId != thiefId) {
                bot.botChasePlayerId = thiefId;
                setBotGoalAndPath(state, bot, BotGoal::ChaseThief, thief.pos);
            }
            bot.botPathTimer -= dt;
            if (bot.botPathTimer <= 0.f) {
                findPathAStar(state.navGrid, bot.pos, thief.pos, bot.botPath);
                bot.botPathTimer = dp.repathInterval;
            }
            outMove = followBotPath(state, bot, thief.pos);
            float d = vecDist(bot.pos, thief.pos);
            if (d < Config::BONK_RANGE - 6.f && bot.bonkCooldown <= 0.f) {
                outBonk = true;
            } else if (dp.useDashForTravel && d > 130.f && bot.dashCooldown <= 0.f) {
                outDash = true;
            }
        } else {
            // Clear chase/return states if finished
            if (bot.botGoal == BotGoal::ChaseThief || bot.botGoal == BotGoal::ReturnStolen) {
                bot.botGoal = BotGoal::Idle;
            }

            // Pick a goal immediately if Idle (ZERO AFK!)
            if (bot.botGoal == BotGoal::Idle) {
                chooseBotGoal(state, bot);
            }

            // Execute committed goal
            switch (bot.botGoal) {
                case BotGoal::RetreatHeal: {
                    outMove = followBotPath(state, bot, bot.botGoalPos);
                    if (bot.hp >= 75 || vecDist(bot.pos, bot.botGoalPos) < 45.f) {
                        if (bot.hp >= 75) {
                            bot.botGoal = BotGoal::Idle;
                            chooseBotGoal(state, bot);
                        }
                    }
                    break;
                }
                case BotGoal::CollectVault: {
                    outMove = followBotPath(state, bot, ownBase.vaultPos);
                    if (vecDist(bot.pos, ownBase.vaultPos) < 46.f || ownBase.storedMoney < 5.f) {
                        bot.botGoal = BotGoal::Idle;
                        chooseBotGoal(state, bot);
                    }
                    break;
                }
                case BotGoal::BuyMarket: {
                    bool offerValid = (bot.botTargetOfferIdx >= 0 &&
                                       bot.botTargetOfferIdx < static_cast<int>(state.marketOffers.size()) &&
                                       !state.marketOffers[bot.botTargetOfferIdx].sold &&
                                       static_cast<double>(state.marketOffers[bot.botTargetOfferIdx].price) <= bot.money &&
                                       findFreeBaseSlot(state, bot.id) >= 0);
                    if (!offerValid) {
                        // Offer bought by someone else or no longer affordable -> immediately re-pick!
                        int alt = findBestAffordableOffer(state, bot);
                        if (alt >= 0) {
                            bot.botTargetOfferIdx = alt;
                            setBotGoalAndPath(state, bot, BotGoal::BuyMarket, state.marketOffers[alt].pedestalPos);
                        } else {
                            bot.botGoal = BotGoal::Idle;
                            chooseBotGoal(state, bot);
                        }
                        break;
                    }
                    sf::Vector2f pedPos = state.marketOffers[bot.botTargetOfferIdx].pedestalPos;
                    outMove = followBotPath(state, bot, pedPos);
                    if (vecDist(bot.pos, pedPos) < 48.f || state.marketZone.contains(bot.pos)) {
                        if (vecDist(bot.pos, pedPos) < 52.f) {
                            buyMarketOffer(state, bot.id, bot.botTargetOfferIdx);
                            bot.botGoal = BotGoal::Idle;
                            chooseBotGoal(state, bot);
                        }
                    }
                    break;
                }
                case BotGoal::UpgradeBase: {
                    if (!canAffordAnyUpgrade(state, bot)) {
                        bot.botGoal = BotGoal::Idle;
                        chooseBotGoal(state, bot);
                        break;
                    }
                    outMove = followBotPath(state, bot, ownBase.upgradePos);
                    if (vecDist(bot.pos, ownBase.upgradePos) < 58.f) {
                        if (canFuseAnyCreatures(state, bot.id)) fuseDuplicateCreatures(state, bot.id);
                        else if (findFreeBaseSlot(state, bot.id) < 0) upgradeBaseSlots(state, bot.id);
                        else if (bot.botArchetype == BotArchetype::Guardian && ownBase.securityLevel < 5 && upgradeBaseSecurity(state, bot.id)) {}
                        else if (bot.botArchetype == BotArchetype::Raider && bot.speedLevel < 5 && upgradePlayerSpeed(state, bot.id)) {}
                        else if (upgradeCreatureLevel(state, bot.id, -1)) {}
                        else if (upgradePlayerSpeed(state, bot.id)) {}
                        else if (upgradePlayerDash(state, bot.id)) {}
                        else upgradeBaseSecurity(state, bot.id);

                        bot.botGoal = BotGoal::Idle;
                        chooseBotGoal(state, bot);
                    }
                    break;
                }
                case BotGoal::StealCreature: {
                    Creature* target = findCreatureById(state, bot.botTargetCreatureId);
                    if (!target || target->ownerId == bot.id || target->isBeingCarried ||
                        findFreeBaseSlot(state, bot.id) < 0) {
                        bot.botGoal = BotGoal::Idle;
                        chooseBotGoal(state, bot);
                        break;
                    }

                    Base& enemyBase = state.bases[target->ownerId];
                    sf::Vector2f doorCenter(enemyBase.doorRect.left + enemyBase.doorRect.width * 0.5f,
                                            enemyBase.doorRect.top + enemyBase.doorRect.height * 0.5f);
                    if (enemyBase.doorLocked && vecDist(bot.pos, doorCenter) < 88.f) {
                        outSteal = true; // Hack the locked door!
                        outMove = {0.f, 0.f};
                        break;
                    }

                    float d = vecDist(bot.pos, target->pos);
                    if (d < Config::STEAL_RANGE + 10.f || bot.stealingCreatureId == target->id) {
                        outSteal = true;

                        // Trigger Counter-Brainrot Flex if bot owns the counter!
                        if (bot.flexCooldown <= 0.f) {
                            CreatureSpecies counterSp = CreatureSpecies::BananiniCriminalini;
                            if (botOwnsCounterFor(state, bot.id, target->species, counterSp)) {
                                if (randFloat(0.f, 1.f) <= dp.flexChance) {
                                    bot.flexSpecies = counterSp;
                                    outFlex = true;
                                }
                            }
                        }

                        // ORBIT & WEAVE around the creature inside the Heist Tether to dodge shots!
                        sf::Vector2f radial = vecNormalize(bot.pos - target->pos);
                        if (vecLength(radial) < 0.01f) radial = {1.f, 0.f};
                        sf::Vector2f tangent(-radial.y * bot.botOrbitSign, radial.x * bot.botOrbitSign);
                        float idealDist = 86.f;
                        float radialPull = std::clamp((idealDist - d) / 45.f, -0.6f, 0.6f);
                        sf::Vector2f orbitDir = vecNormalize(tangent + radial * radialPull);

                        // Reverse orbit direction if about to bump a wall
                        if (!isPointClearOfWalls(state, bot.pos + orbitDir * 32.f, bot.radius)) {
                            bot.botOrbitSign = -bot.botOrbitSign;
                            orbitDir = vecNormalize(-tangent + radial * radialPull);
                        }
                        outMove = orbitDir * dp.orbitSpeedFactor;
                    } else {
                        outMove = followBotPath(state, bot, target->pos);
                        if (dp.useDashForTravel && bot.dashCooldown <= 0.f && d > 260.f &&
                            isPointClearOfWalls(state, bot.pos + outMove * 95.f, bot.radius)) {
                            outDash = true;
                        }
                    }
                    break;
                }
                default:
                    chooseBotGoal(state, bot);
                    break;
            }
        }
    }

    // 5. Smart Trajectory-Based Projectile & 67-Rain Dodging!
    for (const auto& pr : state.projectiles) {
        if (pr.ownerPlayerId == bot.id) continue;
        float d = vecDist(pr.pos, bot.pos);
        if (d < 115.f) {
            sf::Vector2f toBot = bot.pos - pr.pos;
            float speedSq = pr.vel.x * pr.vel.x + pr.vel.y * pr.vel.y;
            float dot = toBot.x * pr.vel.x + toBot.y * pr.vel.y;
            if (dot > 0.f && speedSq > 100.f) {
                // Closest point on projectile ray to bot
                float projT = dot / speedSq;
                sf::Vector2f closest = pr.pos + pr.vel * projT;
                if (vecDist(closest, bot.pos) < bot.radius + pr.radius + 14.f) {
                    if (bot.botDodgeTimer <= 0.f && randFloat(0.f, 1.f) <= dp.dodgeChance) {
                        sf::Vector2f perp1 = vecNormalize({-pr.vel.y, pr.vel.x});
                        sf::Vector2f perp2 = -perp1;
                        // Pick the perpendicular direction that is clear of walls!
                        bool clear1 = isPointClearOfWalls(state, bot.pos + perp1 * 42.f, bot.radius);
                        bot.botDodgeDir = clear1 ? perp1 : perp2;
                        bot.botDodgeTimer = 0.24f;
                        bool heavyShot = (pr.type == ProjectileType::ExplosiveEgg ||
                                          pr.type == ProjectileType::Giant67 ||
                                          pr.type == ProjectileType::Rain67);
                        if (bot.dashCooldown <= 0.f && (d < 68.f || heavyShot)) {
                            outDash = true;
                        }
                    }
                    break;
                }
            }
        }
    }

    if (bot.botDodgeTimer > 0.f) {
        bot.botDodgeTimer -= dt;
        outMove = vecNormalize(outMove * 0.35f + bot.botDodgeDir * 0.95f);
    }

    // 6. Anti-Stuck Recovery: if barely moved while trying to travel, recompute A* & sidestep!
    if (!outSteal && vecLength(outMove) > 0.2f) {
        if (vecDist(bot.pos, bot.botLastPos) < 10.f) {
            bot.botStuckTimer += dt;
            if (bot.botStuckTimer > 0.55f) {
                bot.botStuckTimer = 0.f;
                bot.botUnstickTimer = 0.32f;
                sf::Vector2f perp(-outMove.y, outMove.x);
                bot.botUnstickDir = isPointClearOfWalls(state, bot.pos + perp * 36.f, bot.radius) ? perp : -perp;
                findPathAStar(state.navGrid, bot.pos, bot.botGoalPos, bot.botPath);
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
