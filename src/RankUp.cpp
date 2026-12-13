#include "RankUp.hpp"
#include "Draw.hpp"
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
        bool m_welcome = false;
        bool m_first = true;
        float m_medalY = 38.f;

        void playSound(char const* file) {
            if (Mod::get()->getSettingValue<bool>("sounds")) FMODAudioEngine::sharedEngine()->playEffect(file);
        }

        CCNode* makeMedal() {
            auto node = CCNode::create();
            auto d = CCDrawNode::create();
            CCPoint c{0.f, 0.f};
            // a starburst behind the disc: more points for higher ranks
            int spikes = 6 + m_rank / 2;
            for (int i = 0; i < spikes; i++) {
                float a0 = 6.2831853f * (static_cast<float>(i) - 0.28f) / static_cast<float>(spikes);
                float a1 = 6.2831853f * static_cast<float>(i) / static_cast<float>(spikes);
                float a2 = 6.2831853f * (static_cast<float>(i) + 0.28f) / static_cast<float>(spikes);
                draw::poly(d, {ccp(std::cos(a0) * 34.f, std::sin(a0) * 34.f), ccp(std::cos(a1) * 50.f, std::sin(a1) * 50.f),
                               ccp(std::cos(a2) * 34.f, std::sin(a2) * 34.f)}, draw::col3(m_tint, -0.1f));
            }
            draw::disc(d, c, 40.f, draw::col(0, 0, 0, 100), 44);
            draw::disc(d, c, 38.f, draw::col(0, 0, 0), 44);
            draw::disc(d, c, 35.f, draw::col3(m_tint, -0.25f), 44);
            draw::disc(d, c, 32.f, draw::col3(m_tint), 44);
            draw::disc(d, c, 25.f, draw::col3(m_tint, 0.18f), 44);
            draw::disc(d, c, 23.5f, draw::col3(m_tint, -0.04f), 44);
            draw::blob(d, ccp(-9.f, 15.f), 11.f, 4.5f, draw::col(255, 255, 255, 110), 16);
            node->addChild(d);
            auto number = CCLabelBMFont::create(std::to_string(m_rank + 1).c_str(), "bigFont.fnt");
            number->setScale(0.95f);
            node->addChild(number, 1);
            return node;
        }

        void confetti() {
            ccColor3B palette[6] = {m_tint, {255, 255, 255}, {255, 220, 70}, {255, 110, 150}, {90, 230, 255}, {150, 255, 110}};
            for (int i = 0; i < 70; i++) {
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
            for (int i = 0; i < 3; i++) {
                if (auto ring = glowSprite("fx_ring.png"_spr, i == 0 ? ccColor3B{255, 255, 255} : m_tint, 230, 0.15f)) {
                    ring->setPosition({0.f, m_medalY});
                    m_stage->addChild(ring, 20);
                    ring->runAction(CCSequence::create(CCDelayTime::create(0.12f * static_cast<float>(i)),
                        CCSpawn::create(CCEaseOut::create(CCScaleTo::create(0.9f, 4.2f), 2.f), CCFadeOut::create(0.9f), nullptr),
                        CCRemoveSelf::create(), nullptr));
                }
            }
            if (auto flash = glowSprite("fx_glow.png"_spr, {255, 255, 255}, 255, 3.f)) {
                flash->setPosition({0.f, m_medalY});
                m_stage->addChild(flash, 25);
                flash->runAction(CCSequence::create(CCFadeOut::create(0.45f), CCRemoveSelf::create(), nullptr));
            }
            // a little screen shake
            m_stage->runAction(CCSequence::create(
                CCMoveBy::create(0.03f, {6.f, 4.f}), CCMoveBy::create(0.05f, {-12.f, -8.f}), CCMoveBy::create(0.05f, {10.f, 6.f}),
                CCMoveBy::create(0.05f, {-8.f, -4.f}), CCMoveBy::create(0.05f, {4.f, 2.f}), CCMoveBy::create(0.04f, {0.f, 0.f}), nullptr));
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
                for (auto child : CCArrayExt<CCNode*>(kids)) {
                    auto letter = typeinfo_cast<CCSprite*>(child);
                    if (!letter) continue;
                    letter->setOpacity(0);
                    letter->setScale(2.2f);
                    float t = delay + 0.09f * static_cast<float>(i++);
                    letter->runAction(CCSequence::create(CCDelayTime::create(t),
                        CCSpawn::create(CCFadeIn::create(0.06f), CCEaseBackOut::create(CCScaleTo::create(0.16f, 1.f)), nullptr), nullptr));
                }
                float total = delay + 0.09f * static_cast<float>(i) + 0.2f;
                this->runAction(CCSequence::create(CCDelayTime::create(total), CCCallFunc::create(this, callfunc_selector(RankUpPopup::onNameDone)), nullptr));
            }
        }

        bool init(int rank, std::string levelName, bool welcome) {
            if (!Popup::init(380.f, 280.f)) return false;
            m_rank = rank;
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
            beams->runAction(CCSequence::create(CCDelayTime::create(0.15f), CCEaseOut::create(CCScaleTo::create(0.5f, 1.f), 2.f), nullptr));
            beams->runAction(CCRepeatForever::create(CCRotateBy::create(18.f, 360.f)));
            m_stage->addChild(beams, 1);

            // a soft glow that breathes
            if (auto glow = glowSprite("fx_glow.png"_spr, m_tint, 170, 0.f)) {
                glow->setPosition({0.f, m_medalY});
                m_stage->addChild(glow, 2);
                glow->runAction(CCRepeatForever::create(CCSequence::create(CCScaleTo::create(1.3f, 4.3f), CCScaleTo::create(1.3f, 3.6f), nullptr)));
            }

            // the heading
            auto heading = CCLabelBMFont::create(welcome ? "YOUR TIER" : "TIER UP!", "bigFont.fnt");
            heading->setScale(0.f);
            heading->setPosition({0.f, 112.f});
            heading->setColor({255, 236, 140});
            m_stage->addChild(heading, 10);
            heading->runAction(CCSequence::create(CCDelayTime::create(0.5f), CCEaseBackOut::create(CCScaleTo::create(0.3f, 0.85f)), nullptr));

            // the medal falls in from above, big, and lands with a bang
            m_medal = this->makeMedal();
            m_medal->setPosition({0.f, m_medalY});
            m_medal->setScale(5.f);
            m_medal->setVisible(false);
            m_stage->addChild(m_medal, 8);
            m_medal->runAction(CCSequence::create(
                CCDelayTime::create(0.3f), CCShow::create(),
                CCEaseIn::create(CCScaleTo::create(0.28f, 1.f), 2.5f),
                CCCallFunc::create(this, callfunc_selector(RankUpPopup::onSlam)),
                CCScaleTo::create(0.08f, 1.12f), CCScaleTo::create(0.1f, 1.f), nullptr));

            // a gentle bob
            m_medal->runAction(CCRepeatForever::create(CCSequence::create(CCMoveBy::create(1.1f, {0.f, 4.f}), CCMoveBy::create(1.1f, {0.f, -4.f}), nullptr)));

            auto cont = ui::pillButton("Continue", {110.f, 28.f}, {110, 220, 50}, this, menu_selector(RankUpPopup::onClose), 0.6f);
            cont->setVisible(false);
            cont->runAction(CCSequence::create(CCDelayTime::create(1.7f), CCShow::create(), nullptr));
            m_buttonMenu->addChildAtPosition(cont, Anchor::Center, ccp(0, -112));
            return true;
        }

        void onSlam() {
            this->playSound("explode_11.ogg");
            this->shockwave();
            this->confetti();
            this->revealName(0.3f);
        }

        void onNameDone() {
            this->playSound("achievement_01.ogg");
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
        static RankUpPopup* create(int rank, std::string levelName, bool welcome) {
            auto ret = new RankUpPopup();
            if (ret->init(rank, std::move(levelName), welcome)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

}

void rankup::show(int rank, std::string const& levelName, bool welcome) {
    if (auto popup = RankUpPopup::create(rank, levelName, welcome)) popup->show();
}
