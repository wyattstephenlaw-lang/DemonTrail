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
            {0.00f, {156, 214, 250}}, {0.20f, {110, 178, 238}}, {0.34f, {232, 196, 178}}, {0.48f, {250, 152, 132}},
            {0.60f, {198, 102, 152}}, {0.72f, {98, 66, 142}}, {0.86f, {34, 34, 96}}, {1.00f, {10, 14, 46}},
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

    // the sky: gradient bands, sunny at the foot of the mountain and night at the summit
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

    // the sun hangs low on the right, where the sky turns to sunset
    scenery::sun(world, ccp(W * 0.8f, baseY + span * 0.36f), 1.15f, -29);

    // stars come out as the sky darkens
    int stars = static_cast<int>(span / 7.f);
    for (int i = 0; i < stars; i++) {
        float p = 0.5f + 0.5f * noise(i, 301);
        float y = baseY + span * p + (Hc - peakY) * noise(i, 306) * (p > 0.97f ? 1.f : 0.f);
        float fade = std::clamp((p - 0.5f) / 0.3f, 0.f, 1.f);
        auto star = glow(world, ccp(W * noise(i, 302), y), 0.04f + 0.08f * noise(i, 303), {225, 235, 255}, static_cast<GLubyte>(60 + 170 * fade), -28);
        if (star && animate) {
            float t = 0.8f + noise(i, 304) * 1.4f;
            star->runAction(CCRepeatForever::create(CCSequence::create(
                CCDelayTime::create(noise(i, 305) * 2.f), CCFadeTo::create(t, 50), CCFadeTo::create(t, static_cast<GLubyte>(60 + 170 * fade)), nullptr)));
        }
    }
    // stars above the summit too
    for (int i = 0; i < 24; i++) {
        glow(world, ccp(W * noise(i, 311), peakY + (Hc - peakY) * noise(i, 312)), 0.05f + 0.08f * noise(i, 313), {225, 235, 255}, 210, -28);
    }

    // a moon near the top, with a glow
    float moonY = baseY + span * 0.88f;
    glow(world, ccp(W * 0.2f, moonY), 3.2f, {170, 190, 255}, 110, -28);
    auto moon = CCDrawNode::create();
    disc(moon, ccp(W * 0.2f, moonY), 17.f, col(244, 244, 226), 28);
    disc(moon, ccp(W * 0.2f + 7.f, moonY + 4.f), 15.f, col3(skyColor(0.88f)), 28);
    world->addChild(moon, -27);

    // an aurora across the dark part of the sky
    ribbon(world, W, baseY + span * 0.84f, 110.f, {90, 255, 170}, 1, animate);
    ribbon(world, W, baseY + span * 0.93f, 90.f, {160, 110, 255}, 2, animate);
    for (int i = 0; i < 3; i++) {
        shootingStar(world, ccp(W * (0.55f + 0.4f * noise(i, 440)), baseY + span * (0.7f + 0.25f * noise(i, 441))),
                     4.f + 5.f * static_cast<float>(i) + 3.f * noise(i, 442), animate);
    }

    // far away: hazy mountain ranges on the horizon, and a mist over them
    float horizon = baseY - 30.f;
    range(world, W, horizon, 150.f, {176, 196, 232}, 811, -25);
    range(world, W, horizon, 105.f, {150, 172, 218}, 821, -24);
    if (auto mist = CCLayerGradient::create(ccc4(255, 255, 255, 0), ccc4(255, 255, 255, 150))) {
        mist->setContentSize({W, 110.f});
        mist->setPosition({0.f, horizon - 30.f});
        world->addChild(mist, -23);
    }

    // a sea of clouds under the floating island
    float seaTop = std::max(40.f, baseY - 80.f);
    if (auto fill = CCLayerColor::create(ccc4(226, 238, 252, 255), W, seaTop)) {
        world->addChild(fill, -22);
    }
    cloudRow(world, W, seaTop - 10.f, 44.f, {244, 250, 255}, {196, 216, 244}, 901, -21, animate);
    cloudRow(world, W, seaTop - 50.f, 52.f, {255, 255, 255}, {206, 224, 248}, 911, -20, animate);
    cloudRow(world, W, std::max(20.f, seaTop - 90.f), 60.f, {255, 255, 255}, {214, 230, 250}, 921, -19, animate);
}
