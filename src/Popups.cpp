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

            auto hint = CCLabelBMFont::create("Level ID of the demon to train for", "goldFont.fnt");
            hint->setScale(0.55f);
            m_mainLayer->addChildAtPosition(hint, Anchor::Center, ccp(0, 62));

            m_input = TextInput::create(260.f, "Level ID (required)", "bigFont.fnt");
            m_input->setFilter("0123456789");
            m_input->setMaxCharCount(9);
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

            Ref<LoadingCircle> circle = ui::busy(this);
            Ref<CustomPopup> self = this;
            flows::customFromText(m_input->getString(), m_count, [circle, self](flows::Outcome out) {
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
