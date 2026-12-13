#include "Popups.hpp"
#include "Choose.hpp"
#include "Flows.hpp"
#include "Scan.hpp"
#include "Screens.hpp"
#include "Types.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    // ============================================================ trail length

    class LengthPopup : public Popup {
    protected:
        CCLabelBMFont* m_countLabel = nullptr;
        int m_count = 0; // 0 = automatic
        std::function<void()> m_changed;

        CCLabelBMFont* m_startLabel = nullptr;
        std::vector<double> m_starts;
        size_t m_startAt = 0;

        bool init(std::function<void()> changed) {
            if (!Popup::init(300.f, 250.f)) return false;
            this->setTitle("Custom Trail options");
            m_changed = std::move(changed);
            m_count = flows::savedLength();

            auto cap1 = CCLabelBMFont::create("Number of levels", "goldFont.fnt");
            cap1->setScale(0.45f);
            m_mainLayer->addChildAtPosition(cap1, Anchor::Center, ccp(0, 80));

            m_countLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_countLabel->setScale(0.8f);
            m_mainLayer->addChildAtPosition(m_countLabel, Anchor::Center, ccp(0, 52));

            struct Step { char const* text; int delta; float x; };
            Step steps[4] = {{"-5", -5, -112.f}, {"-1", -1, -62.f}, {"+1", 1, 62.f}, {"+5", 5, 112.f}};
            for (auto const& s : steps) {
                auto btn = ui::pillButton(s.text, {44.f, 24.f}, {150, 150, 150}, this, menu_selector(LengthPopup::onStep), 0.6f);
                btn->setTag(s.delta);
                m_buttonMenu->addChildAtPosition(btn, Anchor::Center, ccp(s.x, 52));
            }
            auto autoBtn = ui::pillButton("Automatic", {120.f, 26.f}, {110, 220, 50}, this, menu_selector(LengthPopup::onAuto), 0.6f);
            m_buttonMenu->addChildAtPosition(autoBtn, Anchor::Center, ccp(0, 20));

            // how hard the first level is
            auto cap2 = CCLabelBMFont::create("Difficulty of the first level", "goldFont.fnt");
            cap2->setScale(0.45f);
            m_mainLayer->addChildAtPosition(cap2, Anchor::Center, ccp(0, -14));

            m_starts.push_back(0.0); // automatic
            for (int stars = 2; stars <= 9; stars++) m_starts.push_back(static_cast<double>(stars));
            for (double tier : {1.0, 3.0, 6.0, 9.0, 12.0, 15.0, 18.0, 22.0, 26.0, 30.0, 35.0}) m_starts.push_back(levelscale::demonRating(tier));
            double saved = flows::savedStart();
            for (size_t i = 0; i < m_starts.size(); i++) if (std::abs(m_starts[i] - saved) < 0.01) m_startAt = i;

            auto leftSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            leftSpr->setScale(0.6f);
            auto lb = CCMenuItemSpriteExtra::create(leftSpr, this, menu_selector(LengthPopup::onStartStep));
            lb->setTag(-1);
            m_buttonMenu->addChildAtPosition(lb, Anchor::Center, ccp(-100, -42));
            auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            rightSpr->setScale(0.6f);
            rightSpr->setFlipX(true);
            auto rb = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(LengthPopup::onStartStep));
            rb->setTag(1);
            m_buttonMenu->addChildAtPosition(rb, Anchor::Center, ccp(100, -42));

            m_startLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_mainLayer->addChildAtPosition(m_startLabel, Anchor::Center, ccp(0, -42));

            auto note = CCLabelBMFont::create("Automatic starts a little below your level.\nThe trail then climbs steadily to the goal.", "chatFont.fnt");
            note->setScale(0.6f);
            m_mainLayer->addChildAtPosition(note, Anchor::Center, ccp(0, -86));
            this->show_();
            return true;
        }

        void show_() {
            m_countLabel->setString(m_count <= 0 ? "Auto" : std::to_string(m_count).c_str());
            double start = m_starts[m_startAt];
            std::string text = start <= 0.0 ? std::string("Automatic") : ui::tierText(start);
            m_startLabel->setString(text.c_str());
            float w = std::max(1.f, m_startLabel->getContentSize().width);
            m_startLabel->setScale(std::min(0.6f, 130.f / w));
        }

    public:
        static LengthPopup* create(std::function<void()> changed) {
            auto ret = new LengthPopup();
            if (ret->init(std::move(changed))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onStep(CCObject* sender) {
            int delta = static_cast<CCNode*>(sender)->getTag();
            if (m_count <= 0) m_count = 10;
            m_count = std::clamp(m_count + delta, 3, 25);
            this->apply();
        }
        void onAuto(CCObject*) {
            m_count = 0;
            this->apply();
        }
        void onStartStep(CCObject* sender) {
            int dir = static_cast<CCNode*>(sender)->getTag();
            size_t n = m_starts.size();
            m_startAt = (m_startAt + n + static_cast<size_t>(dir + static_cast<int>(n))) % n;
            flows::saveStart(m_starts[m_startAt]);
            this->show_();
            if (m_changed) m_changed();
        }
        void apply() {
            flows::saveLength(m_count);
            this->show_();
            if (m_changed) m_changed();
        }
    };

    // ============================================================ Custom Trail

    class CustomPopup : public Popup {
    protected:
        TextInput* m_input = nullptr;
        CCLabelBMFont* m_lengthLabel = nullptr;
        bool m_busy = false;

        bool init() {
            if (!Popup::init(340.f, 240.f)) return false;
            this->setTitle("Custom Trail");

            auto hint = CCLabelBMFont::create("Pick the level you want to train for", "goldFont.fnt");
            hint->setScale(0.55f);
            m_mainLayer->addChildAtPosition(hint, Anchor::Center, ccp(0, 78));

            auto chooseBtn = ui::textButton("Choose Level", 160, this, menu_selector(CustomPopup::onChoose), "GJ_button_01.png", 0.85f, 32.f);
            m_buttonMenu->addChildAtPosition(chooseBtn, Anchor::Center, ccp(0, 46));

            auto orLabel = CCLabelBMFont::create("or type its level ID", "goldFont.fnt");
            orLabel->setScale(0.45f);
            m_mainLayer->addChildAtPosition(orLabel, Anchor::Center, ccp(0, 14));

            m_input = TextInput::create(220.f, "Level ID", "bigFont.fnt");
            m_input->setFilter("0123456789");
            m_input->setMaxCharCount(9);
            m_mainLayer->addChildAtPosition(m_input, Anchor::Center, ccp(0, -12));

            m_lengthLabel = CCLabelBMFont::create("", "chatFont.fnt");
            m_lengthLabel->setScale(0.7f);
            m_lengthLabel->setColor({210, 210, 210});
            m_mainLayer->addChildAtPosition(m_lengthLabel, Anchor::Center, ccp(0, -42));
            this->showLength();

            auto go = ui::textButton("Make Trail", 120, this, menu_selector(CustomPopup::onGo), "GJ_button_01.png", 0.8f, 30.f);
            m_buttonMenu->addChildAtPosition(go, Anchor::Center, ccp(0, -78));

            // a small settings button in the corner, for choosing the number of levels yourself
            CCSprite* gear = CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
            if (!gear) gear = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
            CCMenuItemSpriteExtra* settings = nullptr;
            if (gear) {
                gear->setScale(0.62f);
                settings = CCMenuItemSpriteExtra::create(gear, this, menu_selector(CustomPopup::onSettings));
            } else {
                settings = ui::textButton("Length", 50, this, menu_selector(CustomPopup::onSettings), "GJ_button_04.png", 0.5f, 20.f);
            }
            m_buttonMenu->addChildAtPosition(settings, Anchor::BottomLeft, ccp(24, 24));
            return true;
        }

        void showLength() {
            int n = flows::savedLength();
            m_lengthLabel->setString(n <= 0 ? "Trail length: automatic (change it with the gear)"
                : fmt::format("Trail length: {} levels (change it with the gear)", n).c_str());
        }

    public:
        static CustomPopup* create() {
            auto ret = new CustomPopup();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onSettings(CCObject*) {
            Ref<CustomPopup> self = this;
            if (auto p = LengthPopup::create([self]() { if (self->getParent()) self->showLength(); })) p->show();
        }

        void onChoose(CCObject*) {
            // close this window and open the Choose screen; the level you pick comes back to the Trail page
            this->onClose(nullptr);
            screens::showPicker();
        }

        void onGo(CCObject*) {
            if (m_busy) return;
            m_busy = true;

            Ref<LoadingCircle> circle = ui::busy(this);
            Ref<CustomPopup> self = this;
            flows::customFromText(m_input->getString(), flows::savedLength(), [circle, self](flows::Outcome out) {
                circle->fadeAndRemove();
                self->m_busy = false;
                if (out.ok) {
                    if (self->getParent()) self->onClose(nullptr);
                }
                screens::handle(std::move(out), false);
            });
        }
    };

}

void popups::openCustom(CCNode*) {
    if (auto p = CustomPopup::create()) p->show();
}
