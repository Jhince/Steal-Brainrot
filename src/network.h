#pragma once

#include "types.h"
#include <SFML/Network.hpp>
#include <array>
#include <memory>
#include <vector>

enum class NetActionType : sf::Uint8 {
    Dash = 1,
    Flex,
    CycleFlex,
    DoorLock,
    Bonk,
    SellNearest,
    BuyMarketOffer,
    RerollMarket,
    UpgradeSlots,
    UpgradeSpeed,
    UpgradeDash,
    UpgradeSecurity,
    UpgradeCreature,
    BuyPedestal,
    FuseCreatures
};

struct RemoteClient {
    std::unique_ptr<sf::TcpSocket> tcp;
    int playerId = -1;
    sf::IpAddress ip;
    unsigned short udpPort = 0;
    sf::Uint32 sessionToken = 0; // Anti-spoofing token verified on every UDP packet
};

struct NetworkState {
    bool isHost = false;
    bool isClient = false;

    // Host sockets
    sf::TcpListener listener;
    std::vector<RemoteClient> clients;

    // Client socket
    sf::TcpSocket clientTcp;
    sf::IpAddress hostIp;
    sf::Uint32 clientSessionToken = 0;

    // Shared UDP socket (Host binds to LAN_UDP_HOST_PORT, Client binds to AnyPort)
    sf::UdpSocket udpSocket;
    unsigned short localUdpPort = 0;

    // Remote inputs collected on Host (indexed by playerId 0..9)
    std::array<sf::Vector2f, 10> remoteMove{};
    std::array<bool, 10> remoteSteal{};
    std::array<bool, 10> remoteDash{};
    std::array<bool, 10> remoteFlex{};
    std::array<bool, 10> remoteDoor{};
    std::array<bool, 10> remoteBonk{};
    std::array<bool, 10> remoteSell{};

    float snapshotTimer = 0.f;
    float inputSendTimer = 0.f;
};

void resetNetwork(NetworkState& net, GameState& state);
bool startLanHost(NetworkState& net, GameState& state);
bool joinLanHost(NetworkState& net, GameState& state, const std::string& ipStr);
void hostLaunchLanMatch(NetworkState& net, GameState& state);

void sendClientActionTCP(NetworkState& net, NetActionType action, sf::Int32 arg = 0);
void updateNetworkHost(NetworkState& net, GameState& state, float dt);
void updateNetworkClient(NetworkState& net, GameState& state, float dt,
                         sf::Vector2f localMove, bool localStealHeld);
void hostBroadcastGameOver(NetworkState& net);
