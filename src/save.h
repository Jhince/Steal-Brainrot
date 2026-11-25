#pragma once

#include "types.h"

void loadSettings(GameSettings& settings);
void saveSettings(const GameSettings& settings);

void loadHighScores(std::vector<HighScoreEntry>& highScores);
void saveHighScores(const std::vector<HighScoreEntry>& highScores);
void recordMatchHighScore(GameState& state);
