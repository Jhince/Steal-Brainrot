#pragma once

#include "types.h"
#include <SFML/Graphics.hpp>
#include <array>

struct TextureBank {
    std::array<sf::Texture, static_cast<size_t>(CreatureSpecies::Count)> creatureTex;
    std::array<bool, static_cast<size_t>(CreatureSpecies::Count)> hasCreatureTex{};

    std::array<sf::Texture, static_cast<size_t>(MapId::Count)> floorTex;
    std::array<bool, static_cast<size_t>(MapId::Count)> hasFloorTex{};

    // Procedurally generated smooth lighting & shadow textures
    sf::Texture glowTex;
    sf::Texture shadowTex;
};

void initTextureBank(TextureBank& bank);
