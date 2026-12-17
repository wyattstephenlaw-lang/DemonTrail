#include "RankUp.hpp"
#include "Draw.hpp"
#include "Medal.hpp"
#include "Timer.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <cmath>

using namespace geode::prelude;

namespace {

    CCSprite* glowSprite(char const* file, ccColor3B color, GLubyte opacity, float scale) {
        auto spr = CCSprite::create(file);
        if (!spr) return nullptr;
        spr->setColor(color);
        spr->setOpacity(opacity);
        spr->setScale(scale);
        spr->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
        return spr;
    }

    class RankUpPopup : public Popup {
    protected:
        int m_rank = 0;
        ccColor3B m_tint{255, 255, 255};
        CCNode* m_stage = nullptr;      // everything that shakes
        CCNode* m_medal = nullptr;
        CCNode* m_nameHolder = nullptr;
        std::string m_level;
        std::string m_number;
        bool m_welcome = false;
        bool m_first = true;
        float m_medalY = 38.f;
        CCNode* m_cont = nullptr;
        CCNode* m_heading = nullptr;
        CCNode* m_glow = nullptr;
        bool m_embers = false;

        void playSound(char const* file) {
            if (Mod::get()->getSettingValue<bool>("sounds")) FMODAudioEngine::sharedEngine()->playEffect(file);
        }

        CCNode* makeMedal() {
            auto node = CCNode::create();
            auto d = CCDrawNode::create();
            medal::paint(d, ccp(0.f, 0.f), m_tint, 38.f, m_rank);
            node->addChild(d);
            auto number = CCLabelBMFont::create(m_number.c_str(), "bigFont.fnt");
            float w = std::max(1.f, number->getContentSize().width);
            number->setScale(std::min(0.9f, 52.f / w));
            node->addChild(number, 1);
            return node;
        }

        // the whole scene jolts: `amp` pixels at first, dying away over `steps` jolts, ending exactly where it began
        void shake(float amp, int steps, float stepTime = 0.035f) {
            CCFiniteTimeAction* seq = nullptr;
            float accX = 0.f, accY = 0.f;
            for (int i = 0; i < steps; i++) {
                float fade = 1.f - static_cast<float>(i) / static_cast<float>(steps);
                float dx = (CCRANDOM_0_1() - 0.5f) * 2.f * amp * fade;
                float dy = (CCRANDOM_0_1() - 0.5f) * 2.f * amp * fade;
                accX += dx;
                accY += dy;
                auto step = CCMoveBy::create(stepTime, {dx, dy});
                seq = seq ? static_cast<CCFiniteTimeAction*>(CCSequence::createWithTwoActions(seq, step)) : step;
            }
            if (!seq) return;
            seq = CCSequence::createWithTwoActions(seq, CCMoveBy::create(stepTime, {-accX, -accY}));
            m_stage->runAction(seq);
        }

        // a flash over the whole screen
        void screenFlash(GLubyte strength, float time) {
            auto win = CCDirector::get()->getWinSize();
            auto layer = CCLayerColor::create(ccc4(255, 255, 255, strength), win.width, win.height);
            layer->setZOrder(100);
            this->addChild(layer);
            layer->runAction(CCSequence::create(CCFadeOut::create(time), CCRemoveSelf::create(), nullptr));
        }

        // sparks rushing in from every side towards the medal while it is still up in the air
        void chargeUp() {
            for (int i = 0; i < 46; i++) {
                float a = CCRANDOM_0_1() * 6.2831853f;
                float r = 150.f + CCRANDOM_0_1() * 90.f;
                auto spark = glowSprite("fx_sparkle.png"_spr, i % 3 == 0 ? ccColor3B{255, 255, 255} : m_tint, 0, 0.3f + CCRANDOM_0_1() * 0.25f);
                if (!spark) continue;
                spark->setPosition({std::cos(a) * r, m_medalY + std::sin(a) * r * 0.75f});
                m_stage->addChild(spark, 6);
                float delay = CCRANDOM_0_1() * 0.55f;
                spark->runAction(CCSequence::create(CCDelayTime::create(delay),
                    CCSpawn::create(CCEaseIn::create(CCMoveTo::create(0.7f, {0.f, m_medalY}), 2.2f),
                        CCSequence::create(CCFadeIn::create(0.15f), CCDelayTime::create(0.3f), CCFadeOut::create(0.25f), nullptr), nullptr),
                    CCRemoveSelf::create(), nullptr));
            }
            // a glow that swells where the medal is about to land
            if (auto swell = glowSprite("fx_glow.png"_spr, m_tint, 0, 0.3f)) {
                swell->setPosition({0.f, m_medalY});
                m_stage->addChild(swell, 3);
                swell->runAction(CCSequence::create(
                    CCSpawn::create(CCEaseIn::create(CCScaleTo::create(1.2f, 3.2f), 2.f), CCFadeTo::create(1.2f, 230), nullptr),
                    CCFadeOut::create(0.1f), CCRemoveSelf::create(), nullptr));
            }
            // a low rumble that grows
            this->shake(1.2f, 8, 0.05f);
            Ref<RankUpPopup> self = this;
            timer::after(0.4f, [self]() { if (self->getParent()) self->shake(2.2f, 10, 0.04f); });
            timer::after(0.8f, [self]() { if (self->getParent()) self->shake(3.4f, 10, 0.04f); });
        }

        // glowing embers keep drifting up around the medal until you press Continue
        void ember() {
            if (!this->getParent()) return;
            for (int i = 0; i < 2; i++) {
                auto spark = glowSprite("fx_sparkle.png"_spr, i == 0 ? m_tint : ccColor3B{255, 235, 150}, 0, 0.18f + CCRANDOM_0_1() * 0.15f);
                if (!spark) continue;
                float x = (CCRANDOM_0_1() - 0.5f) * 340.f;
                spark->setPosition({x, -130.f});
                m_stage->addChild(spark, 4);
                float rise = 170.f + CCRANDOM_0_1() * 120.f;
                float life = 1.8f + CCRANDOM_0_1() * 1.2f;
                spark->runAction(CCSpawn::create(
                    CCMoveBy::create(life, {(CCRANDOM_0_1() - 0.5f) * 50.f, rise}),
                    CCSequence::create(CCFadeTo::create(0.3f, 220), CCDelayTime::create(life - 0.9f), CCFadeOut::create(0.6f), nullptr), nullptr));
                spark->runAction(CCSequence::create(CCDelayTime::create(life), CCRemoveSelf::create(), nullptr));
            }
            Ref<RankUpPopup> self = this;
            timer::after(0.1f, [self]() { self->ember(); });
        }

        void confetti() {
            ccColor3B palette[6] = {m_tint, {255, 255, 255}, {255, 220, 70}, {255, 110, 150}, {90, 230, 255}, {150, 255, 110}};
            for (int i = 0; i < 130; i++) {
                auto piece = CCLayerColor::create(ccc4(palette[i % 6].r, palette[i % 6].g, palette[i % 6].b, 255), 5.f + CCRANDOM_0_1() * 4.f, 3.f + CCRANDOM_0_1() * 3.f);
                piece->ignoreAnchorPointForPosition(false);
                piece->setAnchorPoint({0.5f, 0.5f});
                piece->setPosition({0.f, m_medalY});
                piece->setRotation(CCRANDOM_0_1() * 360.f);
                m_stage->addChild(piece, 30);
                float angle = CCRANDOM_0_1() * 6.2831853f;
                float speed = 70.f + CCRANDOM_0_1() * 130.f;
                float dx = std::cos(angle) * speed, dy = std::sin(angle) * speed * 0.8f + 30.f;
                float life = 1.3f + CCRANDOM_0_1() * 0.8f;
                piece->runAction(CCSpawn::create(
                    CCEaseOut::create(CCMoveBy::create(life, {dx, dy}), 2.f),
                    CCRotateBy::create(life, (CCRANDOM_0_1() - 0.5f) * 900.f),
                    CCSequence::create(CCDelayTime::create(life * 0.55f), CCFadeOut::create(life * 0.45f), CCRemoveSelf::create(), nullptr),
                    nullptr));
                // gravity: a second, slower pull down
                piece->runAction(CCSequence::create(CCDelayTime::create(life * 0.4f), CCMoveBy::create(life * 0.6f, {0.f, -60.f}), nullptr));
            }
        }

        void shockwave() {
            for (int i = 0; i < 5; i++) {
                if (auto ring = glowSprite("fx_ring.png"_spr, i % 2 == 0 ? ccColor3B{255, 255, 255} : m_tint, 240, 0.15f)) {
                    ring->setPosition({0.f, m_medalY});
                    m_stage->addChild(ring, 20);
                    ring->runAction(CCSequence::create(CCDelayTime::create(0.1f * static_cast<float>(i)),
                        CCSpawn::create(CCEaseOut::create(CCScaleTo::create(1.1f, 6.5f), 2.f), CCFadeOut::create(1.1f), nullptr),
                        CCRemoveSelf::create(), nullptr));
                }
            }
            if (auto flash = glowSprite("fx_glow.png"_spr, {255, 255, 255}, 255, 3.f)) {
                flash->setPosition({0.f, m_medalY});
                m_stage->addChild(flash, 25);
                flash->runAction(CCSequence::create(CCFadeOut::create(0.5f), CCRemoveSelf::create(), nullptr));
            }
            // a pillar of light shooting up and down, and a streak across
            if (auto pillar = glowSprite("fx_glow.png"_spr, m_tint, 255, 1.f)) {
                pillar->setPosition({0.f, m_medalY});
                pillar->setScaleX(0.7f);
                pillar->setScaleY(0.5f);
                m_stage->addChild(pillar, 22);
                pillar->runAction(CCSequence::create(
                    CCSpawn::create(CCEaseOut::create(CCScaleTo::create(0.9f, 0.25f, 14.f), 2.f), CCFadeOut::create(0.9f), nullptr),
                    CCRemoveSelf::create(), nullptr));
            }
            if (auto streak = glowSprite("fx_glow.png"_spr, {255, 255, 255}, 255, 1.f)) {
                streak->setPosition({0.f, m_medalY});
                streak->setScaleX(1.f);
                streak->setScaleY(0.4f);
                m_stage->addChild(streak, 23);
                streak->runAction(CCSequence::create(
                    CCSpawn::create(CCEaseOut::create(CCScaleTo::create(0.8f, 16.f, 0.12f), 2.f), CCFadeOut::create(0.8f), nullptr),
                    CCRemoveSelf::create(), nullptr));
            }
            this->screenFlash(235, 0.7f);
            this->shake(15.f, 14);
        }

        void revealName(float delay) {
            auto name = CCLabelBMFont::create(ui::rankName(m_rank).c_str(), "bigFont.fnt");
            float w = std::max(1.f, name->getContentSize().width);
            float scale = std::min(1.0f, 270.f / w);
            name->setScale(scale);
            name->setColor(m_tint);
            name->setPosition({0.f, -34.f});
            m_stage->addChild(name, 12);
            if (auto kids = name->getChildren()) {
                int i = 0;
                auto size = name->getContentSize();
                for (auto child : CCArrayExt<CCNode*>(kids)) {
                    auto letter = typeinfo_cast<CCSprite*>(child);
                    if (!letter) continue;
                    letter->setOpacity(0);
                    letter->setScale(3.4f);
                    float t = delay + 0.12f * static_cast<float>(i);
                    letter->runAction(CCSequence::create(CCDelayTime::create(t),
                        CCSpawn::create(CCFadeIn::create(0.05f), CCEaseIn::create(CCScaleTo::create(0.14f, 1.f), 2.f), nullptr), nullptr));
                    // every letter lands with a pop of sparks and a small jolt
                    CCPoint at = ccp(name->getPositionX() + (letter->getPositionX() - size.width / 2.f) * scale,
                                     name->getPositionY() + (letter->getPositionY() - size.height / 2.f) * scale);
                    Ref<RankUpPopup> self = this;
                    timer::after(t + 0.14f, [self, at]() {
                        if (!self->getParent()) return;
                        self->playSound("counter003.ogg");
                        self->shake(3.5f, 4, 0.025f);
                        for (int k = 0; k < 7; k++) {
                            auto spark = glowSprite("fx_sparkle.png"_spr, k % 2 ? ccColor3B{255, 255, 255} : self->m_tint, 255, 0.22f);
                            if (!spark) continue;
                            spark->setPosition(at);
                            self->m_stage->addChild(spark, 14);
                            float ang = 6.2831853f * static_cast<float>(k) / 7.f + CCRANDOM_0_1();
                            float sp = 22.f + CCRANDOM_0_1() * 22.f;
                            spark->runAction(CCSpawn::create(CCEaseOut::create(CCMoveBy::create(0.5f, {std::cos(ang) * sp, std::sin(ang) * sp}), 2.f),
                                CCFadeOut::create(0.5f), nullptr));
                            spark->runAction(CCSequence::create(CCDelayTime::create(0.5f), CCRemoveSelf::create(), nullptr));
                        }
                    });
                    i++;
                }
                float total = delay + 0.12f * static_cast<float>(i) + 0.3f;
                this->runAction(CCSequence::create(CCDelayTime::create(total), CCCallFunc::create(this, callfunc_selector(RankUpPopup::onNameDone)), nullptr));
            }
        }

        bool init(int rank, std::string levelName, bool welcome, double level) {
            if (!Popup::init(380.f, 280.f)) return false;
            m_rank = rank;
            m_number = level > 0.0 ? ui::tierNumber(level) : std::to_string(rank + 1);
            m_level = std::move(levelName);
            m_welcome = welcome;
            m_tint = ui::rankColorFor(rank);
            m_noElasticity = true;
            if (m_bgSprite) m_bgSprite->setVisible(false);
            if (m_closeBtn) m_closeBtn->setVisible(false);

            m_stage = CCNode::create();
            m_mainLayer->addChildAtPosition(m_stage, Anchor::Center);

            // light beams turning behind the medal
            auto beams = CCNode::create();
            beams->setPosition({0.f, m_medalY});
            auto bd = CCDrawNode::create();
            int rays = 14;
            for (int i = 0; i < rays; i++) {
                float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(rays);
                float a1 = a0 + 6.2831853f / static_cast<float>(rays) * 0.5f;
                draw::poly(bd, {ccp(0.f, 0.f), ccp(std::cos(a0) * 260.f, std::sin(a0) * 260.f), ccp(std::cos(a1) * 260.f, std::sin(a1) * 260.f)},
                           draw::col3(m_tint, 0.25f, 0.2f));
            }
            beams->addChild(bd);
            beams->setScale(0.f);
            beams->runAction(CCSequence::create(CCDelayTime::create(1.45f), CCEaseOut::create(CCScaleTo::create(0.7f, 1.35f), 2.f), nullptr));
            beams->runAction(CCRepeatForever::create(CCRotateBy::create(11.f, 360.f)));
            m_stage->addChild(beams, 1);

            // a soft glow that breathes
            if (auto glow = glowSprite("fx_glow.png"_spr, m_tint, 170, 0.f)) {
                glow->setPosition({0.f, m_medalY});
                m_stage->addChild(glow, 2);
                m_glow = glow;
            }

            // the heading
            auto heading = CCLabelBMFont::create(welcome ? "YOUR TIER" : "TIER UP!", "bigFont.fnt");
            heading->setScale(0.f);
            heading->setPosition({0.f, 112.f});
            heading->setColor({255, 236, 140});
            m_stage->addChild(heading, 10);
            m_heading = heading;

            this->chargeUp();

            // the medal falls in from above, big, and lands with a bang
            m_medal = this->makeMedal();
            m_medal->setPosition({0.f, m_medalY});
            m_medal->setScale(12.f);
            m_medal->setVisible(false);
            m_stage->addChild(m_medal, 8);
            m_medal->runAction(CCSequence::create(
                CCDelayTime::create(1.3f), CCShow::create(),
                CCEaseIn::create(CCScaleTo::create(0.5f, 1.f), 3.f),
                CCCallFunc::create(this, callfunc_selector(RankUpPopup::onSlam)),
                CCScaleTo::create(0.09f, 1.22f), CCScaleTo::create(0.12f, 1.f), nullptr));

            // a gentle bob
            m_medal->runAction(CCRepeatForever::create(CCSequence::create(CCMoveBy::create(1.1f, {0.f, 4.f}), CCMoveBy::create(1.1f, {0.f, -4.f}), nullptr)));

            auto cont = ui::pillButton("Continue", {150.f, 32.f}, {110, 220, 50}, this, menu_selector(RankUpPopup::onClose), 0.75f);
            cont->setScale(0.f);
            m_cont = cont;
            m_buttonMenu->addChildAtPosition(cont, Anchor::Center, ccp(0, -112));
            return true;
        }

        void onContShown() {
            // a gentle pulse so it's clear what to press
            if (m_cont) m_cont->runAction(CCRepeatForever::create(CCSequence::create(CCScaleTo::create(0.8f, 1.06f), CCScaleTo::create(0.8f, 1.f), nullptr)));
        }

        void onSlam() {
            this->playSound("explode_11.ogg");
            this->shockwave();
            this->confetti();
            this->revealName(0.3f);
            // the heavy hit: a full flash, and fireworks to follow
            if (auto flash = glowSprite("fx_glow.png"_spr, {255, 255, 255}, 255, 9.f)) {
                flash->setPosition({0.f, m_medalY});
                m_stage->addChild(flash, 40);
                flash->runAction(CCSequence::create(CCFadeOut::create(0.6f), CCRemoveSelf::create(), nullptr));
            }
            int bursts = 8 + m_rank / 2;
            for (int i = 0; i < bursts; i++) {
                float dx = (i % 2 == 0 ? -1.f : 1.f) * (60.f + 36.f * static_cast<float>(i / 2));
                float dy = m_medalY + 10.f + 26.f * static_cast<float>((i * 7) % 5);
                Ref<RankUpPopup> self = this;
                timer::after(0.3f + 0.24f * static_cast<float>(i), [self, dx, dy]() {
                    if (self->getParent()) self->firework(ccp(dx, dy));
                });
            }
            // the heading crashes in
            if (m_heading) {
                m_heading->setScale(3.f);
                m_heading->runAction(CCSequence::create(CCDelayTime::create(0.1f), CCEaseIn::create(CCScaleTo::create(0.16f, 0.85f), 2.f),
                    CCScaleTo::create(0.06f, 1.05f), CCScaleTo::create(0.08f, 0.85f), nullptr));
            }
            // the glow behind the medal breathes from now on
            if (m_glow) {
                m_glow->setScale(7.f);
                m_glow->runAction(CCEaseOut::create(CCScaleTo::create(0.5f, 4.4f), 2.f));
                Ref<RankUpPopup> self = this;
                timer::after(0.55f, [self]() {
                    if (self->getParent() && self->m_glow) {
                        self->m_glow->runAction(CCRepeatForever::create(CCSequence::create(CCScaleTo::create(1.2f, 4.6f), CCScaleTo::create(1.2f, 3.8f), nullptr)));
                    }
                });
            }
            // little stars circling the medal
            auto orbit = CCNode::create();
            orbit->setPosition({0.f, m_medalY});
            for (int i = 0; i < 6; i++) {
                if (auto star = glowSprite("fx_sparkle.png"_spr, i % 2 ? ccColor3B{255, 255, 255} : m_tint, 255, 0.5f)) {
                    float a = 6.2831853f * static_cast<float>(i) / 6.f;
                    star->setPosition({std::cos(a) * 66.f, std::sin(a) * 66.f});
                    orbit->addChild(star);
                }
            }
            m_stage->addChild(orbit, 9);
            orbit->runAction(CCRepeatForever::create(CCRotateBy::create(5.f, -360.f)));
            if (!m_embers) {
                m_embers = true;
                this->ember();
            }
        }

        // one firework: a ball of sparks flying outwards, then falling
        void firework(CCPoint at) {
            this->playSound("explode_11.ogg");
            ccColor3B palette[5] = {m_tint, {255, 230, 110}, {255, 255, 255}, {255, 120, 170}, {110, 235, 255}};
            auto main = palette[static_cast<int>(CCRANDOM_0_1() * 4.99f)];
            for (int i = 0; i < 26; i++) {
                if (auto spark = glowSprite("fx_sparkle.png"_spr, i % 3 == 0 ? ccColor3B{255, 255, 255} : main, 255, 0.35f + CCRANDOM_0_1() * 0.2f)) {
                    spark->setPosition(at);
                    m_stage->addChild(spark, 30);
                    float a = 6.2831853f * static_cast<float>(i) / 26.f;
                    float sp = 55.f + CCRANDOM_0_1() * 30.f;
                    spark->runAction(CCSpawn::create(
                        CCEaseOut::create(CCMoveBy::create(0.9f, {std::cos(a) * sp, std::sin(a) * sp}), 2.5f),
                        CCSequence::create(CCDelayTime::create(0.45f), CCFadeOut::create(0.55f), nullptr), nullptr));
                    spark->runAction(CCSequence::create(CCDelayTime::create(0.6f), CCMoveBy::create(0.5f, {0.f, -26.f}), CCRemoveSelf::create(), nullptr));
                }
            }
            if (auto pop = glowSprite("fx_glow.png"_spr, main, 220, 0.2f)) {
                pop->setPosition(at);
                m_stage->addChild(pop, 29);
                pop->runAction(CCSequence::create(CCSpawn::create(CCScaleTo::create(0.35f, 1.8f), CCFadeOut::create(0.35f), nullptr), CCRemoveSelf::create(), nullptr));
            }
        }


        void onNameDone() {
            this->playSound("achievement_01.ogg");
            if (m_cont) {
                m_cont->runAction(CCSequence::create(CCDelayTime::create(0.5f), CCEaseBackOut::create(CCScaleTo::create(0.3f, 1.f)),
                    CCCallFunc::create(this, callfunc_selector(RankUpPopup::onContShown)), nullptr));
            }
            std::string line = m_welcome ? std::string("This is your tier right now. Beat harder levels to climb.")
                : (m_level.empty() ? std::string("") : fmt::format("for beating {}", m_level));
            if (!line.empty()) {
                auto sub = ui::fitLabel(line, "chatFont.fnt", 0.85f, 300.f);
                sub->setPosition({0.f, -64.f});
                sub->setOpacity(0);
                m_stage->addChild(sub, 12);
                sub->runAction(CCFadeIn::create(0.4f));
            }
            std::string next = m_rank + 1 < ui::rankCount()
                ? fmt::format("Next: {} (tier {})", ui::rankName(m_rank + 1), ui::tierText(ui::rankFrom(m_rank + 1)))
                : std::string("You've reached the top tier!");
            auto nextLabel = ui::fitLabel(next, "goldFont.fnt", 0.5f, 300.f);
            nextLabel->setPosition({0.f, -86.f});
            nextLabel->setOpacity(0);
            m_stage->addChild(nextLabel, 12);
            nextLabel->runAction(CCSequence::create(CCDelayTime::create(0.25f), CCFadeIn::create(0.4f), nullptr));
        }

    public:
        static RankUpPopup* create(int rank, std::string levelName, bool welcome, double level) {
            auto ret = new RankUpPopup();
            if (ret->init(rank, std::move(levelName), welcome, level)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

}

void rankup::show(int rank, std::string const& levelName, bool welcome, double level) {
    if (auto popup = RankUpPopup::create(rank, levelName, welcome, level)) popup->show();
}
