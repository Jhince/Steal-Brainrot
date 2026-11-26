#pragma once

#include "types.h"

void triggerDash(GameState& state, Player& p, sf::Vector2f dir);
void triggerFlex(GameState& state, Player& p);
void triggerBonk(GameState& state, Player& p);
void cycleFlexSpecies(GameState& state, Player& p);
void updatePlayerPhysics(GameState& state, Player& p, float dt, sf::Vector2f moveInput,
                         bool dashPressed, bool flexPressed, bool doorPressed, bool bonkPressed);
void resolvePlayerCollisions(GameState& state, Player& p);
