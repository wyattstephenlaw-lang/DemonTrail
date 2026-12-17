#pragma once
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

// Little drawing helpers shared by the trail map and the main trail page.
//
// Everything is drawn from filled polygons (each one convex). Round dots and round line ends
// come out as squares in this game, so CCDrawNode's dot and segment drawing is never used.
namespace draw {

using Pts = std::vector<cocos2d::CCPoint>;

inline cocos2d::ccColor4F col(int r, int g, int b, int a = 255) {
    return cocos2d::ccColor4F{r / 255.f, g / 255.f, b / 255.f, a / 255.f};
}

inline cocos2d::ccColor4F col3(cocos2d::ccColor3B c, float lighten = 0.f, float alpha = 1.f) {
    auto up = [&](GLubyte v) { return std::clamp(v / 255.f + lighten, 0.f, 1.f); };
    return cocos2d::ccColor4F{up(c.r), up(c.g), up(c.b), alpha};
}

inline void poly(cocos2d::CCDrawNode* node, Pts pts, cocos2d::ccColor4F color) {
    // two identical neighbouring points make the game draw a stray spike, so drop repeats
    Pts clean;
    for (auto const& q : pts) {
        if (!clean.empty() && std::abs(clean.back().x - q.x) < 0.01f && std::abs(clean.back().y - q.y) < 0.01f) continue;
        clean.push_back(q);
    }
    while (clean.size() > 1 && std::abs(clean.back().x - clean.front().x) < 0.01f && std::abs(clean.back().y - clean.front().y) < 0.01f) clean.pop_back();
    pts = std::move(clean);
    if (pts.size() < 3) return;
    node->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), color, 0.f, cocos2d::ccColor4F{0.f, 0.f, 0.f, 0.f});
}

inline void blob(cocos2d::CCDrawNode* node, cocos2d::CCPoint c, float rx, float ry, cocos2d::ccColor4F color, int segs = 22) {
    Pts p;
    for (int i = 0; i < segs; i++) {
        float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(segs);
        p.push_back(ccp(c.x + std::cos(a) * rx, c.y + std::sin(a) * ry));
    }
    poly(node, std::move(p), color);
}

inline void disc(cocos2d::CCDrawNode* node, cocos2d::CCPoint c, float r, cocos2d::ccColor4F color, int segs = 22) {
    blob(node, c, r, r, color, segs);
}

inline void seg(cocos2d::CCDrawNode* node, cocos2d::CCPoint a, cocos2d::CCPoint b, float hw, cocos2d::ccColor4F color) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = -dy / len * hw, ny = dx / len * hw;
    poly(node, {ccp(a.x + nx, a.y + ny), ccp(b.x + nx, b.y + ny),
                ccp(b.x - nx, b.y - ny), ccp(a.x - nx, a.y - ny)}, color);
}

// a thick line through several points; the joints are filled so there are no gaps
inline void strokeLine(cocos2d::CCDrawNode* node, Pts const& pts, float hw, cocos2d::ccColor4F color, bool joints = true) {
    for (size_t i = 1; i < pts.size(); i++) seg(node, pts[i - 1], pts[i], hw, color);
    if (joints && hw > 0.9f) {
        for (auto const& p : pts) disc(node, p, hw, color, 10);
    }
}

// the outline of a closed shape
inline void strokeLoop(cocos2d::CCDrawNode* node, Pts pts, float hw, cocos2d::ccColor4F color) {
    if (pts.empty()) return;
    pts.push_back(pts.front());
    strokeLine(node, pts, hw, color, true);
}

inline float noise(int a, int b = 0) {
    float v = std::sin(static_cast<float>(a) * 12.9898f + static_cast<float>(b) * 78.233f) * 43758.5453f;
    return v - std::floor(v);
}

inline cocos2d::ccColor3B mixC(cocos2d::ccColor3B a, cocos2d::ccColor3B b, float t) {
    auto m = [&](GLubyte x, GLubyte y) { return static_cast<GLubyte>(x + (y - x) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// Fills a shape that can be seen in full from `center` (it doesn't have to be convex)
// with one triangle per edge.
inline void fanFill(cocos2d::CCDrawNode* node, cocos2d::CCPoint center, Pts const& ring, cocos2d::ccColor4F color) {
    for (size_t i = 0; i + 1 < ring.size(); i++) poly(node, {center, ring[i], ring[i + 1]}, color);
}

// A see-through colour for the game's drawing nodes, which expect the colour already multiplied by its alpha.
inline cocos2d::ccColor4F soft(int r, int g, int b, int a) {
    float k = a / 255.f;
    return cocos2d::ccColor4F{r / 255.f * k, g / 255.f * k, b / 255.f * k, k};
}

// A rounded rectangle as one convex polygon. Real corners (not stretched pictures), so it looks right at any size.
inline Pts roundRectPts(float x0, float y0, float x1, float y1, float r, int segs = 6) {
    r = std::max(0.5f, std::min(r, std::min(x1 - x0, y1 - y0) / 2.f - 0.05f));
    Pts p;
    struct Corner { float cx, cy, a0; };
    Corner cs[4] = {{x1 - r, y0 + r, -90.f}, {x1 - r, y1 - r, 0.f}, {x0 + r, y1 - r, 90.f}, {x0 + r, y0 + r, 180.f}};
    for (auto const& c : cs) {
        for (int i = 0; i <= segs; i++) {
            float a = (c.a0 + 90.f * static_cast<float>(i) / static_cast<float>(segs)) * 0.017453293f;
            p.push_back(ccp(c.cx + std::cos(a) * r, c.cy + std::sin(a) * r));
        }
    }
    return p;
}

inline void roundRect(cocos2d::CCDrawNode* node, float x0, float y0, float x1, float y1, float r, cocos2d::ccColor4F color) {
    poly(node, roundRectPts(x0, y0, x1, y1, r), color);
}

// the tree colours (the trail map's theme sets them): the three layers of leaves, and the trunk
inline cocos2d::ccColor4F g_pineA = col(32, 128, 64), g_pineB = col(48, 158, 76), g_pineC = col(78, 188, 92), g_trunk = col(96, 64, 40);

// which kind of plant grows on the map: 0 pine, 1 cactus, 2 palm, 3 lollipop, 4 crystal, 5 burnt tree
inline int g_plant = 0;

inline void pineTree(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    poly(node, {ccp(x - 1.3f * s, y), ccp(x + 1.3f * s, y), ccp(x + 1.3f * s, y + 5.f * s), ccp(x - 1.3f * s, y + 5.f * s)}, g_trunk);
    struct Layer { float half, base, height; cocos2d::ccColor4F color; };
    Layer const layers[] = {
        {9.f, 3.f, 12.f, g_pineA},
        {7.2f, 9.f, 12.f, g_pineB},
        {5.2f, 15.f, 11.f, g_pineC},
    };
    for (auto const& t : layers) {
        Pts tri = {ccp(x - t.half * s, y + t.base * s), ccp(x + t.half * s, y + t.base * s), ccp(x, y + (t.base + t.height) * s)};
        poly(node, tri, t.color);
        if (outline) strokeLoop(node, tri, 0.6f, col(0, 0, 0, 230));
    }
}

inline void cactus(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    auto box = [&](float x0, float y0, float x1, float y1, cocos2d::ccColor4F c) {
        Pts r = {ccp(x + x0 * s, y + y0 * s), ccp(x + x1 * s, y + y0 * s), ccp(x + x1 * s, y + y1 * s), ccp(x + x0 * s, y + y1 * s)};
        if (outline) poly(node, {ccp(r[0].x - 0.8f, r[0].y - 0.8f), ccp(r[1].x + 0.8f, r[1].y - 0.8f), ccp(r[2].x + 0.8f, r[2].y + 0.8f), ccp(r[3].x - 0.8f, r[3].y + 0.8f)}, col(0, 0, 0, 230));
        poly(node, r, c);
    };
    // arms first, so the body overlaps them
    box(-8.f, 7.f, -2.f, 10.f, g_pineB);
    box(-8.f, 7.f, -5.f, 16.f, g_pineB);
    box(2.f, 10.f, 8.f, 13.f, g_pineB);
    box(5.f, 10.f, 8.f, 19.f, g_pineB);
    box(-3.f, 0.f, 3.f, 24.f, g_pineA);
    box(0.5f, 0.f, 3.f, 24.f, g_pineB);
    disc(node, ccp(x, y + 24.f * s), 3.f * s, g_pineA, 10);
    box(-0.4f, 8.f, 0.4f, 9.f, g_pineC);
    box(-0.4f, 15.f, 0.4f, 16.f, g_pineC);
}

inline void palm(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    // a leaning trunk in three pieces
    Pts spine = {ccp(x, y), ccp(x + 2.f * s, y + 8.f * s), ccp(x + 3.f * s, y + 16.f * s), ccp(x + 2.f * s, y + 24.f * s)};
    if (outline) strokeLine(node, spine, 2.3f * s, col(0, 0, 0, 230), false);
    strokeLine(node, spine, 1.5f * s, g_trunk, false);
    cocos2d::CCPoint top = spine.back();
    // fronds: a fan of leaves
    float const ang[] = {-2.7f, -2.0f, -1.2f, 0.f, 1.2f, 2.0f, 2.7f};
    for (int i = 0; i < 7; i++) {
        float a = ang[i];
        float len = (i == 3) ? 9.f : 15.f;
        float dx = std::sin(a) * len * s, dy = std::cos(a) * len * s * 0.55f;
        cocos2d::CCPoint tip = ccp(top.x + dx, top.y + dy - (std::abs(a) > 1.f ? 7.f * s : 0.f));
        cocos2d::CCPoint mid = ccp(top.x + dx * 0.5f, top.y + dy * 0.5f + 5.f * s);
        Pts leaf = {top, mid, tip, ccp(top.x + dx * 0.5f, top.y + dy * 0.5f - 1.f * s)};
        if (outline) strokeLoop(node, leaf, 0.5f, col(0, 0, 0, 200));
        poly(node, leaf, (i % 2 == 0) ? g_pineB : g_pineC);
    }
    disc(node, ccp(top.x - 1.5f * s, top.y - 1.5f * s), 1.5f * s, g_trunk, 8);
    disc(node, ccp(top.x + 1.5f * s, top.y - 1.5f * s), 1.5f * s, g_trunk, 8);
}

inline void lollipop(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    Pts stick = {ccp(x - 1.1f * s, y), ccp(x + 1.1f * s, y), ccp(x + 1.1f * s, y + 14.f * s), ccp(x - 1.1f * s, y + 14.f * s)};
    if (outline) strokeLoop(node, stick, 0.5f, col(0, 0, 0, 200));
    poly(node, stick, g_trunk);
    auto c = ccp(x, y + 19.f * s);
    if (outline) disc(node, c, 8.6f * s, col(0, 0, 0, 230), 20);
    disc(node, c, 7.6f * s, g_pineA, 20);
    disc(node, c, 5.6f * s, g_pineC, 18);
    disc(node, c, 3.6f * s, g_pineB, 14);
    disc(node, c, 1.6f * s, g_pineC, 10);
}

inline void crystal(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    struct Shard { float dx, w, h; cocos2d::ccColor4F c; };
    Shard const shards[] = {{-6.f, 3.2f, 13.f, g_pineA}, {6.f, 3.f, 11.f, g_pineB}, {0.f, 4.2f, 22.f, g_pineC}};
    for (auto const& sh : shards) {
        Pts p = {ccp(x + (sh.dx - sh.w) * s, y), ccp(x + (sh.dx - sh.w) * s, y + sh.h * 0.6f * s), ccp(x + sh.dx * s, y + sh.h * s),
                 ccp(x + (sh.dx + sh.w) * s, y + sh.h * 0.6f * s), ccp(x + (sh.dx + sh.w) * s, y)};
        poly(node, p, sh.c);
        poly(node, {ccp(x + sh.dx * s, y), ccp(x + (sh.dx + sh.w) * s, y), ccp(x + (sh.dx + sh.w) * s, y + sh.h * 0.6f * s), ccp(x + sh.dx * s, y + sh.h * s)},
             col(255, 255, 255, 55));
        if (outline) strokeLoop(node, p, 0.6f, col(0, 0, 0, 220));
    }
}

inline void burnt(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    auto dark = g_pineA;
    Pts trunk = {ccp(x, y), ccp(x + 1.f * s, y + 8.f * s), ccp(x - 1.f * s, y + 16.f * s), ccp(x, y + 22.f * s)};
    if (outline) strokeLine(node, trunk, 2.2f * s, col(0, 0, 0, 230), false);
    strokeLine(node, trunk, 1.4f * s, dark, false);
    Pts b1 = {ccp(x + 1.f * s, y + 8.f * s), ccp(x + 7.f * s, y + 14.f * s), ccp(x + 9.f * s, y + 19.f * s)};
    Pts b2 = {ccp(x - 1.f * s, y + 14.f * s), ccp(x - 7.f * s, y + 19.f * s), ccp(x - 8.f * s, y + 25.f * s)};
    for (auto const& b : {b1, b2}) {
        if (outline) strokeLine(node, b, 1.6f * s, col(0, 0, 0, 230), false);
        strokeLine(node, b, 0.9f * s, g_pineB, false);
    }
    disc(node, ccp(x, y + 22.f * s), 1.2f * s, g_pineC, 8); // a glowing ember on the tip
}

inline void pine(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
    switch (g_plant) {
        case 1: cactus(node, x, y, s * 0.8f, outline); break;
        case 2: palm(node, x, y, s * 0.95f, outline); break;
        case 3: lollipop(node, x, y, s * 0.9f, outline); break;
        case 4: crystal(node, x, y, s * 0.85f, outline); break;
        case 5: burnt(node, x, y, s * 0.9f, outline); break;
        default: pineTree(node, x, y, s, outline); break;
    }
}

}
