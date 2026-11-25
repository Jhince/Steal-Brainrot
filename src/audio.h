#pragma once

#include "types.h"
#include <SFML/Audio.hpp>
#include <array>

struct AudioSystem {
    bool enabled = true;
    std::array<sf::SoundBuffer, static_cast<size_t>(SoundId::Count)> buffers;
    std::array<float, static_cast<size_t>(SoundId::Count)> lastPlayTime{};
    std::vector<sf::Sound> activeSounds;
};

void initAudio(AudioSystem& audio);
void processSoundQueue(AudioSystem& audio, GameState& state);
