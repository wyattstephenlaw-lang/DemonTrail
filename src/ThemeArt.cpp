#include "ThemeArt.hpp"
#include "Draw.hpp"
#include "Scenery.hpp"
#include <algorithm>
#include <cmath>

using namespace geode::prelude;
using namespace draw;

namespace {
    constexpr float kPi = 3.1415927f;

    float edgeX(std::vector<CCPoint> const& edge, float y) {
        for (size_t i = 1; i < edge.size(); i++) {
            if (y <= edge[i].y) {
                float t = (y - edge[i - 1].y) / std::max(0.001f, edge[i].y - edge[i - 1].y);
                return edge[i - 1].x + (edge[i].x - edge[i - 1].x) * t;
            }
        }
        return edge.back().x;
    }

    CCSprite* glow(CCNode* parent, CCPoint at, float scale, ccColor3B color, GLubyte opacity, int z, bool additive = true) {
        auto spr = CCSprite::create("fx_glow.png"_spr);
        if (!spr) return nullptr;
        spr->setPosition(at);
        spr->setScale(scale);
        spr->setColor(color);
        spr->setOpacity(opacity);
        if (additive) spr->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
        parent->addChild(spr, z);
        return spr;
    }

    // moves a node across the screen from left to right, forever
    void driftAcross(CCNode* node, float y, float speed, float startX, float W, float margin) {
        node->setPosition({startX, y});
        float full = (W + margin * 2.f) / speed;
        node->runAction(CCSequence::create(
            CCMoveTo::create(std::max(0.1f, (W + margin - startX) / speed), ccp(W + margin, y)),
            CCPlace::create(ccp(-margin, y)),
            CCRepeatForever::create(CCSequence::create(
                CCMoveTo::create(full, ccp(W + margin, y)),
                CCPlace::create(ccp(-margin, y)),
                nullptr)),
            nullptr));
    }

    void bob(CCNode* node, float amount, float time) {
        node->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCMoveBy::create(time, ccp(0.f, amount))),
            CCEaseSineInOut::create(CCMoveBy::create(time, ccp(0.f, -amount))), nullptr)));
    }

    float seaTopFor(float baseY) { return std::max(30.f, baseY - 165.f); }

    // ---------------------------------------------------------------- sky pieces

    void ribbon(CCNode* world, float W, float y, float height, ccColor3B c, int seed, bool animate) {
        auto node = CCDrawNode::create();
        int segs = 26;
        float x0 = -60.f, dx = (W + 120.f) / static_cast<float>(segs);
        for (int layer = 0; layer < 5; layer++) {
            float f = static_cast<float>(layer + 1) / 5.f;
            for (int i = 0; i < segs; i++) {
                float a0 = x0 + dx * static_cast<float>(i), a1 = a0 + dx;
                float b0 = y + 26.f * std::sin(static_cast<float>(i) * 0.45f + static_cast<float>(seed));
                float b1 = y + 26.f * std::sin(static_cast<float>(i + 1) * 0.45f + static_cast<float>(seed));
                float t0 = b0 + height * f * (0.75f + 0.25f * std::sin(static_cast<float>(i) * 0.9f + static_cast<float>(seed) * 2.f));
                float t1 = b1 + height * f * (0.75f + 0.25f * std::sin(static_cast<float>(i + 1) * 0.9f + static_cast<float>(seed) * 2.f));
                poly(node, {ccp(a0, b0), ccp(a1, b1), ccp(a1, t1), ccp(a0, t0)}, col3(c, 0.f, 0.11f));
            }
        }
        world->addChild(node, -26);
        if (animate) {
            node->runAction(CCRepeatForever::create(CCSequence::create(
                CCEaseSineInOut::create(CCMoveBy::create(5.f + static_cast<float>(seed), ccp(22.f, 6.f))),
                CCEaseSineInOut::create(CCMoveBy::create(5.f + static_cast<float>(seed), ccp(-22.f, -6.f))), nullptr)));
        }
    }

    void shootingStar(CCNode* world, CCPoint start, float delay, bool animate) {
        if (!animate) return;
        auto spr = glow(world, start, 1.f, {230, 240, 255}, 0, -25);
        if (!spr) return;
        spr->setScaleX(1.8f);
        spr->setScaleY(0.07f);
        spr->setRotation(-26.f);
        spr->runAction(CCRepeatForever::create(CCSequence::create(
            CCDelayTime::create(delay), CCPlace::create(start), CCFadeTo::create(0.05f, 255),
            CCSpawn::create(CCMoveBy::create(0.9f, ccp(-280.f, -140.f)),
                CCSequence::create(CCDelayTime::create(0.35f), CCFadeTo::create(0.55f, 0), nullptr), nullptr),
            nullptr)));
    }

    CCNode* ringedPlanet(float r, ccColor3B body, ccColor3B lit, ccColor3B ring) {
        auto node = CCNode::create();
        auto back = CCDrawNode::create();
        auto mid = CCDrawNode::create();
        auto front = CCDrawNode::create();
        node->addChild(back, 0);
        node->addChild(mid, 1);
        node->addChild(front, 2);
        float rx = r * 1.95f, ry = r * 0.42f;
        Pts upper, lower;
        for (int k = 0; k <= 24; k++) {
            float a = kPi * static_cast<float>(k) / 24.f;
            upper.push_back(ccp(std::cos(a) * rx, std::sin(a) * ry));
            lower.push_back(ccp(std::cos(a + kPi) * rx, std::sin(a + kPi) * ry));
        }
        strokeLine(back, upper, r * 0.2f, col(0, 0, 0), false);
        strokeLine(back, upper, r * 0.12f, col3(ring, -0.15f), false);
        disc(mid, ccp(0.f, 0.f), r + 1.6f, col(0, 0, 0), 32);
        disc(mid, ccp(0.f, 0.f), r, col3(body), 32);
        // bands across the planet
        for (int b = 0; b < 3; b++) {
            float y0 = r * (-0.55f + 0.42f * static_cast<float>(b)), y1 = y0 + r * 0.18f;
            float w0 = std::sqrt(std::max(0.f, r * r - y0 * y0)) - 0.5f, w1 = std::sqrt(std::max(0.f, r * r - y1 * y1)) - 0.5f;
            poly(mid, {ccp(-w0, y0), ccp(w0, y0), ccp(w1, y1), ccp(-w1, y1)}, col3(body, -0.1f, 0.7f));
        }
        blob(mid, ccp(-r * 0.3f, r * 0.32f), r * 0.42f, r * 0.3f, col3(lit, 0.f, 0.55f), 18);
        strokeLine(front, lower, r * 0.2f, col(0, 0, 0), false);
        strokeLine(front, lower, r * 0.12f, col3(ring), false);
        node->setRotation(-16.f);
        return node;
    }

    CCNode* smallPlanet(float r, ccColor3B body, ccColor3B band) {
        auto node = CCDrawNode::create();
        disc(node, ccp(0.f, 0.f), r + 1.5f, col(0, 0, 0), 28);
        disc(node, ccp(0.f, 0.f), r, col3(body), 28);
        for (int b = 0; b < 2; b++) {
            float y0 = r * (-0.3f + 0.5f * static_cast<float>(b)), y1 = y0 + r * 0.24f;
            float w0 = std::sqrt(std::max(0.f, r * r - y0 * y0)) - 0.4f, w1 = std::sqrt(std::max(0.f, r * r - y1 * y1)) - 0.4f;
            poly(node, {ccp(-w0, y0), ccp(w0, y0), ccp(w1, y1), ccp(-w1, y1)}, col3(band, 0.f, 0.8f));
        }
        blob(node, ccp(-r * 0.3f, r * 0.35f), r * 0.35f, r * 0.22f, col(255, 255, 255, 70), 14);
        return node;
    }

    // ---------------------------------------------------------------- moving pieces

    CCNode* sailboat() {
        auto node = CCDrawNode::create();
        poly(node, {ccp(-17.f, 1.f), ccp(17.f, 1.f), ccp(11.f, -8.f), ccp(-11.f, -8.f)}, col(0, 0, 0));
        poly(node, {ccp(-15.5f, 0.f), ccp(15.5f, 0.f), ccp(10.f, -6.8f), ccp(-10.f, -6.8f)}, col(160, 100, 60));
        poly(node, {ccp(-15.5f, 0.f), ccp(15.5f, 0.f), ccp(14.f, -2.2f), ccp(-14.f, -2.2f)}, col(226, 70, 70));
        seg(node, ccp(0.f, 0.f), ccp(0.f, 28.f), 1.2f, col(0, 0, 0));
        seg(node, ccp(0.f, 1.f), ccp(0.f, 27.f), 0.6f, col(120, 84, 52));
        Pts sail = {ccp(1.5f, 4.f), ccp(14.f, 4.f), ccp(1.5f, 27.f)};
        strokeLoop(node, sail, 0.8f, col(0, 0, 0));
        poly(node, sail, col(255, 252, 244));
        Pts jib = {ccp(-1.5f, 4.f), ccp(-11.f, 4.f), ccp(-1.5f, 21.f)};
        strokeLoop(node, jib, 0.8f, col(0, 0, 0));
        poly(node, jib, col(255, 224, 200));
        return node;
    }

    CCNode* balloon(ccColor3B a, ccColor3B b) {
        auto node = CCDrawNode::create();
        disc(node, ccp(0.f, 0.f), 17.f, col(0, 0, 0), 28);
        disc(node, ccp(0.f, 0.f), 15.4f, col3(a), 28);
        blob(node, ccp(0.f, 0.f), 9.f, 15.4f, col3(b), 22);
        blob(node, ccp(0.f, 0.f), 3.6f, 15.4f, col3(a), 16);
        poly(node, {ccp(-9.f, -11.f), ccp(9.f, -11.f), ccp(5.f, -22.f), ccp(-5.f, -22.f)}, col(0, 0, 0));
        poly(node, {ccp(-8.f, -11.f), ccp(8.f, -11.f), ccp(4.4f, -21.f), ccp(-4.4f, -21.f)}, col3(b, -0.15f));
        poly(node, {ccp(-6.f, -21.f), ccp(6.f, -21.f), ccp(6.f, -29.f), ccp(-6.f, -29.f)}, col(0, 0, 0));
        poly(node, {ccp(-4.8f, -22.f), ccp(4.8f, -22.f), ccp(4.8f, -27.8f), ccp(-4.8f, -27.8f)}, col(160, 110, 66));
        return node;
    }

    CCNode* sweet(int kind, int seed) {
        auto node = CCDrawNode::create();
        static ccColor3B const pal[] = {{255, 120, 170}, {120, 220, 255}, {255, 214, 90}, {170, 140, 255}, {140, 235, 160}};
        auto c = pal[seed % 5];
        auto d = pal[(seed + 2) % 5];
        if (kind == 0) {
            // a wrapped sweet
            poly(node, {ccp(-20.f, 9.f), ccp(-8.f, 0.f), ccp(-20.f, -9.f)}, col(0, 0, 0));
            poly(node, {ccp(20.f, 9.f), ccp(8.f, 0.f), ccp(20.f, -9.f)}, col(0, 0, 0));
            poly(node, {ccp(-18.5f, 7.f), ccp(-9.f, 0.f), ccp(-18.5f, -7.f)}, col3(d));
            poly(node, {ccp(18.5f, 7.f), ccp(9.f, 0.f), ccp(18.5f, -7.f)}, col3(d));
            disc(node, ccp(0.f, 0.f), 10.4f, col(0, 0, 0), 20);
            disc(node, ccp(0.f, 0.f), 8.8f, col3(c), 20);
            blob(node, ccp(-2.f, 3.f), 4.f, 2.f, col(255, 255, 255, 130), 10);
        } else if (kind == 1) {
            // a gumdrop
            Pts dome;
            for (int k = 0; k <= 12; k++) {
                float a = kPi * static_cast<float>(k) / 12.f;
                dome.push_back(ccp(std::cos(a) * 11.f, std::sin(a) * 12.f));
            }
            Pts outer = dome;
            for (auto& p : outer) { p.x *= 1.14f; p.y = p.y * 1.12f + 0.f; }
            poly(node, outer, col(0, 0, 0));
            poly(node, {ccp(-12.5f, 0.f), ccp(12.5f, 0.f), ccp(12.5f, -1.2f), ccp(-12.5f, -1.2f)}, col(0, 0, 0));
            poly(node, dome, col3(c));
            poly(node, {ccp(-11.f, 0.f), ccp(11.f, 0.f), ccp(11.f, -4.f), ccp(-11.f, -4.f)}, col3(c, -0.12f));
            blob(node, ccp(-4.f, 6.f), 3.f, 2.f, col(255, 255, 255, 140), 10);
        } else {
            // a swirly lollipop
            lollipop(node, 0.f, -14.f, 1.f, true);
        }
        return node;
    }

    CCNode* asteroid(int seed, float size) {
        auto node = CCDrawNode::create();
        Pts rock;
        int n = 8;
        for (int i = 0; i < n; i++) {
            float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n);
            float r = size * (0.7f + 0.45f * noise(seed, i));
            rock.push_back(ccp(std::cos(a) * r, std::sin(a) * r * 0.85f));
        }
        auto const& th = scenery::theme();
        fanFill(node, ccp(0.f, 0.f), [&] { Pts p = rock; p.push_back(rock.front()); return p; }(), col3(th.islandShade, 0.05f));
        poly(node, {ccp(0.f, 0.f), rock[1], rock[2], rock[3]}, col3(th.islandLit, 0.0f));
        strokeLoop(node, rock, 1.1f, col(0, 0, 0));
        disc(node, ccp(-size * 0.2f, size * 0.15f), size * 0.16f, col(0, 0, 0, 70), 10);
        disc(node, ccp(size * 0.25f, -size * 0.2f), size * 0.1f, col(0, 0, 0, 70), 10);
        return node;
    }

    CCNode* ufo() {
        auto node = CCDrawNode::create();
        Pts dome;
        for (int k = 0; k <= 12; k++) {
            float a = kPi * static_cast<float>(k) / 12.f;
            dome.push_back(ccp(std::cos(a) * 9.f, 3.f + std::sin(a) * 10.f));
        }
        Pts outer = dome;
        for (auto& p : outer) { p.x *= 1.12f; p.y = (p.y - 3.f) * 1.12f + 3.f; }
        poly(node, outer, col(0, 0, 0));
        poly(node, dome, col(150, 240, 255, 220));
        blob(node, ccp(0.f, 0.f), 20.f, 7.4f, col(0, 0, 0), 26);
        blob(node, ccp(0.f, 0.f), 18.6f, 6.2f, col(170, 176, 204), 26);
        blob(node, ccp(0.f, -1.f), 18.6f, 3.4f, col(120, 126, 164), 26);
        for (int i = -2; i <= 2; i++) disc(node, ccp(static_cast<float>(i) * 6.5f, -0.6f), 1.5f, col(255, 236, 120), 8);
        blob(node, ccp(-4.f, 9.f), 3.f, 1.8f, col(255, 255, 255, 140), 10);
        return node;
    }

    ccColor3B candyColor(int i) {
        static ccColor3B const pal[] = {{255, 90, 150}, {255, 214, 90}, {120, 220, 255}, {170, 140, 255}, {140, 235, 160}};
        return pal[i % 5];
    }
}

// ================================================================ the ground far below

void themeart::ground(CCNode* world, float W, float baseY, bool animate) {
    auto const& th = scenery::theme();
    if (th.sea == 0) return;
    float top = seaTopFor(baseY);

    ccColor4B a, b;
    switch (th.sea) {
        case 2: a = ccc4(255, 138, 36, 255); b = ccc4(140, 28, 20, 255); break;
        case 3: a = ccc4(246, 212, 144, 255); b = ccc4(198, 140, 86, 255); break;
        case 4: a = ccc4(255, 222, 238, 255); b = ccc4(226, 150, 204, 255); break;
        default: a = ccc4(36, 150, 214, 255); b = ccc4(8, 56, 132, 255); break;
    }
    auto layer = CCLayerGradient::create(a, b);
    layer->setContentSize({W, top});
    layer->setPosition({0.f, 0.f});
    world->addChild(layer, -27);

    auto art = CCDrawNode::create();
    world->addChild(art, -26);

    if (th.sea == 1 || th.sea == 2) {
        // rows of little waves (on lava they are bright, hot streaks)
        auto line = th.sea == 2 ? col(255, 226, 110, 230) : col(220, 246, 255, 150);
        for (int row = 0; row < 3; row++) {
            float y = top - 6.f - 11.f * static_cast<float>(row);
            for (float x = -20.f; x < W + 40.f; x += 46.f) {
                float off = static_cast<float>(row % 2) * 23.f + 8.f * noise(static_cast<int>(x), row);
                strokeLine(art, {ccp(x + off, y), ccp(x + off + 10.f, y + 3.f), ccp(x + off + 22.f, y)}, 0.9f, line, false);
            }
        }
        if (th.sea == 2) {
            // dark crust floating on the lava
            for (int i = 0; i < 9; i++) {
                float x = W * noise(i, 410), y = 8.f + (top - 40.f) * noise(i, 411);
                float s = 10.f + 16.f * noise(i, 412);
                Pts crust = {ccp(x - s, y), ccp(x - s * 0.4f, y + s * 0.38f), ccp(x + s * 0.5f, y + s * 0.3f), ccp(x + s, y - s * 0.05f), ccp(x + s * 0.3f, y - s * 0.3f), ccp(x - s * 0.6f, y - s * 0.26f)};
                poly(art, crust, col(60, 30, 36));
                poly(art, {crust[0], crust[1], crust[2], ccp(x, y)}, col(88, 48, 52));
                strokeLoop(art, crust, 0.7f, col(0, 0, 0, 200));
            }
            if (auto g = glow(world, ccp(W / 2.f, top), 14.f, {255, 140, 50}, 90, -26)) {
                g->setScaleY(3.f);
            }
        }
    } else if (th.sea == 3) {
        // soft dunes, one behind the other
        for (int row = 0; row < 3; row++) {
            float y = top - 4.f - 22.f * static_cast<float>(row);
            for (float x = -60.f; x < W + 60.f; x += 120.f) {
                float cx = x + 40.f * noise(static_cast<int>(x) + row, 420);
                float w = 70.f + 24.f * noise(row, static_cast<int>(x));
                float h = 18.f + 8.f * noise(static_cast<int>(x), row + 3);
                Pts lit, shade;
                for (int k = 0; k <= 10; k++) {
                    float t = static_cast<float>(k) / 10.f;
                    float px = cx - w + 2.f * w * t;
                    float py = y + h * std::sin(t * kPi);
                    (t < 0.5f ? lit : shade).push_back(ccp(px, py));
                }
                lit.push_back(ccp(cx, y + h));
                lit.insert(lit.begin(), ccp(cx - w, y - 40.f));
                lit.push_back(ccp(cx, y - 40.f));
                shade.insert(shade.begin(), ccp(cx, y + h));
                shade.insert(shade.begin(), ccp(cx, y - 40.f));
                shade.push_back(ccp(cx + w, y - 40.f));
                auto base = mixC({246, 212, 144}, {206, 150, 96}, static_cast<float>(row) / 3.f);
                // each side is drawn as a fan from its crest, so every piece is convex
                for (size_t i = 1; i + 1 < lit.size(); i++) poly(art, {lit[0], lit[i], lit[i + 1]}, col3(base, 0.05f));
                for (size_t i = 1; i + 1 < shade.size(); i++) poly(art, {shade[0], shade[i], shade[i + 1]}, col3(base, -0.1f));
            }
        }
    } else if (th.sea == 4) {
        // cream clouds along the top, with sprinkles
        for (float x = -10.f; x < W + 30.f; x += 34.f) {
            float r = 14.f + 9.f * noise(static_cast<int>(x), 430);
            disc(art, ccp(x, top - r * 0.4f), r, col(255, 242, 250), 20);
        }
        for (float x = 5.f; x < W + 30.f; x += 40.f) {
            float r = 10.f + 6.f * noise(static_cast<int>(x), 431);
            disc(art, ccp(x, top - 26.f), r, col(255, 226, 242), 18);
        }
        for (int i = 0; i < 40; i++) {
            float x = W * noise(i, 432), y = 6.f + (top - 36.f) * noise(i, 433);
            float a = noise(i, 434) * kPi;
            seg(art, ccp(x - std::cos(a) * 3.f, y - std::sin(a) * 3.f), ccp(x + std::cos(a) * 3.f, y + std::sin(a) * 3.f), 0.9f, col3(candyColor(i)));
        }
    }

    if (animate && (th.sea == 1 || th.sea == 2)) {
        art->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCMoveBy::create(2.4f, ccp(14.f, 0.f))),
            CCEaseSineInOut::create(CCMoveBy::create(2.4f, ccp(-14.f, 0.f))), nullptr)));
    }
}

// ================================================================ extra sky

void themeart::sky(CCNode* world, float W, float Hc, float baseY, bool animate) {
    auto const& th = scenery::theme();
    float span = Hc - baseY;

    if (th.name == "Night") {
        ribbon(world, W, baseY + span * 0.46f, 120.f, {90, 255, 170}, 1, animate);
        ribbon(world, W, baseY + span * 0.62f, 100.f, {160, 110, 255}, 2, animate);
        ribbon(world, W, baseY + span * 0.80f, 90.f, {90, 220, 255}, 3, animate);
    }
    if (th.stars) {
        for (int i = 0; i < 3; i++) {
            shootingStar(world, ccp(W * (0.55f + 0.4f * noise(i, 440)), baseY + span * (0.45f + 0.45f * noise(i, 441))), 4.f + 5.f * static_cast<float>(i) + 3.f * noise(i, 442), animate);
        }
    }
    if (th.name == "Space") {
        // glowing nebula clouds
        static ccColor3B const neb[] = {{150, 70, 230}, {230, 80, 170}, {60, 170, 230}, {120, 80, 220}};
        for (int i = 0; i < 6; i++) {
            auto g = glow(world, ccp(W * (0.1f + 0.8f * noise(i, 450)), baseY + 80.f + (span - 100.f) * noise(i, 451)),
                          7.f + 6.f * noise(i, 452), neb[i % 4], 60, -28);
            if (g && animate) {
                float t = 4.f + 3.f * noise(i, 453);
                g->runAction(CCRepeatForever::create(CCSequence::create(CCFadeTo::create(t, 30), CCFadeTo::create(t, 75), nullptr)));
            }
        }
        // a big ringed planet and a small striped one
        auto big = ringedPlanet(34.f, {226, 150, 96}, {255, 214, 150}, {240, 214, 160});
        big->setPosition({W * 0.17f, baseY + span * 0.62f});
        world->addChild(big, -27);
        if (animate) bob(big, 7.f, 3.6f);
        auto littlePlanet = smallPlanet(15.f, {80, 190, 200}, {40, 120, 160});
        littlePlanet->setPosition({W * 0.84f, baseY + span * 0.36f});
        world->addChild(littlePlanet, -27);
        if (animate) bob(littlePlanet, 5.f, 2.9f);
        auto moon = smallPlanet(6.f, {220, 210, 240}, {170, 160, 200});
        moon->setPosition({W * 0.84f + 30.f, baseY + span * 0.36f + 16.f});
        world->addChild(moon, -27);
        if (animate) bob(moon, 4.f, 2.4f);
        auto tiny = smallPlanet(9.f, {236, 110, 150}, {190, 60, 120});
        tiny->setPosition({W * 0.3f, baseY + span * 0.9f});
        world->addChild(tiny, -27);
    }
}

// ================================================================ the mountain itself

void themeart::mountain(CCNode* world, std::vector<CCPoint> const& left, std::vector<CCPoint> const& right,
                        CCPoint peak, float baseY, int levels) {
    auto const& th = scenery::theme();
    float h = peak.y - baseY;
    auto L = [&](float y) { return edgeX(left, y) + 2.5f; };
    auto R = [&](float y) { return edgeX(right, y) - 2.5f; };

    // sandstone layers
    if (th.strata) {
        auto node = CCDrawNode::create();
        world->addChild(node, -9);
        int bands = 9;
        for (int b = 0; b < bands; b++) {
            float f = static_cast<float>(b) / static_cast<float>(bands);
            float y0 = baseY + 6.f + (h - 30.f) * f;
            float y1 = y0 + (h / static_cast<float>(bands)) * (0.35f + 0.25f * noise(b, 460));
            poly(node, {ccp(L(y0), y0), ccp(R(y0), y0), ccp(R(y1), y1), ccp(L(y1), y1)},
                 (b % 2 == 0) ? col(176, 92, 60, 95) : col(255, 226, 160, 70));
            poly(node, {ccp(L(y0), y0), ccp(R(y0), y0), ccp(R(y0 + 1.6f), y0 + 1.6f), ccp(L(y0 + 1.6f), y0 + 1.6f)}, col(120, 60, 40, 90));
        }
    }

    // lava or frosting on top
    if (th.cap == 1 || th.cap == 3) {
        auto cap = CCDrawNode::create();
        world->addChild(cap, -9);
        bool lava = th.cap == 1;
        float capY = peak.y - h * (lava ? 0.26f : 0.22f);
        float sl = L(capY), sr = R(capY);
        int teeth = 9;
        Pts edge;
        for (int i = 0; i <= teeth; i++) {
            float t = static_cast<float>(i) / static_cast<float>(teeth);
            float drip = (i % 2 == 0) ? -3.f : -(18.f + 20.f * noise(i, 470));
            edge.push_back(ccp(sl + (sr - sl) * t, capY + drip));
        }
        for (size_t i = 1; i < edge.size(); i++) {
            bool shadow = edge[i].x > peak.x;
            poly(cap, {peak, edge[i - 1], edge[i]}, shadow ? col3(th.snowShade) : col3(th.snowLit));
        }
        if (lava) {
            // a hot bright core, and streams running down the rock
            for (size_t i = 1; i < edge.size(); i++) {
                poly(cap, {ccp(peak.x, peak.y - 6.f), ccp(edge[i - 1].x * 0.55f + peak.x * 0.45f, edge[i - 1].y + 10.f),
                           ccp(edge[i].x * 0.55f + peak.x * 0.45f, edge[i].y + 10.f)}, col(255, 214, 90, 150));
            }
            for (int s = 0; s < 3; s++) {
                float u = 0.25f + 0.25f * static_cast<float>(s) + 0.05f * noise(s, 471);
                float y = capY - 12.f;
                float len = 70.f + 60.f * noise(s, 472);
                float w = 4.2f;
                for (float yy = y; yy > y - len && yy > baseY + 30.f; yy -= 8.f) {
                    float ya = yy, yb = yy - 8.f;
                    float xa = L(ya) + (R(ya) - L(ya)) * u + 3.f * std::sin(ya * 0.09f);
                    float xb = L(yb) + (R(yb) - L(yb)) * u + 3.f * std::sin(yb * 0.09f);
                    float taper = std::max(0.35f, 1.f - (y - ya) / len);
                    poly(cap, {ccp(xa - w * taper, ya), ccp(xa + w * taper, ya), ccp(xb + w * taper, yb), ccp(xb - w * taper, yb)}, col(222, 78, 24));
                    poly(cap, {ccp(xa - w * taper * 0.45f, ya), ccp(xa + w * taper * 0.45f, ya), ccp(xb + w * taper * 0.45f, yb), ccp(xb - w * taper * 0.45f, yb)}, col(255, 206, 80));
                }
            }
        } else {
            // round, glossy drips of frosting
            for (size_t i = 1; i + 1 < edge.size(); i += 2) disc(cap, ccp(edge[i].x, edge[i].y + 1.f), 5.2f, col3(i > edge.size() / 2 ? th.snowShade : th.snowLit), 14);
            for (int i = 0; i < 8; i++) {
                float y = capY + 4.f + (peak.y - capY - 14.f) * noise(i, 473);
                float a = noise(i, 474) * kPi;
                float x = L(y) + (R(y) - L(y)) * (0.2f + 0.6f * noise(i, 475));
                seg(cap, ccp(x - std::cos(a) * 3.f, y - std::sin(a) * 3.f), ccp(x + std::cos(a) * 3.f, y + std::sin(a) * 3.f), 0.9f, col3(candyColor(i)));
            }
        }
        strokeLine(cap, edge, 1.0f, lava ? col(120, 30, 10, 220) : col(190, 90, 150, 220), false);
        strokeLine(cap, {ccp(sl - 1.f, capY), peak, ccp(sr + 1.f, capY)}, 2.0f, col(0, 0, 0));
    }

    // sprinkles all over the candy mountain
    if (th.sprinkles) {
        auto node = CCDrawNode::create();
        world->addChild(node, -9);
        int count = 26 + levels;
        for (int i = 0; i < count; i++) {
            float y = baseY + 12.f + (h * 0.68f - 12.f) * noise(i, 480);
            float x = L(y) + 8.f + (R(y) - L(y) - 16.f) * noise(i, 481);
            if (R(y) - L(y) < 24.f) continue;
            float a = noise(i, 482) * kPi;
            seg(node, ccp(x - std::cos(a) * 3.4f, y - std::sin(a) * 3.4f), ccp(x + std::cos(a) * 3.4f, y + std::sin(a) * 3.4f), 1.1f, col3(candyColor(i)));
        }
    }

    // glowing crystals on the slopes
    if (th.crystals) {
        auto node = CCDrawNode::create();
        world->addChild(node, -9);
        struct C { float x, y, s; };
        std::vector<C> list;
        int count = 8 + levels / 2;
        for (int i = 0; i < count; i++) {
            float y = baseY + 14.f + (h * 0.8f) * noise(i, 490);
            float xl = L(y) + 10.f, xr = R(y) - 10.f;
            if (xr - xl < 26.f) continue;
            list.push_back({xl + (xr - xl) * noise(i, 491), y, 0.8f + 0.7f * noise(i, 492)});
        }
        std::sort(list.begin(), list.end(), [](C const& a, C const& b) { return a.y > b.y; });
        for (auto const& c : list) {
            crystal(node, c.x, c.y, c.s, true);
            glow(world, ccp(c.x, c.y + 8.f * c.s), 0.55f * c.s, {120, 255, 235}, 110, -9);
        }
    }

    // two streams running down the rock
    if (th.waterfalls) {
        auto node = CCDrawNode::create();
        world->addChild(node, -9);
        float starts[2] = {0.5f, 0.38f}, us[2] = {0.32f, 0.7f};
        for (int s = 0; s < 2; s++) {
            float top = baseY + h * starts[s], bottom = baseY + 8.f;
            for (float y = top; y > bottom + 6.f; y -= 8.f) {
                float yb = std::max(bottom, y - 8.f);
                float xa = L(y) + (R(y) - L(y)) * us[s], xb = L(yb) + (R(yb) - L(yb)) * us[s];
                float w = 3.4f + 1.6f * (top - y) / std::max(1.f, top - bottom);
                poly(node, {ccp(xa - w, y), ccp(xa + w, y), ccp(xb + w, yb), ccp(xb - w, yb)}, col(46, 150, 220));
                poly(node, {ccp(xa - w * 0.5f, y), ccp(xa + w * 0.5f, y), ccp(xb + w * 0.5f, yb), ccp(xb - w * 0.5f, yb)}, col(130, 216, 250));
            }
            float fx = L(bottom) + (R(bottom) - L(bottom)) * us[s];
            blob(node, ccp(fx, bottom), 11.f, 4.f, col(150, 226, 250, 200), 16);
        }
    }
}

// ================================================================ things that move

void themeart::ambient(CCNode* world, float W, float Hc, float baseY, CCPoint peak, float baseHalf) {
    auto const& th = scenery::theme();
    float span = Hc - baseY;
    float cx = W / 2.f;
    float h = peak.y - baseY;

    if (th.smoke) {
        CCPoint vents[2] = {ccp(cx - baseHalf * 0.8f, baseY + h * 0.33f), ccp(cx + baseHalf * 0.84f, baseY + h * 0.26f)};
        for (int v = 0; v < 2; v++) {
            if (auto g = glow(world, vents[v], 1.2f, {255, 130, 40}, 150, -10)) {
                g->runAction(CCRepeatForever::create(CCSequence::create(CCFadeTo::create(0.9f, 90), CCFadeTo::create(0.9f, 170), nullptr)));
            }
            for (int i = 0; i < 6; i++) {
                auto puff = glow(world, vents[v], 0.5f, {70, 56, 64}, 0, -10, false);
                if (!puff) break;
                float life = 6.f;
                puff->runAction(CCRepeatForever::create(CCSequence::create(
                    CCDelayTime::create(life * static_cast<float>(i) / 6.f),
                    CCPlace::create(vents[v]),
                    CCSpawn::create(
                        CCMoveBy::create(life, ccp(18.f + 10.f * static_cast<float>(v == 0 ? -1 : 1), 190.f)),
                        CCScaleTo::create(life, 2.1f),
                        CCSequence::create(CCFadeTo::create(1.2f, 170), CCFadeTo::create(life - 1.2f, 0), nullptr),
                        nullptr),
                    nullptr)));
            }
        }
        // embers drifting up
        for (int i = 0; i < 18; i++) {
            float x = W * noise(i, 500), y = baseY - 20.f + h * 0.5f * noise(i, 501);
            auto e = glow(world, ccp(x, y), 0.1f + 0.08f * noise(i, 502), {255, 170, 60}, 230, 8);
            if (!e) break;
            float t = 4.f + 4.f * noise(i, 503);
            e->runAction(CCRepeatForever::create(CCSequence::create(
                CCPlace::create(ccp(x, y)), CCFadeTo::create(0.01f, 230),
                CCSpawn::create(CCMoveBy::create(t, ccp(30.f * (noise(i, 504) - 0.5f), 200.f)), CCSequence::create(CCDelayTime::create(t * 0.4f), CCFadeTo::create(t * 0.6f, 0), nullptr), nullptr),
                nullptr)));
        }
    }

    if (th.name == "Desert") {
        for (int i = 0; i < 2; i++) {
            auto b = balloon(i == 0 ? ccColor3B{226, 70, 70} : ccColor3B{70, 150, 226}, ccColor3B{255, 232, 170});
            b->setScale(0.9f + 0.3f * static_cast<float>(i));
            world->addChild(b, -18);
            driftAcross(b, baseY + span * (0.28f + 0.3f * static_cast<float>(i)), 5.f + 2.f * static_cast<float>(i), W * (0.1f + 0.5f * static_cast<float>(i)), W, 60.f);
        }
    }

    if (th.name == "Ocean") {
        float top = seaTopFor(baseY);
        for (int i = 0; i < 2; i++) {
            auto boat = sailboat();
            boat->setScale(0.9f + 0.3f * static_cast<float>(i));
            world->addChild(boat, -25);
            driftAcross(boat, top - 6.f - 22.f * static_cast<float>(i), 6.f + 3.f * static_cast<float>(i), W * (0.2f + 0.45f * static_cast<float>(i)), W, 50.f);
            boat->runAction(CCRepeatForever::create(CCSequence::create(
                CCEaseSineInOut::create(CCRotateTo::create(1.6f, 3.f)), CCEaseSineInOut::create(CCRotateTo::create(1.6f, -3.f)), nullptr)));
        }
    }

    if (th.name == "Candy") {
        for (int i = 0; i < 8; i++) {
            auto s = sweet(i % 3, i);
            bool left = i % 2 == 0;
            float x = left ? W * (0.04f + 0.14f * noise(i, 510)) : W * (0.82f + 0.14f * noise(i, 511));
            float y = baseY + 80.f + (span - 160.f) * (static_cast<float>(i) + 0.4f) / 8.f;
            s->setPosition({x, y});
            s->setScale(0.85f + 0.4f * noise(i, 512));
            world->addChild(s, -17);
            bob(s, 8.f + 6.f * noise(i, 513), 2.2f + 1.4f * noise(i, 514));
            float t = 3.f + 2.f * noise(i, 515);
            s->runAction(CCRepeatForever::create(CCSequence::create(
                CCEaseSineInOut::create(CCRotateTo::create(t, 14.f)), CCEaseSineInOut::create(CCRotateTo::create(t, -14.f)), nullptr)));
        }
    }

    if (th.name == "Space") {
        for (int i = 0; i < 7; i++) {
            auto a = asteroid(i + 3, 7.f + 9.f * noise(i, 520));
            world->addChild(a, -18);
            driftAcross(a, baseY + 100.f + (span - 200.f) * (static_cast<float>(i) + 0.3f) / 7.f, 3.f + 3.f * noise(i, 521), W * noise(i, 522), W, 40.f);
            a->runAction(CCRepeatForever::create(CCRotateBy::create(14.f + 10.f * noise(i, 523), 360.f)));
        }
        auto saucer = ufo();
        world->addChild(saucer, -18);
        driftAcross(saucer, baseY + span * 0.55f, 14.f, W * 0.3f, W, 60.f);
        bob(saucer, 8.f, 1.3f);
    }
}
