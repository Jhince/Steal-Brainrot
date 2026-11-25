#pragma once

#include "types.h"

void updateRandomEvents(GameState& state, float dt);
void triggerRandomEvent(GameState& state, RandomEventType type);
float getEventSpeedMultiplier(RandomEventType e);
float getEventFireRateMultiplier(RandomEventType e);
float getEventIncomeMultiplier(RandomEventType e);
float getEventCounterRangeMultiplier(RandomEventType e);
