#pragma once

#include "types.h"

// Math & Random utilities
float vecLength(sf::Vector2f v);
sf::Vector2f vecNormalize(sf::Vector2f v);
float vecDistSq(sf::Vector2f a, sf::Vector2f b);
float vecDist(sf::Vector2f a, sf::Vector2f b);
int randInt(int minVal, int maxVal);
float randFloat(float minVal, float maxVal);

// Visual feedback & sound queueing
void spawnParticles(GameState& state, sf::Vector2f pos, sf::Color color, int count, float speed, float size = 5.f);
void spawnFloatingText(GameState& state, sf::Vector2f pos, const std::string& text, sf::Color color, int fontSize = 18);
void pushToast(GameState& state, const std::string& text, sf::Color color = sf::Color::White);
void triggerScreenShake(GameState& state, float duration, float intensity);
void queueSound(GameState& state, SoundId id);

// Query helpers
Creature* findCreatureById(GameState& state, int creatureId);
const Creature* findCreatureByIdConst(const GameState& state, int creatureId);
int countOwnedCreatures(const GameState& state, int playerId);
int findFreeBaseSlot(const GameState& state, int playerId);
float getCreatureIncomePerSec(const Creature& c, RandomEventType activeEvent);
double getCreatureMarketValue(const Creature& c);
double getPlayerIncomePerSec(const GameState& state, int playerId);
bool isPlayerInSafeZone(const GameState& state, sf::Vector2f pos);

// Contracts & Bounty helpers
void assignNewContract(Player& p);
void checkContractCompletion(GameState& state, int playerId, ContractType completedType);
void claimBountyIfTarget(GameState& state, int hunterId, int victimId);

// Core lifecycle
void initGame(GameState& state);
void startNewMatch(GameState& state);
void updateGame(GameState& state, float dt,
                const std::vector<sf::Vector2f>& moveInputs,
                const std::vector<bool>& stealHeld,
                const std::vector<bool>& dashPressed,
                const std::vector<bool>& flexPressed,
                const std::vector<bool>& doorPressed,
                const std::vector<bool>& bonkPressed,
                const std::vector<bool>& sellPressed);
void calculateScoreboard(GameState& state);
