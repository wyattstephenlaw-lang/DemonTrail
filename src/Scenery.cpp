#include "Scenery.hpp"
#include "Draw.hpp"

using namespace geode::prelude;
using namespace draw;

namespace {
    scenery::Theme g_theme;
    bool g_themeSet = false;

    ccColor3B C(int r, int g, int b) {
        return ccColor3B{static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b)};
    }

    scenery::Theme makeTheme(std::string const& name) {
        scenery::Theme t;
        // Mountain (the default)
        t.sky[0] = C(206, 236, 252); t.sky[1] = C(158, 214, 247); t.sky[2] = C(104, 176, 240); t.sky[3] = C(76, 138, 226); t.sky[4] = C(84, 108, 208);
        t.sunCore = C(255, 246, 176); t.sunRim = C(255, 232, 130); t.sunGlow = C(255, 244, 190);
        t.litA = C(96, 126, 196); t.litB = C(120, 150, 214); t.litC = C(158, 184, 232);
        t.shA = C(56, 70, 136); t.shB = C(72, 90, 156); t.shC = C(106, 124, 192);
        t.snowLit = C(252, 253, 255); t.snowShade = C(196, 214, 246);
        t.grass = C(106, 200, 76); t.grassHi = C(138, 218, 96); t.lipLit = C(92, 184, 66); t.lipShade = C(78, 164, 58); t.lipHi = C(120, 208, 84);
        t.islandLit = C(144, 130, 152); t.islandShade = C(92, 84, 114); t.soilLit = C(160, 114, 74); t.soilShade = C(118, 82, 54);
        t.pineA = C(32, 128, 64); t.pineB = C(48, 158, 76); t.pineC = C(78, 188, 92); t.trunk = C(96, 64, 40);
        t.cloudWhite = C(255, 255, 255); t.cloudShade = C(206, 224, 246); t.cloudHaze = C(196, 224, 248);
        t.sparkle = C(255, 240, 150);

        if (name == "Volcano") {
            t.sky[0] = C(255, 170, 90); t.sky[1] = C(214, 96, 60); t.sky[2] = C(120, 44, 52); t.sky[3] = C(62, 28, 48); t.sky[4] = C(36, 20, 40);
            t.sunCore = C(255, 150, 70); t.sunRim = C(255, 110, 50); t.sunGlow = C(255, 100, 50);
            t.litA = C(110, 70, 70); t.litB = C(140, 86, 80); t.litC = C(178, 104, 84);
            t.shA = C(54, 34, 44); t.shB = C(70, 42, 52); t.shC = C(96, 56, 60);
            t.snowLit = C(255, 176, 60); t.snowShade = C(214, 92, 30);
            t.grass = C(86, 72, 66); t.grassHi = C(110, 92, 80); t.lipLit = C(74, 60, 56); t.lipShade = C(60, 48, 48); t.lipHi = C(96, 80, 70);
            t.islandLit = C(118, 86, 90); t.islandShade = C(70, 52, 66); t.soilLit = C(120, 80, 60); t.soilShade = C(84, 56, 46);
            t.pineA = C(46, 38, 40); t.pineB = C(66, 52, 50); t.pineC = C(92, 70, 62); t.trunk = C(60, 40, 34);
            t.cloudWhite = C(130, 104, 112); t.cloudShade = C(92, 72, 88); t.cloudHaze = C(170, 110, 100);
            t.sparkle = C(255, 150, 60);
        } else if (name == "Desert") {
            t.sky[0] = C(255, 240, 200); t.sky[1] = C(255, 222, 150); t.sky[2] = C(250, 190, 110); t.sky[3] = C(236, 150, 90); t.sky[4] = C(210, 120, 90);
            t.sunCore = C(255, 240, 170); t.sunRim = C(255, 214, 100); t.sunGlow = C(255, 230, 150);
            t.litA = C(214, 160, 104); t.litB = C(232, 180, 116); t.litC = C(246, 204, 140);
            t.shA = C(150, 98, 70); t.shB = C(174, 116, 80); t.shC = C(204, 146, 100);
            t.snowLit = C(255, 240, 200); t.snowShade = C(230, 196, 150);
            t.grass = C(234, 200, 128); t.grassHi = C(246, 218, 150); t.lipLit = C(214, 176, 108); t.lipShade = C(190, 150, 92); t.lipHi = C(236, 200, 130);
            t.islandLit = C(190, 134, 96); t.islandShade = C(140, 96, 76); t.soilLit = C(176, 120, 80); t.soilShade = C(134, 90, 62);
            t.pineA = C(50, 120, 70); t.pineB = C(72, 150, 86); t.pineC = C(100, 176, 104); t.trunk = C(150, 110, 70);
            t.cloudWhite = C(255, 246, 230); t.cloudShade = C(240, 214, 186); t.cloudHaze = C(250, 220, 190);
            t.sparkle = C(255, 220, 120);
        } else if (name == "Night") {
            t.sky[0] = C(60, 70, 140); t.sky[1] = C(36, 44, 108); t.sky[2] = C(24, 28, 80); t.sky[3] = C(14, 16, 56); t.sky[4] = C(8, 8, 34);
            t.sunCore = C(236, 240, 255); t.sunRim = C(214, 224, 248); t.sunGlow = C(170, 190, 255);
            t.moon = true; t.stars = true;
            t.litA = C(60, 76, 140); t.litB = C(78, 96, 164); t.litC = C(120, 140, 200);
            t.shA = C(28, 36, 84); t.shB = C(36, 46, 100); t.shC = C(58, 70, 130);
            t.snowLit = C(214, 228, 255); t.snowShade = C(150, 170, 220);
            t.grass = C(48, 110, 96); t.grassHi = C(66, 136, 112); t.lipLit = C(40, 96, 84); t.lipShade = C(32, 80, 74); t.lipHi = C(56, 120, 100);
            t.islandLit = C(70, 76, 128); t.islandShade = C(40, 44, 86); t.soilLit = C(84, 66, 86); t.soilShade = C(56, 44, 66);
            t.pineA = C(20, 70, 70); t.pineB = C(30, 90, 86); t.pineC = C(44, 112, 104); t.trunk = C(60, 44, 52);
            t.cloudWhite = C(96, 108, 178); t.cloudShade = C(64, 72, 136); t.cloudHaze = C(52, 62, 124);
            t.sparkle = C(190, 230, 255);
        } else if (name == "Ocean") {
            t.sky[0] = C(214, 246, 252); t.sky[1] = C(150, 226, 244); t.sky[2] = C(96, 200, 236); t.sky[3] = C(60, 164, 226); t.sky[4] = C(40, 126, 206);
            t.sea = true;
            t.litA = C(70, 150, 170); t.litB = C(96, 180, 192); t.litC = C(150, 214, 214);
            t.shA = C(36, 90, 124); t.shB = C(48, 110, 144); t.shC = C(76, 146, 170);
            t.snowLit = C(250, 255, 255); t.snowShade = C(190, 230, 240);
            t.grass = C(240, 222, 160); t.grassHi = C(250, 236, 182); t.lipLit = C(222, 200, 136); t.lipShade = C(196, 176, 116); t.lipHi = C(244, 228, 168);
            t.islandLit = C(120, 150, 164); t.islandShade = C(70, 100, 126); t.soilLit = C(176, 150, 110); t.soilShade = C(130, 110, 84);
            t.pineA = C(30, 140, 100); t.pineB = C(44, 170, 116); t.pineC = C(80, 200, 130); t.trunk = C(150, 110, 70);
            t.sparkle = C(200, 255, 250);
        } else if (name == "Candy") {
            t.sky[0] = C(255, 226, 240); t.sky[1] = C(250, 190, 226); t.sky[2] = C(226, 160, 236); t.sky[3] = C(180, 130, 236); t.sky[4] = C(140, 120, 230);
            t.sunCore = C(255, 236, 246); t.sunRim = C(255, 210, 236); t.sunGlow = C(255, 190, 230);
            t.litA = C(240, 170, 206); t.litB = C(250, 190, 220); t.litC = C(255, 214, 236);
            t.shA = C(176, 110, 170); t.shB = C(196, 128, 190); t.shC = C(220, 156, 210);
            t.snowLit = C(255, 250, 250); t.snowShade = C(255, 214, 232);
            t.grass = C(150, 230, 190); t.grassHi = C(176, 246, 208); t.lipLit = C(124, 214, 170); t.lipShade = C(104, 190, 150); t.lipHi = C(170, 240, 200);
            t.islandLit = C(214, 150, 190); t.islandShade = C(160, 106, 150); t.soilLit = C(150, 96, 80); t.soilShade = C(116, 72, 60);
            t.pineA = C(230, 110, 170); t.pineB = C(246, 140, 190); t.pineC = C(255, 176, 214); t.trunk = C(150, 100, 100);
            t.cloudWhite = C(255, 240, 250); t.cloudShade = C(244, 206, 236); t.cloudHaze = C(236, 200, 244);
            t.sparkle = C(255, 210, 240);
        } else if (name == "Snow") {
            t.sky[0] = C(240, 248, 255); t.sky[1] = C(206, 228, 248); t.sky[2] = C(160, 196, 238); t.sky[3] = C(124, 160, 222); t.sky[4] = C(96, 124, 204);
            t.sunCore = C(255, 255, 240); t.sunRim = C(236, 244, 255); t.sunGlow = C(230, 240, 255);
            t.litA = C(150, 176, 214); t.litB = C(182, 204, 232); t.litC = C(220, 234, 250);
            t.shA = C(100, 122, 176); t.shB = C(124, 148, 198); t.shC = C(168, 188, 226);
            t.snowLit = C(255, 255, 255); t.snowShade = C(214, 228, 250);
            t.grass = C(238, 246, 255); t.grassHi = C(252, 254, 255); t.lipLit = C(214, 230, 248); t.lipShade = C(184, 206, 234); t.lipHi = C(244, 250, 255);
            t.islandLit = C(150, 164, 196); t.islandShade = C(102, 114, 158); t.soilLit = C(150, 130, 128); t.soilShade = C(108, 92, 100);
            t.pineA = C(30, 96, 82); t.pineB = C(44, 120, 98); t.pineC = C(220, 236, 248); t.trunk = C(84, 64, 56);
            t.sparkle = C(235, 248, 255);
        } else if (name == "Jungle") {
            t.sky[0] = C(222, 246, 196); t.sky[1] = C(170, 226, 150); t.sky[2] = C(104, 196, 126); t.sky[3] = C(56, 156, 112); t.sky[4] = C(30, 112, 96);
            t.sunCore = C(255, 250, 170); t.sunRim = C(255, 236, 110); t.sunGlow = C(240, 255, 170);
            t.litA = C(66, 140, 84); t.litB = C(92, 168, 98); t.litC = C(140, 202, 118);
            t.shA = C(30, 84, 66); t.shB = C(40, 104, 76); t.shC = C(70, 140, 92);
            t.snowLit = C(250, 236, 120); t.snowShade = C(214, 188, 70);
            t.grass = C(70, 176, 70); t.grassHi = C(104, 206, 84); t.lipLit = C(54, 154, 60); t.lipShade = C(40, 130, 54); t.lipHi = C(90, 192, 76);
            t.islandLit = C(124, 112, 90); t.islandShade = C(80, 70, 62); t.soilLit = C(140, 96, 60); t.soilShade = C(100, 66, 44);
            t.pineA = C(20, 100, 56); t.pineB = C(32, 134, 66); t.pineC = C(60, 170, 80); t.trunk = C(100, 66, 40);
            t.cloudWhite = C(246, 255, 240); t.cloudShade = C(200, 232, 196); t.cloudHaze = C(190, 232, 190);
            t.sparkle = C(220, 255, 140);
        } else if (name == "Space") {
            t.sky[0] = C(70, 40, 120); t.sky[1] = C(44, 24, 96); t.sky[2] = C(26, 14, 70); t.sky[3] = C(14, 8, 46); t.sky[4] = C(6, 4, 26);
            t.sunCore = C(255, 190, 120); t.sunRim = C(255, 150, 100); t.sunGlow = C(255, 120, 150);
            t.stars = true;
            t.litA = C(96, 80, 156); t.litB = C(122, 102, 182); t.litC = C(170, 150, 220);
            t.shA = C(48, 38, 100); t.shB = C(62, 48, 120); t.shC = C(94, 78, 154);
            t.snowLit = C(150, 255, 240); t.snowShade = C(90, 190, 220);
            t.grass = C(110, 90, 190); t.grassHi = C(140, 118, 220); t.lipLit = C(94, 76, 168); t.lipShade = C(76, 60, 144); t.lipHi = C(128, 108, 206);
            t.islandLit = C(104, 96, 140); t.islandShade = C(62, 56, 100); t.soilLit = C(96, 70, 110); t.soilShade = C(64, 46, 82);
            t.pineA = C(40, 130, 130); t.pineB = C(56, 160, 156); t.pineC = C(110, 214, 196); t.trunk = C(80, 56, 90);
            t.cloudWhite = C(150, 110, 200); t.cloudShade = C(104, 72, 160); t.cloudHaze = C(84, 56, 150);
            t.sparkle = C(255, 200, 250);
        } else if (name == "Autumn") {
            t.sky[0] = C(255, 238, 206); t.sky[1] = C(252, 214, 170); t.sky[2] = C(236, 182, 150); t.sky[3] = C(206, 150, 150); t.sky[4] = C(160, 120, 156);
            t.sunCore = C(255, 236, 170); t.sunRim = C(255, 200, 110); t.sunGlow = C(255, 214, 150);
            t.litA = C(176, 112, 90); t.litB = C(200, 134, 100); t.litC = C(228, 168, 120);
            t.shA = C(110, 66, 72); t.shB = C(134, 80, 80); t.shC = C(168, 106, 96);
            t.snowLit = C(255, 246, 226); t.snowShade = C(236, 206, 178);
            t.grass = C(196, 170, 70); t.grassHi = C(222, 196, 90); t.lipLit = C(178, 142, 56); t.lipShade = C(150, 114, 46); t.lipHi = C(208, 176, 80);
            t.islandLit = C(150, 120, 112); t.islandShade = C(100, 76, 82); t.soilLit = C(150, 100, 64); t.soilShade = C(110, 70, 48);
            t.pineA = C(190, 80, 36); t.pineB = C(222, 116, 40); t.pineC = C(244, 162, 60); t.trunk = C(96, 62, 40);
            t.cloudWhite = C(255, 244, 232); t.cloudShade = C(240, 208, 196); t.cloudHaze = C(240, 206, 190);
            t.sparkle = C(255, 200, 100);
        }
        return t;
    }

    ccColor3B skyAt(float t) {
        auto const& th = g_theme;
        struct Stop { float at; ccColor3B c; };
        Stop const stops[] = {
            {0.00f, th.sky[0]}, {0.22f, th.sky[1]}, {0.55f, th.sky[2]}, {0.82f, th.sky[3]}, {1.00f, th.sky[4]},
        };
        t = std::clamp(t, 0.f, 1.f);
        for (size_t i = 1; i < std::size(stops); i++) {
            if (t <= stops[i].at) {
                float k = (t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at);
                return mixC(stops[i - 1].c, stops[i].c, k);
            }
        }
        return stops[std::size(stops) - 1].c;
    }

    float arcY(float baseY, float ry, float u) {
        return baseY - ry * std::sqrt(std::max(0.f, 1.f - u * u));
    }
}

void scenery::applyTheme(std::string const& name) {
    g_theme = makeTheme(name);
    g_themeSet = true;
    draw::g_pineA = col3(g_theme.pineA);
    draw::g_pineB = col3(g_theme.pineB);
    draw::g_pineC = col3(g_theme.pineC);
    draw::g_trunk = col3(g_theme.trunk);
}

scenery::Theme const& scenery::theme() {
    if (!g_themeSet) scenery::applyTheme("Mountain");
    return g_theme;
}

ccColor3B scenery::rockColor(float f, bool lit) {
    auto const& t = scenery::theme();
    f = std::clamp(f, 0.f, 1.f);
    if (lit) {
        return f < 0.55f ? mixC(t.litA, t.litB, f / 0.55f) : mixC(t.litB, t.litC, (f - 0.55f) / 0.45f);
    }
    return f < 0.55f ? mixC(t.shA, t.shB, f / 0.55f) : mixC(t.shB, t.shC, (f - 0.55f) / 0.45f);
}

void scenery::sky(CCNode* parent, float width, float height, int z) {
    scenery::theme();
    int bands = 5;
    for (int i = 0; i < bands; i++) {
        float t0 = static_cast<float>(i) / static_cast<float>(bands);
        float t1 = static_cast<float>(i + 1) / static_cast<float>(bands);
        auto low = skyAt(t0), high = skyAt(t1);
        auto g = CCLayerGradient::create(ccc4(high.r, high.g, high.b, 255), ccc4(low.r, low.g, low.b, 255));
        g->setContentSize({width, (t1 - t0) * height + 1.f});
        g->setPosition({0.f, t0 * height});
        parent->addChild(g, z);
    }
}

void scenery::sun(CCNode* parent, CCPoint at, float scale, int z) {
    if (auto glow = CCSprite::create("fx_glow.png"_spr)) {
        glow->setPosition(at);
        glow->setScale(3.4f * scale);
        glow->setColor(scenery::theme().sunGlow);
        glow->setOpacity(120);
        glow->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
        parent->addChild(glow, z);
        glow->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(3.f, 3.8f * scale)),
            CCEaseSineInOut::create(CCScaleTo::create(3.f, 3.1f * scale)), nullptr)));
    }
    auto disk = CCDrawNode::create();
    auto const& th = scenery::theme();
    disc(disk, at, 21.f * scale, col3(th.sunRim), 32);
    disc(disk, at, 17.f * scale, col3(th.sunCore), 32);
    if (th.moon) {
        // craters
        disc(disk, {at.x - 6.f * scale, at.y + 4.f * scale}, 4.f * scale, col(190, 200, 232, 200), 14);
        disc(disk, {at.x + 6.f * scale, at.y - 5.f * scale}, 3.f * scale, col(190, 200, 232, 200), 12);
        disc(disk, {at.x + 4.f * scale, at.y + 8.f * scale}, 2.f * scale, col(190, 200, 232, 200), 10);
    } else {
        disc(disk, {at.x - 5.f * scale, at.y + 5.f * scale}, 6.f * scale, col(255, 252, 226, 200), 16);
    }
    parent->addChild(disk, z + 1);
}

CCNode* scenery::cloud(float scale, float haze) {
    auto node = CCDrawNode::create();
    auto const& th = scenery::theme();
    auto white = mixC(th.cloudWhite, th.cloudHaze, haze);
    auto shade = mixC(th.cloudShade, mixC(th.cloudShade, th.cloudHaze, 0.5f), haze);
    struct Puff { float x, y, r; };
    static Puff const puffs[] = {
        {-36.f, -2.f, 14.f}, {-16.f, 7.f, 20.f}, {8.f, 11.f, 24.f}, {34.f, 4.f, 18.f}, {52.f, -3.f, 12.f},
    };
    // a soft shadow underneath, then the white body, then a small highlight on top
    for (auto const& p : puffs) disc(node, {p.x * scale, (p.y - 4.f) * scale}, p.r * scale, col3(shade), 20);
    poly(node, {ccp(-40.f * scale, -16.f * scale), ccp(54.f * scale, -16.f * scale), ccp(54.f * scale, -2.f * scale), ccp(-40.f * scale, -2.f * scale)}, col3(shade));
    for (auto const& p : puffs) disc(node, {p.x * scale, p.y * scale}, p.r * scale, col3(white), 20);
    poly(node, {ccp(-38.f * scale, -12.f * scale), ccp(54.f * scale, -12.f * scale), ccp(54.f * scale, 0.f), ccp(-38.f * scale, 0.f)}, col3(white));
    blob(node, {2.f * scale, 17.f * scale}, 9.f * scale, 4.f * scale, col(255, 255, 255, 160), 14);
    return node;
}

CCNode* scenery::islet(float scale, int seed, bool bob) {
    auto holder = CCNode::create();
    auto art = CCDrawNode::create();
    holder->addChild(art);

    float rx = 44.f * scale, ry = 11.f * scale, depth = (30.f + 20.f * noise(seed, 1)) * scale;
    int N = 10;
    Pts top, low;
    for (int i = 0; i <= N; i++) {
        float u = -1.f + 2.f * static_cast<float>(i) / static_cast<float>(N);
        float y = arcY(0.f, ry, u);
        top.push_back(ccp(u * rx, y));
        float taper = 1.f - std::pow(std::abs(u), 1.4f);
        float jag = (i % 2 == 0) ? 1.f : 0.55f;
        low.push_back(ccp(u * rx, y - depth * taper * jag * (0.85f + 0.3f * noise(seed, i))));
    }
    for (int i = 0; i < N; i++) {
        bool lit = i < N / 2;
        auto const& th = scenery::theme();
        auto c = lit ? col3(th.islandLit, -0.03f) : col3(th.islandShade);
        poly(art, {top[i], top[i + 1], low[i + 1]}, c);
        poly(art, {top[i], low[i + 1], low[i]}, (i % 2) ? col3(scenery::theme().islandLit, -0.08f) : c);
    }
    strokeLine(art, low, 1.2f * std::max(0.7f, scale), col(0, 0, 0), true);
    // soil, then grass
    Pts soil;
    for (int i = 0; i <= N; i++) {
        float u = -1.f + 2.f * static_cast<float>(i) / static_cast<float>(N);
        soil.push_back(ccp(u * rx, arcY(0.f, ry, u) - 4.f * scale * std::sqrt(std::max(0.f, 1.f - u * u))));
    }
    for (int i = 0; i < N; i++) poly(art, {top[i], top[i + 1], soil[i + 1], soil[i]}, i < N / 2 ? col3(scenery::theme().soilLit) : col3(scenery::theme().soilShade));
    blob(art, {0.f, 0.f}, rx, ry, col3(scenery::theme().grass), 26);
    blob(art, {0.f, 1.5f * scale}, rx * 0.8f, ry * 0.6f, col3(scenery::theme().grassHi), 22);
    Pts rim;
    for (int i = 0; i < 26; i++) {
        float a = 6.2831853f * static_cast<float>(i) / 26.f;
        rim.push_back(ccp(std::cos(a) * rx, std::sin(a) * ry));
    }
    strokeLoop(art, rim, 1.2f * std::max(0.7f, scale), col(0, 0, 0));
    // a tree or two
    int trees = 1 + static_cast<int>(noise(seed, 7) * 2.f);
    for (int t = 0; t < trees; t++) {
        float x = (t == 0 ? -0.25f : 0.35f) * rx + (noise(seed, 8 + t) - 0.5f) * 8.f * scale;
        pine(art, x, 1.f * scale, 0.55f * scale, true);
    }
    if (bob) {
        float d = 4.f + 5.f * noise(seed, 3);
        float t = 2.4f + 1.6f * noise(seed, 4);
        holder->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCMoveBy::create(t, ccp(0.f, d))),
            CCEaseSineInOut::create(CCMoveBy::create(t, ccp(0.f, -d))), nullptr)));
    }
    return holder;
}

void scenery::sidePeak(CCDrawNode* node, CCPoint apex, float halfBase, float baseY, float snow) {
    CCPoint l = ccp(apex.x - halfBase, baseY), r = ccp(apex.x + halfBase, baseY), m = ccp(apex.x, baseY);
    float h = apex.y - baseY;
    float f = 0.25f;
    poly(node, {l, apex, m}, col3(rockColor(f, true)));
    poly(node, {m, apex, r}, col3(rockColor(f, false)));
    // snow near the top
    float sy = apex.y - h * snow;
    float sl = apex.x - halfBase * (1.f - (sy - baseY) / h);
    float sr = apex.x + halfBase * (1.f - (sy - baseY) / h);
    poly(node, {ccp(sl, sy), apex, ccp(apex.x, sy - h * 0.05f)}, col3(scenery::theme().snowLit));
    poly(node, {ccp(apex.x, sy - h * 0.05f), apex, ccp(sr, sy)}, col3(scenery::theme().snowShade));
    strokeLoop(node, {l, apex, r}, 1.4f, col(0, 0, 0));
}

scenery::Island scenery::island(CCNode* parent, float cx, float baseY, float rx, float ry, float depth, int zBack, int zFront) {
    Island out;
    out.back = CCDrawNode::create();
    out.front = CCDrawNode::create();
    parent->addChild(out.back, zBack);
    parent->addChild(out.front, zFront);
    auto art = out.back;

    int N = 18;
    std::vector<float> us;
    Pts arc, bottom, soilLow;
    for (int i = 0; i <= N; i++) {
        float u = -1.f + 2.f * static_cast<float>(i) / static_cast<float>(N);
        us.push_back(u);
        float y = arcY(baseY, ry, u);
        arc.push_back(ccp(cx + u * rx, y));
        float taper = 1.f - std::pow(std::abs(u), 1.35f);
        float jag = (i % 2 == 0) ? 1.f : 0.5f;
        bottom.push_back(ccp(cx + u * rx * 0.98f, y - depth * taper * jag * (0.86f + 0.28f * noise(i, 77))));
        float sd = 15.f * std::sqrt(std::max(0.f, 1.f - u * u)) + 3.f;
        soilLow.push_back(ccp(cx + u * rx, y - sd));
    }

    // a few small chunks of rock hanging below
    for (int k = 0; k < 4; k++) {
        float x = cx + (noise(k, 91) - 0.5f) * rx * 0.9f;
        float y = baseY - depth * (1.05f + 0.35f * noise(k, 92));
        float s = 4.f + 6.f * noise(k, 93);
        Pts chunk = {ccp(x - s, y + s * 0.6f), ccp(x, y - s * 0.9f), ccp(x + s, y + s * 0.5f), ccp(x + s * 0.3f, y + s * 1.2f)};
        poly(art, chunk, col(100, 92, 118));
        poly(art, {chunk[1], chunk[2], chunk[3]}, col(70, 64, 88));
        strokeLoop(art, chunk, 1.0f, col(0, 0, 0));
    }

    // the rock
    for (int i = 0; i < N; i++) {
        bool lit = i < N / 2;
        float shade = (i % 2 == 0) ? 0.f : -0.05f;
        auto rock = lit ? scenery::theme().islandLit : scenery::theme().islandShade;
        poly(art, {arc[i], arc[i + 1], bottom[i + 1]}, col3(rock, shade));
        poly(art, {arc[i], bottom[i + 1], bottom[i]}, col3(rock, shade + 0.05f));
        if (i % 2 == 1) {
            // a crack running down from the soil
            strokeLine(art, {ccp(arc[i].x, arc[i].y - 16.f), ccp((arc[i].x + bottom[i].x) / 2.f, (arc[i].y + bottom[i].y) / 2.f)},
                0.6f, col(0, 0, 0, 90), false);
        }
    }
    {
        Pts edge = bottom;
        strokeLine(art, edge, 1.6f, col(0, 0, 0), true);
    }
    // the soil band
    for (int i = 0; i < N; i++) {
        bool lit = i < N / 2;
        poly(art, {arc[i], arc[i + 1], soilLow[i + 1], soilLow[i]}, lit ? col3(scenery::theme().soilLit) : col3(scenery::theme().soilShade));
    }
    strokeLine(art, soilLow, 0.7f, col(60, 36, 20, 150), false);

    // the grass top
    blob(art, {cx, baseY}, rx, ry, col3(scenery::theme().grass), 40);
    blob(art, {cx, baseY + ry * 0.12f}, rx * 0.86f, ry * 0.72f, col3(scenery::theme().grassHi), 36);
    Pts rim;
    for (int i = 0; i < 40; i++) {
        float a = 6.2831853f * static_cast<float>(i) / 40.f;
        rim.push_back(ccp(cx + std::cos(a) * rx, baseY + std::sin(a) * ry));
    }
    strokeLoop(art, rim, 1.8f, col(0, 0, 0));

    // flowers on the grass
    for (int k = 0; k < 14; k++) {
        float u = (noise(k, 61) - 0.5f) * 1.7f;
        float v = (noise(k, 62) - 0.5f) * 1.4f;
        ccColor4F c = (k % 3 == 0) ? col(255, 248, 250) : ((k % 3 == 1) ? col(255, 214, 90) : col(255, 150, 170));
        disc(art, ccp(cx + u * rx, baseY + v * ry * 0.8f), 1.5f, c, 8);
    }

    // the front lip of the grass, which hides the mountain's foot
    auto lip = out.front;
    float bump = 7.f;
    Pts lipTop;
    for (int i = 0; i <= N; i++) {
        float u = us[i];
        lipTop.push_back(ccp(cx + u * rx, baseY + bump * (1.f - u * u)));
    }
    for (int i = 0; i < N; i++) {
        poly(lip, {lipTop[i], lipTop[i + 1], arc[i + 1], arc[i]}, (i < N / 2) ? col3(scenery::theme().lipLit) : col3(scenery::theme().lipShade));
    }
    // a lighter strip along the top of the lip
    Pts lipHi;
    for (int i = 0; i <= N; i++) lipHi.push_back(ccp(lipTop[i].x, lipTop[i].y - 4.f * std::sqrt(std::max(0.f, 1.f - us[i] * us[i]))));
    for (int i = 0; i < N; i++) poly(lip, {lipTop[i], lipTop[i + 1], lipHi[i + 1], lipHi[i]}, col3(scenery::theme().lipHi));
    strokeLine(lip, lipTop, 1.5f, col(0, 0, 0), true);
    strokeLine(lip, arc, 1.8f, col(0, 0, 0), true);
    return out;
}
