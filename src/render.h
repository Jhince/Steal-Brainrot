#pragma once

#include "network.h"
#include "textures.h"
#include "types.h"

struct RenderContext {
    sf::Font font;
    bool fontLoaded = false;
    TextureBank textures;
    sf::View worldView;
    sf::View uiView;
};

bool initRenderer(RenderContext& rc);
void renderFrame(sf::RenderWindow& window, RenderContext& rc, const GameState& state, sf::Vector2f mouseUi);
void handleMenuClick(GameState& state, NetworkState& net, sf::Vector2f mousePos);
void handleModalClick(GameState& state, NetworkState& net, sf::Vector2f mousePos);
