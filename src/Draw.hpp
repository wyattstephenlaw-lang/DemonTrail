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

// the tree colours (the trail map's theme sets them): the three layers of leaves, and the trunk
inline cocos2d::ccColor4F g_pineA = col(32, 128, 64), g_pineB = col(48, 158, 76), g_pineC = col(78, 188, 92), g_trunk = col(96, 64, 40);

inline void pine(cocos2d::CCDrawNode* node, float x, float y, float s, bool outline) {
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

}
