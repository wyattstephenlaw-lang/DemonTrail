#include "Medal.hpp"
#include "Draw.hpp"
#include <cmath>

using namespace geode::prelude;

namespace {

    constexpr float kPi = 3.14159265f;

    // the outline of the medal for a rank, as points around (0,0) at radius 1
    draw::Pts outline(int rank, float s) {
        draw::Pts p;
        auto regular = [&](int n, float rot, float inner) {
            // inner < 1 makes a star with `n` points
            int count = inner < 1.f ? n * 2 : n;
            for (int i = 0; i < count; i++) {
                float a = rot + 2.f * kPi * static_cast<float>(i) / static_cast<float>(count);
                float r = (inner < 1.f && i % 2 == 1) ? inner : 1.f;
                p.push_back(ccp(std::cos(a) * r * s, std::sin(a) * r * s));
            }
        };
        float up = kPi / 2.f;
        switch (rank) {
            case 0: regular(28, 0.f, 1.f); break;                 // a plain disc
            case 1: regular(4, up, 1.f); break;                   // diamond
            case 2: regular(5, up, 1.f); break;                   // pentagon
            case 3: regular(6, up, 1.f); break;                   // hexagon
            case 4: regular(8, up + kPi / 8.f, 1.f); break;       // octagon
            case 5: {                                             // shield
                float pts[8][2] = {{-0.86f, 0.80f}, {0.f, 0.98f}, {0.86f, 0.80f}, {0.86f, 0.05f}, {0.55f, -0.52f}, {0.f, -1.f}, {-0.55f, -0.52f}, {-0.86f, 0.05f}};
                for (auto& q : pts) p.push_back(ccp(q[0] * s, q[1] * s));
                break;
            }
            case 6: regular(6, up, 0.70f); break;                 // six-point star
            case 7: regular(8, up, 0.76f); break;                 // eight points
            case 8: regular(10, up, 0.80f); break;                // ten points
            case 9: regular(12, up, 0.82f); break;                // twelve points
            case 10: regular(12, up, 0.74f); break;               // sharper twelve
            case 11: regular(16, up, 0.82f); break;               // sixteen
            default: regular(20, up, 0.84f); break;               // the top: twenty
        }
        return p;
    }

    void fill(CCDrawNode* node, CCPoint at, draw::Pts ring, ccColor4F color) {
        for (auto& q : ring) q = ccp(q.x + at.x, q.y + at.y);
        ring.push_back(ring.front());
        draw::fanFill(node, at, ring, color);
    }

}

void medal::paint(CCDrawNode* node, CCPoint at, ccColor3B tint, float radius, int rank) {
    rank = std::max(0, std::min(rank, 12));
    float R = radius;

    // the higher ranks get a golden star behind the medal, turned half a step
    if (rank >= 9) {
        float back = 1.2f + (rank - 9) * 0.03f;
        // a star turned by half a point
        draw::Pts turned;
        for (auto const& q : outline(rank, R * back)) {
            float a = std::atan2(q.y, q.x) + kPi / 14.f;
            float r = std::sqrt(q.x * q.x + q.y * q.y);
            turned.push_back(ccp(std::cos(a) * r, std::sin(a) * r));
        }
        fill(node, at, turned, draw::col(0, 0, 0));
        draw::Pts inner;
        for (auto const& q : turned) inner.push_back(ccp(q.x * 0.93f, q.y * 0.93f));
        fill(node, at, inner, draw::col(236, 190, 60));
    }

    fill(node, at, outline(rank, R * 1.1f), draw::col(0, 0, 0));                         // black edge
    auto dark = draw::mixC(tint, {0, 0, 0}, 0.45f);
    auto light = draw::mixC(tint, {255, 255, 255}, 0.35f);
    fill(node, at, outline(rank, R * 1.03f), draw::col3(dark));                         // rim
    fill(node, at, outline(rank, R * 0.88f), draw::col3(tint));                         // face
    fill(node, at, outline(rank, R * 0.74f), draw::col3(light, 0.f, 0.55f));            // a lighter inner plate
    // the face of the number
    draw::disc(node, ccp(at.x, at.y), R * 0.56f, draw::col3(dark, 0.f, 0.55f), 24);

    // a shine across the top
    draw::poly(node, {ccp(at.x - R * 0.42f, at.y + R * 0.62f), ccp(at.x + R * 0.18f, at.y + R * 0.62f),
                      ccp(at.x + R * 0.02f, at.y + R * 0.22f), ccp(at.x - R * 0.58f, at.y + R * 0.22f)},
               draw::soft(255, 255, 255, 38));

    // gems on the highest ranks
    if (rank >= 11) {
        for (int i = 0; i < 4; i++) {
            float a = kPi / 4.f + kPi / 2.f * static_cast<float>(i);
            draw::disc(node, ccp(at.x + std::cos(a) * R * 0.8f, at.y + std::sin(a) * R * 0.8f), R * 0.075f, draw::col(255, 255, 255, 230), 10);
        }
    }
}
