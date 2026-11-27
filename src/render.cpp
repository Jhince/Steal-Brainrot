#include "render.h"
#include "ai.h"
#include "config.h"
#include "creature.h"
#include "economy.h"
#include "game.h"
#include "save.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
    sf::Color hsvToRgb(float h, float s, float v) {
        float c = v * s;
        float x = c * (1.f - std::fabs(std::fmod(h / 60.f, 2.f) - 1.f));
        float m = v - c;
        float r = 0.f, g = 0.f, b = 0.f;
        if (h < 60.f) { r = c; g = x; }
        else if (h < 120.f) { r = x; g = c; }
        else if (h < 180.f) { g = c; b = x; }
        else if (h < 240.f) { g = x; b = c; }
        else if (h < 300.f) { r = x; b = c; }
        else { r = c; b = x; }
        return sf::Color(
            static_cast<sf::Uint8>((r + m) * 255.f),
            static_cast<sf::Uint8>((g + m) * 255.f),
            static_cast<sf::Uint8>((b + m) * 255.f)
        );
    }

    sf::Color brighten(sf::Color c, int delta) {
        return sf::Color(
            static_cast<sf::Uint8>(std::clamp(static_cast<int>(c.r) + delta, 0, 255)),
            static_cast<sf::Uint8>(std::clamp(static_cast<int>(c.g) + delta, 0, 255)),
            static_cast<sf::Uint8>(std::clamp(static_cast<int>(c.b) + delta, 0, 255)),
            c.a
        );
    }

    std::string formatTime(float sec) {
        int total = std::max(0, static_cast<int>(std::ceil(sec)));
        int m = total / 60;
        int s = total % 60;
        std::ostringstream oss;
        oss << std::setw(2) << std::setfill('0') << m << ":"
            << std::setw(2) << std::setfill('0') << s;
        return oss.str();
    }

    std::string formatMoney(double val) {
        long long n = static_cast<long long>(std::floor(val));
        if (n >= 1000000) {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(1) << (static_cast<double>(n) / 1000000.0) << "M";
            return "$" + oss.str();
        }
        return "$" + std::to_string(n);
    }

    void drawText(sf::RenderWindow& window, const RenderContext& rc, const std::string& str,
                  sf::Vector2f pos, unsigned int size, sf::Color color, bool centered = false,
                  bool outline = true) {
        if (!rc.fontLoaded) return;
        sf::Text txt;
        txt.setFont(rc.font);
        txt.setString(str);
        txt.setCharacterSize(size);
        txt.setFillColor(color);
        if (outline) {
            txt.setOutlineColor(sf::Color(15, 18, 25, 225));
            txt.setOutlineThickness(2.f);
        }
        if (centered) {
            sf::FloatRect b = txt.getLocalBounds();
            txt.setOrigin(b.left + b.width * 0.5f, b.top + b.height * 0.5f);
        }
        txt.setPosition(pos);
        window.draw(txt);
    }

    void drawButton(sf::RenderWindow& window, const RenderContext& rc, sf::FloatRect rect,
                    const std::string& label, sf::Color fill, sf::Vector2f mouseUi,
                    sf::Color border = sf::Color::White, unsigned int textSize = 21) {
        bool hovered = rect.contains(mouseUi);
        sf::RectangleShape box({rect.width, rect.height});
        box.setPosition(rect.left, rect.top);
        box.setFillColor(hovered ? brighten(fill, 28) : fill);
        box.setOutlineThickness(hovered ? 3.5f : 2.f);
        box.setOutlineColor(hovered ? sf::Color(255, 240, 130) : border);
        window.draw(box);

        drawText(window, rc, label,
                 {rect.left + rect.width * 0.5f, rect.top + rect.height * 0.5f},
                 textSize, sf::Color::White, true);
    }

    void drawProgressRing(sf::RenderWindow& window, sf::Vector2f center, float radius, float progress, sf::Color color) {
        int segs = 28;
        int filled = static_cast<int>(std::clamp(progress, 0.f, 1.f) * segs);
        sf::CircleShape bg(radius);
        bg.setOrigin(radius, radius);
        bg.setPosition(center);
        bg.setFillColor(sf::Color::Transparent);
        bg.setOutlineThickness(5.f);
        bg.setOutlineColor(sf::Color(20, 20, 30, 180));
        window.draw(bg);

        if (filled <= 0) return;
        sf::VertexArray arc(sf::TriangleStrip, static_cast<size_t>((filled + 1) * 2));
        for (int i = 0; i <= filled; ++i) {
            float ang = -1.570796f + (static_cast<float>(i) / static_cast<float>(segs)) * 6.283185f;
            sf::Vector2f dir(std::cos(ang), std::sin(ang));
            arc[i * 2].position = center + dir * (radius - 4.f);
            arc[i * 2].color = color;
            arc[i * 2 + 1].position = center + dir * (radius + 4.f);
            arc[i * 2 + 1].color = color;
        }
        window.draw(arc);
    }

    void drawOffscreenArrow(sf::RenderWindow& window, const RenderContext& rc,
                            sf::Vector2f camCenter, sf::Vector2f targetWorldPos,
                            sf::Color color, const std::string& label) {
        const float W = static_cast<float>(Config::WINDOW_WIDTH);
        const float H = static_cast<float>(Config::WINDOW_HEIGHT);
        sf::Vector2f diff = targetWorldPos - camCenter;

        // Already visible on screen? Skip arrow!
        if (std::fabs(diff.x) < W * 0.46f && std::fabs(diff.y) < H * 0.44f) return;

        float angle = std::atan2(diff.y, diff.x);
        float marginX = W * 0.5f - 48.f;
        float marginY = H * 0.5f - 85.f;
        float cosA = std::cos(angle);
        float sinA = std::sin(angle);

        float scale = 1e9f;
        if (std::fabs(cosA) > 0.001f) scale = std::min(scale, marginX / std::fabs(cosA));
        if (std::fabs(sinA) > 0.001f) scale = std::min(scale, marginY / std::fabs(sinA));

        sf::Vector2f pos(W * 0.5f + cosA * scale, H * 0.5f + sinA * scale);

        sf::CircleShape tri(14.f, 3);
        tri.setOrigin(14.f, 14.f);
        tri.setPosition(pos);
        tri.setRotation(angle * 180.f / 3.14159265f + 90.f);
        tri.setFillColor(color);
        tri.setOutlineThickness(2.f);
        tri.setOutlineColor(sf::Color(15, 18, 25));
        window.draw(tri);

        sf::Vector2f labelPos = pos - sf::Vector2f(cosA * 26.f, sinA * 24.f);
        drawText(window, rc, label, labelPos, 12, color, true);
    }

    void drawGlow(sf::RenderWindow& window, const RenderContext& rc, sf::Vector2f pos,
                  float radius, sf::Color color) {
        sf::Sprite spr(rc.textures.glowTex);
        sf::Vector2u sz = rc.textures.glowTex.getSize();
        if (sz.x == 0) return;
        spr.setOrigin(static_cast<float>(sz.x) * 0.5f, static_cast<float>(sz.y) * 0.5f);
        spr.setPosition(pos);
        float s = (radius * 2.f) / static_cast<float>(sz.x);
        spr.setScale(s, s);
        spr.setColor(color);
        window.draw(spr, sf::RenderStates(sf::BlendAdd));
    }

    void drawShadow(sf::RenderWindow& window, const RenderContext& rc, sf::Vector2f pos,
                    float rx, float ry, float alphaScale = 1.f) {
        sf::Sprite spr(rc.textures.shadowTex);
        sf::Vector2u sz = rc.textures.shadowTex.getSize();
        if (sz.x == 0) return;
        spr.setOrigin(static_cast<float>(sz.x) * 0.5f, static_cast<float>(sz.y) * 0.5f);
        spr.setPosition(pos);
        spr.setScale((rx * 2.f) / static_cast<float>(sz.x), (ry * 2.f) / static_cast<float>(sz.y));
        spr.setColor(sf::Color(255, 255, 255, static_cast<sf::Uint8>(220.f * alphaScale)));
        window.draw(spr);
    }

    void drawCreatureVisual(sf::RenderWindow& window, const RenderContext& rc,
                            CreatureSpecies species, Mutation mutation, int level,
                            sf::Vector2f pos, float animPhase, bool distracted,
                            float elapsedTime, float alphaScale = 1.f, float recoilTimer = 0.f) {
        const CreatureDef& def = Config::getCreatureDef(species);
        float bobSin = std::sin(animPhase);
        float bobY = bobSin * (distracted ? 7.f : 3.5f);
        float danceX = distracted ? std::cos(animPhase * 1.4f) * 5.5f : 0.f;
        sf::Vector2f p = pos + sf::Vector2f(danceX, bobY);
        sf::Uint8 a = static_cast<sf::Uint8>(255.f * alphaScale);

        // Soft additive glow for mutations & Legendary species!
        if (mutation != Mutation::None) {
            sf::Color haloCol(255, 215, 50, static_cast<sf::Uint8>(175 * alphaScale));
            if (mutation == Mutation::Diamond) haloCol = sf::Color(80, 235, 255, static_cast<sf::Uint8>(195 * alphaScale));
            else if (mutation == Mutation::Rainbow) {
                haloCol = hsvToRgb(std::fmod(elapsedTime * 160.f, 360.f), 0.9f, 1.f);
                haloCol.a = static_cast<sf::Uint8>(215 * alphaScale);
            } else if (mutation == Mutation::Mutation67) {
                haloCol = sf::Color(255, 65, 225, static_cast<sf::Uint8>(235 * alphaScale));
            }
            float pulse = 26.f + std::sin(elapsedTime * 7.f) * 3.5f;
            drawGlow(window, rc, p, pulse * 1.65f, sf::Color(haloCol.r, haloCol.g, haloCol.b, static_cast<sf::Uint8>(145 * alphaScale)));
            sf::CircleShape halo(pulse);
            halo.setOrigin(pulse, pulse);
            halo.setPosition(p);
            halo.setFillColor(sf::Color(haloCol.r, haloCol.g, haloCol.b, static_cast<sf::Uint8>(40 * alphaScale)));
            halo.setOutlineThickness(2.5f);
            halo.setOutlineColor(haloCol);
            window.draw(halo);
        } else if (def.rarity == Rarity::Legendary) {
            drawGlow(window, rc, p, 44.f, sf::Color(255, 200, 65, static_cast<sf::Uint8>(110 * alphaScale)));
        }

        // Soft elliptical ground contact shadow
        drawShadow(window, rc, {pos.x, pos.y + 20.f}, 21.f, 9.f, alphaScale);

        // Primary path: High-res transparent cartoon PNG Sprite with Squash & Stretch + Recoil + Dance Wobble!
        size_t spIdx = static_cast<size_t>(species);
        if (spIdx < rc.textures.hasCreatureTex.size() && rc.textures.hasCreatureTex[spIdx]) {
            const sf::Texture& tex = rc.textures.creatureTex[spIdx];
            sf::Sprite spr(tex);
            sf::Vector2u sz = tex.getSize();
            spr.setOrigin(static_cast<float>(sz.x) * 0.5f, static_cast<float>(sz.y) * 0.5f);
            spr.setPosition(p);

            float targetPx = (def.rarity == Rarity::Legendary) ? 64.f : 56.f;
            float baseScale = targetPx / static_cast<float>(std::max(1u, sz.x));

            // Squash & stretch on bobbing + crisp punch on shoot recoil
            float squash = 1.f + bobSin * (distracted ? 0.09f : 0.045f);
            float recoilKick = (recoilTimer > 0.f) ? (recoilTimer / 0.16f) * 0.22f : 0.f;
            float sx = baseScale * (1.f / squash + recoilKick);
            float sy = baseScale * (squash - recoilKick * 0.65f);
            spr.setScale(sx, sy);

            float rot = distracted ? (std::sin(animPhase * 1.6f) * 16.f)
                                   : (recoilTimer > 0.f ? -10.f * (recoilTimer / 0.16f) : std::sin(animPhase * 0.5f) * 2.5f);
            spr.setRotation(rot);

            // Subtle mutation tint shimmer
            sf::Color tint(255, 255, 255, a);
            if (mutation == Mutation::Golden) tint = sf::Color(255, 238, 175, a);
            else if (mutation == Mutation::Diamond) tint = sf::Color(195, 245, 255, a);
            else if (mutation == Mutation::Rainbow) {
                sf::Color rcCol = hsvToRgb(std::fmod(elapsedTime * 150.f, 360.f), 0.38f, 1.f);
                tint = sf::Color(rcCol.r, rcCol.g, rcCol.b, a);
            } else if (mutation == Mutation::Mutation67) {
                tint = sf::Color(255, 210, 245, a);
            }
            spr.setColor(tint);
            window.draw(spr);

            if (level > 1 && alphaScale > 0.8f) {
                std::string stars(static_cast<size_t>(level), '*');
                drawText(window, rc, stars, {p.x, p.y - 31.f}, 14, sf::Color(255, 230, 65), true);
            }
            if (distracted && alphaScale > 0.8f) {
                const char* tag = (species == CreatureSpecies::The67God) ? "DANCING!" : "DISTRACTED!";
                drawText(window, rc, tag, {p.x, p.y - 40.f}, 12, sf::Color(255, 130, 255), true);
            }
            return;
        }

        // Vector Fallback (used only if a PNG file is missing)
        sf::Color col1 = def.primaryColor; col1.a = a;
        sf::Color col2 = def.accentColor; col2.a = a;

        switch (species) {
            case CreatureSpecies::BananiniCriminalini: {
                sf::CircleShape body(16.f);
                body.setScale(0.75f, 1.25f);
                body.setOrigin(16.f, 16.f);
                body.setPosition(p);
                body.setRotation(15.f);
                body.setFillColor(col1);
                body.setOutlineThickness(2.f);
                body.setOutlineColor(sf::Color(80, 60, 15, a));
                window.draw(body);

                sf::RectangleShape mask({22.f, 8.f});
                mask.setOrigin(11.f, 4.f);
                mask.setPosition(p.x, p.y - 4.f);
                mask.setFillColor(col2);
                window.draw(mask);

                sf::CircleShape eye(2.5f);
                eye.setFillColor(sf::Color(255, 255, 255, a));
                eye.setPosition(p.x - 7.f, p.y - 6.5f);
                window.draw(eye);
                eye.setPosition(p.x + 2.f, p.y - 6.5f);
                window.draw(eye);
                break;
            }
            case CreatureSpecies::Fridgerino: {
                sf::RectangleShape body({26.f, 34.f});
                body.setOrigin(13.f, 17.f);
                body.setPosition(p);
                body.setFillColor(col1);
                body.setOutlineThickness(2.5f);
                body.setOutlineColor(col2);
                window.draw(body);

                sf::RectangleShape line({26.f, 2.f});
                line.setOrigin(13.f, 1.f);
                line.setPosition(p.x, p.y - 4.f);
                line.setFillColor(col2);
                window.draw(line);

                sf::CircleShape eye(2.8f);
                eye.setFillColor(sf::Color(20, 40, 80, a));
                eye.setPosition(p.x - 7.f, p.y - 12.f);
                window.draw(eye);
                eye.setPosition(p.x + 2.f, p.y - 12.f);
                window.draw(eye);
                break;
            }
            case CreatureSpecies::PigeonioMafia: {
                sf::CircleShape body(16.f);
                body.setOrigin(16.f, 16.f);
                body.setPosition(p);
                body.setFillColor(col1);
                body.setOutlineThickness(2.f);
                body.setOutlineColor(col2);
                window.draw(body);

                sf::RectangleShape brim({32.f, 5.f});
                brim.setOrigin(16.f, 2.5f);
                brim.setPosition(p.x, p.y - 13.f);
                brim.setFillColor(col2);
                window.draw(brim);

                sf::RectangleShape hat({18.f, 10.f});
                hat.setOrigin(9.f, 10.f);
                hat.setPosition(p.x, p.y - 13.f);
                hat.setFillColor(col2);
                window.draw(hat);

                sf::CircleShape beak(4.5f, 3);
                beak.setOrigin(4.5f, 4.5f);
                beak.setPosition(p.x + 11.f, p.y - 1.f);
                beak.setRotation(90.f);
                beak.setFillColor(sf::Color(255, 165, 35, a));
                window.draw(beak);
                break;
            }
            case CreatureSpecies::FrogginiRizzini: {
                sf::CircleShape body(17.f);
                body.setScale(1.1f, 0.9f);
                body.setOrigin(17.f, 17.f);
                body.setPosition(p);
                body.setFillColor(col1);
                body.setOutlineThickness(2.f);
                body.setOutlineColor(sf::Color(35, 110, 45, a));
                window.draw(body);

                sf::RectangleShape shades({24.f, 7.f});
                shades.setOrigin(12.f, 3.5f);
                shades.setPosition(p.x, p.y - 5.f);
                shades.setFillColor(sf::Color(15, 15, 25, a));
                shades.setOutlineThickness(1.5f);
                shades.setOutlineColor(col2);
                window.draw(shades);
                break;
            }
            case CreatureSpecies::CappuccinioAssassino: {
                sf::RectangleShape cup({24.f, 26.f});
                cup.setOrigin(12.f, 13.f);
                cup.setPosition(p.x, p.y + 2.f);
                cup.setFillColor(col1);
                cup.setOutlineThickness(2.f);
                cup.setOutlineColor(col2);
                window.draw(cup);

                sf::CircleShape foam(12.f);
                foam.setScale(1.f, 0.45f);
                foam.setOrigin(12.f, 12.f);
                foam.setPosition(p.x, p.y - 10.f);
                foam.setFillColor(sf::Color(245, 235, 220, a));
                window.draw(foam);

                sf::RectangleShape band({26.f, 5.5f});
                band.setOrigin(13.f, 2.75f);
                band.setPosition(p.x, p.y - 4.f);
                band.setFillColor(sf::Color(220, 40, 55, a));
                window.draw(band);
                break;
            }
            case CreatureSpecies::Sharkanini67: {
                sf::CircleShape fin(10.f, 3);
                fin.setOrigin(10.f, 10.f);
                fin.setPosition(p.x, p.y - 16.f);
                fin.setFillColor(col1);
                window.draw(fin);

                sf::CircleShape body(18.f);
                body.setOrigin(18.f, 18.f);
                body.setPosition(p);
                body.setFillColor(col1);
                body.setOutlineThickness(2.5f);
                body.setOutlineColor(col2);
                window.draw(body);

                drawText(window, rc, "67", p, 13, sf::Color::White, true);
                break;
            }
            case CreatureSpecies::The67God: {
                sf::CircleShape aura(24.f);
                aura.setOrigin(24.f, 24.f);
                aura.setPosition(p);
                aura.setFillColor(sf::Color(255, 210, 50, static_cast<sf::Uint8>(75 * alphaScale)));
                aura.setOutlineThickness(3.f);
                aura.setOutlineColor(col2);
                window.draw(aura);

                sf::CircleShape core(18.f);
                core.setOrigin(18.f, 18.f);
                core.setPosition(p);
                core.setFillColor(col1);
                core.setOutlineThickness(2.5f);
                core.setOutlineColor(sf::Color::White);
                window.draw(core);

                sf::ConvexShape crown;
                crown.setPointCount(5);
                crown.setPoint(0, {-11.f, 0.f});
                crown.setPoint(1, {-11.f, -10.f});
                crown.setPoint(2, {0.f, -5.f});
                crown.setPoint(3, {11.f, -10.f});
                crown.setPoint(4, {11.f, 0.f});
                crown.setPosition(p.x, p.y - 18.f);
                crown.setFillColor(sf::Color(255, 235, 70, a));
                window.draw(crown);

                drawText(window, rc, "67", p, 16, sf::Color::White, true);
                break;
            }
            case CreatureSpecies::TralaleroTralala: {
                // Blue shark wearing crisp white sneakers!
                sf::CircleShape body(17.f);
                body.setOrigin(17.f, 17.f);
                body.setPosition(p.x, p.y - 2.f);
                body.setFillColor(col1);
                body.setOutlineThickness(2.f);
                body.setOutlineColor(sf::Color(25, 85, 130, a));
                window.draw(body);

                // Two little white sneakers underneath
                sf::RectangleShape shoe({11.f, 7.f});
                shoe.setFillColor(col2);
                shoe.setOutlineThickness(1.5f);
                shoe.setOutlineColor(sf::Color(30, 120, 210, a));
                shoe.setPosition(p.x - 13.f, p.y + 11.f);
                window.draw(shoe);
                shoe.setPosition(p.x + 2.f, p.y + 11.f);
                window.draw(shoe);
                break;
            }
            case CreatureSpecies::BombardiroCrocodilo: {
                // Bomber wings + green croc fuselage
                sf::RectangleShape wings({40.f, 10.f});
                wings.setOrigin(20.f, 5.f);
                wings.setPosition(p);
                wings.setFillColor(col2);
                wings.setOutlineThickness(1.5f);
                wings.setOutlineColor(sf::Color(60, 70, 80, a));
                window.draw(wings);

                sf::RectangleShape body({20.f, 30.f});
                body.setOrigin(10.f, 15.f);
                body.setPosition(p);
                body.setFillColor(col1);
                body.setOutlineThickness(2.f);
                body.setOutlineColor(sf::Color(35, 85, 35, a));
                window.draw(body);
                break;
            }
            case CreatureSpecies::TungTungSahur: {
                // Wooden drum log titan with golden rim & glowing eyes
                sf::RectangleShape log({24.f, 38.f});
                log.setOrigin(12.f, 19.f);
                log.setPosition(p);
                log.setFillColor(col1);
                log.setOutlineThickness(2.5f);
                log.setOutlineColor(col2);
                window.draw(log);

                sf::CircleShape eye(3.2f);
                eye.setFillColor(sf::Color(255, 250, 220, a));
                eye.setPosition(p.x - 7.f, p.y - 10.f);
                window.draw(eye);
                eye.setPosition(p.x + 2.f, p.y - 10.f);
                window.draw(eye);
                break;
            }
            default:
                break;
        }

        if (level > 1 && alphaScale > 0.8f) {
            std::string stars(static_cast<size_t>(level), '*');
            drawText(window, rc, stars, {p.x, p.y - 25.f}, 14, sf::Color(255, 230, 65), true);
        }

        if (distracted && alphaScale > 0.8f) {
            const char* tag = (species == CreatureSpecies::The67God) ? "DANCING!" : "DISTRACTED!";
            drawText(window, rc, tag, {p.x, p.y - 34.f}, 12, sf::Color(255, 130, 255), true);
        }
    }

    bool playerOwnsSpecies(const GameState& state, int playerId, CreatureSpecies sp) {
        for (const auto& c : state.creatures) {
            if (c.ownerId == playerId) {
                if (sp == CreatureSpecies::The67God && Config::getCreatureDef(c.species).is67Family) return true;
                if (c.species == sp) return true;
            }
        }
        return false;
    }
}

bool initRenderer(RenderContext& rc) {
    rc.fontLoaded = rc.font.loadFromFile("assets/fonts/game_font.ttf");
    if (!rc.fontLoaded) rc.fontLoaded = rc.font.loadFromFile("C:/Windows/Fonts/arialbd.ttf");
    if (!rc.fontLoaded) rc.fontLoaded = rc.font.loadFromFile("C:/Windows/Fonts/arial.ttf");

    initTextureBank(rc.textures);

    rc.uiView = sf::View(sf::FloatRect(0.f, 0.f, static_cast<float>(Config::WINDOW_WIDTH),
                                       static_cast<float>(Config::WINDOW_HEIGHT)));
    rc.worldView = rc.uiView;
    return rc.fontLoaded;
}

static void renderWorld(sf::RenderWindow& window, RenderContext& rc, const GameState& state, sf::Vector2f& outCamCenter) {
    int camPid = std::clamp(state.localPlayerId, 0, std::max(0, static_cast<int>(state.players.size()) - 1));
    bool useFullMap = (state.settings.mode == GameMode::Local2P) || state.settings.fullMapCamera;

    if (useFullMap) {
        rc.worldView = sf::View(sf::FloatRect(0.f, 0.f, state.worldWidth, state.worldHeight));
        outCamCenter = {state.worldWidth * 0.5f, state.worldHeight * 0.5f};
    } else {
        sf::Vector2f center = state.players.empty() ? sf::Vector2f(state.worldWidth * 0.5f, state.worldHeight * 0.5f)
                                                    : state.players[camPid].pos;
        float halfW = Config::WINDOW_WIDTH * 0.5f;
        float halfH = Config::WINDOW_HEIGHT * 0.5f;
        center.x = std::clamp(center.x, halfW, std::max(halfW, state.worldWidth - halfW));
        center.y = std::clamp(center.y, halfH, std::max(halfH, state.worldHeight - halfH));
        outCamCenter = center;
        rc.worldView = sf::View(center, {static_cast<float>(Config::WINDOW_WIDTH),
                                         static_cast<float>(Config::WINDOW_HEIGHT)});
    }

    if (state.screenShakeTimer > 0.f) {
        sf::Vector2f off(randFloat(-state.screenShakeIntensity, state.screenShakeIntensity),
                         randFloat(-state.screenShakeIntensity, state.screenShakeIntensity));
        rc.worldView.move(off);
    }

    window.setView(rc.worldView);

    const MapDef& mapDef = Config::getMapDef(state.settings.mapId);

    // 1. Map-themed Seamless Tiled Floor Texture + subtle grid/atmosphere
    size_t mapIdx = static_cast<size_t>(state.settings.mapId);
    if (mapIdx < rc.textures.hasFloorTex.size() && rc.textures.hasFloorTex[mapIdx]) {
        sf::Sprite floorSpr(rc.textures.floorTex[mapIdx]);
        floorSpr.setTextureRect(sf::IntRect(0, 0, static_cast<int>(state.worldWidth), static_cast<int>(state.worldHeight)));
        window.draw(floorSpr);
    } else {
        sf::RectangleShape bg({state.worldWidth, state.worldHeight});
        bg.setFillColor(mapDef.floorColor);
        window.draw(bg);

        sf::VertexArray grid(sf::Lines);
        for (float x = 0.f; x <= state.worldWidth; x += 80.f) {
            grid.append({{x, 0.f}, mapDef.gridColor});
            grid.append({{x, state.worldHeight}, mapDef.gridColor});
        }
        for (float y = 0.f; y <= state.worldHeight; y += 80.f) {
            grid.append({{0.f, y}, mapDef.gridColor});
            grid.append({{state.worldWidth, y}, mapDef.gridColor});
        }
        window.draw(grid);
    }

    // Extra visual flavor per map theme
    if (state.settings.mapId == MapId::VolcanoVault) {
        // Glowing magma veins across the mid-field
        sf::RectangleShape vein({state.worldWidth - 160.f, 4.f});
        vein.setPosition(80.f, state.worldHeight * 0.5f - 2.f);
        vein.setFillColor(sf::Color(255, 110, 35, 95));
        window.draw(vein);
    } else if (state.settings.mapId == MapId::NeonGrid67) {
        // Cyber synthwave horizon accent lanes
        sf::RectangleShape lane1({state.worldWidth, 3.f});
        lane1.setPosition(0.f, state.worldHeight * 0.5f - 190.f);
        lane1.setFillColor(sf::Color(80, 240, 255, 70));
        window.draw(lane1);
        lane1.setPosition(0.f, state.worldHeight * 0.5f + 187.f);
        lane1.setFillColor(sf::Color(255, 75, 225, 70));
        window.draw(lane1);
    } else if (state.settings.mapId == MapId::FrostFortress) {
        // Icy frost arena ring around center
        sf::CircleShape frostRing(255.f);
        frostRing.setOrigin(255.f, 255.f);
        frostRing.setPosition(state.worldWidth * 0.5f, state.worldHeight * 0.5f);
        frostRing.setFillColor(sf::Color::Transparent);
        frostRing.setOutlineThickness(3.f);
        frostRing.setOutlineColor(sf::Color(140, 225, 255, 55));
        window.draw(frostRing);
    }

    // 1.5. Interactive Map Zones with Additive Glows!
    for (const auto& z : state.mapZones) {
        if (z.type == MapZoneType::SpeedPad) {
            drawGlow(window, rc, z.pos, z.radius * 1.6f, sf::Color(70, 255, 145, 110));
            sf::CircleShape pad(z.radius);
            pad.setOrigin(z.radius, z.radius);
            pad.setPosition(z.pos);
            pad.setFillColor(sf::Color(45, 215, 115, 75));
            pad.setOutlineThickness(3.f);
            pad.setOutlineColor(sf::Color(110, 255, 165));
            window.draw(pad);
            drawText(window, rc, ">> BOOST >>", z.pos, 11, sf::Color(165, 255, 195), true);
        } else if (z.type == MapZoneType::IcePatch) {
            drawGlow(window, rc, z.pos, z.radius * 1.25f, sf::Color(120, 220, 255, 70));
            sf::CircleShape ice(z.radius);
            ice.setOrigin(z.radius, z.radius);
            ice.setPosition(z.pos);
            ice.setFillColor(sf::Color(145, 225, 255, 58));
            ice.setOutlineThickness(2.5f);
            ice.setOutlineColor(sf::Color(200, 242, 255, 170));
            window.draw(ice);
            drawText(window, rc, "ICE DRIFT", z.pos, 11, sf::Color(200, 245, 255, 185), true, false);
        } else if (z.type == MapZoneType::LavaGeyser) {
            bool warning = (z.timer >= 2.5f && !z.active);
            if (z.active) drawGlow(window, rc, z.pos, z.radius * 2.1f, sf::Color(255, 110, 30, 175));
            else if (warning) drawGlow(window, rc, z.pos, z.radius * 1.5f, sf::Color(255, 195, 45, 100));
            sf::CircleShape pit(z.radius);
            pit.setOrigin(z.radius, z.radius);
            pit.setPosition(z.pos);
            if (z.active) {
                pit.setFillColor(sf::Color(255, 95, 25, 200));
                pit.setOutlineThickness(4.f);
                pit.setOutlineColor(sf::Color(255, 235, 85));
            } else if (warning) {
                pit.setFillColor(sf::Color(255, 175, 45, 85));
                pit.setOutlineThickness(3.f);
                pit.setOutlineColor(sf::Color(255, 215, 65));
            } else {
                pit.setFillColor(sf::Color(65, 28, 22, 130));
                pit.setOutlineThickness(2.f);
                pit.setOutlineColor(sf::Color(135, 55, 35));
            }
            window.draw(pit);
            if (z.active) drawText(window, rc, "LAVA!!", z.pos, 13, sf::Color::White, true);
            else if (warning) drawText(window, rc, "WATCH OUT!", z.pos, 10, sf::Color(255, 235, 95), true);
        } else if (z.type == MapZoneType::PortalA || z.type == MapZoneType::PortalB) {
            sf::Color pCol = (z.type == MapZoneType::PortalA) ? sf::Color(75, 245, 255) : sf::Color(255, 85, 235);
            float pulse = z.radius + std::sin(state.elapsedTime * 6.f) * 3.f;
            drawGlow(window, rc, z.pos, pulse * 1.85f, sf::Color(pCol.r, pCol.g, pCol.b, 145));
            sf::CircleShape ring(pulse);
            ring.setOrigin(pulse, pulse);
            ring.setPosition(z.pos);
            ring.setFillColor(sf::Color(pCol.r, pCol.g, pCol.b, 55));
            ring.setOutlineThickness(3.5f);
            ring.setOutlineColor(pCol);
            window.draw(ring);
            drawText(window, rc, "WARP", z.pos, 12, sf::Color::White, true);
        }
    }

    // 1.6. Arena Power-Ups & Mystery Brainrot Crate with Additive Glows
    for (const auto& pu : state.powerUps) {
        if (!pu.active) continue;
        sf::Color c = Config::getPowerUpColor(pu.type);
        float bob = std::sin(state.elapsedTime * 6.f) * 4.f;
        drawGlow(window, rc, {pu.pos.x, pu.pos.y + bob}, 42.f, sf::Color(c.r, c.g, c.b, 150));
        sf::CircleShape orb(18.f);
        orb.setOrigin(18.f, 18.f);
        orb.setPosition(pu.pos.x, pu.pos.y + bob);
        orb.setFillColor(sf::Color(c.r, c.g, c.b, 215));
        orb.setOutlineThickness(3.f);
        orb.setOutlineColor(sf::Color::White);
        window.draw(orb);
        drawText(window, rc, Config::getPowerUpName(pu.type), {pu.pos.x, pu.pos.y + 26.f}, 11, c, true);
    }

    if (state.mysteryCrate.active) {
        sf::Vector2f cp = state.mysteryCrate.pos;
        float pulse = 26.f + std::sin(state.elapsedTime * 7.f) * 2.5f;
        drawGlow(window, rc, cp, pulse * 2.2f, sf::Color(255, 215, 55, 165));
        drawShadow(window, rc, {cp.x, cp.y + 16.f}, 24.f, 9.f, 1.f);

        sf::RectangleShape chest({34.f, 28.f});
        chest.setOrigin(17.f, 14.f);
        chest.setPosition(cp);
        chest.setFillColor(sf::Color(215, 155, 35));
        chest.setOutlineThickness(3.f);
        chest.setOutlineColor(sf::Color(255, 240, 120));
        window.draw(chest);
        drawText(window, rc, "?", cp, 20, sf::Color::White, true);
        drawText(window, rc, "MYSTERY CRATE [Hold E]", {cp.x, cp.y + 26.f}, 11, sf::Color(255, 230, 85), true);
        if (state.mysteryCrate.openProgress > 0.01f) {
            drawProgressRing(window, cp, 30.f, state.mysteryCrate.openProgress, sf::Color(255, 230, 75));
        }
    }

    // 2. Central Market Safe Zone + 5 Physical Creature Pedestals!
    sf::RectangleShape mkt({state.marketZone.width, state.marketZone.height});
    mkt.setPosition(state.marketZone.left, state.marketZone.top);
    mkt.setFillColor(mapDef.marketFill);
    mkt.setOutlineThickness(4.f);
    mkt.setOutlineColor(mapDef.marketOutline);
    window.draw(mkt);

    drawText(window, rc, "CENTRAL MARKET (SAFE ZONE) - Restock " + std::to_string(static_cast<int>(state.marketRefreshTimer) + 1) + "s",
             {state.marketZone.left + state.marketZone.width * 0.5f, state.marketZone.top + 16.f},
             13, sf::Color(255, 225, 95), true);
    drawText(window, rc, "Walk to pedestal + [E] to Buy  |  [B] Full Shop & Reroll",
             {state.marketZone.left + state.marketZone.width * 0.5f, state.marketZone.top + state.marketZone.height - 14.f},
             11, sf::Color(185, 235, 255), true);

    for (size_t i = 0; i < state.marketOffers.size(); ++i) {
        const auto& off = state.marketOffers[i];
        const CreatureDef& def = Config::getCreatureDef(off.species);

        sf::CircleShape ped(24.f);
        ped.setOrigin(24.f, 24.f);
        ped.setPosition(off.pedestalPos);
        ped.setFillColor(off.sold ? sf::Color(35, 40, 48, 150) : sf::Color(30, 45, 62, 220));
        ped.setOutlineThickness(2.5f);
        ped.setOutlineColor(off.sold ? sf::Color(90, 95, 105) : Config::getRarityColor(def.rarity));
        window.draw(ped);

        if (off.sold) {
            drawText(window, rc, "SOLD", off.pedestalPos, 11, sf::Color(140, 145, 155), true);
        } else {
            drawCreatureVisual(window, rc, off.species, off.mutation, 1, off.pedestalPos,
                               state.elapsedTime * 3.5f + static_cast<float>(i), false, state.elapsedTime, 0.95f);
            drawText(window, rc, "$" + std::to_string(off.price),
                     {off.pedestalPos.x, off.pedestalPos.y + 27.f}, 12, sf::Color(135, 255, 145), true);

            // Show quick-buy prompt when local player stands near this pedestal
            if (!state.players.empty() && vecDist(state.players[camPid].pos, off.pedestalPos) < 52.f) {
                drawText(window, rc, "[E] BUY " + std::string(def.shortName),
                         {off.pedestalPos.x, off.pedestalPos.y - 30.f}, 12, sf::Color(255, 235, 90), true);
            }
        }
    }

    // 3. Bases
    for (const auto& b : state.bases) {
        sf::RectangleShape floor({b.bounds.width, b.bounds.height});
        floor.setPosition(b.bounds.left, b.bounds.top);
        sf::Color tint = b.color;
        tint.a = (b.alarmTimer > 0.f && static_cast<int>(state.elapsedTime * 10.f) % 2 == 0) ? 95 : 42;
        floor.setFillColor(tint);
        window.draw(floor);

        drawText(window, rc, state.players[b.ownerId].name + "'s BASE (Sec Lvl " + std::to_string(b.securityLevel) + ")",
                 {b.bounds.left + b.bounds.width * 0.5f, b.bounds.top + 24.f}, 15, b.color, true);

        for (int s = 0; s < Config::MAX_SLOTS; ++s) {
            bool unlocked = (s < b.maxSlots);
            sf::CircleShape slot(24.f);
            slot.setOrigin(24.f, 24.f);
            slot.setPosition(b.slotPositions[s]);
            slot.setFillColor(unlocked ? sf::Color(25, 32, 38, 175) : sf::Color(25, 25, 28, 90));
            slot.setOutlineThickness(2.f);
            slot.setOutlineColor(unlocked ? sf::Color(b.color.r, b.color.g, b.color.b, 170) : sf::Color(80, 80, 90, 90));
            window.draw(slot);
            if (!unlocked) {
                drawText(window, rc, "LOCK", b.slotPositions[s], 10, sf::Color(130, 130, 145), true, false);
            }
        }

        // Vault Pad with warm golden glow
        if (b.storedMoney >= 10.f) {
            drawGlow(window, rc, b.vaultPos, 46.f, sf::Color(255, 215, 65, 120));
        }
        sf::CircleShape vault(28.f);
        vault.setOrigin(28.f, 28.f);
        vault.setPosition(b.vaultPos);
        vault.setFillColor(sf::Color(220, 180, 35, 170));
        vault.setOutlineThickness(3.f);
        vault.setOutlineColor(sf::Color(255, 240, 130));
        window.draw(vault);
        drawText(window, rc, "VAULT", {b.vaultPos.x, b.vaultPos.y - 8.f}, 11, sf::Color::White, true);
        drawText(window, rc, formatMoney(b.storedMoney), {b.vaultPos.x, b.vaultPos.y + 9.f}, 13, sf::Color(150, 255, 140), true);

        // Upgrade Terminal
        sf::RectangleShape upg({62.f, 44.f});
        upg.setOrigin(31.f, 22.f);
        upg.setPosition(b.upgradePos);
        upg.setFillColor(sf::Color(70, 95, 195, 195));
        upg.setOutlineThickness(2.5f);
        upg.setOutlineColor(sf::Color(150, 195, 255));
        window.draw(upg);
        drawText(window, rc, "UPG [U]", b.upgradePos, 11, sf::Color::White, true);

        // Security Door
        sf::RectangleShape door({b.doorRect.width, b.doorRect.height});
        door.setPosition(b.doorRect.left, b.doorRect.top);
        if (b.doorLocked) {
            door.setFillColor(sf::Color(255, 65, 85, 220));
            door.setOutlineThickness(2.f);
            door.setOutlineColor(sf::Color::White);
            window.draw(door);
            drawText(window, rc, "LOCKED " + std::to_string(static_cast<int>(b.doorLockTimer) + 1) + "s",
                     {b.doorRect.left + b.doorRect.width * 0.5f, b.doorRect.top + 8.f}, 12, sf::Color::White, true);
        } else {
            door.setFillColor(sf::Color(100, 255, 160, 75));
            window.draw(door);
        }
    }

    // 4. 2.5D Shaded Obstacles & Base Walls (Drop Shadow + Top Bevel + Front Depth Face!)
    for (const auto& obs : state.obstacles) {
        // Drop shadow
        sf::RectangleShape sh({obs.width, obs.height});
        sh.setPosition(obs.left + 5.f, obs.top + 7.f);
        sh.setFillColor(sf::Color(0, 0, 0, 95));
        window.draw(sh);

        // Main wall body
        sf::RectangleShape r({obs.width, obs.height});
        r.setPosition(obs.left, obs.top);
        r.setFillColor(mapDef.wallFill);
        r.setOutlineThickness(2.f);
        r.setOutlineColor(mapDef.wallOutline);
        window.draw(r);

        // Bright top highlight bevel
        float bevH = std::min(6.f, obs.height * 0.35f);
        sf::RectangleShape topBev({std::max(0.f, obs.width - 4.f), bevH});
        topBev.setPosition(obs.left + 2.f, obs.top + 2.f);
        topBev.setFillColor(brighten(mapDef.wallFill, 32));
        window.draw(topBev);

        // Darker front/bottom 2.5D face
        sf::RectangleShape botFace({std::max(0.f, obs.width - 4.f), bevH});
        botFace.setPosition(obs.left + 2.f, obs.top + obs.height - bevH - 2.f);
        botFace.setFillColor(brighten(mapDef.wallFill, -28));
        window.draw(botFace);
    }

    // 5. Active Flex Holograms
    for (const auto& p : state.players) {
        if (!p.flexActive) continue;
        float rad = Config::FLEX_RADIUS * (state.activeEvent == RandomEventType::CounterDay ? 2.f : 1.f);
        sf::CircleShape aura(rad);
        aura.setOrigin(rad, rad);
        aura.setPosition(p.flexPos);
        aura.setFillColor(sf::Color(255, 85, 230, 26));
        aura.setOutlineThickness(2.f);
        aura.setOutlineColor(sf::Color(255, 110, 240, 150));
        window.draw(aura);

        drawCreatureVisual(window, rc, p.flexSpecies, Mutation::None, 1, p.flexPos,
                           state.elapsedTime * 8.f, false, state.elapsedTime, 0.7f);
        drawText(window, rc, "FLEX DECOY (" + std::to_string(static_cast<int>(p.flexTimer) + 1) + "s)",
                 p.flexPos + sf::Vector2f(0.f, 26.f), 12, sf::Color(255, 150, 255), true);
    }

    // 6. Creatures + Proximity Counter-Brainrot / Sell tooltips!
    const Player* localP = state.players.empty() ? nullptr : &state.players[camPid];
    for (const auto& c : state.creatures) {
        if (c.isBeingCarried) continue;
        drawCreatureVisual(window, rc, c.species, c.mutation, c.level, c.pos,
                           c.animPhase, c.distractedTimer > 0.f, state.elapsedTime, 1.f, c.recoilTimer);
        const CreatureDef& def = Config::getCreatureDef(c.species);
        drawText(window, rc, def.shortName, {c.pos.x, c.pos.y + 28.f}, 11, Config::getRarityColor(def.rarity), true);

        if (localP) {
            float d = vecDist(localP->pos, c.pos);
            if (c.ownerId != localP->id && d < 165.f) {
                // Counter-Brainrot hint right next to enemy creature!
                const CreatureDef& counterDef = Config::getCreatureDef(def.counterBy);
                bool hasCounter = playerOwnsSpecies(state, localP->id, c.species == CreatureSpecies::The67God ? CreatureSpecies::The67God : def.counterBy);
                std::string hint = (c.species == CreatureSpecies::The67God)
                    ? "Counter: Any 67 [Q]"
                    : ("Counter: " + std::string(counterDef.shortName) + " [Q]");
                drawText(window, rc, hint, {c.pos.x, c.pos.y + 36.f}, 10,
                         hasCounter ? sf::Color(135, 255, 155) : sf::Color(200, 185, 215), true);
            } else if (c.ownerId == localP->id && d < 66.f) {
                int refund = static_cast<int>(std::round(getCreatureMarketValue(c) * Config::SELL_REFUND_RATIO));
                drawText(window, rc, "[X] Sell +$" + std::to_string(refund),
                         {c.pos.x, c.pos.y + 36.f}, 11, sf::Color(255, 225, 95), true);
            }
        }
    }

    // 7. Projectiles
    for (const auto& pr : state.projectiles) {
        switch (pr.type) {
            case ProjectileType::BananaPeel: {
                sf::CircleShape peel(pr.radius);
                peel.setScale(1.3f, 0.7f);
                peel.setOrigin(pr.radius, pr.radius);
                peel.setPosition(pr.pos);
                peel.setFillColor(sf::Color(255, 230, 50));
                peel.setOutlineThickness(2.f);
                peel.setOutlineColor(sf::Color(110, 80, 15));
                window.draw(peel);
                break;
            }
            case ProjectileType::IceCube: {
                sf::RectangleShape cube({pr.radius * 2.f, pr.radius * 2.f});
                cube.setOrigin(pr.radius, pr.radius);
                cube.setPosition(pr.pos);
                cube.setRotation(state.elapsedTime * 220.f);
                cube.setFillColor(sf::Color(145, 230, 255));
                cube.setOutlineThickness(2.f);
                cube.setOutlineColor(sf::Color::White);
                window.draw(cube);
                break;
            }
            case ProjectileType::ExplosiveEgg: {
                sf::CircleShape egg(pr.radius);
                egg.setScale(0.85f, 1.2f);
                egg.setOrigin(pr.radius, pr.radius);
                egg.setPosition(pr.pos);
                egg.setFillColor(sf::Color(255, 215, 165));
                egg.setOutlineThickness(2.5f);
                egg.setOutlineColor(sf::Color(255, 70, 30));
                window.draw(egg);
                break;
            }
            case ProjectileType::StickySlime: {
                sf::CircleShape slime(pr.radius);
                slime.setOrigin(pr.radius, pr.radius);
                slime.setPosition(pr.pos);
                slime.setFillColor(sf::Color(85, 240, 115, 220));
                slime.setOutlineThickness(2.f);
                slime.setOutlineColor(sf::Color(40, 140, 60));
                window.draw(slime);
                break;
            }
            case ProjectileType::EspressoShot: {
                sf::CircleShape shot(pr.radius);
                shot.setOrigin(pr.radius, pr.radius);
                shot.setPosition(pr.pos);
                shot.setFillColor(sf::Color(125, 65, 30));
                shot.setOutlineThickness(2.f);
                shot.setOutlineColor(sf::Color(245, 215, 175));
                window.draw(shot);
                break;
            }
            case ProjectileType::WaterJet: {
                sf::CircleShape drop(pr.radius);
                drop.setOrigin(pr.radius, pr.radius);
                drop.setPosition(pr.pos);
                drop.setFillColor(sf::Color(65, 195, 255));
                window.draw(drop);
                break;
            }
            case ProjectileType::Giant67:
            case ProjectileType::Rain67: {
                sf::CircleShape orb(pr.radius);
                orb.setOrigin(pr.radius, pr.radius);
                orb.setPosition(pr.pos);
                orb.setFillColor(sf::Color(255, 190, 45, 220));
                orb.setOutlineThickness(3.f);
                orb.setOutlineColor(sf::Color(255, 65, 225));
                window.draw(orb);
                drawText(window, rc, "67", pr.pos, 16, sf::Color::White, true);
                break;
            }
            case ProjectileType::BouncingSneaker: {
                sf::RectangleShape snk({pr.radius * 2.1f, pr.radius * 1.3f});
                snk.setOrigin(pr.radius * 1.05f, pr.radius * 0.65f);
                snk.setPosition(pr.pos);
                snk.setRotation(state.elapsedTime * 420.f);
                snk.setFillColor(sf::Color::White);
                snk.setOutlineThickness(2.5f);
                snk.setOutlineColor(sf::Color(45, 185, 245));
                window.draw(snk);
                break;
            }
            case ProjectileType::MiniBomb: {
                sf::CircleShape bomb(pr.radius);
                bomb.setOrigin(pr.radius, pr.radius);
                bomb.setPosition(pr.pos);
                bomb.setFillColor(sf::Color(45, 50, 58));
                bomb.setOutlineThickness(2.5f);
                bomb.setOutlineColor(sf::Color(255, 120, 35));
                window.draw(bomb);
                break;
            }
            case ProjectileType::SonicWave: {
                sf::CircleShape wave(pr.radius);
                wave.setOrigin(pr.radius, pr.radius);
                wave.setPosition(pr.pos);
                wave.setFillColor(sf::Color(255, 210, 95, 35));
                wave.setOutlineThickness(4.f);
                wave.setOutlineColor(sf::Color(255, 225, 115, 210));
                window.draw(wave);
                break;
            }
        }
    }

    // 7.5. Dash Afterimage Silhouettes
    for (const auto& dg : state.dashGhosts) {
        float ratio = std::clamp(dg.life / dg.maxLife, 0.f, 1.f);
        sf::CircleShape gh(dg.radius * (0.85f + 0.15f * ratio));
        gh.setOrigin(gh.getRadius(), gh.getRadius());
        gh.setPosition(dg.pos);
        sf::Color col = dg.color;
        col.a = static_cast<sf::Uint8>(125.f * ratio);
        gh.setFillColor(col);
        window.draw(gh);
    }

    // 8. Players + Bonk shockwaves + Directional Hands + Soft Shadows
    for (const auto& p : state.players) {
        if (p.respawnTimer > 0.f) continue;

        // Soft ground contact shadow
        drawShadow(window, rc, {p.pos.x, p.pos.y + 18.f}, 21.f, 9.f, p.ghostCloakTimer > 0.f ? 0.35f : 1.f);

        // Bonk shockwave ring
        if (p.bonkAnimTimer > 0.f) {
            float prog = 1.f - (p.bonkAnimTimer / Config::BONK_ANIM_DURATION);
            float rad = 26.f + prog * (Config::BONK_RANGE - 20.f);
            sf::CircleShape ring(rad);
            ring.setOrigin(rad, rad);
            ring.setPosition(p.pos + p.facing * 24.f);
            ring.setFillColor(sf::Color(255, 215, 70, static_cast<sf::Uint8>(110.f * (1.f - prog))));
            ring.setOutlineThickness(4.f);
            ring.setOutlineColor(sf::Color(255, 235, 110, static_cast<sf::Uint8>(230.f * (1.f - prog))));
            window.draw(ring);
        }

        // Getaway Shield bubble right after grabbing a stolen creature!
        if (p.getawayShieldTimer > 0.f) {
            float pulse = p.radius + 11.f + std::sin(state.elapsedTime * 22.f) * 2.5f;
            sf::CircleShape sh(pulse);
            sh.setOrigin(pulse, pulse);
            sh.setPosition(p.pos);
            sh.setFillColor(sf::Color(90, 235, 255, 55));
            sh.setOutlineThickness(3.f);
            sh.setOutlineColor(sf::Color(145, 250, 255, 225));
            window.draw(sh);
        }

        if (p.slimeTimer > 0.f || p.slowTimer > 0.f || p.slipTimer > 0.f) {
            sf::CircleShape st(p.radius + 7.f);
            st.setOrigin(p.radius + 7.f, p.radius + 7.f);
            st.setPosition(p.pos);
            st.setFillColor(sf::Color::Transparent);
            st.setOutlineThickness(3.5f);
            if (p.slipTimer > 0.f) st.setOutlineColor(sf::Color(255, 230, 50));
            else if (p.slimeTimer > 0.f) st.setOutlineColor(sf::Color(85, 245, 120));
            else st.setOutlineColor(sf::Color(135, 225, 255));
            window.draw(st);
        }

        // Iron Shield aura
        if (p.ironShieldCharges > 0) {
            sf::CircleShape ish(p.radius + 9.f);
            ish.setOrigin(p.radius + 9.f, p.radius + 9.f);
            ish.setPosition(p.pos);
            ish.setFillColor(sf::Color(80, 210, 255, 45));
            ish.setOutlineThickness(3.f);
            ish.setOutlineColor(sf::Color(110, 235, 255));
            window.draw(ish);
        }

        sf::CircleShape body(p.radius);
        body.setOrigin(p.radius, p.radius);
        body.setPosition(p.pos);
        sf::Color bodyCol = (p.invulnTimer > 0.f && static_cast<int>(state.elapsedTime * 18.f) % 2 == 0)
                            ? sf::Color::White : p.color;
        if (p.ghostCloakTimer > 0.f) bodyCol.a = 105; // Ghost Cloak stealth translucency!
        body.setFillColor(bodyCol);
        body.setOutlineThickness(3.f);
        body.setOutlineColor(p.stealStreak >= 2 ? sf::Color(255, 165, 45) : sf::Color(20, 25, 32));
        window.draw(body);

        // Leader BOUNTY crown tag!
        if (p.id == state.bountyPlayerId) {
            drawText(window, rc, "BOUNTY +$" + std::to_string(state.bountyReward),
                     {p.pos.x, p.pos.y - 44.f}, 12, sf::Color(255, 220, 55), true);
        }

        sf::Vector2f f = vecNormalize(p.facing);
        if (vecLength(f) < 0.01f) f = {1.f, 0.f};
        sf::Vector2f perp(-f.y, f.x);

        // Cute expressive cartoon hands (reach up when carrying, punch forward when BONKing!)
        float bonkReach = (p.bonkAnimTimer > 0.f) ? 14.f : 0.f;
        sf::Vector2f handL = (p.carryingCreatureId >= 0) ? (p.pos + sf::Vector2f(-15.f, -14.f))
                                                         : (p.pos + f * (13.f + bonkReach) + perp * 16.f);
        sf::Vector2f handR = (p.carryingCreatureId >= 0) ? (p.pos + sf::Vector2f(15.f, -14.f))
                                                         : (p.pos + f * (13.f + bonkReach) - perp * 16.f);
        sf::CircleShape hand(6.f);
        hand.setOrigin(6.f, 6.f);
        hand.setFillColor(brighten(bodyCol, 28));
        hand.setOutlineThickness(2.f);
        hand.setOutlineColor(sf::Color(20, 25, 32, bodyCol.a));
        hand.setPosition(handL);
        window.draw(hand);
        hand.setPosition(handR);
        window.draw(hand);

        // Eyes with crisp pupils
        sf::CircleShape eye(4.5f);
        eye.setOrigin(4.5f, 4.5f);
        eye.setFillColor(sf::Color(255, 255, 255, bodyCol.a));
        sf::CircleShape pupil(2.1f);
        pupil.setOrigin(2.1f, 2.1f);
        pupil.setFillColor(sf::Color(15, 18, 25, bodyCol.a));

        sf::Vector2f eyeL = p.pos + f * 7.f + perp * 6.5f;
        sf::Vector2f eyeR = p.pos + f * 7.f - perp * 6.5f;
        eye.setPosition(eyeL); window.draw(eye);
        eye.setPosition(eyeR); window.draw(eye);
        pupil.setPosition(eyeL + f * 1.8f); window.draw(pupil);
        pupil.setPosition(eyeR + f * 1.8f); window.draw(pupil);

        if (p.carryingCreatureId >= 0) {
            if (const Creature* carried = findCreatureByIdConst(state, p.carryingCreatureId)) {
                drawCreatureVisual(window, rc, carried->species, carried->mutation, carried->level,
                                   p.pos + sf::Vector2f(0.f, -32.f), carried->animPhase, false, state.elapsedTime);
            }
        }

        drawText(window, rc, p.name, {p.pos.x, p.pos.y + 30.f}, 13, sf::Color::White, true);
        if (p.hp < p.maxHp) {
            sf::RectangleShape hpBg({36.f, 5.f});
            hpBg.setOrigin(18.f, 2.5f);
            hpBg.setPosition(p.pos.x, p.pos.y - 28.f);
            hpBg.setFillColor(sf::Color(30, 30, 35, 210));
            window.draw(hpBg);

            float ratio = static_cast<float>(p.hp) / static_cast<float>(p.maxHp);
            sf::RectangleShape hpFill({36.f * ratio, 5.f});
            hpFill.setPosition(p.pos.x - 18.f, p.pos.y - 30.5f);
            hpFill.setFillColor(ratio > 0.4f ? sf::Color(90, 235, 115) : sf::Color(255, 75, 75));
            window.draw(hpFill);
        }

        if (p.stealingCreatureId >= 0) {
            if (const Creature* target = findCreatureByIdConst(state, p.stealingCreatureId)) {
                bool boosted = (target->distractedTimer > 0.f);
                sf::Color beamCol = boosted ? sf::Color(255, 105, 255) : sf::Color(255, 220, 60);

                // Neon Heist Tether laser beam connecting thief & creature!
                sf::Vector2f diff = target->pos - p.pos;
                float len = vecLength(diff);
                float ang = std::atan2(diff.y, diff.x) * 180.f / 3.14159265f;
                sf::RectangleShape beam({len, boosted ? 6.f : 4.f});
                beam.setOrigin(0.f, boosted ? 3.f : 2.f);
                beam.setPosition(p.pos);
                beam.setRotation(ang);
                beam.setFillColor(sf::Color(beamCol.r, beamCol.g, beamCol.b, 200));
                window.draw(beam);

                drawProgressRing(window, target->pos, 32.f, p.stealProgress, beamCol);
                drawText(window, rc, boosted ? "2.6x FAST HEIST!" : "HEISTING...",
                         {target->pos.x, target->pos.y - 44.f}, 13, beamCol, true);
            }
        }

        if (p.hackingBaseId >= 0 && p.hackingBaseId < static_cast<int>(state.bases.size())) {
            const Base& b = state.bases[p.hackingBaseId];
            sf::Vector2f dc(b.doorRect.left + b.doorRect.width * 0.5f, b.doorRect.top + 8.f);
            drawProgressRing(window, dc, 28.f, p.hackProgress, sf::Color(255, 150, 50));
            drawText(window, rc, "HACKING DOOR...", dc + sf::Vector2f(0.f, -38.f), 13, sf::Color(255, 175, 70), true);
        }
    }

    // 9. Particles & Floating Texts
    for (const auto& pt : state.particles) {
        float ratio = std::clamp(pt.life / pt.maxLife, 0.f, 1.f);
        sf::CircleShape c(pt.size * ratio);
        c.setOrigin(pt.size * ratio, pt.size * ratio);
        c.setPosition(pt.pos);
        sf::Color col = pt.color;
        col.a = static_cast<sf::Uint8>(255.f * ratio);
        c.setFillColor(col);
        window.draw(c);
    }

    for (const auto& ft : state.floatingTexts) {
        float ratio = std::clamp(ft.life / ft.maxLife, 0.f, 1.f);
        sf::Color col = ft.color;
        col.a = static_cast<sf::Uint8>(255.f * ratio);
        drawText(window, rc, ft.text, ft.pos, static_cast<unsigned int>(ft.fontSize), col, true);
    }
}

static void renderHUD(sf::RenderWindow& window, const RenderContext& rc, const GameState& state, sf::Vector2f camCenter) {
    window.setView(rc.uiView);
    const float W = static_cast<float>(Config::WINDOW_WIDTH);
    const float H = static_cast<float>(Config::WINDOW_HEIGHT);

    int myId = std::clamp(state.localPlayerId, 0, std::max(0, static_cast<int>(state.players.size()) - 1));
    bool useFullMap = (state.settings.mode == GameMode::Local2P) || state.settings.fullMapCamera;

    // Off-screen directional arrows in Follow Camera mode!
    if (!useFullMap && !state.players.empty()) {
        const Player& me = state.players[myId];
        const Base& myBase = state.bases[myId];
        sf::Vector2f mktCenter(state.marketZone.left + state.marketZone.width * 0.5f,
                               state.marketZone.top + state.marketZone.height * 0.5f);

        drawOffscreenArrow(window, rc, camCenter, mktCenter, sf::Color(255, 220, 75), "MARKET");
        drawOffscreenArrow(window, rc, camCenter, myBase.spawnPos,
                           me.carryingCreatureId >= 0 ? sf::Color(95, 255, 130) : myBase.color,
                           me.carryingCreatureId >= 0 ? "RETURN STOLEN!" : "YOUR BASE");

        // Flashing red arrow pointing at any thief carrying YOUR creature!
        for (const auto& pl : state.players) {
            if (pl.id == myId || pl.carryingCreatureId < 0) continue;
            const Creature* carried = findCreatureByIdConst(state, pl.carryingCreatureId);
            if (carried && carried->ownerId == myId) {
                drawOffscreenArrow(window, rc, camCenter, pl.pos, sf::Color(255, 65, 75), "THIEF! BONK!");
            }
        }
    }

    // Top-left local player card (with visual HP bar + visual Base Slot dots!)
    if (!state.players.empty()) {
        const Player& p1 = state.players[myId];
        const Base& b1 = state.bases[myId];
        sf::RectangleShape panel({320.f, 108.f});
        panel.setPosition(14.f, 12.f);
        panel.setFillColor(sf::Color(18, 22, 32, 225));
        panel.setOutlineThickness(2.5f);
        panel.setOutlineColor(p1.color);
        window.draw(panel);

        drawText(window, rc, p1.name + "   " + formatMoney(p1.money), {26.f, 18.f}, 21, sf::Color(135, 255, 145));
        drawText(window, rc, "+" + formatMoney(getPlayerIncomePerSec(state, myId)) + "/s   |   Vault: " + formatMoney(b1.storedMoney)
                             + "   |   Steals: " + std::to_string(p1.stealsCompleted),
                 {26.f, 45.f}, 13, sf::Color(255, 230, 120));

        // Visual HP Bar
        drawText(window, rc, "HP", {26.f, 67.f}, 12, sf::Color(210, 225, 240));
        sf::RectangleShape hpBg({130.f, 12.f});
        hpBg.setPosition(52.f, 69.f);
        hpBg.setFillColor(sf::Color(35, 40, 52));
        hpBg.setOutlineThickness(1.f);
        hpBg.setOutlineColor(sf::Color(90, 105, 130));
        window.draw(hpBg);
        float hpRatio = std::clamp(static_cast<float>(p1.hp) / static_cast<float>(p1.maxHp), 0.f, 1.f);
        sf::RectangleShape hpFill({130.f * hpRatio, 12.f});
        hpFill.setPosition(52.f, 69.f);
        hpFill.setFillColor(hpRatio > 0.5f ? sf::Color(85, 230, 120)
                          : (hpRatio > 0.25f ? sf::Color(255, 195, 55) : sf::Color(255, 75, 75)));
        window.draw(hpFill);
        drawText(window, rc, std::to_string(p1.hp) + "/" + std::to_string(p1.maxHp), {117.f, 75.f}, 10, sf::Color::White, true, false);

        // Visual Base Slot Dots
        int ownedCount = countOwnedCreatures(state, myId);
        drawText(window, rc, "Slots:", {26.f, 92.f}, 12, sf::Color(200, 215, 235));
        for (int s = 0; s < b1.maxSlots; ++s) {
            sf::CircleShape dot(5.5f);
            dot.setOrigin(5.5f, 5.5f);
            dot.setPosition(76.f + static_cast<float>(s) * 16.f, 99.f);
            dot.setFillColor(s < ownedCount ? p1.color : sf::Color(42, 48, 62));
            dot.setOutlineThickness(1.5f);
            dot.setOutlineColor(s < ownedCount ? sf::Color::White : sf::Color(110, 125, 150));
            window.draw(dot);
        }
    }

    // Top-right card: P2 in Local 2P OR Live Leaderboard
    if (state.settings.mode == GameMode::Local2P && state.players.size() > 1) {
        const Player& p2 = state.players[1];
        const Base& b2 = state.bases[1];
        sf::RectangleShape panel({305.f, 96.f});
        panel.setPosition(W - 319.f, 12.f);
        panel.setFillColor(sf::Color(18, 22, 32, 218));
        panel.setOutlineThickness(2.f);
        panel.setOutlineColor(p2.color);
        window.draw(panel);

        drawText(window, rc, p2.name + "  |  " + formatMoney(p2.money), {W - 307.f, 20.f}, 20, sf::Color(135, 255, 145));
        drawText(window, rc, "Income: +" + formatMoney(getPlayerIncomePerSec(state, 1)) + "/s   Vault: " + formatMoney(b2.storedMoney),
                 {W - 307.f, 48.f}, 14, sf::Color(255, 230, 120));
        drawText(window, rc, "Slots: " + std::to_string(countOwnedCreatures(state, 1)) + "/" + std::to_string(b2.maxSlots)
                             + "   Steals: " + std::to_string(p2.stealsCompleted)
                             + "   HP: " + std::to_string(p2.hp),
                 {W - 307.f, 72.f}, 14, sf::Color(210, 225, 240));
    } else {
        // Sort players by live income so 2..10 player matches always show Top 5 cleanly!
        std::vector<int> rankedIds;
        for (const auto& pl : state.players) rankedIds.push_back(pl.id);
        std::sort(rankedIds.begin(), rankedIds.end(), [&](int a, int b) {
            return getPlayerIncomePerSec(state, a) > getPlayerIncomePerSec(state, b);
        });

        size_t showCount = std::min<size_t>(rankedIds.size(), 5);
        float boxH = 38.f + static_cast<float>(showCount) * 18.f;
        sf::RectangleShape lb({268.f, boxH});
        lb.setPosition(W - 282.f, 12.f);
        lb.setFillColor(sf::Color(18, 22, 32, 215));
        lb.setOutlineThickness(2.f);
        lb.setOutlineColor(sf::Color(90, 105, 130));
        window.draw(lb);

        drawText(window, rc, "TOP INCOME (" + std::to_string(state.players.size()) + "P)",
                 {W - 148.f, 26.f}, 13, sf::Color(255, 220, 95), true);
        for (size_t i = 0; i < showCount; ++i) {
            const auto& pl = state.players[rankedIds[i]];
            std::string row = "#" + std::to_string(i + 1) + " " + pl.name + ": "
                            + formatMoney(getPlayerIncomePerSec(state, pl.id)) + "/s ("
                            + std::to_string(pl.stealsCompleted) + ")";
            drawText(window, rc, row, {W - 272.f, 40.f + static_cast<float>(i) * 18.f}, 12, pl.color);
        }
    }

    // Top-center Timer & Active Event Banner
    sf::RectangleShape timerBox({160.f, 42.f});
    timerBox.setOrigin(80.f, 0.f);
    timerBox.setPosition(W * 0.5f, 10.f);
    timerBox.setFillColor(sf::Color(18, 22, 32, 225));
    timerBox.setOutlineThickness(2.f);
    timerBox.setOutlineColor(state.matchTimeRemaining < 30.f ? sf::Color(255, 80, 80) : sf::Color(255, 215, 80));
    window.draw(timerBox);
    drawText(window, rc, formatTime(state.matchTimeRemaining), {W * 0.5f, 30.f}, 24,
             state.matchTimeRemaining < 30.f ? sf::Color(255, 95, 95) : sf::Color::White, true);

    if (state.activeEvent != RandomEventType::None) {
        sf::RectangleShape evBox({460.f, 48.f});
        evBox.setOrigin(230.f, 0.f);
        evBox.setPosition(W * 0.5f, 58.f);
        evBox.setFillColor(sf::Color(85, 28, 120, 225));
        evBox.setOutlineThickness(2.5f);
        evBox.setOutlineColor(sf::Color(255, 210, 60));
        window.draw(evBox);
        drawText(window, rc, std::string("EVENT: ") + Config::getEventName(state.activeEvent)
                             + " (" + std::to_string(static_cast<int>(state.eventDurationTimer) + 1) + "s)",
                 {W * 0.5f, 72.f}, 16, sf::Color(255, 230, 80), true);
        drawText(window, rc, Config::getEventDesc(state.activeEvent), {W * 0.5f, 92.f}, 12, sf::Color::White, true);
    } else if (state.upcomingEvent != RandomEventType::None) {
        drawText(window, rc, std::string("INCOMING EVENT: ") + Config::getEventName(state.upcomingEvent)
                             + " in " + std::to_string(static_cast<int>(state.eventWarningTimer) + 1) + "s!",
                 {W * 0.5f, 70.f}, 17, sf::Color(255, 185, 65), true);
    } else if (!state.players.empty()) {
        // Live Heist Contract Pill right under the timer when no Random Event banner is up!
        const Contract& ct = state.players[myId].activeContract;
        sf::RectangleShape cBox({420.f, 28.f});
        cBox.setOrigin(210.f, 0.f);
        cBox.setPosition(W * 0.5f, 58.f);
        cBox.setFillColor(sf::Color(22, 30, 46, 215));
        cBox.setOutlineThickness(1.5f);
        cBox.setOutlineColor(sf::Color(115, 240, 170));
        window.draw(cBox);
        drawText(window, rc, std::string("CONTRACT: ") + Config::getContractDesc(ct.type)
                             + " (+$" + std::to_string(ct.reward) + ")",
                 {W * 0.5f, 72.f}, 12, sf::Color(145, 255, 185), true, false);
    }

    // Alarm flash for local player
    if (!state.bases.empty() && state.bases[myId].alarmTimer > 0.f) {
        if (static_cast<int>(state.elapsedTime * 6.f) % 2 == 0) {
            sf::RectangleShape al({540.f, 34.f});
            al.setOrigin(270.f, 0.f);
            al.setPosition(W * 0.5f, 114.f);
            al.setFillColor(sf::Color(210, 30, 45, 230));
            window.draw(al);
            drawText(window, rc, state.bases[myId].alarmMessage, {W * 0.5f, 130.f}, 16, sf::Color::White, true);
        }
    }

    // Bottom-left Iconic Ability Cards + Visual Cooldown Bars + Smart Context Prompt!
    if (!state.players.empty()) {
        const Player& p1 = state.players[myId];
        const Base& b1 = state.bases[myId];

        auto drawAbilityCard = [&](float x, float y, float w, const std::string& keyCap,
                                   const std::string& name, float cd, float maxCd, sf::Color accent) {
            bool ready = (cd <= 0.01f);
            sf::RectangleShape card({w, 50.f});
            card.setPosition(x, y);
            card.setFillColor(sf::Color(20, 25, 38, 228));
            card.setOutlineThickness(ready ? 2.5f : 1.5f);
            card.setOutlineColor(ready ? accent : sf::Color(75, 85, 105));
            window.draw(card);

            // Visual cooldown recharge bar at bottom of card
            float readyFrac = ready ? 1.f : std::clamp(1.f - (cd / std::max(0.1f, maxCd)), 0.f, 1.f);
            sf::RectangleShape fill({(w - 4.f) * readyFrac, 6.f});
            fill.setPosition(x + 2.f, y + 42.f);
            fill.setFillColor(ready ? accent : sf::Color(115, 125, 150));
            window.draw(fill);

            // Keycap badge
            sf::RectangleShape cap({w - 14.f, 17.f});
            cap.setPosition(x + 7.f, y + 4.f);
            cap.setFillColor(ready ? sf::Color(accent.r / 4, accent.g / 4, accent.b / 4, 220) : sf::Color(38, 42, 54));
            window.draw(cap);
            drawText(window, rc, keyCap, {x + w * 0.5f, y + 12.f}, 10, ready ? accent : sf::Color(165, 175, 195), true, false);

            std::string st = ready ? name : (std::to_string(static_cast<int>(std::ceil(cd))) + "s");
            drawText(window, rc, st, {x + w * 0.5f, y + 31.f}, 12, ready ? sf::Color::White : sf::Color(185, 190, 205), true, false);
        };

        float dashMax = std::max(0.9f, Config::BASE_DASH_COOLDOWN - Config::DASH_COOLDOWN_STEP * static_cast<float>(p1.dashLevel - 1));
        float flexMax = Config::FLEX_COOLDOWN * (state.activeEvent == RandomEventType::CounterDay ? 0.5f : 1.f);

        drawAbilityCard(14.f,  H - 64.f, 102.f, "SPACE",   "DASH",  p1.dashCooldown, dashMax, sf::Color(95, 245, 145));
        drawAbilityCard(124.f, H - 64.f, 108.f, "G / LMB", "BONK!", p1.bonkCooldown, Config::BONK_COOLDOWN, sf::Color(255, 210, 75));
        drawAbilityCard(240.f, H - 64.f, 102.f, "Q",       "FLEX",  p1.flexCooldown, flexMax, sf::Color(255, 125, 255));
        drawAbilityCard(350.f, H - 64.f, 106.f, "F",       b1.doorLocked ? "LOCKED" : "DOOR",
                        b1.doorLocked ? b1.doorLockTimer : b1.doorCooldown,
                        Config::DOOR_LOCK_COOLDOWN,
                        b1.doorLocked ? sf::Color(255, 85, 95) : sf::Color(110, 205, 255));
        drawAbilityCard(464.f, H - 64.f, 88.f,  "C",       "CAMERA", 0.f, 1.f, sf::Color(150, 175, 235));

        // Owned Counter-Flex Species Chips directly above the cards
        sf::RectangleShape chipBar({538.f, 26.f});
        chipBar.setPosition(14.f, H - 96.f);
        chipBar.setFillColor(sf::Color(18, 22, 32, 210));
        chipBar.setOutlineThickness(1.5f);
        chipBar.setOutlineColor(sf::Color(115, 75, 155));
        window.draw(chipBar);

        drawText(window, rc, "Flex [TAB]:", {22.f, H - 90.f}, 11, sf::Color(225, 175, 255));
        float chipX = 95.f;
        for (int sp = 0; sp < static_cast<int>(CreatureSpecies::Count); ++sp) {
            auto species = static_cast<CreatureSpecies>(sp);
            if (!playerOwnsSpecies(state, myId, species)) continue;
            const CreatureDef& def = Config::getCreatureDef(species);
            bool selected = (p1.flexSpecies == species);
            sf::RectangleShape chip({72.f, 18.f});
            chip.setPosition(chipX, H - 92.f);
            chip.setFillColor(selected ? sf::Color(135, 50, 165) : sf::Color(35, 42, 58));
            chip.setOutlineThickness(selected ? 2.f : 1.f);
            chip.setOutlineColor(selected ? sf::Color(255, 225, 85) : def.primaryColor);
            window.draw(chip);
            drawText(window, rc, def.shortName, {chipX + 36.f, H - 83.f}, 9,
                     selected ? sf::Color::White : def.primaryColor, true, false);
            chipX += 76.f;
            if (chipX > 480.f) break;
        }

        // Dynamic Smart Context Action Banner (tells the player the #1 action right now!)
        std::string ctxPrompt;
        sf::Color ctxColor(210, 235, 255);

        if (p1.carryingCreatureId >= 0) {
            ctxPrompt = "CARRYING STOLEN CREATURE! Run back to YOUR BASE (3 hits = drop)!";
            ctxColor = sf::Color(110, 255, 145);
        } else if (isPlayerNearMarket(state, myId)) {
            ctxPrompt = "IN MARKET: Walk onto a pedestal + [E] to Buy  |  Press [B] for Full Market & Reroll";
            ctxColor = sf::Color(255, 225, 85);
        } else {
            // Check nearest enemy creature or locked door
            const Creature* nearEnemy = nullptr;
            float nearDist = 115.f;
            for (const auto& c : state.creatures) {
                if (c.ownerId != myId && !c.isBeingCarried) {
                    float d = vecDist(p1.pos, c.pos);
                    if (d < nearDist) { nearDist = d; nearEnemy = &c; }
                }
            }
            if (nearEnemy) {
                const CreatureDef& edef = Config::getCreatureDef(nearEnemy->species);
                ctxPrompt = "Hold [E] to HEIST " + std::string(edef.shortName)
                          + " (weave to dodge!)  |  [Q] Counter-Flex = 2.6x FASTER!";
                ctxColor = sf::Color(255, 185, 95);
            } else if (b1.bounds.contains(p1.pos)) {
                if (b1.storedMoney >= 25.f) {
                    ctxPrompt = "IN YOUR BASE: Step on gold VAULT (" + formatMoney(b1.storedMoney)
                              + ")  |  [U] Upgrades  |  [X] near creature to Sell";
                    ctxColor = sf::Color(145, 255, 165);
                } else {
                    ctxPrompt = "IN YOUR BASE: Press [U] for Upgrades  |  [F] Lock Door  |  [X] Sell Creature";
                    ctxColor = sf::Color(145, 215, 255);
                }
            } else {
                ctxPrompt = "Go to CENTRAL MARKET (gold) to Buy, or raid a rival base (Hold [E] to Heist)!";
            }
        }

        if (!ctxPrompt.empty()) {
            sf::RectangleShape pill({680.f, 26.f});
            pill.setOrigin(340.f, 0.f);
            pill.setPosition(W * 0.5f, H - 128.f);
            pill.setFillColor(sf::Color(16, 20, 30, 215));
            pill.setOutlineThickness(1.5f);
            pill.setOutlineColor(ctxColor);
            window.draw(pill);
            drawText(window, rc, ctxPrompt, {W * 0.5f, H - 115.f}, 13, ctxColor, true, false);
        }
    }

    // Bottom-right Minimap (scales dynamically to 2..10 player worldWidth/worldHeight)
    float mmW = 208.f, mmH = 132.f;
    float mmX = W - mmW - 14.f, mmY = H - mmH - 14.f;
    sf::RectangleShape mmBg({mmW, mmH});
    mmBg.setPosition(mmX, mmY);
    mmBg.setFillColor(sf::Color(16, 22, 26, 220));
    mmBg.setOutlineThickness(2.f);
    mmBg.setOutlineColor(sf::Color(110, 130, 155));
    window.draw(mmBg);

    float sx = mmW / state.worldWidth;
    float sy = mmH / state.worldHeight;

    sf::RectangleShape mmMkt({state.marketZone.width * sx, state.marketZone.height * sy});
    mmMkt.setPosition(mmX + state.marketZone.left * sx, mmY + state.marketZone.top * sy);
    mmMkt.setFillColor(sf::Color(255, 215, 70, 120));
    window.draw(mmMkt);

    for (const auto& b : state.bases) {
        sf::RectangleShape br({b.bounds.width * sx, b.bounds.height * sy});
        br.setPosition(mmX + b.bounds.left * sx, mmY + b.bounds.top * sy);
        sf::Color c = b.color; c.a = 110;
        br.setFillColor(c);
        window.draw(br);
    }

    for (const auto& p : state.players) {
        if (p.respawnTimer > 0.f) continue;
        sf::CircleShape dot(p.carryingCreatureId >= 0 ? 5.f : 3.5f);
        dot.setOrigin(dot.getRadius(), dot.getRadius());
        dot.setPosition(mmX + p.pos.x * sx, mmY + p.pos.y * sy);
        dot.setFillColor(p.carryingCreatureId >= 0 ? sf::Color(255, 255, 90) : p.color);
        window.draw(dot);
    }

    for (size_t i = 0; i < state.toasts.size(); ++i) {
        const auto& tm = state.toasts[i];
        float y = H - 154.f - static_cast<float>(state.toasts.size() - 1 - i) * 24.f;
        drawText(window, rc, tm.text, {W * 0.5f, y}, 14, tm.color, true);
    }
}

static void renderModal(sf::RenderWindow& window, const RenderContext& rc, const GameState& state, sf::Vector2f mouseUi) {
    if (state.activeModal == ActiveModal::None) return;
    window.setView(rc.uiView);
    const float W = static_cast<float>(Config::WINDOW_WIDTH);
    const float H = static_cast<float>(Config::WINDOW_HEIGHT);

    sf::RectangleShape dim({W, H});
    dim.setFillColor(sf::Color(0, 0, 0, 155));
    window.draw(dim);

    sf::RectangleShape box({760.f, 550.f});
    box.setPosition(260.f, 85.f);
    box.setFillColor(sf::Color(24, 29, 42, 246));
    box.setOutlineThickness(3.f);
    box.setOutlineColor(state.activeModal == ActiveModal::Market ? sf::Color(255, 215, 70) : sf::Color(110, 185, 255));
    window.draw(box);

    int pid = std::clamp(state.modalPlayerId, 0, std::max(0, static_cast<int>(state.players.size()) - 1));
    const Player& p = state.players[pid];
    const Base& b = state.bases[pid];

    if (state.activeModal == ActiveModal::Market) {
        drawText(window, rc, "CENTRAL BRAINROT MARKET", {640.f, 118.f}, 28, sf::Color(255, 225, 85), true);
        drawText(window, rc, p.name + " Cash: " + formatMoney(p.money) + "   |   Free Slots: "
                             + std::to_string(b.maxSlots - countOwnedCreatures(state, p.id))
                             + "   |   Click or [1-5] to Buy",
                 {640.f, 152.f}, 15, sf::Color(200, 230, 255), true);

        for (size_t i = 0; i < state.marketOffers.size(); ++i) {
            const auto& off = state.marketOffers[i];
            const CreatureDef& def = Config::getCreatureDef(off.species);
            float y = 180.f + static_cast<float>(i) * 68.f;

            sf::RectangleShape row({700.f, 58.f});
            row.setPosition(290.f, y);
            row.setFillColor(off.sold ? sf::Color(35, 38, 45) : sf::Color(36, 44, 62));
            row.setOutlineThickness(2.f);
            row.setOutlineColor(off.sold ? sf::Color(80, 80, 90) : Config::getRarityColor(def.rarity));
            window.draw(row);

            std::string mut = Config::getMutationName(off.mutation);
            std::string title = "[" + std::to_string(i + 1) + "] " + (mut.empty() ? "" : (mut + " ")) + def.name;
            float inc = def.baseIncome * Config::getMutationMultiplier(off.mutation);
            std::string sub = std::string(Config::getRarityName(def.rarity))
                            + "  |  +$" + std::to_string(static_cast<int>(inc)) + "/s  |  " + def.attackDesc;

            drawText(window, rc, title, {308.f, y + 8.f}, 17,
                     off.sold ? sf::Color(125, 125, 135) : Config::getRarityColor(def.rarity));
            drawText(window, rc, sub, {308.f, y + 33.f}, 13, sf::Color(195, 210, 225));

            sf::FloatRect buyBtn(845.f, y + 9.f, 130.f, 40.f);
            if (off.sold) {
                drawButton(window, rc, buyBtn, "SOLD", sf::Color(65, 65, 75), mouseUi, sf::Color(110, 110, 120), 16);
            } else {
                bool canAfford = p.money >= off.price;
                drawButton(window, rc, buyBtn, "BUY $" + std::to_string(off.price),
                           canAfford ? sf::Color(45, 155, 85) : sf::Color(125, 50, 55), mouseUi, sf::Color::White, 16);
            }
        }

        drawButton(window, rc, {310.f, 565.f, 240.f, 46.f}, "REROLL [R] ($60)", sf::Color(65, 110, 195), mouseUi, sf::Color::White, 17);
        drawButton(window, rc, {790.f, 565.f, 180.f, 46.f}, "CLOSE [B / ESC]", sf::Color(150, 55, 65), mouseUi, sf::Color::White, 17);
    } else if (state.activeModal == ActiveModal::Upgrades) {
        drawText(window, rc, "BASE & PLAYER UPGRADE STATION + FUSION LAB", {640.f, 112.f}, 24, sf::Color(125, 205, 255), true);
        drawText(window, rc, p.name + " Cash: " + formatMoney(p.money) + "   |   Click or [1-7]",
                 {640.f, 140.f}, 14, sf::Color(200, 230, 255), true);

        struct UpgRow { std::string title; std::string desc; std::string price; bool maxed; bool canBuy; sf::Color customCol; };
        int slotPurch = b.maxSlots - Config::INITIAL_SLOTS;
        int slotCost = (slotPurch < 4) ? Config::SLOT_UPGRADE_COSTS[slotPurch] : 0;
        int spdCost = (p.speedLevel < 5) ? Config::SPEED_UPGRADE_COSTS[p.speedLevel - 1] : 0;
        int dashCost = (p.dashLevel < 5) ? Config::DASH_UPGRADE_COSTS[p.dashLevel - 1] : 0;
        int secCost = (b.securityLevel < 5) ? Config::SECURITY_UPGRADE_COSTS[b.securityLevel - 1] : 0;

        int bestCreatureCost = 0;
        std::string bestCreatureName = "None (Max Lvl 3)";
        bool hasUpgCreature = false;
        float bestInc = -1.f;
        int weakestRefund = 0;
        std::string weakestName = "None";
        double lowestVal = 1e18;
        bool hasAnyCreature = false;

        for (const auto& c : state.creatures) {
            if (c.ownerId == p.id && !c.isBeingCarried) {
                hasAnyCreature = true;
                const CreatureDef& d = Config::getCreatureDef(c.species);
                double mv = getCreatureMarketValue(c);
                if (mv < lowestVal) {
                    lowestVal = mv;
                    weakestRefund = static_cast<int>(std::round(mv * Config::SELL_REFUND_RATIO));
                    weakestName = d.shortName;
                }
                if (c.level < 3) {
                    float inc = getCreatureIncomePerSec(c, state.activeEvent);
                    if (inc > bestInc) {
                        bestInc = inc;
                        bestCreatureCost = static_cast<int>(d.baseCost * (c.level == 1 ? 0.75f : 1.35f));
                        bestCreatureName = std::string(d.shortName) + " -> Lvl " + std::to_string(c.level + 1);
                        hasUpgCreature = true;
                    }
                }
            }
        }

        std::string fusePreview = "Need 2 identical creatures";
        bool canFuse = canFuseAnyCreatures(state, p.id, &fusePreview);

        std::vector<UpgRow> rows = {
            {"[1] Extra Creature Slot (" + std::to_string(b.maxSlots) + "/10)", "Hold more brainrots in your base!",
             slotPurch < 4 ? ("$" + std::to_string(slotCost)) : "MAX", slotPurch >= 4, p.money >= slotCost, sf::Color(45, 155, 95)},
            {"[2] Movement Speed (Lvl " + std::to_string(p.speedLevel) + "/5)", "+24 speed for escapes & chasing thieves!",
             p.speedLevel < 5 ? ("$" + std::to_string(spdCost)) : "MAX", p.speedLevel >= 5, p.money >= spdCost, sf::Color(45, 155, 95)},
            {"[3] Dash Cooldown (Lvl " + std::to_string(p.dashLevel) + "/5)", "Faster dash recovery!",
             p.dashLevel < 5 ? ("$" + std::to_string(dashCost)) : "MAX", p.dashLevel >= 5, p.money >= dashCost, sf::Color(45, 155, 95)},
            {"[4] Base Security (Lvl " + std::to_string(b.securityLevel) + "/5)", "Longer door lock & slower enemy steals!",
             b.securityLevel < 5 ? ("$" + std::to_string(secCost)) : "MAX", b.securityLevel >= 5, p.money >= secCost, sf::Color(45, 155, 95)},
            {"[5] Level Up Creature (" + bestCreatureName + ")", "+30% income & +15% fire rate!",
             hasUpgCreature ? ("$" + std::to_string(bestCreatureCost)) : "MAX", !hasUpgCreature, p.money >= bestCreatureCost, sf::Color(45, 155, 95)},
            {"[6] Sell Weakest (" + weakestName + ")", "Free up a base slot & refund 60% value (or [X] near creature)",
             hasAnyCreature ? ("+$" + std::to_string(weakestRefund)) : "NONE", !hasAnyCreature, hasAnyCreature, sf::Color(185, 120, 40)},
            {"[7] FUSE DUPLICATES (" + fusePreview + ")", "Merge 2 identical Brainrots into higher Mutation (Gold->Diamond->Rainbow->67x)!",
             canFuse ? "FUSE FREE!" : "NEED PAIR", !canFuse, canFuse, sf::Color(165, 55, 195)}
        };

        for (size_t i = 0; i < rows.size(); ++i) {
            float y = 162.f + static_cast<float>(i) * 56.f;
            sf::RectangleShape row({700.f, 49.f});
            row.setPosition(290.f, y);
            row.setFillColor(sf::Color(34, 42, 60));
            row.setOutlineThickness(2.f);
            row.setOutlineColor(i == 6 ? sf::Color(255, 115, 245) : (i == 5 ? sf::Color(255, 195, 75) : sf::Color(95, 130, 195)));
            window.draw(row);

            drawText(window, rc, rows[i].title, {308.f, y + 6.f}, 15, sf::Color::White);
            drawText(window, rc, rows[i].desc, {308.f, y + 27.f}, 11, sf::Color(185, 210, 235));

            sf::FloatRect btn(845.f, y + 6.f, 130.f, 36.f);
            sf::Color bc = rows[i].maxed ? sf::Color(70, 75, 85)
                         : (rows[i].canBuy ? rows[i].customCol : sf::Color(125, 50, 55));
            drawButton(window, rc, btn, rows[i].price, bc, mouseUi, sf::Color::White, 14);
        }

        drawButton(window, rc, {540.f, 570.f, 200.f, 42.f}, "CLOSE [U / ESC]", sf::Color(150, 55, 65), mouseUi, sf::Color::White, 16);
    }
}

static void renderMenuScreens(sf::RenderWindow& window, const RenderContext& rc, const GameState& state, sf::Vector2f mouseUi) {
    window.setView(rc.uiView);
    const float W = static_cast<float>(Config::WINDOW_WIDTH);
    const float H = static_cast<float>(Config::WINDOW_HEIGHT);

    sf::RectangleShape bg({W, H});
    bg.setFillColor(sf::Color(20, 24, 38));
    window.draw(bg);

    if (state.screen == GameScreen::MainMenu) {
        // Soft atmospheric title glow + showcase of ALL 10 cartoon Brainrot sprites!
        drawGlow(window, rc, {W * 0.5f, 65.f}, 240.f, sf::Color(255, 195, 45, 75));
        for (int i = 0; i < static_cast<int>(CreatureSpecies::Count); ++i) {
            float x = 86.f + static_cast<float>(i) * 123.f;
            float y = 635.f + std::sin(state.elapsedTime * 2.6f + static_cast<float>(i) * 0.7f) * 10.f;
            Mutation showMut = (i == 6) ? Mutation::Rainbow : ((i == 9) ? Mutation::Golden : Mutation::None);
            drawCreatureVisual(window, rc, static_cast<CreatureSpecies>(i),
                               showMut, 1,
                               {x, y}, state.elapsedTime * 4.2f + static_cast<float>(i), false, state.elapsedTime);
        }

        drawText(window, rc, "STEAL MY BRAINROT", {W * 0.5f, 52.f}, 48, sf::Color(255, 215, 55), true);
        drawText(window, rc, "Choose Players (2-10) & Map below, then steal rare brainrots!",
                 {W * 0.5f, 94.f}, 15, sf::Color(185, 225, 255), true);

        // Quick Match Setup Box (Players 2..10 + Bot Difficulty + 4 Themed Maps!)
        const MapDef& mDef = Config::getMapDef(state.settings.mapId);
        sf::RectangleShape setupBox({680.f, 148.f});
        setupBox.setPosition(300.f, 108.f);
        setupBox.setFillColor(sf::Color(28, 34, 52, 232));
        setupBox.setOutlineThickness(2.5f);
        setupBox.setOutlineColor(mDef.marketOutline);
        window.draw(setupBox);

        // Row 1: Players / Bots count (2..10)
        int nP = std::clamp(state.settings.totalPlayers, Config::MIN_PLAYERS, Config::MAX_PLAYERS);
        drawText(window, rc, "PLAYERS (2-10):", {318.f, 124.f}, 15, sf::Color(255, 225, 110));
        drawButton(window, rc, {485.f, 117.f, 40.f, 32.f}, "-", sf::Color(80, 95, 135), mouseUi, sf::Color::White, 21);
        drawText(window, rc, std::to_string(nP), {555.f, 133.f}, 23, sf::Color(135, 255, 150), true);
        drawButton(window, rc, {585.f, 117.f, 40.f, 32.f}, "+", sf::Color(80, 95, 135), mouseUi, sf::Color::White, 21);
        drawText(window, rc, "Solo: 1 + " + std::to_string(nP - 1) + " Bots  |  2P: 2 + " + std::to_string(nP - 2) + " Bots",
                 {642.f, 125.f}, 13, sf::Color(200, 225, 245));

        // Row 2: Bot Difficulty (Easy / Normal / Hard)
        drawText(window, rc, "BOT AI:", {318.f, 166.f}, 15, sf::Color(255, 225, 110));
        drawButton(window, rc, {410.f, 158.f, 145.f, 32.f}, "EASY",
                   state.settings.botDifficulty == BotDifficulty::Easy ? sf::Color(48, 165, 95) : sf::Color(55, 65, 88), mouseUi, sf::Color::White, 15);
        drawButton(window, rc, {568.f, 158.f, 145.f, 32.f}, "NORMAL",
                   state.settings.botDifficulty == BotDifficulty::Normal ? sf::Color(60, 130, 215) : sf::Color(55, 65, 88), mouseUi, sf::Color::White, 15);
        drawButton(window, rc, {726.f, 158.f, 145.f, 32.f}, "HARD (SMART)",
                   state.settings.botDifficulty == BotDifficulty::Hard ? sf::Color(195, 60, 75) : sf::Color(55, 65, 88), mouseUi, sf::Color::White, 14);

        // Row 3: Map Selector (4 Maps)
        drawText(window, rc, "MAP:", {318.f, 209.f}, 15, sf::Color(255, 225, 110));
        drawButton(window, rc, {410.f, 200.f, 42.f, 34.f}, "<", sf::Color(80, 95, 135), mouseUi, sf::Color::White, 20);
        drawText(window, rc, mDef.name, {688.f, 209.f}, 17, mDef.marketOutline, true);
        drawText(window, rc, mDef.subtitle, {688.f, 232.f}, 11, sf::Color(190, 210, 235), true, false);
        drawButton(window, rc, {922.f, 200.f, 42.f, 34.f}, ">", sf::Color(80, 95, 135), mouseUi, sf::Color::White, 20);

        // Main Action Buttons
        drawButton(window, rc, {415.f, 270.f, 450.f, 46.f},
                   "PLAY SOLO (You + " + std::to_string(nP - 1) + " " + getDifficultyName(state.settings.botDifficulty) + " Bots)",
                   sf::Color(48, 155, 92), mouseUi, sf::Color(150, 255, 180), 19);
        drawButton(window, rc, {415.f, 324.f, 450.f, 46.f},
                   "PLAY LOCAL 2P (2 Players + " + std::to_string(nP - 2) + " Bots)",
                   sf::Color(60, 125, 215), mouseUi, sf::Color(155, 215, 255), 19);
        drawButton(window, rc, {415.f, 378.f, 450.f, 46.f},
                   "LAN MULTIPLAYER (Host / Join up to " + std::to_string(nP) + "P)",
                   sf::Color(145, 70, 195), mouseUi, sf::Color(235, 175, 255), 18);
        drawButton(window, rc, {415.f, 434.f, 220.f, 42.f},
                   "SETTINGS (" + std::to_string(state.settings.matchDurationSeconds / 60) + "m)",
                   sf::Color(85, 85, 150), mouseUi, sf::Color::White, 15);
        drawButton(window, rc, {645.f, 434.f, 220.f, 42.f}, "HALL OF FAME",
                   sf::Color(190, 145, 40), mouseUi, sf::Color(255, 230, 120), 15);
        drawButton(window, rc, {415.f, 484.f, 220.f, 42.f}, "HOW TO PLAY",
                   sf::Color(175, 110, 45), mouseUi, sf::Color(255, 215, 130), 15);
        drawButton(window, rc, {645.f, 484.f, 220.f, 42.f}, "QUIT",
                   sf::Color(165, 50, 60), mouseUi, sf::Color(255, 150, 160), 16);
    } else if (state.screen == GameScreen::Settings) {
        drawText(window, rc, "GAME SETTINGS (Auto-Saved)", {W * 0.5f, 95.f}, 42, sf::Color(255, 220, 80), true);

        drawText(window, rc, "Match Duration:", {W * 0.5f, 185.f}, 22, sf::Color::White, true);
        drawButton(window, rc, {310.f, 215.f, 200.f, 52.f}, "3 MIN (DEMO)",
                   state.settings.matchDurationSeconds == 180 ? sf::Color(45, 165, 95) : sf::Color(55, 65, 85), mouseUi, sf::Color::White, 19);
        drawButton(window, rc, {540.f, 215.f, 200.f, 52.f}, "10 MIN (STD)",
                   state.settings.matchDurationSeconds == 600 ? sf::Color(45, 165, 95) : sf::Color(55, 65, 85), mouseUi, sf::Color::White, 19);
        drawButton(window, rc, {770.f, 215.f, 200.f, 52.f}, "25 MIN (FULL)",
                   state.settings.matchDurationSeconds == 1500 ? sf::Color(45, 165, 95) : sf::Color(55, 65, 85), mouseUi, sf::Color::White, 19);

        drawText(window, rc, "Sound Volume: " + std::to_string(static_cast<int>(state.settings.volume)) + "%",
                 {W * 0.5f, 320.f}, 22, sf::Color::White, true);
        drawButton(window, rc, {450.f, 350.f, 160.f, 48.f}, "VOL -15%", sf::Color(70, 95, 140), mouseUi, sf::Color::White, 19);
        drawButton(window, rc, {670.f, 350.f, 160.f, 48.f}, "VOL +15%", sf::Color(70, 95, 140), mouseUi, sf::Color::White, 19);

        drawText(window, rc, std::string("Solo Camera Mode: ") + (state.settings.fullMapCamera ? "FULL ARENA" : "FOLLOW PLAYER"),
                 {W * 0.5f, 445.f}, 22, sf::Color::White, true);
        drawButton(window, rc, {490.f, 475.f, 300.f, 48.f}, "TOGGLE CAMERA MODE", sf::Color(90, 95, 165), mouseUi, sf::Color::White, 19);

        drawButton(window, rc, {515.f, 575.f, 250.f, 52.f}, "BACK TO MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 20);
    } else if (state.screen == GameScreen::HighScores) {
        drawText(window, rc, "HALL OF BRAINROT FAME (Top 5)", {W * 0.5f, 82.f}, 40, sf::Color(255, 220, 75), true);
        drawText(window, rc, "Saved persistently to highscores.txt", {W * 0.5f, 126.f}, 16, sf::Color(180, 215, 245), true);

        sf::RectangleShape tbl({1020.f, 385.f});
        tbl.setPosition(130.f, 162.f);
        tbl.setFillColor(sf::Color(28, 34, 50, 235));
        tbl.setOutlineThickness(3.f);
        tbl.setOutlineColor(sf::Color(255, 210, 65));
        window.draw(tbl);

        drawText(window, rc, "RANK     PLAYER              SCORE        STEALS     RAREST CREATURE             MATCH",
                 {160.f, 182.f}, 16, sf::Color(255, 225, 110));

        if (state.highScores.empty()) {
            drawText(window, rc, "No matches recorded yet! Finish a match to claim the #1 throne!",
                     {W * 0.5f, 355.f}, 22, sf::Color(190, 205, 225), true);
        } else {
            for (size_t i = 0; i < state.highScores.size(); ++i) {
                const auto& hs = state.highScores[i];
                float y = 225.f + static_cast<float>(i) * 60.f;
                sf::RectangleShape row({960.f, 48.f});
                row.setPosition(160.f, y);
                row.setFillColor(i == 0 ? sf::Color(70, 60, 30) : sf::Color(38, 46, 65));
                row.setOutlineThickness(2.f);
                row.setOutlineColor(i == 0 ? sf::Color(255, 215, 65) : sf::Color(90, 115, 160));
                window.draw(row);

                drawText(window, rc, "#" + std::to_string(i + 1), {185.f, y + 12.f}, 19, i == 0 ? sf::Color(255, 225, 65) : sf::Color::White);
                drawText(window, rc, hs.playerName, {255.f, y + 12.f}, 19, sf::Color(135, 225, 255));
                drawText(window, rc, std::to_string(hs.score) + " pts", {460.f, y + 12.f}, 19, sf::Color(135, 255, 150));
                drawText(window, rc, std::to_string(hs.steals), {615.f, y + 12.f}, 19, sf::Color(255, 185, 95));
                drawText(window, rc, hs.rarestCreature, {715.f, y + 12.f}, 17, sf::Color(255, 215, 110));
                drawText(window, rc, std::to_string(hs.matchMinutes) + "m", {1030.f, y + 12.f}, 18, sf::Color::White);
            }
        }

        drawButton(window, rc, {515.f, 585.f, 250.f, 52.f}, "BACK TO MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 20);
    } else if (state.screen == GameScreen::LanLobby) {
        drawText(window, rc, "LAN MULTIPLAYER LOBBY", {W * 0.5f, 82.f}, 42, sf::Color(225, 145, 255), true);
        drawText(window, rc, "Server-Authoritative Hybrid Architecture: TCP (Actions/Shop) + UDP (30Hz Movement/State)",
                 {W * 0.5f, 128.f}, 16, sf::Color(185, 225, 255), true);

        sf::RectangleShape panel({820.f, 395.f});
        panel.setPosition(230.f, 155.f);
        panel.setFillColor(sf::Color(28, 34, 52, 235));
        panel.setOutlineThickness(3.f);
        panel.setOutlineColor(sf::Color(185, 110, 245));
        window.draw(panel);

        drawText(window, rc, state.lanStatusText, {W * 0.5f, 190.f}, 17, sf::Color(255, 230, 95), true);

        // Security scope toggle (Localhost-only vs LAN Wi-Fi)
        drawButton(window, rc, {285.f, 215.f, 710.f, 40.f},
                   state.lanLocalhostOnly
                       ? "SECURITY MODE: LOCALHOST ONLY (127.0.0.1 - 100% Private, Hidden from Wi-Fi) [Click to Toggle]"
                       : "SECURITY MODE: LAN WI-FI (Friends on Same Router + Token Auth) [Click to Toggle]",
                   state.lanLocalhostOnly ? sf::Color(35, 120, 85) : sf::Color(125, 65, 165),
                   mouseUi, sf::Color::White, 14);

        // Host section
        drawButton(window, rc, {285.f, 272.f, 310.f, 52.f},
                   state.lanLocalhostOnly ? "HOST LOCALHOST (127.0.0.1)" : "HOST LAN GAME (Port 54000)",
                   sf::Color(48, 155, 92), mouseUi, sf::Color::White, 17);
        if (state.lanIsHosting) {
            drawButton(window, rc, {650.f, 272.f, 345.f, 52.f},
                       "START LAN MATCH (" + std::to_string(state.lanConnectedPlayers)
                       + "/" + std::to_string(state.settings.totalPlayers) + ")",
                       sf::Color(215, 145, 35), mouseUi, sf::Color(255, 240, 140), 19);
        } else {
            const MapDef& mDef = Config::getMapDef(state.settings.mapId);
            drawText(window, rc, "Match: " + std::to_string(state.settings.totalPlayers) + "P on " + std::string(mDef.name),
                     {820.f, 286.f}, 14, mDef.marketOutline, true);
            drawText(window, rc, "Empty slots are automatically filled by AI Bots!", {820.f, 308.f}, 13, sf::Color(180, 200, 225), true);
        }

        // Join section + IP input box
        drawText(window, rc, "Host IP Address (click box to type, 127.0.0.1 for local 2-window test):",
                 {285.f, 350.f}, 15, sf::Color(210, 225, 245));

        sf::FloatRect ipBox(285.f, 382.f, 360.f, 48.f);
        sf::RectangleShape ipRect({ipBox.width, ipBox.height});
        ipRect.setPosition(ipBox.left, ipBox.top);
        ipRect.setFillColor(sf::Color(18, 22, 34));
        ipRect.setOutlineThickness(state.lanEditingIp ? 3.f : 2.f);
        ipRect.setOutlineColor(state.lanEditingIp ? sf::Color(255, 225, 80) : sf::Color(120, 145, 185));
        window.draw(ipRect);
        drawText(window, rc, state.settings.lanIp + (state.lanEditingIp ? "_" : ""),
                 {ipBox.left + 16.f, ipBox.top + 11.f}, 21, sf::Color::White);

        drawButton(window, rc, {665.f, 382.f, 330.f, 48.f}, "JOIN HOST (Connect)", sf::Color(60, 125, 215), mouseUi, sf::Color::White, 19);

        drawText(window, rc, "Protected with Server-Authoritative validation, IP matching, 32-bit Session Tokens & Packet Rate Limits.",
                 {W * 0.5f, 468.f}, 13, sf::Color(145, 240, 175), true);
        drawText(window, rc, "Tip: Open two copies of StealMyBrainrot.exe -> Host in #1 -> Join 127.0.0.1 in #2!",
                 {W * 0.5f, 496.f}, 13, sf::Color(185, 220, 250), true);

        drawButton(window, rc, {515.f, 578.f, 250.f, 52.f}, "BACK TO MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 20);
    } else if (state.screen == GameScreen::Help) {
        drawText(window, rc, "HOW TO PLAY & COUNTER-BRAINROTS", {W * 0.5f, 58.f}, 34, sf::Color(255, 220, 80), true);

        const char* lines[] = {
            "GOAL: Collect rare Brainrots, steal from rivals, BONK thieves, and become SUPREME BRAINROT LORD!",
            "P1: [WASD] Move | [SPACE] Dash | [G / LMB] BONK Thief | [Hold E] Steal / Buy Pedestal | [Q] Flex | [TAB] Cycle",
            "BASE & SHOP: Step on VAULT for cash | [B] Market (in Center) | [U] Upgrades (in Base) | [X] Sell | [F] Lock Door",
            "P2 (Local 2P): [Arrows] Move | [RShift] Dash | [K] BONK | [Enter/RCtrl] Steal/Buy | [M] Flex | [L] Sell | [.] Door",
            "HEISTING & DEFENSE: Hold [E] & weave to dodge! Counter-Flex [Q] steals 2.6x faster! Getaway shield protects you on pickup; 3 hits or 1 BONK drops it!",
            "COUNTER-BRAINROT: Press [Q] near rivals to spawn a Flex hologram that stuns/dances its counter:"
        };
        for (int i = 0; i < 6; ++i) {
            drawText(window, rc, lines[i], {64.f, 108.f + static_cast<float>(i) * 33.f}, 15,
                     i == 0 ? sf::Color(135, 255, 160) : sf::Color(220, 232, 245));
        }

        sf::RectangleShape tbl({1150.f, 275.f});
        tbl.setPosition(64.f, 320.f);
        tbl.setFillColor(sf::Color(30, 36, 52, 230));
        tbl.setOutlineThickness(2.f);
        tbl.setOutlineColor(sf::Color(255, 140, 240));
        window.draw(tbl);

        for (size_t i = 0; i < Config::CREATURES.size(); ++i) {
            const auto& d = Config::CREATURES[i];
            const auto& counterDef = Config::getCreatureDef(d.counterBy);
            std::string cText = (d.species == CreatureSpecies::The67God)
                ? "ANY 67 creature (Starts DANCING!)"
                : (std::string(counterDef.name) + " (Stops shooting!)");
            std::string row = std::string(d.name) + " (" + Config::getRarityName(d.rarity) + ")  ->  "
                            + d.attackDesc + "   |   Countered by: " + cText;
            drawText(window, rc, row, {84.f, 330.f + static_cast<float>(i) * 25.5f}, 13, Config::getRarityColor(d.rarity));
        }

        drawButton(window, rc, {515.f, 615.f, 250.f, 52.f}, "BACK TO MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 20);
    } else if (state.screen == GameScreen::GameOver) {
        drawText(window, rc, "MATCH COMPLETE!", {W * 0.5f, 70.f}, 42, sf::Color(255, 225, 80), true);
        if (!state.scoreboard.empty()) {
            drawText(window, rc, "SUPREME BRAINROT LORD: " + state.scoreboard[0].name,
                     {W * 0.5f, 128.f}, 34, state.scoreboard[0].color, true);
        }

        sf::RectangleShape tbl({1120.f, 375.f});
        tbl.setPosition(80.f, 170.f);
        tbl.setFillColor(sf::Color(28, 34, 48, 235));
        tbl.setOutlineThickness(3.f);
        tbl.setOutlineColor(sf::Color(255, 210, 65));
        window.draw(tbl);

        drawText(window, rc, "RANK   PLAYER            CREATURE VALUE    EARNED         STEALS    RAREST CREATURE            SCORE",
                 {105.f, 184.f}, 15, sf::Color(255, 225, 110));

        // Dynamically scale row height so 2..10 players all fit cleanly!
        size_t nRows = state.scoreboard.size();
        float availH = 322.f;
        float stepY = (nRows > 0) ? std::min(64.f, availH / static_cast<float>(nRows)) : 64.f;
        float rowH = std::max(26.f, stepY - 6.f);
        unsigned int fontSz = (nRows <= 5) ? 18 : ((nRows <= 7) ? 15 : 13);

        for (size_t i = 0; i < nRows; ++i) {
            const auto& sc = state.scoreboard[i];
            float y = 216.f + static_cast<float>(i) * stepY;
            sf::RectangleShape row({1070.f, rowH});
            row.setPosition(105.f, y);
            row.setFillColor(i == 0 ? sf::Color(70, 62, 32) : sf::Color(38, 46, 64));
            row.setOutlineThickness(i == 0 ? 2.5f : 1.5f);
            row.setOutlineColor(i == 0 ? sf::Color(255, 215, 60) : sc.color);
            window.draw(row);

            float textY = y + rowH * 0.5f - static_cast<float>(fontSz) * 0.62f;
            drawText(window, rc, "#" + std::to_string(i + 1), {125.f, textY}, fontSz, i == 0 ? sf::Color(255, 225, 65) : sf::Color::White);
            drawText(window, rc, sc.name, {185.f, textY}, fontSz, sc.color);
            drawText(window, rc, formatMoney(sc.creatureValue), {365.f, textY}, fontSz, sf::Color::White);
            drawText(window, rc, formatMoney(sc.moneyEarned), {530.f, textY}, fontSz, sf::Color(135, 255, 150));
            drawText(window, rc, std::to_string(sc.steals), {675.f, textY}, fontSz, sf::Color(255, 180, 90));
            drawText(window, rc, sc.rarestName, {765.f, textY}, fontSz, Config::getRarityColor(sc.rarestRarity));
            drawText(window, rc, std::to_string(sc.totalScore) + " pts", {1045.f, textY}, fontSz, sf::Color(255, 230, 85));
        }

        drawButton(window, rc, {270.f, 575.f, 230.f, 54.f}, "PLAY AGAIN", sf::Color(48, 155, 92), mouseUi, sf::Color::White, 21);
        drawButton(window, rc, {525.f, 575.f, 230.f, 54.f}, "HALL OF FAME", sf::Color(190, 145, 40), mouseUi, sf::Color::White, 21);
        drawButton(window, rc, {780.f, 575.f, 230.f, 54.f}, "MAIN MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 21);
    }
}

void renderFrame(sf::RenderWindow& window, RenderContext& rc, const GameState& state, sf::Vector2f mouseUi) {
    window.clear(sf::Color(18, 22, 30));

    if (state.screen == GameScreen::Playing || state.screen == GameScreen::Paused) {
        sf::Vector2f camCenter(800.f, 600.f);
        renderWorld(window, rc, state, camCenter);
        renderHUD(window, rc, state, camCenter);
        if (state.screen == GameScreen::Playing) {
            renderModal(window, rc, state, mouseUi);
        } else {
            window.setView(rc.uiView);
            sf::RectangleShape dim({static_cast<float>(Config::WINDOW_WIDTH), static_cast<float>(Config::WINDOW_HEIGHT)});
            dim.setFillColor(sf::Color(0, 0, 0, 165));
            window.draw(dim);
            drawText(window, rc, "PAUSED", {Config::WINDOW_WIDTH * 0.5f, 180.f}, 52, sf::Color(255, 220, 80), true);
            drawButton(window, rc, {490.f, 270.f, 300.f, 56.f}, "RESUME [ESC]", sf::Color(48, 155, 92), mouseUi, sf::Color::White, 22);
            drawButton(window, rc, {490.f, 346.f, 300.f, 56.f}, "RESTART MATCH", sf::Color(65, 125, 205), mouseUi, sf::Color::White, 22);
            drawButton(window, rc, {490.f, 422.f, 300.f, 56.f}, "MAIN MENU", sf::Color(165, 55, 65), mouseUi, sf::Color::White, 22);
        }
    } else {
        renderMenuScreens(window, rc, state, mouseUi);
    }

    window.display();
}

void handleMenuClick(GameState& state, NetworkState& net, sf::Vector2f m) {
    if (state.screen == GameScreen::MainMenu) {
        // Quick Setup controls: Players (2..10), Bot Difficulty, & Map (4 Maps)
        if (sf::FloatRect(485.f, 117.f, 40.f, 32.f).contains(m)) {
            state.settings.totalPlayers = std::max(Config::MIN_PLAYERS, state.settings.totalPlayers - 1);
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(585.f, 117.f, 40.f, 32.f).contains(m)) {
            state.settings.totalPlayers = std::min(Config::MAX_PLAYERS, state.settings.totalPlayers + 1);
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(410.f, 158.f, 145.f, 32.f).contains(m)) {
            state.settings.botDifficulty = BotDifficulty::Easy;
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(568.f, 158.f, 145.f, 32.f).contains(m)) {
            state.settings.botDifficulty = BotDifficulty::Normal;
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(726.f, 158.f, 145.f, 32.f).contains(m)) {
            state.settings.botDifficulty = BotDifficulty::Hard;
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(410.f, 200.f, 42.f, 34.f).contains(m)) {
            int cnt = static_cast<int>(MapId::Count);
            int cur = static_cast<int>(state.settings.mapId);
            state.settings.mapId = static_cast<MapId>((cur + cnt - 1) % cnt);
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(922.f, 200.f, 42.f, 34.f).contains(m)) {
            int cnt = static_cast<int>(MapId::Count);
            int cur = static_cast<int>(state.settings.mapId);
            state.settings.mapId = static_cast<MapId>((cur + 1) % cnt);
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        } else if (sf::FloatRect(415.f, 270.f, 450.f, 46.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.settings.mode = GameMode::SoloVsBots;
            startNewMatch(state);
        } else if (sf::FloatRect(415.f, 324.f, 450.f, 46.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.settings.mode = GameMode::Local2P;
            startNewMatch(state);
        } else if (sf::FloatRect(415.f, 378.f, 450.f, 46.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.screen = GameScreen::LanLobby;
        } else if (sf::FloatRect(415.f, 434.f, 220.f, 42.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.screen = GameScreen::Settings;
        } else if (sf::FloatRect(645.f, 434.f, 220.f, 42.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            loadHighScores(state.highScores);
            state.screen = GameScreen::HighScores;
        } else if (sf::FloatRect(415.f, 484.f, 220.f, 42.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.screen = GameScreen::Help;
        } else if (sf::FloatRect(645.f, 484.f, 220.f, 42.f).contains(m)) {
            state.quitRequested = true;
        }
    } else if (state.screen == GameScreen::Settings) {
        bool changed = false;
        if (sf::FloatRect(310.f, 215.f, 200.f, 52.f).contains(m)) { state.settings.matchDurationSeconds = 180; changed = true; }
        else if (sf::FloatRect(540.f, 215.f, 200.f, 52.f).contains(m)) { state.settings.matchDurationSeconds = 600; changed = true; }
        else if (sf::FloatRect(770.f, 215.f, 200.f, 52.f).contains(m)) { state.settings.matchDurationSeconds = 1500; changed = true; }
        else if (sf::FloatRect(450.f, 350.f, 160.f, 48.f).contains(m)) { state.settings.volume = std::max(0.f, state.settings.volume - 15.f); changed = true; }
        else if (sf::FloatRect(670.f, 350.f, 160.f, 48.f).contains(m)) { state.settings.volume = std::min(100.f, state.settings.volume + 15.f); changed = true; }
        else if (sf::FloatRect(490.f, 475.f, 300.f, 48.f).contains(m)) { state.settings.fullMapCamera = !state.settings.fullMapCamera; changed = true; }
        else if (sf::FloatRect(515.f, 575.f, 250.f, 52.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
            state.screen = GameScreen::MainMenu;
        }
        if (changed) {
            queueSound(state, SoundId::UiClick);
            saveSettings(state.settings);
        }
    } else if (state.screen == GameScreen::HighScores) {
        if (sf::FloatRect(515.f, 585.f, 250.f, 52.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.screen = GameScreen::MainMenu;
        }
    } else if (state.screen == GameScreen::LanLobby) {
        state.lanEditingIp = sf::FloatRect(285.f, 382.f, 360.f, 48.f).contains(m);
        if (sf::FloatRect(285.f, 215.f, 710.f, 40.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.lanLocalhostOnly = !state.lanLocalhostOnly;
            if (state.lanIsHosting) {
                resetNetwork(net, state);
            }
            state.lanStatusText = state.lanLocalhostOnly
                ? "Security Mode: LOCALHOST ONLY (127.0.0.1 - private to this PC)"
                : "Security Mode: LAN WI-FI (friends on the same local network can join)";
        } else if (sf::FloatRect(285.f, 272.f, 310.f, 52.f).contains(m)) {
            startLanHost(net, state);
        } else if (state.lanIsHosting && sf::FloatRect(650.f, 272.f, 345.f, 52.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            hostLaunchLanMatch(net, state);
        } else if (sf::FloatRect(665.f, 382.f, 330.f, 48.f).contains(m)) {
            saveSettings(state.settings);
            joinLanHost(net, state, state.settings.lanIp);
        } else if (sf::FloatRect(515.f, 578.f, 250.f, 52.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.screen = GameScreen::MainMenu;
        }
    } else if (state.screen == GameScreen::Help) {
        if (sf::FloatRect(515.f, 615.f, 250.f, 52.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.screen = GameScreen::MainMenu;
        }
    } else if (state.screen == GameScreen::Paused) {
        if (sf::FloatRect(490.f, 270.f, 300.f, 56.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.screen = GameScreen::Playing;
        } else if (sf::FloatRect(490.f, 346.f, 300.f, 56.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            if (net.isHost) hostLaunchLanMatch(net, state);
            else if (!net.isClient) startNewMatch(state);
        } else if (sf::FloatRect(490.f, 422.f, 300.f, 56.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.screen = GameScreen::MainMenu;
        }
    } else if (state.screen == GameScreen::GameOver) {
        if (sf::FloatRect(270.f, 575.f, 230.f, 54.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            if (net.isHost) hostLaunchLanMatch(net, state);
            else if (!net.isClient) startNewMatch(state);
        } else if (sf::FloatRect(525.f, 575.f, 230.f, 54.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            loadHighScores(state.highScores);
            state.screen = GameScreen::HighScores;
        } else if (sf::FloatRect(780.f, 575.f, 230.f, 54.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            resetNetwork(net, state);
            state.screen = GameScreen::MainMenu;
        }
    }
}

void handleModalClick(GameState& state, NetworkState& net, sf::Vector2f m) {
    if (state.activeModal == ActiveModal::Market) {
        for (size_t i = 0; i < state.marketOffers.size(); ++i) {
            float y = 180.f + static_cast<float>(i) * 68.f;
            if (sf::FloatRect(845.f, y + 9.f, 130.f, 40.f).contains(m)) {
                if (net.isClient) sendClientActionTCP(net, NetActionType::BuyMarketOffer, static_cast<sf::Int32>(i));
                else buyMarketOffer(state, state.modalPlayerId, static_cast<int>(i));
                return;
            }
        }
        if (sf::FloatRect(310.f, 565.f, 240.f, 46.f).contains(m)) {
            if (net.isClient) sendClientActionTCP(net, NetActionType::RerollMarket);
            else rerollMarket(state, state.modalPlayerId);
        } else if (sf::FloatRect(790.f, 565.f, 180.f, 46.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.activeModal = ActiveModal::None;
        }
    } else if (state.activeModal == ActiveModal::Upgrades) {
        for (int i = 0; i < 7; ++i) {
            float y = 162.f + static_cast<float>(i) * 56.f;
            if (sf::FloatRect(845.f, y + 6.f, 130.f, 36.f).contains(m)) {
                if (net.isClient) {
                    if (i == 0) sendClientActionTCP(net, NetActionType::UpgradeSlots);
                    else if (i == 1) sendClientActionTCP(net, NetActionType::UpgradeSpeed);
                    else if (i == 2) sendClientActionTCP(net, NetActionType::UpgradeDash);
                    else if (i == 3) sendClientActionTCP(net, NetActionType::UpgradeSecurity);
                    else if (i == 4) sendClientActionTCP(net, NetActionType::UpgradeCreature);
                    else if (i == 5) sendClientActionTCP(net, NetActionType::SellNearest, 1);
                    else if (i == 6) sendClientActionTCP(net, NetActionType::FuseCreatures);
                } else {
                    if (i == 0) upgradeBaseSlots(state, state.modalPlayerId);
                    else if (i == 1) upgradePlayerSpeed(state, state.modalPlayerId);
                    else if (i == 2) upgradePlayerDash(state, state.modalPlayerId);
                    else if (i == 3) upgradeBaseSecurity(state, state.modalPlayerId);
                    else if (i == 4) upgradeCreatureLevel(state, state.modalPlayerId, -1);
                    else if (i == 5) sellWeakestOwnedCreature(state, state.modalPlayerId);
                    else if (i == 6) fuseDuplicateCreatures(state, state.modalPlayerId);
                }
                return;
            }
        }
        if (sf::FloatRect(540.f, 570.f, 200.f, 42.f).contains(m)) {
            queueSound(state, SoundId::UiClick);
            state.activeModal = ActiveModal::None;
        }
    }
}
