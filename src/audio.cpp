#include "audio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {
    constexpr unsigned int SAMPLE_RATE = 44100;
    constexpr float PI = 3.14159265f;

    void synthesizeTone(sf::SoundBuffer& buf, float durationSec, float startFreq, float endFreq,
                        int waveType, float gain = 0.35f) {
        size_t count = static_cast<size_t>(durationSec * SAMPLE_RATE);
        std::vector<sf::Int16> samples(count);
        float phase = 0.f;
        uint32_t noiseSeed = 1337u;

        for (size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(count);
            float freq = startFreq + (endFreq - startFreq) * t;
            phase += 2.f * PI * freq / static_cast<float>(SAMPLE_RATE);

            float env = 1.f;
            if (t < 0.05f) env = t / 0.05f;
            else env = std::pow(1.f - t, 1.3f);

            float sample = 0.f;
            if (waveType == 0) { // Sine
                sample = std::sin(phase);
            } else if (waveType == 1) { // Square (retro)
                sample = (std::sin(phase) >= 0.f) ? 0.7f : -0.7f;
            } else if (waveType == 2) { // Noise + low rumble (explosion)
                noiseSeed = noiseSeed * 1664525u + 1013904223u;
                float n = (static_cast<float>((noiseSeed >> 16) & 0xFFFF) / 32768.f) - 1.f;
                sample = n * 0.75f + std::sin(phase) * 0.45f;
            } else { // Silly wobble FM
                sample = std::sin(phase + std::sin(phase * 0.25f) * 2.5f);
            }

            float val = std::clamp(sample * env * gain, -1.f, 1.f);
            samples[i] = static_cast<sf::Int16>(val * 32000.f);
        }

        buf.loadFromSamples(samples.data(), samples.size(), 1, SAMPLE_RATE);
    }

    void synthesizeFanfare(sf::SoundBuffer& buf, const std::vector<float>& notes, float noteDur, int waveType) {
        size_t perNote = static_cast<size_t>(noteDur * SAMPLE_RATE);
        std::vector<sf::Int16> samples(perNote * notes.size(), 0);
        for (size_t n = 0; n < notes.size(); ++n) {
            float phase = 0.f;
            for (size_t i = 0; i < perNote; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(perNote);
                phase += 2.f * PI * notes[n] / static_cast<float>(SAMPLE_RATE);
                float env = (t < 0.08f) ? (t / 0.08f) : std::pow(1.f - t, 0.9f);
                float s = (waveType == 1) ? ((std::sin(phase) >= 0.f) ? 0.6f : -0.6f) : std::sin(phase);
                samples[n * perNote + i] = static_cast<sf::Int16>(std::clamp(s * env * 0.35f, -1.f, 1.f) * 32000.f);
            }
        }
        buf.loadFromSamples(samples.data(), samples.size(), 1, SAMPLE_RATE);
    }
}

void initAudio(AudioSystem& audio) {
    // Load optional external WAVs if user adds custom ones, otherwise synthesize crisp retro SFX
    auto loadOrSynth = [&](SoundId id, const char* filename, auto synthFn) {
        size_t idx = static_cast<size_t>(id);
        std::string path = std::string("assets/sounds/") + filename;
        if (!audio.buffers[idx].loadFromFile(path)) {
            synthFn(audio.buffers[idx]);
        }
    };

    loadOrSynth(SoundId::Coin, "coin.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {880.f, 1320.f}, 0.075f, 0);
    });
    loadOrSynth(SoundId::Buy, "buy.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {523.f, 659.f, 784.f}, 0.08f, 1);
    });
    loadOrSynth(SoundId::Error, "error.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.18f, 190.f, 120.f, 1, 0.28f);
    });
    loadOrSynth(SoundId::Dash, "dash.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.14f, 620.f, 210.f, 2, 0.28f);
    });
    loadOrSynth(SoundId::Shoot, "shoot.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.09f, 520.f, 220.f, 1, 0.18f);
    });
    loadOrSynth(SoundId::Hit, "hit.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.15f, 260.f, 95.f, 2, 0.35f);
    });
    loadOrSynth(SoundId::Explosion, "explosion.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.35f, 150.f, 45.f, 2, 0.45f);
    });
    loadOrSynth(SoundId::StealStart, "steal_start.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.16f, 320.f, 640.f, 3, 0.25f);
    });
    loadOrSynth(SoundId::StealSuccess, "steal_success.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {523.f, 659.f, 784.f, 1046.f}, 0.09f, 0);
    });
    loadOrSynth(SoundId::Alarm, "alarm.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {860.f, 620.f, 860.f, 620.f}, 0.10f, 1);
    });
    loadOrSynth(SoundId::EventStart, "event.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {392.f, 494.f, 587.f, 784.f}, 0.11f, 1);
    });
    loadOrSynth(SoundId::Flex, "flex.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.28f, 300.f, 920.f, 3, 0.35f);
    });
    loadOrSynth(SoundId::DoorLock, "door.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.16f, 440.f, 280.f, 1, 0.30f);
    });
    loadOrSynth(SoundId::Victory, "victory.wav", [](sf::SoundBuffer& b) {
        synthesizeFanfare(b, {523.f, 659.f, 784.f, 659.f, 1046.f}, 0.14f, 0);
    });
    loadOrSynth(SoundId::Bonk, "bonk.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.18f, 340.f, 95.f, 3, 0.45f);
    });
    loadOrSynth(SoundId::UiClick, "click.wav", [](sf::SoundBuffer& b) {
        synthesizeTone(b, 0.055f, 760.f, 1040.f, 0, 0.22f);
    });
}

void processSoundQueue(AudioSystem& audio, GameState& state) {
    // Prune finished sound channels
    audio.activeSounds.erase(
        std::remove_if(audio.activeSounds.begin(), audio.activeSounds.end(),
                       [](const sf::Sound& s) { return s.getStatus() == sf::Sound::Stopped; }),
        audio.activeSounds.end());

    if (!audio.enabled || state.settings.volume <= 0.5f) {
        state.soundQueue.clear();
        return;
    }

    auto getMinInterval = [](SoundId id) -> float {
        switch (id) {
            case SoundId::Coin:  return 0.35f;
            case SoundId::Shoot: return 0.08f;
            case SoundId::Hit:   return 0.12f;
            case SoundId::Error: return 0.25f;
            default:             return 0.06f;
        }
    };

    for (SoundId id : state.soundQueue) {
        if (audio.activeSounds.size() >= 20) break;
        size_t idx = static_cast<size_t>(id);
        if (idx < audio.buffers.size()) {
            float now = state.elapsedTime;
            if (now >= audio.lastPlayTime[idx] && (now - audio.lastPlayTime[idx]) < getMinInterval(id)) {
                continue;
            }
            audio.lastPlayTime[idx] = now;
            audio.activeSounds.emplace_back();
            sf::Sound& snd = audio.activeSounds.back();
            snd.setBuffer(audio.buffers[idx]);
            snd.setVolume(state.settings.volume);
            snd.play();
        }
    }
    state.soundQueue.clear();
}
