#include "network.h"
#include "config.h"
#include "economy.h"
#include "game.h"
#include "player.h"
#include "save.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
    enum class NetTcpMsg : sf::Uint8 {
        AssignId = 1,
        LobbyUpdate = 2,
        StartMatch = 3,
        ClientUdpPort = 4,
        ClientAction = 5,
        GameOver = 6
    };

    sf::Uint32 generateSessionToken() {
        static std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<sf::Uint32> dist(1u, 0xFFFFFFFEu);
        return dist(rng);
    }

    void packSnapshot(const GameState& state, sf::Packet& pkt) {
        pkt << state.elapsedTime << state.matchTimeRemaining
            << static_cast<sf::Uint8>(state.activeEvent)
            << static_cast<sf::Uint8>(state.upcomingEvent)
            << state.eventWarningTimer << state.eventDurationTimer
            << state.marketRefreshTimer;

        pkt << static_cast<sf::Uint8>(state.players.size());
        for (const auto& p : state.players) {
            pkt << p.name << p.isBot << p.isRemote
                << p.pos.x << p.pos.y << p.facing.x << p.facing.y
                << static_cast<sf::Int16>(p.hp) << p.respawnTimer
                << static_cast<float>(p.money) << static_cast<float>(p.totalEarned)
                << static_cast<sf::Int16>(p.stealsCompleted)
                << static_cast<sf::Uint8>(p.speedLevel) << static_cast<sf::Uint8>(p.dashLevel)
                << p.dashCooldown << p.bonkCooldown << p.bonkAnimTimer << p.getawayShieldTimer
                << p.slipTimer << p.slowTimer << p.slimeTimer
                << static_cast<sf::Int32>(p.stealingCreatureId) << p.stealProgress
                << static_cast<sf::Int32>(p.carryingCreatureId)
                << static_cast<sf::Int16>(p.hackingBaseId) << p.hackProgress
                << static_cast<sf::Uint8>(p.flexSpecies) << p.flexActive
                << p.flexPos.x << p.flexPos.y << p.flexTimer << p.flexCooldown;
        }

        pkt << static_cast<sf::Uint8>(state.bases.size());
        for (const auto& b : state.bases) {
            pkt << static_cast<sf::Uint8>(b.maxSlots)
                << static_cast<sf::Uint8>(b.securityLevel)
                << b.storedMoney << b.doorLocked << b.doorLockTimer
                << b.doorCooldown << b.alarmTimer << b.alarmMessage;
        }

        sf::Uint16 cCount = static_cast<sf::Uint16>(std::min<size_t>(state.creatures.size(), 120));
        pkt << cCount;
        for (sf::Uint16 i = 0; i < cCount; ++i) {
            const auto& c = state.creatures[i];
            pkt << static_cast<sf::Int32>(c.id)
                << static_cast<sf::Uint8>(c.species)
                << static_cast<sf::Uint8>(c.mutation)
                << static_cast<sf::Uint8>(c.level)
                << static_cast<sf::Int8>(c.ownerId)
                << static_cast<sf::Int8>(c.slotIndex)
                << c.pos.x << c.pos.y << c.homePos.x << c.homePos.y
                << c.isBeingCarried << static_cast<sf::Int8>(c.carrierPlayerId)
                << c.distractedTimer;
        }

        sf::Uint16 projCount = static_cast<sf::Uint16>(std::min<size_t>(state.projectiles.size(), 64));
        pkt << projCount;
        for (sf::Uint16 i = 0; i < projCount; ++i) {
            const auto& pr = state.projectiles[i];
            pkt << pr.pos.x << pr.pos.y << pr.vel.x << pr.vel.y
                << static_cast<sf::Uint8>(pr.type)
                << static_cast<sf::Int8>(pr.ownerPlayerId)
                << pr.radius << pr.isTrap;
        }

        pkt << static_cast<sf::Uint8>(state.marketOffers.size());
        for (const auto& off : state.marketOffers) {
            pkt << static_cast<sf::Uint8>(off.species)
                << static_cast<sf::Uint8>(off.mutation)
                << static_cast<sf::Int32>(off.price)
                << off.sold;
        }
    }

    void unpackSnapshot(GameState& state, sf::Packet& pkt) {
        sf::Uint8 actEv = 0, upEv = 0;
        if (!(pkt >> state.elapsedTime >> state.matchTimeRemaining
                  >> actEv >> upEv
                  >> state.eventWarningTimer >> state.eventDurationTimer
                  >> state.marketRefreshTimer)) {
            return;
        }
        state.activeEvent = (actEv <= 5) ? static_cast<RandomEventType>(actEv) : RandomEventType::None;
        state.upcomingEvent = (upEv <= 5) ? static_cast<RandomEventType>(upEv) : RandomEventType::None;

        sf::Uint8 pCount = 0;
        if (!(pkt >> pCount) || pCount > Config::MAX_PLAYERS) return;
        for (sf::Uint8 i = 0; i < pCount; ++i) {
            if (i >= state.players.size()) break;
            Player& p = state.players[i];
            sf::Int16 hp = 100, steals = 0, hackId = -1;
            sf::Uint8 spd = 1, dsh = 1, flexSp = 0;
            sf::Int32 stealId = -1, carryId = -1;
            float mon = 0.f, earned = 0.f;

            if (!(pkt >> p.name >> p.isBot >> p.isRemote
                      >> p.pos.x >> p.pos.y >> p.facing.x >> p.facing.y
                      >> hp >> p.respawnTimer
                      >> mon >> earned >> steals
                      >> spd >> dsh
                      >> p.dashCooldown >> p.bonkCooldown >> p.bonkAnimTimer >> p.getawayShieldTimer
                      >> p.slipTimer >> p.slowTimer >> p.slimeTimer
                      >> stealId >> p.stealProgress >> carryId
                      >> hackId >> p.hackProgress
                      >> flexSp >> p.flexActive
                      >> p.flexPos.x >> p.flexPos.y >> p.flexTimer >> p.flexCooldown)) {
                return;
            }

            if (p.name.size() > 32) p.name.resize(32);
            p.hp = std::clamp<int>(hp, 0, 200);
            p.money = std::isfinite(mon) ? std::max(0.f, mon) : 0.f;
            p.totalEarned = std::isfinite(earned) ? std::max(0.f, earned) : 0.f;
            p.stealsCompleted = std::max<int>(0, steals);
            p.speedLevel = std::clamp<int>(spd, 1, 5);
            p.dashLevel = std::clamp<int>(dsh, 1, 5);
            p.stealingCreatureId = stealId;
            p.carryingCreatureId = carryId;
            p.hackingBaseId = hackId;
            p.flexSpecies = (flexSp < static_cast<sf::Uint8>(CreatureSpecies::Count))
                ? static_cast<CreatureSpecies>(flexSp) : CreatureSpecies::BananiniCriminalini;
        }

        sf::Uint8 bCount = 0;
        if (!(pkt >> bCount) || bCount > Config::MAX_PLAYERS) return;
        for (sf::Uint8 i = 0; i < bCount; ++i) {
            if (i >= state.bases.size()) break;
            Base& b = state.bases[i];
            sf::Uint8 maxS = 6, secL = 1;
            if (!(pkt >> maxS >> secL >> b.storedMoney >> b.doorLocked
                      >> b.doorLockTimer >> b.doorCooldown >> b.alarmTimer >> b.alarmMessage)) {
                return;
            }
            if (b.alarmMessage.size() > 96) b.alarmMessage.resize(96);
            b.maxSlots = std::clamp<int>(maxS, Config::INITIAL_SLOTS, Config::MAX_SLOTS);
            b.securityLevel = std::clamp<int>(secL, 1, 5);
        }

        sf::Uint16 cCount = 0;
        if (!(pkt >> cCount) || cCount > 120) return;
        state.creatures.clear();
        state.creatures.reserve(cCount);
        for (sf::Uint16 i = 0; i < cCount; ++i) {
            Creature c;
            sf::Int32 cid = 0;
            sf::Uint8 sp = 0, mut = 0, lvl = 1;
            sf::Int8 own = -1, slot = -1, carr = -1;
            if (!(pkt >> cid >> sp >> mut >> lvl >> own >> slot
                      >> c.pos.x >> c.pos.y >> c.homePos.x >> c.homePos.y
                      >> c.isBeingCarried >> carr >> c.distractedTimer)) {
                return;
            }
            c.id = cid;
            c.species = (sp < static_cast<sf::Uint8>(CreatureSpecies::Count))
                ? static_cast<CreatureSpecies>(sp) : CreatureSpecies::BananiniCriminalini;
            c.mutation = (mut <= static_cast<sf::Uint8>(Mutation::Mutation67))
                ? static_cast<Mutation>(mut) : Mutation::None;
            c.level = std::clamp<int>(lvl, 1, 3);
            c.ownerId = own;
            c.slotIndex = slot;
            c.carrierPlayerId = carr;
            c.animPhase = state.elapsedTime * 4.5f + static_cast<float>(cid);
            state.creatures.push_back(c);
        }

        sf::Uint16 prCount = 0;
        if (!(pkt >> prCount) || prCount > 64) return;
        state.projectiles.clear();
        state.projectiles.reserve(prCount);
        for (sf::Uint16 i = 0; i < prCount; ++i) {
            Projectile pr;
            sf::Uint8 pt = 0;
            sf::Int8 own = -1;
            if (!(pkt >> pr.pos.x >> pr.pos.y >> pr.vel.x >> pr.vel.y
                      >> pt >> own >> pr.radius >> pr.isTrap)) {
                return;
            }
            pr.type = (pt <= static_cast<sf::Uint8>(ProjectileType::SonicWave))
                ? static_cast<ProjectileType>(pt) : ProjectileType::BananaPeel;
            pr.ownerPlayerId = own;
            pr.radius = std::clamp(pr.radius, 4.f, 32.f);
            pr.alive = true;
            state.projectiles.push_back(pr);
        }

        sf::Uint8 mCount = 0;
        if (!(pkt >> mCount) || mCount > 8) return;
        for (sf::Uint8 i = 0; i < mCount && i < state.marketOffers.size(); ++i) {
            sf::Uint8 sp = 0, mut = 0;
            sf::Int32 price = 100;
            if (!(pkt >> sp >> mut >> price >> state.marketOffers[i].sold)) return;
            state.marketOffers[i].species = (sp < static_cast<sf::Uint8>(CreatureSpecies::Count))
                ? static_cast<CreatureSpecies>(sp) : CreatureSpecies::BananiniCriminalini;
            state.marketOffers[i].mutation = (mut <= static_cast<sf::Uint8>(Mutation::Mutation67))
                ? static_cast<Mutation>(mut) : Mutation::None;
            state.marketOffers[i].price = std::max(1, price);
        }
    }
}

void resetNetwork(NetworkState& net, GameState& state) {
    net.listener.close();
    net.clients.clear();
    net.clientTcp.disconnect();
    net.udpSocket.unbind();
    net.isHost = false;
    net.isClient = false;
    net.localUdpPort = 0;
    net.clientSessionToken = 0;
    net.remoteMove.fill({0.f, 0.f});
    net.remoteSteal.fill(false);
    net.remoteDash.fill(false);
    net.remoteFlex.fill(false);
    net.remoteDoor.fill(false);
    net.remoteBonk.fill(false);
    net.remoteSell.fill(false);

    state.localPlayerId = 0;
    state.lanIsHosting = false;
    state.lanIsConnected = false;
    state.lanConnectedPlayers = 1;
    state.lanStatusText = "Choose HOST or JOIN (Default: Safe Localhost-Only 127.0.0.1)";
}

bool startLanHost(NetworkState& net, GameState& state) {
    resetNetwork(net, state);

    // Safe default: bind strictly to 127.0.0.1 (localhost-only, invisible to Wi-Fi/internet)
    // unless user explicitly toggled LAN Wi-Fi mode!
    sf::IpAddress bindAddr = state.lanLocalhostOnly ? sf::IpAddress::LocalHost : sf::IpAddress::Any;

    if (net.listener.listen(Config::LAN_TCP_PORT, bindAddr) != sf::Socket::Done) {
        state.lanStatusText = "ERROR: Could not bind TCP port 54000 (already in use?)";
        queueSound(state, SoundId::Error);
        return false;
    }
    net.listener.setBlocking(false);

    if (net.udpSocket.bind(Config::LAN_UDP_HOST_PORT, bindAddr) != sf::Socket::Done) {
        net.listener.close();
        state.lanStatusText = "ERROR: Could not bind UDP port 54001!";
        queueSound(state, SoundId::Error);
        return false;
    }
    net.udpSocket.setBlocking(false);

    net.isHost = true;
    state.localPlayerId = 0;
    state.lanIsHosting = true;
    state.lanIsConnected = true;
    state.lanConnectedPlayers = 1;
    state.lanLocalIp = state.lanLocalhostOnly ? "127.0.0.1" : sf::IpAddress::getLocalAddress().toString();
    state.lanStatusText = (state.lanLocalhostOnly ? "HOSTING [LOCALHOST ONLY] 127.0.0.1:54000"
                                                  : ("HOSTING [LAN WI-FI] " + state.lanLocalIp + ":54000"))
                        + " | Players: 1/" + std::to_string(state.settings.totalPlayers);
    queueSound(state, SoundId::Buy);
    return true;
}

bool joinLanHost(NetworkState& net, GameState& state, const std::string& ipStr) {
    resetNetwork(net, state);

    sf::IpAddress targetIp(ipStr.empty() ? "127.0.0.1" : ipStr);
    if (targetIp == sf::IpAddress::None) {
        state.lanStatusText = "Invalid IP address format!";
        queueSound(state, SoundId::Error);
        return false;
    }

    net.clientTcp.setBlocking(true);
    if (net.clientTcp.connect(targetIp, Config::LAN_TCP_PORT, sf::seconds(2.0f)) != sf::Socket::Done) {
        state.lanStatusText = "Could not connect to " + targetIp.toString() + ":54000!";
        queueSound(state, SoundId::Error);
        return false;
    }
    net.clientTcp.setBlocking(false);

    sf::IpAddress udpBind = (targetIp == sf::IpAddress::LocalHost) ? sf::IpAddress::LocalHost : sf::IpAddress::Any;
    if (net.udpSocket.bind(sf::Socket::AnyPort, udpBind) != sf::Socket::Done) {
        net.clientTcp.disconnect();
        state.lanStatusText = "Failed to bind client UDP socket!";
        queueSound(state, SoundId::Error);
        return false;
    }
    net.udpSocket.setBlocking(false);
    net.localUdpPort = net.udpSocket.getLocalPort();
    net.hostIp = targetIp;
    net.isClient = true;

    sf::Packet portPkt;
    portPkt << static_cast<sf::Uint8>(NetTcpMsg::ClientUdpPort) << static_cast<sf::Uint16>(net.localUdpPort);
    net.clientTcp.send(portPkt);

    state.lanIsConnected = true;
    state.lanStatusText = "Connected to Host (" + targetIp.toString() + ")! Waiting for Host to start...";
    queueSound(state, SoundId::Buy);
    return true;
}

void hostLaunchLanMatch(NetworkState& net, GameState& state) {
    if (!net.isHost) return;
    state.settings.mode = GameMode::LanHost;
    state.localPlayerId = 0;
    startNewMatch(state);

    state.players[0].name = "Host (P1)";
    state.players[0].isBot = false;
    state.players[0].isRemote = false;
    for (const auto& cl : net.clients) {
        if (cl.playerId >= 1 && cl.playerId < static_cast<int>(state.players.size())) {
            state.players[cl.playerId].isBot = false;
            state.players[cl.playerId].isRemote = true;
            state.players[cl.playerId].name = "LAN P" + std::to_string(cl.playerId + 1);
        }
    }

    sf::Packet startPkt;
    startPkt << static_cast<sf::Uint8>(NetTcpMsg::StartMatch)
             << static_cast<sf::Int32>(state.settings.matchDurationSeconds)
             << static_cast<sf::Uint8>(state.settings.totalPlayers)
             << static_cast<sf::Uint8>(state.settings.mapId);
    for (auto& cl : net.clients) {
        if (cl.tcp) cl.tcp->send(startPkt);
    }
}

void sendClientActionTCP(NetworkState& net, NetActionType action, sf::Int32 arg) {
    if (!net.isClient) return;
    sf::Packet pkt;
    pkt << static_cast<sf::Uint8>(NetTcpMsg::ClientAction)
        << static_cast<sf::Uint8>(action)
        << arg;
    net.clientTcp.send(pkt);
}

void hostBroadcastGameOver(NetworkState& net) {
    if (!net.isHost) return;
    sf::Packet pkt;
    pkt << static_cast<sf::Uint8>(NetTcpMsg::GameOver);
    for (auto& cl : net.clients) {
        if (cl.tcp) cl.tcp->send(pkt);
    }
}

void updateNetworkHost(NetworkState& net, GameState& state, float dt) {
    if (!net.isHost) return;

    // 1. Accept new clients while in Lobby (up to totalPlayers - 1 remote clients, max 9)
    size_t maxRemote = static_cast<size_t>(std::clamp(state.settings.totalPlayers - 1, 1, Config::MAX_PLAYERS - 1));
    if (state.screen == GameScreen::LanLobby && net.clients.size() < maxRemote) {
        auto sock = std::make_unique<sf::TcpSocket>();
        if (net.listener.accept(*sock) == sf::Socket::Done) {
            sock->setBlocking(false);
            int assignedId = static_cast<int>(net.clients.size()) + 1;
            sf::Uint32 token = generateSessionToken();

            RemoteClient rc;
            rc.ip = sock->getRemoteAddress();
            rc.playerId = assignedId;
            rc.sessionToken = token;
            rc.tcp = std::move(sock);

            sf::Packet assignPkt;
            assignPkt << static_cast<sf::Uint8>(NetTcpMsg::AssignId)
                      << static_cast<sf::Uint8>(assignedId)
                      << token
                      << static_cast<sf::Int32>(state.settings.matchDurationSeconds)
                      << static_cast<sf::Uint8>(net.clients.size() + 2)
                      << static_cast<sf::Uint8>(state.settings.totalPlayers)
                      << static_cast<sf::Uint8>(state.settings.mapId);
            rc.tcp->send(assignPkt);

            net.clients.push_back(std::move(rc));
            state.lanConnectedPlayers = static_cast<int>(net.clients.size()) + 1;
            state.lanStatusText = (state.lanLocalhostOnly ? "HOSTING [LOCALHOST ONLY] 127.0.0.1:54000"
                                                          : ("HOSTING [LAN WI-FI] " + state.lanLocalIp + ":54000"))
                                + " | Players: " + std::to_string(state.lanConnectedPlayers)
                                + "/" + std::to_string(state.settings.totalPlayers);

            sf::Packet lobPkt;
            lobPkt << static_cast<sf::Uint8>(NetTcpMsg::LobbyUpdate)
                   << static_cast<sf::Uint8>(state.lanConnectedPlayers)
                   << static_cast<sf::Uint8>(state.settings.totalPlayers)
                   << static_cast<sf::Uint8>(state.settings.mapId);
            for (auto& c : net.clients) c.tcp->send(lobPkt);
            queueSound(state, SoundId::Coin);
        }
    }

    // 2. Receive reliable TCP actions from clients (rate-limited per frame)
    for (auto it = net.clients.begin(); it != net.clients.end(); ) {
        sf::Packet pkt;
        sf::Socket::Status status = it->tcp->receive(pkt);
        if (status == sf::Socket::Disconnected) {
            int pid = it->playerId;
            if (pid >= 1 && pid < static_cast<int>(state.players.size())) {
                state.players[pid].isRemote = false;
                state.players[pid].isBot = true;
                state.players[pid].name = "Bot P" + std::to_string(pid + 1);
            }
            pushToast(state, "LAN Player " + std::to_string(pid + 1) + " disconnected (replaced by Bot).", sf::Color(255, 165, 90));
            it = net.clients.erase(it);
            state.lanConnectedPlayers = static_cast<int>(net.clients.size()) + 1;
            continue;
        }
        int processed = 0;
        while (status == sf::Socket::Done && processed < 16) {
            ++processed;
            sf::Uint8 msgType = 0;
            if (!(pkt >> msgType)) break;
            int pid = it->playerId;
            if (msgType == static_cast<sf::Uint8>(NetTcpMsg::ClientUdpPort)) {
                sf::Uint16 uPort = 0;
                if (pkt >> uPort && uPort >= 1024) {
                    it->udpPort = uPort;
                }
            } else if (msgType == static_cast<sf::Uint8>(NetTcpMsg::ClientAction) &&
                       state.screen == GameScreen::Playing &&
                       pid >= 1 && pid < static_cast<int>(state.players.size())) {
                sf::Uint8 actRaw = 0;
                sf::Int32 arg = 0;
                if (!(pkt >> actRaw >> arg)) break;
                auto act = static_cast<NetActionType>(actRaw);

                // Strictly server-authoritative validation (including proximity checks!)
                switch (act) {
                    case NetActionType::Dash:           net.remoteDash[pid] = true; break;
                    case NetActionType::Flex:           net.remoteFlex[pid] = true; break;
                    case NetActionType::CycleFlex:      cycleFlexSpecies(state, state.players[pid]); break;
                    case NetActionType::DoorLock:       net.remoteDoor[pid] = true; break;
                    case NetActionType::Bonk:           net.remoteBonk[pid] = true; break;
                    case NetActionType::SellNearest:
                        if (arg == 1) {
                            if (isPlayerNearOwnUpgrade(state, pid)) sellWeakestOwnedCreature(state, pid);
                        } else {
                            net.remoteSell[pid] = true;
                        }
                        break;
                    case NetActionType::BuyMarketOffer:
                        if (isPlayerNearMarket(state, pid)) buyMarketOffer(state, pid, arg);
                        break;
                    case NetActionType::RerollMarket:
                        if (isPlayerNearMarket(state, pid)) rerollMarket(state, pid);
                        break;
                    case NetActionType::BuyPedestal:
                        if (isPlayerNearMarket(state, pid)) tryBuyNearestMarketPedestal(state, pid);
                        break;
                    case NetActionType::UpgradeSlots:
                        if (isPlayerNearOwnUpgrade(state, pid)) upgradeBaseSlots(state, pid);
                        break;
                    case NetActionType::UpgradeSpeed:
                        if (isPlayerNearOwnUpgrade(state, pid)) upgradePlayerSpeed(state, pid);
                        break;
                    case NetActionType::UpgradeDash:
                        if (isPlayerNearOwnUpgrade(state, pid)) upgradePlayerDash(state, pid);
                        break;
                    case NetActionType::UpgradeSecurity:
                        if (isPlayerNearOwnUpgrade(state, pid)) upgradeBaseSecurity(state, pid);
                        break;
                    case NetActionType::UpgradeCreature:
                        if (isPlayerNearOwnUpgrade(state, pid)) upgradeCreatureLevel(state, pid, -1);
                        break;
                    case NetActionType::FuseCreatures:
                        if (isPlayerNearOwnUpgrade(state, pid)) fuseDuplicateCreatures(state, pid);
                        break;
                }
            }
            pkt.clear();
            status = it->tcp->receive(pkt);
        }
        ++it;
    }

    // 3. Receive frequent UDP movement inputs (authenticated by IP + sessionToken, rate-limited!)
    sf::Packet udpIn;
    sf::IpAddress senderIp;
    unsigned short senderPort = 0;
    int udpProcessed = 0;
    while (udpProcessed < 32 && net.udpSocket.receive(udpIn, senderIp, senderPort) == sf::Socket::Done) {
        ++udpProcessed;
        sf::Uint8 pid = 0;
        sf::Uint32 token = 0;
        float mx = 0.f, my = 0.f;
        bool stealH = false;
        if (udpIn >> pid >> token >> mx >> my >> stealH) {
            if (pid >= 1 && pid < Config::MAX_PLAYERS && std::isfinite(mx) && std::isfinite(my)) {
                for (auto& cl : net.clients) {
                    // Reject spoofed packets from unknown IPs or invalid session tokens!
                    if (cl.playerId == pid && cl.ip == senderIp && cl.sessionToken == token) {
                        net.remoteMove[pid] = {std::clamp(mx, -1.f, 1.f), std::clamp(my, -1.f, 1.f)};
                        net.remoteSteal[pid] = stealH;
                        if (cl.udpPort == 0 && senderPort >= 1024) {
                            cl.udpPort = senderPort;
                        }
                        break;
                    }
                }
            }
        }
        udpIn.clear();
    }

    // 4. Broadcast authoritative UDP state snapshots at ~30 Hz
    if (state.screen == GameScreen::Playing && !net.clients.empty()) {
        net.snapshotTimer += dt;
        if (net.snapshotTimer >= 0.033f) {
            net.snapshotTimer = 0.f;
            sf::Packet snap;
            packSnapshot(state, snap);
            for (const auto& cl : net.clients) {
                if (cl.udpPort != 0) {
                    net.udpSocket.send(snap, cl.ip, cl.udpPort);
                }
            }
        }
    }
}

void updateNetworkClient(NetworkState& net, GameState& state, float dt,
                         sf::Vector2f localMove, bool localStealHeld) {
    if (!net.isClient) return;

    // 1. Poll reliable TCP messages from Host (rate-limited)
    sf::Packet pkt;
    sf::Socket::Status status = net.clientTcp.receive(pkt);
    if (status == sf::Socket::Disconnected) {
        pushToast(state, "Disconnected from LAN Host!", sf::Color(255, 90, 90));
        resetNetwork(net, state);
        state.screen = GameScreen::MainMenu;
        return;
    }
    int tcpProcessed = 0;
    while (status == sf::Socket::Done && tcpProcessed < 16) {
        ++tcpProcessed;
        sf::Uint8 msgType = 0;
        if (!(pkt >> msgType)) break;
        if (msgType == static_cast<sf::Uint8>(NetTcpMsg::AssignId)) {
            sf::Uint8 pid = 1, count = 2, totalP = 4, mapRaw = 0;
            sf::Uint32 token = 0;
            sf::Int32 dur = 180;
            if (pkt >> pid >> token >> dur >> count >> totalP >> mapRaw &&
                pid >= 1 && pid < Config::MAX_PLAYERS) {
                state.localPlayerId = pid;
                net.clientSessionToken = token;
                state.settings.matchDurationSeconds = dur;
                state.settings.totalPlayers = std::clamp<int>(totalP, Config::MIN_PLAYERS, Config::MAX_PLAYERS);
                if (mapRaw < static_cast<sf::Uint8>(MapId::Count)) {
                    state.settings.mapId = static_cast<MapId>(mapRaw);
                }
                state.lanConnectedPlayers = count;
                state.lanStatusText = "Joined as LAN Player " + std::to_string(pid + 1)
                                    + " (" + std::to_string(count) + "/" + std::to_string(state.settings.totalPlayers)
                                    + " connected). Waiting for Host...";
            }
        } else if (msgType == static_cast<sf::Uint8>(NetTcpMsg::LobbyUpdate)) {
            sf::Uint8 count = 2, totalP = 4, mapRaw = 0;
            if (pkt >> count >> totalP >> mapRaw) {
                state.lanConnectedPlayers = count;
                state.settings.totalPlayers = std::clamp<int>(totalP, Config::MIN_PLAYERS, Config::MAX_PLAYERS);
                if (mapRaw < static_cast<sf::Uint8>(MapId::Count)) {
                    state.settings.mapId = static_cast<MapId>(mapRaw);
                }
                state.lanStatusText = "Joined as LAN Player " + std::to_string(state.localPlayerId + 1)
                                    + " (" + std::to_string(count) + "/" + std::to_string(state.settings.totalPlayers)
                                    + " connected). Waiting for Host...";
            }
        } else if (msgType == static_cast<sf::Uint8>(NetTcpMsg::StartMatch)) {
            sf::Int32 dur = 180;
            sf::Uint8 totalP = 4, mapRaw = 0;
            if (pkt >> dur >> totalP >> mapRaw) {
                state.settings.matchDurationSeconds = dur;
                state.settings.totalPlayers = std::clamp<int>(totalP, Config::MIN_PLAYERS, Config::MAX_PLAYERS);
                if (mapRaw < static_cast<sf::Uint8>(MapId::Count)) {
                    state.settings.mapId = static_cast<MapId>(mapRaw);
                }
                state.settings.mode = GameMode::LanClient;
                int myId = state.localPlayerId;
                startNewMatch(state);
                state.localPlayerId = myId;
            }
        } else if (msgType == static_cast<sf::Uint8>(NetTcpMsg::GameOver)) {
            calculateScoreboard(state);
            recordMatchHighScore(state);
            state.screen = GameScreen::GameOver;
            state.activeModal = ActiveModal::None;
            queueSound(state, SoundId::Victory);
        }
        pkt.clear();
        status = net.clientTcp.receive(pkt);
    }

    // 2. Send local movement & steal-hold via authenticated UDP at ~30 Hz
    if (state.screen == GameScreen::Playing && net.clientSessionToken != 0) {
        net.inputSendTimer += dt;
        if (net.inputSendTimer >= 0.033f) {
            net.inputSendTimer = 0.f;
            sf::Packet inPkt;
            inPkt << static_cast<sf::Uint8>(state.localPlayerId)
                  << net.clientSessionToken
                  << std::clamp(localMove.x, -1.f, 1.f)
                  << std::clamp(localMove.y, -1.f, 1.f)
                  << localStealHeld;
            net.udpSocket.send(inPkt, net.hostIp, Config::LAN_UDP_HOST_PORT);
        }

        // 3. Receive authoritative UDP snapshots ONLY from our connected Host IP!
        sf::Packet snap;
        sf::IpAddress senderIp;
        unsigned short senderPort = 0;
        int udpProcessed = 0;
        while (udpProcessed < 32 && net.udpSocket.receive(snap, senderIp, senderPort) == sf::Socket::Done) {
            ++udpProcessed;
            if (senderIp == net.hostIp) {
                unpackSnapshot(state, snap);
            }
            snap.clear();
        }
    }
}
