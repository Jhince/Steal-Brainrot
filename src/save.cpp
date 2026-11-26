#include "save.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace {
    const char* SETTINGS_FILE = "settings.cfg";
    const char* HIGHSCORES_FILE = "highscores.txt";
    constexpr size_t MAX_HIGHSCORES = 5;
}

void loadSettings(GameSettings& settings) {
    std::ifstream in(SETTINGS_FILE);
    if (!in.is_open()) return;

    std::string key;
    while (in >> key) {
        if (key == "matchDuration") {
            int val = 180;
            if (in >> val && (val == 180 || val == 600 || val == 1500)) {
                settings.matchDurationSeconds = val;
            }
        } else if (key == "volume") {
            float v = 65.f;
            if (in >> v) settings.volume = std::clamp(v, 0.f, 100.f);
        } else if (key == "fullMapCamera") {
            int flag = 0;
            if (in >> flag) settings.fullMapCamera = (flag != 0);
        } else if (key == "lanIp") {
            std::string ip;
            if (in >> ip && !ip.empty()) settings.lanIp = ip;
        } else if (key == "totalPlayers") {
            int n = 4;
            if (in >> n) settings.totalPlayers = std::clamp(n, 2, 10);
        } else if (key == "mapId") {
            int m = 0;
            if (in >> m && m >= 0 && m < static_cast<int>(MapId::Count)) {
                settings.mapId = static_cast<MapId>(m);
            }
        } else if (key == "botDifficulty") {
            int d = 1;
            if (in >> d && d >= 0 && d <= 2) {
                settings.botDifficulty = static_cast<BotDifficulty>(d);
            }
        }
    }
}

void saveSettings(const GameSettings& settings) {
    std::ofstream out(SETTINGS_FILE);
    if (!out.is_open()) return;
    out << "matchDuration " << settings.matchDurationSeconds << "\n";
    out << "volume " << static_cast<int>(settings.volume) << "\n";
    out << "fullMapCamera " << (settings.fullMapCamera ? 1 : 0) << "\n";
    out << "lanIp " << (settings.lanIp.empty() ? "127.0.0.1" : settings.lanIp) << "\n";
    out << "totalPlayers " << std::clamp(settings.totalPlayers, 2, 10) << "\n";
    out << "mapId " << static_cast<int>(settings.mapId) << "\n";
    out << "botDifficulty " << static_cast<int>(settings.botDifficulty) << "\n";
}

void loadHighScores(std::vector<HighScoreEntry>& highScores) {
    highScores.clear();
    std::ifstream in(HIGHSCORES_FILE);
    if (!in.is_open()) return;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        HighScoreEntry entry;
        std::string scoreStr, stealsStr, minsStr;
        if (std::getline(ss, entry.playerName, '|') &&
            std::getline(ss, scoreStr, '|') &&
            std::getline(ss, stealsStr, '|') &&
            std::getline(ss, entry.rarestCreature, '|') &&
            std::getline(ss, minsStr, '|')) {
            try {
                entry.score = std::stoi(scoreStr);
                entry.steals = std::stoi(stealsStr);
                entry.matchMinutes = std::stoi(minsStr);
                highScores.push_back(entry);
            } catch (...) {
                // Skip malformed lines safely
            }
        }
    }

    std::sort(highScores.begin(), highScores.end(),
              [](const HighScoreEntry& a, const HighScoreEntry& b) {
                  return a.score > b.score;
              });
    if (highScores.size() > MAX_HIGHSCORES) {
        highScores.resize(MAX_HIGHSCORES);
    }
}

void saveHighScores(const std::vector<HighScoreEntry>& highScores) {
    std::ofstream out(HIGHSCORES_FILE);
    if (!out.is_open()) return;
    for (const auto& e : highScores) {
        out << e.playerName << "|" << e.score << "|" << e.steals << "|"
            << e.rarestCreature << "|" << e.matchMinutes << "\n";
    }
}

void recordMatchHighScore(GameState& state) {
    if (state.scoreSavedThisMatch || state.scoreboard.empty()) return;
    state.scoreSavedThisMatch = true;

    // Record all human players from this match into Hall of Brainrot Fame
    for (const auto& sc : state.scoreboard) {
        if (sc.playerId < 0 || sc.playerId >= static_cast<int>(state.players.size())) continue;
        if (state.players[sc.playerId].isBot) continue;

        HighScoreEntry entry;
        entry.playerName = sc.name;
        entry.score = sc.totalScore;
        entry.steals = sc.steals;
        entry.rarestCreature = sc.rarestName;
        entry.matchMinutes = std::max(1, state.settings.matchDurationSeconds / 60);
        state.highScores.push_back(entry);
    }

    std::sort(state.highScores.begin(), state.highScores.end(),
              [](const HighScoreEntry& a, const HighScoreEntry& b) {
                  return a.score > b.score;
              });
    if (state.highScores.size() > MAX_HIGHSCORES) {
        state.highScores.resize(MAX_HIGHSCORES);
    }
    saveHighScores(state.highScores);
}
