#include "audio.h"
#include "config.h"
#include "economy.h"
#include "game.h"
#include "network.h"
#include "player.h"
#include "render.h"
#include "save.h"

#include <SFML/Graphics.hpp>
#include <algorithm>

int main() {
    sf::RenderWindow window(sf::VideoMode(Config::WINDOW_WIDTH, Config::WINDOW_HEIGHT),
                            "STEAL MY BRAINROT - C++ / SFML",
                            sf::Style::Titlebar | sf::Style::Close);
    window.setFramerateLimit(60);

    GameState state;
    initGame(state);

    RenderContext renderer;
    initRenderer(renderer);

    AudioSystem audio;
    initAudio(audio);

    NetworkState net;
    sf::Clock clock;

    while (window.isOpen()) {
        float dt = std::min(clock.restart().asSeconds(), 0.05f);

        bool p1DashPressed = false;
        bool p1FlexPressed = false;
        bool p1DoorPressed = false;
        bool p1BonkPressed = false;
        bool p1SellPressed = false;

        bool p2DashPressed = false;
        bool p2FlexPressed = false;
        bool p2DoorPressed = false;
        bool p2BonkPressed = false;
        bool p2SellPressed = false;

        sf::Vector2i mousePixel = sf::Mouse::getPosition(window);
        sf::Vector2f mouseUi = window.mapPixelToCoords(mousePixel, renderer.uiView);

        sf::Event ev;
        while (window.pollEvent(ev)) {
            if (ev.type == sf::Event::Closed) {
                window.close();
            } else if (ev.type == sf::Event::TextEntered && state.screen == GameScreen::LanLobby && state.lanEditingIp) {
                sf::Uint32 ch = ev.text.unicode;
                if (ch == 8) { // Backspace
                    if (!state.settings.lanIp.empty()) state.settings.lanIp.pop_back();
                } else if ((ch >= '0' && ch <= '9') || ch == '.') {
                    if (state.settings.lanIp.size() < 20) {
                        state.settings.lanIp.push_back(static_cast<char>(ch));
                    }
                }
            } else if (ev.type == sf::Event::MouseButtonPressed && ev.mouseButton.button == sf::Mouse::Left) {
                sf::Vector2f clickUi = window.mapPixelToCoords({ev.mouseButton.x, ev.mouseButton.y}, renderer.uiView);
                if (state.screen != GameScreen::Playing) {
                    handleMenuClick(state, net, clickUi);
                } else if (state.activeModal != ActiveModal::None) {
                    handleModalClick(state, net, clickUi);
                } else {
                    // Left-click during live gameplay = BONK thief!
                    if (net.isClient) sendClientActionTCP(net, NetActionType::Bonk);
                    else p1BonkPressed = true;
                }
            } else if (ev.type == sf::Event::KeyPressed) {
                if (state.screen == GameScreen::Playing) {
                    int myId = state.localPlayerId;

                    if (ev.key.code == sf::Keyboard::Escape) {
                        if (state.activeModal != ActiveModal::None) {
                            state.activeModal = ActiveModal::None;
                        } else {
                            state.screen = GameScreen::Paused;
                        }
                    } else if (ev.key.code == sf::Keyboard::B) {
                        if (state.activeModal == ActiveModal::Market) {
                            state.activeModal = ActiveModal::None;
                        } else if (isPlayerNearMarket(state, myId)) {
                            state.activeModal = ActiveModal::Market;
                            state.modalPlayerId = myId;
                            queueSound(state, SoundId::UiClick);
                        } else {
                            pushToast(state, "Walk to the CENTRAL MARKET (gold zone) to open [B] Shop!", sf::Color(255, 210, 85));
                            queueSound(state, SoundId::Error);
                        }
                    } else if (ev.key.code == sf::Keyboard::U) {
                        if (state.activeModal == ActiveModal::Upgrades) {
                            state.activeModal = ActiveModal::None;
                        } else if (isPlayerNearOwnUpgrade(state, myId)) {
                            state.activeModal = ActiveModal::Upgrades;
                            state.modalPlayerId = myId;
                            queueSound(state, SoundId::UiClick);
                        } else {
                            pushToast(state, "Return to YOUR BASE Upgrade Station to open [U] Upgrades!", sf::Color(135, 205, 255));
                            queueSound(state, SoundId::Error);
                        }
                    } else if (ev.key.code == sf::Keyboard::C) {
                        state.settings.fullMapCamera = !state.settings.fullMapCamera;
                        saveSettings(state.settings);
                        pushToast(state, state.settings.fullMapCamera ? "Camera: Full Arena View" : "Camera: Follow Player",
                                  sf::Color(150, 225, 255));
                    } else if (state.activeModal != ActiveModal::None) {
                        int numIdx = -1;
                        if (ev.key.code == sf::Keyboard::Num1) numIdx = 0;
                        else if (ev.key.code == sf::Keyboard::Num2) numIdx = 1;
                        else if (ev.key.code == sf::Keyboard::Num3) numIdx = 2;
                        else if (ev.key.code == sf::Keyboard::Num4) numIdx = 3;
                        else if (ev.key.code == sf::Keyboard::Num5) numIdx = 4;
                        else if (ev.key.code == sf::Keyboard::Num6) numIdx = 5;
                        else if (ev.key.code == sf::Keyboard::Num7) numIdx = 6;

                        if (state.activeModal == ActiveModal::Market) {
                            if (numIdx >= 0 && numIdx < 5) {
                                if (net.isClient) sendClientActionTCP(net, NetActionType::BuyMarketOffer, numIdx);
                                else buyMarketOffer(state, state.modalPlayerId, numIdx);
                            } else if (ev.key.code == sf::Keyboard::R) {
                                if (net.isClient) sendClientActionTCP(net, NetActionType::RerollMarket);
                                else rerollMarket(state, state.modalPlayerId);
                            }
                        } else if (state.activeModal == ActiveModal::Upgrades) {
                            if (net.isClient) {
                                if (numIdx == 0) sendClientActionTCP(net, NetActionType::UpgradeSlots);
                                else if (numIdx == 1) sendClientActionTCP(net, NetActionType::UpgradeSpeed);
                                else if (numIdx == 2) sendClientActionTCP(net, NetActionType::UpgradeDash);
                                else if (numIdx == 3) sendClientActionTCP(net, NetActionType::UpgradeSecurity);
                                else if (numIdx == 4) sendClientActionTCP(net, NetActionType::UpgradeCreature);
                                else if (numIdx == 5) sendClientActionTCP(net, NetActionType::SellNearest, 1);
                                else if (numIdx == 6) sendClientActionTCP(net, NetActionType::FuseCreatures);
                            } else {
                                if (numIdx == 0) upgradeBaseSlots(state, state.modalPlayerId);
                                else if (numIdx == 1) upgradePlayerSpeed(state, state.modalPlayerId);
                                else if (numIdx == 2) upgradePlayerDash(state, state.modalPlayerId);
                                else if (numIdx == 3) upgradeBaseSecurity(state, state.modalPlayerId);
                                else if (numIdx == 4) upgradeCreatureLevel(state, state.modalPlayerId, -1);
                                else if (numIdx == 5) sellWeakestOwnedCreature(state, state.modalPlayerId);
                                else if (numIdx == 6) fuseDuplicateCreatures(state, state.modalPlayerId);
                            }
                        }
                    } else {
                        // Gameplay one-shot keys
                        if (ev.key.code == sf::Keyboard::E && isPlayerNearMarket(state, myId)) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::BuyPedestal);
                            else tryBuyNearestMarketPedestal(state, myId);
                        } else if (ev.key.code == sf::Keyboard::Space) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::Dash);
                            else p1DashPressed = true;
                        } else if (ev.key.code == sf::Keyboard::Q) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::Flex);
                            else p1FlexPressed = true;
                        } else if (ev.key.code == sf::Keyboard::F) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::DoorLock);
                            else p1DoorPressed = true;
                        } else if (ev.key.code == sf::Keyboard::G) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::Bonk);
                            else p1BonkPressed = true;
                        } else if (ev.key.code == sf::Keyboard::X) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::SellNearest, 0);
                            else p1SellPressed = true;
                        } else if (ev.key.code == sf::Keyboard::Tab && !state.players.empty()) {
                            if (net.isClient) sendClientActionTCP(net, NetActionType::CycleFlex);
                            else cycleFlexSpecies(state, state.players[myId]);
                        }

                        // Player 2 controls in Local 2P mode
                        if (state.settings.mode == GameMode::Local2P && state.players.size() > 1) {
                            if ((ev.key.code == sf::Keyboard::Return || ev.key.code == sf::Keyboard::RControl) &&
                                isPlayerNearMarket(state, 1)) {
                                tryBuyNearestMarketPedestal(state, 1);
                            } else if (ev.key.code == sf::Keyboard::RShift) p2DashPressed = true;
                            else if (ev.key.code == sf::Keyboard::M) p2FlexPressed = true;
                            else if (ev.key.code == sf::Keyboard::Period) p2DoorPressed = true;
                            else if (ev.key.code == sf::Keyboard::K) p2BonkPressed = true;
                            else if (ev.key.code == sf::Keyboard::L) p2SellPressed = true;
                            else if (ev.key.code == sf::Keyboard::Slash) cycleFlexSpecies(state, state.players[1]);
                            else if (ev.key.code == sf::Keyboard::N) {
                                if (isPlayerNearMarket(state, 1)) {
                                    state.activeModal = ActiveModal::Market;
                                    state.modalPlayerId = 1;
                                } else {
                                    pushToast(state, "Player 2: Walk to Central Market to open [N] Shop!", sf::Color(255, 190, 95));
                                }
                            } else if (ev.key.code == sf::Keyboard::Comma) {
                                if (isPlayerNearOwnUpgrade(state, 1)) {
                                    state.activeModal = ActiveModal::Upgrades;
                                    state.modalPlayerId = 1;
                                } else {
                                    pushToast(state, "Player 2: Return to your base for [,] Upgrades!", sf::Color(150, 210, 255));
                                }
                            }
                        }
                    }
                } else if (state.screen == GameScreen::Paused && ev.key.code == sf::Keyboard::Escape) {
                    state.screen = GameScreen::Playing;
                } else if ((state.screen == GameScreen::Settings || state.screen == GameScreen::Help ||
                            state.screen == GameScreen::HighScores || state.screen == GameScreen::LanLobby) &&
                           ev.key.code == sf::Keyboard::Escape) {
                    if (state.screen == GameScreen::LanLobby) resetNetwork(net, state);
                    if (state.screen == GameScreen::Settings) saveSettings(state.settings);
                    state.screen = GameScreen::MainMenu;
                }
            }
        }

        if (state.quitRequested) {
            saveSettings(state.settings);
            window.close();
            break;
        }

        // Network lobby updates & live gameplay
        if (net.isHost) {
            updateNetworkHost(net, state, dt);
        }

        if (state.screen != GameScreen::Playing) {
            state.elapsedTime += dt;
            if (net.isClient) {
                updateNetworkClient(net, state, dt, {0.f, 0.f}, false);
            }
        } else if (net.isClient) {
            // LAN Client sends local inputs via UDP and receives authoritative state snapshots
            sf::Vector2f localMove{0.f, 0.f};
            bool localSteal = false;
            if (state.activeModal == ActiveModal::None) {
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::W)) localMove.y -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::S)) localMove.y += 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::A)) localMove.x -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::D)) localMove.x += 1.f;
                localSteal = sf::Keyboard::isKeyPressed(sf::Keyboard::E);
            }
            updateNetworkClient(net, state, dt, localMove, localSteal);
        } else {
            // Solo, Local 2P, or LAN Host (authoritative simulation for 2..10 players)
            size_t pCount = std::max<size_t>(state.players.size(), 2);
            std::vector<sf::Vector2f> moveInputs(pCount, {0.f, 0.f});
            std::vector<bool> stealHeld(pCount, false);
            std::vector<bool> dashPressed(pCount, false);
            std::vector<bool> flexPressed(pCount, false);
            std::vector<bool> doorPressed(pCount, false);
            std::vector<bool> bonkPressed(pCount, false);
            std::vector<bool> sellPressed(pCount, false);

            if (state.activeModal == ActiveModal::None) {
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::W)) moveInputs[0].y -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::S)) moveInputs[0].y += 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::A)) moveInputs[0].x -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::D)) moveInputs[0].x += 1.f;
                stealHeld[0] = sf::Keyboard::isKeyPressed(sf::Keyboard::E);

                if (state.settings.mode == GameMode::Local2P && pCount > 1) {
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Up)) moveInputs[1].y -= 1.f;
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Down)) moveInputs[1].y += 1.f;
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Left)) moveInputs[1].x -= 1.f;
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Right)) moveInputs[1].x += 1.f;
                    stealHeld[1] = sf::Keyboard::isKeyPressed(sf::Keyboard::Return) ||
                                   sf::Keyboard::isKeyPressed(sf::Keyboard::RControl);
                }
            }

            dashPressed[0] = p1DashPressed;
            flexPressed[0] = p1FlexPressed;
            doorPressed[0] = p1DoorPressed;
            bonkPressed[0] = p1BonkPressed;
            sellPressed[0] = p1SellPressed;

            if (state.settings.mode == GameMode::Local2P && pCount > 1) {
                dashPressed[1] = p2DashPressed;
                flexPressed[1] = p2FlexPressed;
                doorPressed[1] = p2DoorPressed;
                bonkPressed[1] = p2BonkPressed;
                sellPressed[1] = p2SellPressed;
            }

            // Merge remote LAN client inputs into slots 1..9
            if (net.isHost) {
                for (int i = 1; i < static_cast<int>(state.players.size()) && i < Config::MAX_PLAYERS; ++i) {
                    if (state.players[i].isRemote) {
                        moveInputs[i] = net.remoteMove[i];
                        stealHeld[i] = net.remoteSteal[i];
                        dashPressed[i] = net.remoteDash[i];
                        flexPressed[i] = net.remoteFlex[i];
                        doorPressed[i] = net.remoteDoor[i];
                        bonkPressed[i] = net.remoteBonk[i];
                        sellPressed[i] = net.remoteSell[i];
                        net.remoteDash[i] = false;
                        net.remoteFlex[i] = false;
                        net.remoteDoor[i] = false;
                        net.remoteBonk[i] = false;
                        net.remoteSell[i] = false;
                    }
                }
            }

            GameScreen prevScreen = state.screen;
            updateGame(state, dt, moveInputs, stealHeld, dashPressed, flexPressed, doorPressed, bonkPressed, sellPressed);
            if (net.isHost && prevScreen == GameScreen::Playing && state.screen == GameScreen::GameOver) {
                hostBroadcastGameOver(net);
            }
        }

        processSoundQueue(audio, state);
        renderFrame(window, renderer, state, mouseUi);
    }

    resetNetwork(net, state);
    return 0;
}
