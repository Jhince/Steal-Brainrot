#pragma once

#include "types.h"

Mutation rollMutation(bool boosted67);
void refreshMarket(GameState& state, bool guaranteedRare67 = false);
bool rerollMarket(GameState& state, int playerId);
bool buyMarketOffer(GameState& state, int playerId, int offerIndex);
bool tryBuyNearestMarketPedestal(GameState& state, int playerId);

bool sellNearestOwnedCreature(GameState& state, int playerId);
bool sellWeakestOwnedCreature(GameState& state, int playerId);
bool canFuseAnyCreatures(const GameState& state, int playerId, std::string* outPreview = nullptr);
bool fuseDuplicateCreatures(GameState& state, int playerId);

bool isPlayerNearMarket(const GameState& state, int playerId);
bool isPlayerNearOwnUpgrade(const GameState& state, int playerId);

bool upgradeBaseSlots(GameState& state, int playerId);
bool upgradePlayerSpeed(GameState& state, int playerId);
bool upgradePlayerDash(GameState& state, int playerId);
bool upgradeBaseSecurity(GameState& state, int playerId);
bool upgradeCreatureLevel(GameState& state, int playerId, int creatureId = -1);

void updateEconomy(GameState& state, float dt);
