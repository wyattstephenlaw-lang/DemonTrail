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

}

namespace {
    struct Key { float at; ccColor3B c; };

    ccColor3B skyColor(float p) {
        static Key const keys[] = {
            {0.00f, {156, 214, 250}}, {0.40f, {104, 170, 236}}, {0.75f, {52, 94, 186}}, {1.00f, {26, 44, 116}},
        };
        p = std::clamp(p, 0.f, 1.f);
        for (size_t i = 1; i < std::size(keys); i++) {
            if (p <= keys[i].at) return mixC(keys[i - 1].c, keys[i].c, (p - keys[i - 1].at) / (keys[i].at - keys[i - 1].at));
        }
        return keys[std::size(keys) - 1].c;
    }

    // a row of hazy mountains standing on `y`
    void range(CCNode* world, float W, float y, float height, ccColor3B color, int seed, int z) {
        auto node = CCDrawNode::create();
        float x = -40.f;
        int i = 0;
        while (x < W + 40.f) {
            float w = 60.f + 70.f * noise(i, seed);
            float h = height * (0.45f + 0.55f * noise(i, seed + 1));
            poly(node, {ccp(x - w * 0.6f, y), ccp(x + w * 0.1f * (noise(i, seed + 2) - 0.5f), y + h), ccp(x + w * 0.6f, y)}, col3(color));
            // a lighter face on the left side of each peak
            poly(node, {ccp(x - w * 0.6f, y), ccp(x + w * 0.1f * (noise(i, seed + 2) - 0.5f), y + h), ccp(x, y)}, col3(color, 0.07f));
            x += w * 0.8f;
            i++;
        }
        world->addChild(node, z);
    }

    // a bank of puffy clouds across the whole width
    void cloudRow(CCNode* world, float W, float y, float size, ccColor3B top, ccColor3B under, int seed, int z, bool animate) {
        auto node = CCDrawNode::create();
        float x = -60.f;
        int i = 0;
        while (x < W + 120.f) {
            float rx = size * (0.9f + 0.7f * noise(i, seed));
            float ry = rx * 0.34f;
            blob(node, ccp(x, y - ry * 0.35f), rx, ry, col3(under), 20);
            blob(node, ccp(x, y + ry * 0.2f), rx * 0.92f, ry * 0.9f, col3(top), 20);
            blob(node, ccp(x - rx * 0.25f, y + ry * 0.75f), rx * 0.5f, ry * 0.8f, col3(top, 0.05f), 16);
            x += rx * 1.05f;
            i++;
        }
        world->addChild(node, z);
        if (animate) {
            node->runAction(CCRepeatForever::create(CCSequence::create(
                CCEaseSineInOut::create(CCMoveBy::create(9.f + static_cast<float>(seed % 5), ccp(16.f, 0.f))),
                CCEaseSineInOut::create(CCMoveBy::create(9.f + static_cast<float>(seed % 5), ccp(-16.f, 0.f))), nullptr)));
        }
    }
}

void themeart::climbSky(CCNode* world, float W, float Hc, float baseY, float peakY, bool animate) {
    float span = std::max(1.f, peakY - baseY);
    auto pAt = [&](float y) { return std::clamp((y - baseY) / span, 0.f, 1.f); };

    // the sky: a plain gradient, bright at the foot of the mountain and deeper blue towards the summit
    int bands = 40;
    for (int i = 0; i < bands; i++) {
        float y0 = Hc * static_cast<float>(i) / static_cast<float>(bands);
        float y1 = Hc * static_cast<float>(i + 1) / static_cast<float>(bands);
        auto low = skyColor(pAt(y0)), high = skyColor(pAt(y1));
        auto g = CCLayerGradient::create(ccc4(high.r, high.g, high.b, 255), ccc4(low.r, low.g, low.b, 255));
        g->setContentSize({W, y1 - y0 + 1.f});
        g->setPosition({0.f, y0});
        world->addChild(g, -30);
    }

    // a sea of clouds under the floating island
    float seaTop = std::max(40.f, baseY - 80.f);
    if (auto fill = CCLayerColor::create(ccc4(226, 238, 252, 255), W, seaTop)) {
        world->addChild(fill, -22);
    }
    cloudRow(world, W, seaTop - 10.f, 44.f, {244, 250, 255}, {196, 216, 244}, 901, -21, animate);
    cloudRow(world, W, std::max(20.f, seaTop - 50.f), 52.f, {255, 255, 255}, {206, 224, 248}, 911, -20, animate);
}
