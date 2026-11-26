#pragma once

#include "types.h"
#include <array>

// ============================================================================
// STEAL MY BRAINROT - Game Configuration & Balance Table (config.h)
// Tip for defense: changing stats or adding a creature happens right here!
// ============================================================================

namespace Config {
    // Window & Default World Dimensions
    constexpr unsigned int WINDOW_WIDTH = 1280;
    constexpr unsigned int WINDOW_HEIGHT = 720;
    constexpr float WORLD_WIDTH = 1600.f;
    constexpr float WORLD_HEIGHT = 1200.f;

    // Player Count Limits
    constexpr int MIN_PLAYERS = 2;
    constexpr int MAX_PLAYERS = 10;

    // Base Layout (compact enough to fit 5 bases per row cleanly for 10 players!)
    constexpr float BASE_WIDTH = 380.f;
    constexpr float BASE_HEIGHT = 300.f;
    constexpr float BASE_MARGIN = 40.f;
    constexpr int INITIAL_SLOTS = 6;
    constexpr int MAX_SLOTS = 10;

    // Player Movement & Combat
    constexpr float BASE_PLAYER_SPEED = 235.f;
    constexpr float SPEED_UPGRADE_STEP = 24.f;
    constexpr float CARRY_SPEED_MULTIPLIER = 0.70f;
    constexpr float DASH_SPEED = 660.f;
    constexpr float DASH_DURATION = 0.19f;
    constexpr float BASE_DASH_COOLDOWN = 2.8f;
    constexpr float DASH_COOLDOWN_STEP = 0.35f;
    constexpr int MAX_CARRY_HITS = 3;          // 3 projectile hits (or 1 player BONK!) drops stolen creature

    // Defensive Bonk / Tackle
    constexpr float BONK_RANGE = 76.f;
    constexpr float BONK_COOLDOWN = 1.45f;
    constexpr float BONK_ANIM_DURATION = 0.22f;
    constexpr int BONK_DAMAGE = 18;
    constexpr float SELL_REFUND_RATIO = 0.60f;

    // Networking (LAN Multiplayer)
    constexpr unsigned short LAN_TCP_PORT = 54000;
    constexpr unsigned short LAN_UDP_HOST_PORT = 54001;

    // Stealing & Door Hacking (Fair, Skill-Based Tethered Heist!)
    constexpr float STEAL_RANGE = 82.f;
    constexpr float STEAL_BREAK_RANGE = 152.f; // Wide heist tether lets you weave & dodge projectiles!
    constexpr float BASE_STEAL_TIME = 1.55f;   // Snappier base heist time
    constexpr float COUNTER_STEAL_BOOST = 2.6f;// Counter-Brainrot distracted creature steals 2.6x faster!
    constexpr float GETAWAY_SHIELD_TIME = 1.25f;// Brief shield & speed burst right upon grabbing creature
    constexpr float DOOR_LOCK_DURATION = 10.f;
    constexpr float DOOR_LOCK_COOLDOWN = 26.f;
    constexpr float BASE_HACK_TIME = 1.8f;

    // Counter-Brainrot Flex (Q)
    constexpr float FLEX_DURATION = 6.5f;
    constexpr float FLEX_COOLDOWN = 16.f;
    constexpr float FLEX_RADIUS = 250.f;

    // Economy
    constexpr double STARTING_MONEY = 250.0;
    constexpr int MARKET_OFFER_COUNT = 5;
    constexpr float MARKET_REFRESH_INTERVAL = 40.f;
    constexpr int MARKET_REROLL_COST = 60;

    // Upgrade Costs (by next level)
    constexpr int SLOT_UPGRADE_COSTS[4] = { 300, 700, 1400, 2600 };
    constexpr int SPEED_UPGRADE_COSTS[4] = { 180, 380, 720, 1300 };
    constexpr int DASH_UPGRADE_COSTS[4] = { 200, 420, 800, 1450 };
    constexpr int SECURITY_UPGRADE_COSTS[4] = { 250, 520, 950, 1700 };

    // Events
    constexpr float EVENT_DURATION = 24.f;
    constexpr float EVENT_WARNING_DURATION = 5.f;

    // Creature Catalog (7 unique brainrot creatures)
    inline const std::array<CreatureDef, static_cast<size_t>(CreatureSpecies::Count)> CREATURES = {{
        {
            CreatureSpecies::BananiniCriminalini,
            "Bananini Criminalini",
            "Bananini",
            "Banana peels (slip!)",
            Rarity::Common,
            100, 14.f, 1.25f, 250.f,
            ProjectileType::BananaPeel,
            CreatureSpecies::PigeonioMafia,
            false,
            sf::Color(255, 224, 66), sf::Color(55, 45, 35)
        },
        {
            CreatureSpecies::Fridgerino,
            "Fridgerino",
            "Fridgerino",
            "Ice cubes (slow 45%)",
            Rarity::Common,
            160, 22.f, 1.35f, 270.f,
            ProjectileType::IceCube,
            CreatureSpecies::FrogginiRizzini,
            false,
            sf::Color(185, 232, 255), sf::Color(80, 175, 235)
        },
        {
            CreatureSpecies::PigeonioMafia,
            "Pigeonio Mafia",
            "Pigeonio",
            "Explosive eggs (AoE)",
            Rarity::Rare,
            340, 45.f, 1.95f, 300.f,
            ProjectileType::ExplosiveEgg,
            CreatureSpecies::BananiniCriminalini,
            false,
            sf::Color(145, 155, 175), sf::Color(65, 50, 75)
        },
        {
            CreatureSpecies::FrogginiRizzini,
            "Froggini Rizzini",
            "Froggini",
            "Sticky slime (slow 70%)",
            Rarity::Rare,
            420, 56.f, 1.45f, 280.f,
            ProjectileType::StickySlime,
            CreatureSpecies::Sharkanini67,
            false,
            sf::Color(92, 224, 118), sf::Color(255, 85, 170)
        },
        {
            CreatureSpecies::CappuccinioAssassino,
            "Cappuccinio Assassino",
            "Cappuccinio",
            "Espresso (drains dash)",
            Rarity::Epic,
            820, 105.f, 0.90f, 320.f,
            ProjectileType::EspressoShot,
            CreatureSpecies::Fridgerino,
            false,
            sf::Color(196, 138, 92), sf::Color(90, 48, 28)
        },
        {
            CreatureSpecies::Sharkanini67,
            "Sharkanini 67",
            "Sharkanini 67",
            "Rapid water burst",
            Rarity::Epic,
            1100, 140.f, 1.15f, 320.f,
            ProjectileType::WaterJet,
            CreatureSpecies::CappuccinioAssassino,
            true,
            sf::Color(55, 160, 245), sf::Color(220, 245, 255)
        },
        {
            CreatureSpecies::The67God,
            "THE 67 GOD",
            "THE 67 GOD",
            "Giant glowing 67 orb",
            Rarity::Legendary,
            2800, 380.f, 1.75f, 380.f,
            ProjectileType::Giant67,
            CreatureSpecies::Sharkanini67,
            true,
            sf::Color(255, 200, 45), sf::Color(255, 75, 225)
        },
        {
            CreatureSpecies::TralaleroTralala,
            "Tralalero Tralala",
            "Tralalero",
            "Bouncing sneakers (ricochet!)",
            Rarity::Rare,
            380, 52.f, 1.40f, 300.f,
            ProjectileType::BouncingSneaker,
            CreatureSpecies::BombardiroCrocodilo,
            false,
            sf::Color(55, 185, 235), sf::Color(255, 255, 255)
        },
        {
            CreatureSpecies::BombardiroCrocodilo,
            "Bombardiro Crocodilo",
            "Bombardiro",
            "Mini-bomb blast (AoE)",
            Rarity::Epic,
            960, 122.f, 1.85f, 330.f,
            ProjectileType::MiniBomb,
            CreatureSpecies::TungTungSahur,
            false,
            sf::Color(88, 175, 72), sf::Color(175, 185, 195)
        },
        {
            CreatureSpecies::TungTungSahur,
            "Tung Tung Sahur",
            "Tung Tung",
            "360 drum shockwave!",
            Rarity::Legendary,
            3100, 420.f, 1.95f, 220.f,
            ProjectileType::SonicWave,
            CreatureSpecies::TralaleroTralala,
            false,
            sf::Color(185, 128, 72), sf::Color(255, 225, 130)
        }
    }};

    inline const char* getPowerUpName(PowerUpType t) {
        switch (t) {
            case PowerUpType::SigmaSpeed: return "SIGMA SPEED";
            case PowerUpType::GhostCloak: return "GHOST CLOAK";
            case PowerUpType::IronShield: return "IRON SHIELD";
            case PowerUpType::CashMagnet: return "CASH MAGNET";
            case PowerUpType::MegaBonk:   return "MEGA BONK";
            default:                      return "BOOST";
        }
    }

    inline sf::Color getPowerUpColor(PowerUpType t) {
        switch (t) {
            case PowerUpType::SigmaSpeed: return sf::Color(95, 250, 150);
            case PowerUpType::GhostCloak: return sf::Color(185, 155, 255);
            case PowerUpType::IronShield: return sf::Color(95, 215, 255);
            case PowerUpType::CashMagnet: return sf::Color(255, 220, 65);
            case PowerUpType::MegaBonk:   return sf::Color(255, 115, 75);
            default:                      return sf::Color::White;
        }
    }

    inline const char* getContractDesc(ContractType c) {
        switch (c) {
            case ContractType::StealCreature:  return "Steal any enemy Brainrot";
            case ContractType::BonkRival:      return "BONK a rival player";
            case ContractType::UseCounterFlex: return "Use Counter-Flex [Q] on a rival";
            case ContractType::BuyFromMarket:  return "Buy a Brainrot from Market";
            case ContractType::FuseCreatures:  return "Fuse 2 duplicate Brainrots [U->7]";
            case ContractType::OpenCrate:      return "Open a Mystery Crate [Hold E]";
            default:                           return "Collect Brainrots";
        }
    }

    inline const CreatureDef& getCreatureDef(CreatureSpecies s) {
        size_t idx = static_cast<size_t>(s);
        if (idx >= CREATURES.size()) idx = 0;
        return CREATURES[idx];
    }

    inline float getMutationMultiplier(Mutation m) {
        switch (m) {
            case Mutation::Golden:     return 2.f;
            case Mutation::Diamond:    return 5.f;
            case Mutation::Rainbow:    return 10.f;
            case Mutation::Mutation67: return 67.f;
            default:                   return 1.f;
        }
    }

    inline const char* getMutationName(Mutation m) {
        switch (m) {
            case Mutation::Golden:     return "Golden";
            case Mutation::Diamond:    return "Diamond";
            case Mutation::Rainbow:    return "Rainbow";
            case Mutation::Mutation67: return "67 MUTATION";
            default:                   return "";
        }
    }

    inline sf::Color getRarityColor(Rarity r) {
        switch (r) {
            case Rarity::Common:    return sf::Color(185, 195, 205);
            case Rarity::Rare:      return sf::Color(80, 175, 255);
            case Rarity::Epic:      return sf::Color(195, 95, 255);
            case Rarity::Legendary: return sf::Color(255, 195, 40);
        }
        return sf::Color::White;
    }

    inline const char* getRarityName(Rarity r) {
        switch (r) {
            case Rarity::Common:    return "COMMON";
            case Rarity::Rare:      return "RARE";
            case Rarity::Epic:      return "EPIC";
            case Rarity::Legendary: return "LEGENDARY";
        }
        return "COMMON";
    }

    inline const char* getEventName(RandomEventType e) {
        switch (e) {
            case RandomEventType::Rain67:             return "67 RAIN!";
            case RandomEventType::BrainrotRevolution: return "BRAINROT REVOLUTION!";
            case RandomEventType::CounterDay:         return "COUNTER DAY!";
            case RandomEventType::SpeedMode:          return "SPEED MODE!";
            case RandomEventType::GoldenHour:         return "GOLDEN HOUR!";
            default:                                  return "";
        }
    }

    inline const char* getEventDesc(RandomEventType e) {
        switch (e) {
            case RandomEventType::Rain67:             return "Dodge falling 67s! Market boosted with rare 67s!";
            case RandomEventType::BrainrotRevolution: return "All creatures shoot 2x faster!";
            case RandomEventType::CounterDay:         return "2x Counter-Brainrot range & 50% Flex cooldown!";
            case RandomEventType::SpeedMode:          return "Everyone moves 1.5x faster!";
            case RandomEventType::GoldenHour:         return "All creature income DOUBLED (2x)!";
            default:                                  return "";
        }
    }

    // 4 Visually & Tactically Distinct Maps
    inline const std::array<MapDef, static_cast<size_t>(MapId::Count)> MAPS = {{
        {
            MapId::ClassicArena,
            "CLASSIC BRAINROT PARK",
            "Balanced green arena with symmetrical cover pillars",
            sf::Color(34, 48, 42),   sf::Color(46, 64, 56),
            sf::Color(68, 76, 88),   sf::Color(108, 120, 138),
            sf::Color(42, 66, 86, 210), sf::Color(255, 210, 75)
        },
        {
            MapId::FrostFortress,
            "FRIDGERINO ICE LAB",
            "Frozen bunker walls & long tactical sightlines",
            sf::Color(28, 42, 58),   sf::Color(42, 66, 92),
            sf::Color(115, 165, 200), sf::Color(195, 238, 255),
            sf::Color(35, 78, 108, 215), sf::Color(130, 235, 255)
        },
        {
            MapId::VolcanoVault,
            "OHIO LAVA CITADEL",
            "Obsidian fortress walls & intense close-quarters corridors",
            sf::Color(42, 26, 28),   sf::Color(68, 36, 34),
            sf::Color(76, 48, 48),   sf::Color(255, 120, 55),
            sf::Color(86, 44, 34, 215), sf::Color(255, 165, 55)
        },
        {
            MapId::NeonGrid67,
            "CYBER 67 METROPOLIS",
            "Synthwave neon maze with fast dash & juke lanes",
            sf::Color(22, 20, 44),   sf::Color(54, 34, 96),
            sf::Color(52, 34, 92),   sf::Color(255, 75, 225),
            sf::Color(45, 26, 82, 220), sf::Color(80, 245, 255)
        }
    }};

    inline const MapDef& getMapDef(MapId id) {
        size_t idx = static_cast<size_t>(id);
        if (idx >= MAPS.size()) idx = 0;
        return MAPS[idx];
    }
}
