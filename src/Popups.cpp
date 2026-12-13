#include "Popups.hpp"
#include "Flows.hpp"
#include "Scan.hpp"
#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace {
    // ============================================================ Custom Trail

    class CustomPopup : public Popup {
    protected:
        TextInput* m_input = nullptr;
        CCLabelBMFont* m_countLabel = nullptr;
        int m_count = 10;
        bool m_busy = false;

        bool init() {
            if (!Popup::init(340.f, 230.f)) return false;
            this->setTitle("Custom Trail");
            m_count = flows::savedLength();

            auto hint = CCLabelBMFont::create("Pick a demon to train for", "goldFont.fnt");
            hint->setScale(0.55f);
            m_mainLayer->addChildAtPosition(hint, Anchor::Center, ccp(0, 62));

            m_input = TextInput::create(260.f, "Demon name or level ID", "bigFont.fnt");
            m_mainLayer->addChildAtPosition(m_input, Anchor::Center, ccp(0, 34));

            auto lenTitle = CCLabelBMFont::create("Levels in the trail", "goldFont.fnt");
            lenTitle->setScale(0.55f);
            m_mainLayer->addChildAtPosition(lenTitle, Anchor::Center, ccp(0, -4));

            m_countLabel = CCLabelBMFont::create("10", "bigFont.fnt");
            m_countLabel->setScale(0.8f);
            m_mainLayer->addChildAtPosition(m_countLabel, Anchor::Center, ccp(0, -30));
            this->showCount();

            struct Step { char const* text; int delta; float x; };
            Step steps[4] = {{"-5", -5, -105.f}, {"-1", -1, -55.f}, {"+1", 1, 55.f}, {"+5", 5, 105.f}};
            for (auto const& s : steps) {
                auto btn = ui::textButton(s.text, 36, this, menu_selector(CustomPopup::onStep), "GJ_button_04.png", 0.7f, 26.f);
                btn->setTag(s.delta);
                m_buttonMenu->addChildAtPosition(btn, Anchor::Center, ccp(s.x, -30));
            }

            auto go = ui::textButton("Make Trail", 120, this, menu_selector(CustomPopup::onGo), "GJ_button_01.png", 0.8f, 30.f);
            m_buttonMenu->addChildAtPosition(go, Anchor::Center, ccp(0, -80));
            return true;
        }

        void showCount() {
            m_countLabel->setString(std::to_string(m_count).c_str());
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

        void onStep(CCObject* sender) {
            auto item = static_cast<CCNode*>(sender);
            m_count = std::clamp(m_count + item->getTag(), 3, 25);
            flows::saveLength(m_count);
            this->showCount();
        }

        void onGo(CCObject*) {
            if (m_busy) return;
            m_busy = true;
            flows::saveLength(m_count);

            auto circle = ui::busy(this);
            WeakRef<LoadingCircle> weakCircle = circle;
            WeakRef<CustomPopup> weakSelf = this;
            flows::customFromText(m_input->getString(), m_count, [weakCircle, weakSelf](flows::Outcome out) {
                if (auto c = weakCircle.lock()) c->fadeAndRemove();
                auto self = weakSelf.lock();
                if (self) self->m_busy = false;
                if (out.ok || !out.choices.empty()) {
                    if (self) self->onClose(nullptr);
                }
                screens::handle(std::move(out), false);
            });
        }
    };

    // ============================================================ Tier Trails

    class TierPopup : public Popup {
    protected:
        bool m_busy = false;

        bool init() {
            if (!Popup::init(340.f, 220.f)) return false;
            this->setTitle("Tier Trails");

            auto hint = CCLabelBMFont::create("Ten demons climbing through a tier band", "goldFont.fnt");
            hint->setScale(0.5f);
            m_mainLayer->addChildAtPosition(hint, Anchor::Center, ccp(0, 62));

            for (int i = 0; i < skill::kBands; i++) {
                int lo = skill::kBandLo[i];
                int hi = skill::kBandHi[i];
                auto text = fmt::format("Tier {}-{}", lo, hi);
                auto btn = ui::textButton(text.c_str(), 110, this, menu_selector(TierPopup::onBand), "GJ_button_01.png", 0.7f, 28.f);
                btn->setTag(i);
                float x = (i % 2 == 0) ? -65.f : 65.f;
                float y = 28.f - (i / 2) * 38.f;
                m_buttonMenu->addChildAtPosition(btn, Anchor::Center, ccp(x, y));
            }
            return true;
        }

    public:
        static TierPopup* create() {
            auto ret = new TierPopup();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onBand(CCObject* sender) {
            if (m_busy) return;
            int index = static_cast<CCNode*>(sender)->getTag();
            if (index < 0 || index >= skill::kBands) return;
            m_busy = true;

            auto circle = ui::busy(this);
            WeakRef<LoadingCircle> weakCircle = circle;
            WeakRef<TierPopup> weakSelf = this;
            flows::tier(skill::kBandLo[index], skill::kBandHi[index], [weakCircle, weakSelf](flows::Outcome out) {
                if (auto c = weakCircle.lock()) c->fadeAndRemove();
                if (auto self = weakSelf.lock()) {
                    self->m_busy = false;
                    if (out.ok) self->onClose(nullptr);
                }
                screens::handle(std::move(out), false);
            });
        }
    };

    // ============================================================ Stats

    class StatsPopup : public Popup {
    protected:
        std::function<void()> m_changed;
        CCNode* m_dynamic = nullptr;

        bool init(std::function<void()> changed) {
            if (!Popup::init(380.f, 280.f)) return false;
            m_changed = std::move(changed);
            this->setTitle("Your Level");

            auto lower = ui::textButton("Lower", 60, this, menu_selector(StatsPopup::onLower), "GJ_button_04.png", 0.6f, 26.f);
            auto higher = ui::textButton("Higher", 60, this, menu_selector(StatsPopup::onHigher), "GJ_button_04.png", 0.6f, 26.f);
            auto autoBtn = ui::textButton("Auto", 50, this, menu_selector(StatsPopup::onAuto), "GJ_button_04.png", 0.6f, 26.f);
            auto recheck = ui::textButton("Recheck", 70, this, menu_selector(StatsPopup::onRecheck), "GJ_button_01.png", 0.6f, 26.f);
            m_buttonMenu->addChildAtPosition(lower, Anchor::Center, ccp(-135, -112));
            m_buttonMenu->addChildAtPosition(higher, Anchor::Center, ccp(-65, -112));
            m_buttonMenu->addChildAtPosition(autoBtn, Anchor::Center, ccp(0, -112));
            m_buttonMenu->addChildAtPosition(recheck, Anchor::Center, ccp(115, -112));

            this->rebuild();
            return true;
        }

        void rebuild() {
            if (m_dynamic) m_dynamic->removeFromParent();
            m_dynamic = CCNode::create();
            m_dynamic->setContentSize({0.f, 0.f});
            m_mainLayer->addChildAtPosition(m_dynamic, Anchor::Center);

            // everything below is placed relative to the middle of the popup
            float cx = 0.f;
            float cy = 0.f;

            auto sk = skill::compute(scan::beatenDemons());
            double level = skill::effective(sk);
            bool manual = skill::manualRating() > 0.0;

            std::string head = level > 0.0
                ? fmt::format("{}{}", ui::tierText(level), manual ? "  (set by you)" : "")
                : std::string("No classic demons yet");
            auto headLabel = CCLabelBMFont::create(head.c_str(), "bigFont.fnt");
            headLabel->setScale(0.55f);
            headLabel->setPosition({cx, cy + 92.f});
            m_dynamic->addChild(headLabel);

            std::string sub = sk.beaten > 0
                ? fmt::format("{} demons beaten. Hardest: {}", sk.beaten, sk.hardestName)
                : std::string("Beat some classic demons and press Recheck.");
            auto subLabel = ui::fitLabel(sub, "chatFont.fnt", 0.8f, 330.f);
            subLabel->setPosition({cx, cy + 72.f});
            m_dynamic->addChild(subLabel);

            int most = 1;
            for (int n : sk.perBand) most = std::max(most, n);

            for (int i = 0; i < skill::kBands; i++) {
                float y = cy + 48.f - i * 17.f;
                auto name = fmt::format("{}-{}", skill::kBandLo[i], skill::kBandHi[i]);
                auto label = CCLabelBMFont::create(name.c_str(), "goldFont.fnt");
                label->setScale(0.4f);
                label->setAnchorPoint({1.f, 0.5f});
                label->setPosition({cx - 110.f, y});
                m_dynamic->addChild(label);

                auto bar = ui::makeBar(180.f, {120, 255, 0});
                bar.node->setPosition({cx - 100.f, y - bar.node->getContentSize().height / 2.f});
                ui::setBar(bar, static_cast<float>(sk.perBand[i]) / static_cast<float>(most));
                m_dynamic->addChild(bar.node);

                auto count = CCLabelBMFont::create(std::to_string(sk.perBand[i]).c_str(), "bigFont.fnt");
                count->setScale(0.35f);
                count->setAnchorPoint({0.f, 0.5f});
                count->setPosition({cx + 88.f, y});
                m_dynamic->addChild(count);
            }
        }

        void changed() {
            this->rebuild();
            if (m_changed) m_changed();
        }

        double current() {
            auto sk = skill::compute(scan::beatenDemons());
            return skill::effective(sk);
        }

    public:
        static StatsPopup* create(std::function<void()> changed) {
            auto ret = new StatsPopup();
            if (ret->init(std::move(changed))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onLower(CCObject*) {
            skill::setManualRating(std::max(1.0, this->current() - 1.0));
            this->changed();
        }
        void onHigher(CCObject*) {
            skill::setManualRating(std::min(39.0, this->current() + 1.0));
            this->changed();
        }
        void onAuto(CCObject*) {
            skill::setManualRating(0.0);
            this->changed();
        }
        void onRecheck(CCObject*) {
            this->onClose(nullptr);
            screens::rescan();
        }
    };
}

void popups::openCustom(CCNode*) {
    if (auto p = CustomPopup::create()) p->show();
}

void popups::openTiers(CCNode*) {
    if (auto p = TierPopup::create()) p->show();
}

void popups::openStats(std::function<void()> onChanged) {
    if (auto p = StatsPopup::create(std::move(onChanged))) p->show();
}
