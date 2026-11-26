#pragma once

#include "types.h"

void buildNavGrid(GameState& state);
bool findPathAStar(const NavGrid& grid, sf::Vector2f start, sf::Vector2f goal, std::vector<sf::Vector2f>& outPath);
void updateBotAI(GameState& state, Player& bot, float dt, sf::Vector2f& outMove,
                 bool& outSteal, bool& outDash, bool& outFlex, bool& outDoor, bool& outBonk);
const char* getDifficultyName(BotDifficulty diff);
const char* getArchetypeName(BotArchetype arch);
