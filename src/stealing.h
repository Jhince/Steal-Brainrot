#pragma once

#include "types.h"

void updateStealing(GameState& state, float dt, const std::vector<bool>& stealHeld);
void dropCarriedCreature(GameState& state, Player& carrier, bool knockedByHit);
void tryToggleBaseDoor(GameState& state, int playerId);
