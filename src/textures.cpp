#include "textures.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace {
    void generateRadialTexture(sf::Texture& tex, unsigned int size, float power, sf::Uint8 r, sf::Uint8 g, sf::Uint8 b, float maxAlpha) {
        sf::Image img;
        img.create(size, size, sf::Color::Transparent);
        float half = static_cast<float>(size) * 0.5f;

        for (unsigned int y = 0; y < size; ++y) {
            for (unsigned int x = 0; x < size; ++x) {
                float dx = (static_cast<float>(x) + 0.5f - half) / half;
                float dy = (static_cast<float>(y) + 0.5f - half) / half;
                float dist = std::sqrt(dx * dx + dy * dy);
                if (dist < 1.f) {
                    float falloff = std::pow(1.f - dist, power);
                    sf::Uint8 alpha = static_cast<sf::Uint8>(std::clamp(falloff * maxAlpha, 0.f, 255.f));
                    img.setPixel(x, y, sf::Color(r, g, b, alpha));
                }
            }
        }
        tex.loadFromImage(img);
        tex.setSmooth(true);
    }
}

void initTextureBank(TextureBank& bank) {
    static const char* creatureFiles[static_cast<size_t>(CreatureSpecies::Count)] = {
        "assets/textures/creatures/bananini.png",
        "assets/textures/creatures/fridgerino.png",
        "assets/textures/creatures/pigeonio.png",
        "assets/textures/creatures/froggini.png",
        "assets/textures/creatures/cappuccinio.png",
        "assets/textures/creatures/sharkanini67.png",
        "assets/textures/creatures/the67god.png",
        "assets/textures/creatures/tralalero.png",
        "assets/textures/creatures/bombardiro.png",
        "assets/textures/creatures/tungtung.png"
    };

    for (size_t i = 0; i < bank.creatureTex.size(); ++i) {
        bank.hasCreatureTex[i] = bank.creatureTex[i].loadFromFile(creatureFiles[i]);
        if (bank.hasCreatureTex[i]) {
            bank.creatureTex[i].setSmooth(true);
        }
    }

    static const char* floorFiles[static_cast<size_t>(MapId::Count)] = {
        "assets/textures/floors/floor_classic.png",
        "assets/textures/floors/floor_frost.png",
        "assets/textures/floors/floor_volcano.png",
        "assets/textures/floors/floor_neon.png"
    };

    for (size_t i = 0; i < bank.floorTex.size(); ++i) {
        bank.hasFloorTex[i] = bank.floorTex[i].loadFromFile(floorFiles[i]);
        if (bank.hasFloorTex[i]) {
            bank.floorTex[i].setRepeated(true);
            bank.floorTex[i].setSmooth(true);
        }
    }

    // Soft radial white glow (tinted dynamically and drawn with sf::BlendAdd!)
    generateRadialTexture(bank.glowTex, 128, 2.2f, 255, 255, 255, 215.f);
    // Soft dark contact drop shadow
    generateRadialTexture(bank.shadowTex, 64, 1.7f, 0, 0, 0, 145.f);
}
