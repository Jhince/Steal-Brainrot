#pragma once

#include <SFML/Graphics.hpp>
#include <string>
#include <vector>

// ============================================================================
// STEAL MY BRAINROT - Core Procedural Data Structures (types.h)
// All game state lives in plain structs; all behavior lives in free functions.
// ============================================================================

enum class GameScreen {
    MainMenu,
    Settings,
    Help,
    HighScores,
    LanLobby,
    Playing,
    Paused,
    GameOver
};

enum class GameMode {
    SoloVsBots,   // 1 Human + (N-1) AI Bots
    Local2P,      // 2 Humans (WASD + Arrows) + (N-2) AI Bots
    LanHost,      // Authoritative Server Host + Remote Clients + AI Bots
    LanClient     // Remote Client connected to Host
};

enum class MapId {
    ClassicArena = 0,
    FrostFortress = 1,
    VolcanoVault = 2,
    NeonGrid67 = 3,
    Count = 4
};

enum class BotDifficulty {
    Easy = 0,
    Normal = 1,
    Hard = 2
};

enum class BotArchetype {
    Raider = 0,      // Aggressive thief, prioritizes raids & speed
    Tycoon = 1,      // Economy builder, collects vault, buys & upgrades
    Guardian = 2,    // Base defender, locks doors, bonks intruders
    Opportunist = 3  // Strikes undefended bases & reacts to events
};

enum class BotGoal {
    Idle = 0,
    CollectVault,
    BuyMarket,
    UpgradeBase,
    StealCreature,
    ReturnStolen,
    ChaseThief,
    RetreatHeal
};

struct NavGrid {
    int cols = 0;
    int rows = 0;
    float cellSize = 40.f;
    std::vector<uint8_t> blocked; // 1 = blocked, 0 = walkable
};

struct MapDef {
    MapId id;
    const char* name;
    const char* subtitle;
    sf::Color floorColor;
    sf::Color gridColor;
    sf::Color wallFill;
    sf::Color wallOutline;
    sf::Color marketFill;
    sf::Color marketOutline;
};

enum class Rarity {
    Common,
    Rare,
    Epic,
    Legendary
};

enum class Mutation {
    None,
    Golden,      // 2x income
    Diamond,     // 5x income
    Rainbow,     // 10x income
    Mutation67   // 67x income
};

enum class CreatureSpecies {
    BananiniCriminalini = 0,
    Fridgerino = 1,
    PigeonioMafia = 2,
    FrogginiRizzini = 3,
    CappuccinioAssassino = 4,
    Sharkanini67 = 5,
    The67God = 6,
    TralaleroTralala = 7,
    BombardiroCrocodilo = 8,
    TungTungSahur = 9,
    Count = 10
};

enum class ProjectileType {
    BananaPeel,
    IceCube,
    ExplosiveEgg,
    StickySlime,
    EspressoShot,
    WaterJet,
    Giant67,
    Rain67,
    BouncingSneaker,
    MiniBomb,
    SonicWave
};

enum class MapZoneType {
    SpeedPad,
    IcePatch,
    LavaGeyser,
    PortalA,
    PortalB
};

enum class PowerUpType {
    SigmaSpeed = 0,
    GhostCloak = 1,
    IronShield = 2,
    CashMagnet = 3,
    MegaBonk = 4,
    Count = 5
};

enum class ContractType {
    StealCreature = 0,
    BonkRival = 1,
    UseCounterFlex = 2,
    BuyFromMarket = 3,
    FuseCreatures = 4,
    OpenCrate = 5,
    Count = 6
};

struct MapZone {
    MapZoneType type = MapZoneType::SpeedPad;
    sf::Vector2f pos{0.f, 0.f};
    float radius = 44.f;
    float timer = 0.f;
    bool active = true; // For LavaGeyser: true when erupting!
};

struct ArenaPowerUp {
    PowerUpType type = PowerUpType::SigmaSpeed;
    sf::Vector2f pos{0.f, 0.f};
    float lifetime = 18.f;
    bool active = true;
};

struct MysteryCrate {
    bool active = false;
    sf::Vector2f pos{0.f, 0.f};
    int openerPlayerId = -1;
    float openProgress = 0.f;
    float spawnTimer = 35.f;
};

struct Contract {
    ContractType type = ContractType::StealCreature;
    int reward = 250;
};

enum class RandomEventType {
    None,
    Rain67,
    BrainrotRevolution,
    CounterDay,
    SpeedMode,
    GoldenHour
};

enum class ActiveModal {
    None,
    Market,
    Upgrades
};

enum class SoundId {
    Coin = 0,
    Buy,
    Error,
    Dash,
    Shoot,
    Hit,
    Explosion,
    StealStart,
    StealSuccess,
    Alarm,
    EventStart,
    Flex,
    DoorLock,
    Victory,
    Bonk,
    UiClick,
    Count
};

struct CreatureDef {
    CreatureSpecies species;
    const char* name;
    const char* shortName;
    const char* attackDesc;
    Rarity rarity;
    int baseCost;
    float baseIncome;          // Money per second
    float fireInterval;        // Seconds between shots
    float detectRange;         // Pixels
    ProjectileType projectile;
    CreatureSpecies counterBy; // Species that neutralizes this creature
    bool is67Family;
    sf::Color primaryColor;
    sf::Color accentColor;
};

struct Creature {
    int id = 0;
    CreatureSpecies species = CreatureSpecies::BananiniCriminalini;
    Mutation mutation = Mutation::None;
    int level = 1;                  // 1..3
    int ownerId = -1;               // Player index 0..3
    int slotIndex = -1;             // Slot index inside owner's base
    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f homePos{0.f, 0.f};
    bool isBeingCarried = false;
    int carrierPlayerId = -1;

    float shootTimer = 0.f;
    int burstRemaining = 0;
    float burstTimer = 0.f;
    float distractedTimer = 0.f;    // >0 when counter-brainrot activated
    float animPhase = 0.f;
    float recoilTimer = 0.f;
};

struct Projectile {
    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f vel{0.f, 0.f};
    ProjectileType type = ProjectileType::BananaPeel;
    int ownerPlayerId = -1;         // -1 for neutral (67 Rain)
    float radius = 8.f;
    float lifetime = 3.f;
    float maxLifetime = 3.f;
    bool piercing = false;
    bool isTrap = false;            // Banana peel lingers on ground
    int bouncesLeft = 0;            // Tralalero bouncing sneakers!
    bool alive = true;
};

struct Base {
    int ownerId = 0;
    bool doorOnBottom = true;       // True for top-row bases, false for bottom-row bases
    sf::FloatRect bounds;
    sf::Vector2f spawnPos{0.f, 0.f};
    sf::Vector2f vaultPos{0.f, 0.f};
    sf::Vector2f upgradePos{0.f, 0.f};
    sf::FloatRect doorRect;

    bool doorLocked = false;
    float doorLockTimer = 0.f;
    float doorCooldown = 0.f;

    int maxSlots = 6;               // Expandable up to 10
    int securityLevel = 1;          // 1..5
    float storedMoney = 0.f;
    float vaultCollectTimer = 0.f;  // Throttles repeat collection while standing on vault
    float alarmTimer = 0.f;
    std::string alarmMessage;
    sf::Color color = sf::Color::White;
    std::vector<sf::Vector2f> slotPositions;
};

struct Player {
    int id = 0;
    std::string name;
    bool isBot = false;
    bool isRemote = false;          // Controlled by LAN client
    sf::Color color = sf::Color::White;

    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f vel{0.f, 0.f};
    sf::Vector2f facing{1.f, 0.f};
    float radius = 20.f;

    int hp = 100;
    int maxHp = 100;
    float invulnTimer = 0.f;
    float respawnTimer = 0.f;

    // Economy & stats
    double money = 250.0;
    double totalEarned = 250.0;
    int stealsCompleted = 0;
    int timesStolenFrom = 0;

    // Upgrades (1..5)
    int speedLevel = 1;
    int dashLevel = 1;

    // Dash
    float dashTimer = 0.f;
    float dashCooldown = 0.f;
    sf::Vector2f dashDir{0.f, 0.f};

    // Defensive Bonk / Tackle melee
    float bonkCooldown = 0.f;
    float bonkAnimTimer = 0.f;

    // Status effects
    float slipTimer = 0.f;
    sf::Vector2f slipVel{0.f, 0.f};
    float slowTimer = 0.f;
    float slimeTimer = 0.f;

    // Interactive map gimmicks & Arena Power-Up buffs
    float speedPadTimer = 0.f;
    float portalCooldown = 0.f;
    float sigmaSpeedTimer = 0.f;
    float ghostCloakTimer = 0.f;
    int ironShieldCharges = 0;
    float ironShieldTimer = 0.f;
    float cashMagnetTimer = 0.f;
    float megaBonkTimer = 0.f;

    // Live Heist Contract & Steal Streak
    Contract activeContract;
    int stealStreak = 0;

    // Stealing & carrying
    int stealingCreatureId = -1;
    int lastStealCreatureId = -1;   // Keeps partial steal progress briefly when dodging!
    float stealProgress = 0.f;      // 0..1
    float stealRequiredTime = 2.0f;
    int carryingCreatureId = -1;
    int carryHitsTaken = 0;
    float getawayShieldTimer = 0.f; // Brief shield right after grabbing a creature

    // Door hacking
    int hackingBaseId = -1;
    float hackProgress = 0.f;

    // Counter-Brainrot Flex / Decoy (Q)
    CreatureSpecies flexSpecies = CreatureSpecies::BananiniCriminalini;
    bool flexActive = false;
    sf::Vector2f flexPos{0.f, 0.f};
    float flexTimer = 0.f;
    float flexCooldown = 0.f;

    // Bot AI state (Utility AI + A* Pathfinding)
    BotArchetype botArchetype = BotArchetype::Raider;
    BotGoal botGoal = BotGoal::Idle;
    int botTargetCreatureId = -1;
    int botTargetOfferIdx = -1;
    int botChasePlayerId = -1;
    sf::Vector2f botGoalPos{0.f, 0.f};
    std::vector<sf::Vector2f> botPath;
    float botPathTimer = 0.f;
    float botDecisionTimer = 0.f;
    float botOrbitSign = 1.f;
    float botDodgeTimer = 0.f;
    sf::Vector2f botDodgeDir{0.f, 0.f};
    sf::Vector2f botLastPos{0.f, 0.f};
    float botStuckTimer = 0.f;
    float botUnstickTimer = 0.f;
    sf::Vector2f botUnstickDir{0.f, 0.f};
};

struct MarketOffer {
    CreatureSpecies species = CreatureSpecies::BananiniCriminalini;
    Mutation mutation = Mutation::None;
    int price = 100;
    bool sold = false;
    sf::Vector2f pedestalPos{0.f, 0.f}; // Physical stand inside Central Market
};

struct Particle {
    sf::Vector2f pos{0.f, 0.f};
    sf::Vector2f vel{0.f, 0.f};
    sf::Color color = sf::Color::White;
    float size = 5.f;
    float life = 0.5f;
    float maxLife = 0.5f;
};

struct DashGhost {
    sf::Vector2f pos{0.f, 0.f};
    sf::Color color = sf::Color::White;
    float radius = 20.f;
    float life = 0.25f;
    float maxLife = 0.25f;
};

struct FloatingText {
    sf::Vector2f pos{0.f, 0.f};
    std::string text;
    sf::Color color = sf::Color::White;
    float life = 1.2f;
    float maxLife = 1.2f;
    int fontSize = 18;
};

struct ToastMessage {
    std::string text;
    sf::Color color = sf::Color::White;
    float timer = 0.f;
};

struct PlayerScore {
    int playerId = 0;
    std::string name;
    sf::Color color;
    double creatureValue = 0.0;
    double moneyEarned = 0.0;
    int steals = 0;
    Rarity rarestRarity = Rarity::Common;
    std::string rarestName = "None";
    int totalScore = 0;
};

struct HighScoreEntry {
    std::string playerName;
    int score = 0;
    int steals = 0;
    std::string rarestCreature;
    int matchMinutes = 3;
};

struct GameSettings {
    GameMode mode = GameMode::SoloVsBots;
    int totalPlayers = 4;           // 2..10 total players (Humans + Bots)
    MapId mapId = MapId::ClassicArena;
    BotDifficulty botDifficulty = BotDifficulty::Normal;
    int matchDurationSeconds = 180; // 180 (3m Demo), 600 (10m), 1500 (25m)
    float volume = 65.f;            // 0..100
    bool fullMapCamera = false;
    std::string lanIp = "127.0.0.1";
};

struct GameState {
    GameScreen screen = GameScreen::MainMenu;
    GameSettings settings;

    int localPlayerId = 0;          // 0 for Solo/2P/Host; 1..9 for LAN Client
    ActiveModal activeModal = ActiveModal::None;
    int modalPlayerId = 0;

    // Dynamic world dimensions (scales cleanly for 2..10 players)
    float worldWidth = 1600.f;
    float worldHeight = 1200.f;

    // LAN Lobby UI state
    std::string lanStatusText = "Choose Host or Join a LAN game (TCP + UDP)";
    std::string lanLocalIp = "127.0.0.1";
    int lanConnectedPlayers = 1;
    bool lanIsHosting = false;
    bool lanIsConnected = false;
    bool lanEditingIp = false;
    bool lanLocalhostOnly = true;   // Safe default: binds 127.0.0.1 only unless toggled to LAN Wi-Fi

    // World
    float elapsedTime = 0.f;
    float matchTimeRemaining = 180.f;
    int nextCreatureId = 1;

    std::vector<Player> players;
    std::vector<Base> bases;
    std::vector<Creature> creatures;
    std::vector<Projectile> projectiles;
    std::vector<sf::FloatRect> obstacles;
    sf::FloatRect marketZone;
    NavGrid navGrid;

    // Interactive map zones, arena power-ups, mystery crate & bounty
    std::vector<MapZone> mapZones;
    std::vector<ArenaPowerUp> powerUps;
    float powerUpSpawnTimer = 14.f;
    MysteryCrate mysteryCrate;
    int bountyPlayerId = -1;
    int bountyReward = 250;

    // Market
    std::vector<MarketOffer> marketOffers;
    float marketRefreshTimer = 40.f;

    // Random events
    RandomEventType activeEvent = RandomEventType::None;
    RandomEventType upcomingEvent = RandomEventType::None;
    float eventCooldownTimer = 35.f;
    float eventWarningTimer = 0.f;
    float eventDurationTimer = 0.f;
    float rainSpawnTimer = 0.f;

    // Visual juice
    std::vector<Particle> particles;
    std::vector<DashGhost> dashGhosts;
    std::vector<FloatingText> floatingTexts;
    std::vector<ToastMessage> toasts;
    float screenShakeTimer = 0.f;
    float screenShakeIntensity = 0.f;

    // Scoreboards & persistence
    std::vector<PlayerScore> scoreboard;
    std::vector<HighScoreEntry> highScores;
    bool scoreSavedThisMatch = false;

    // Queued sounds to play this frame
    std::vector<SoundId> soundQueue;

    // Flag to exit window cleanly
    bool quitRequested = false;
};
