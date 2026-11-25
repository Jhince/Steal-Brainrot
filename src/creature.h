#pragma once

#include "types.h"

int spawnCreatureInBase(GameState& state, int ownerId, CreatureSpecies species, Mutation mutation);
bool isCounteredBy(const CreatureDef& def, CreatureSpecies otherSpecies);
void fireCreatureProjectile(GameState& state, Creature& c, sf::Vector2f targetPos);
void updateCreatures(GameState& state, float dt);
void updateProjectiles(GameState& state, float dt);
