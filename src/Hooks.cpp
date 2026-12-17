#include "Choose.hpp"
#include "Deco.hpp"
#include "Saved.hpp"
#include "Similar.hpp"
#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/LevelBrowserLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelSearchLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/Notification.hpp>
#include <algorithm>

using namespace geode::prelude;

// ---------------------------------------------------------------- Create page

class $modify(TrailCreatorLayer, CreatorLayer) {
    static void onModify(auto& self) {
        // same priority Demon Progression uses, so the two don't fight over the page
        static_cast<void>(self.setHookPriority("CreatorLayer::init", -42));
    }

    void onTrail(CCObject*) {
        screens::openFromCreate();
    }

    bool init() {
        if (!CreatorLayer::init()) return false;

        // our own screens use the same background colour as this page
        if (auto bg = typeinfo_cast<CCSprite*>(this->getChildByID("background"))) {
            ui::setBackground(bg->getColor());
        }

        auto menu = this->getChildByID("creator-buttons-menu");
        if (!menu) return true;

        // the bottom row: Featured, Lists, Paths, Map Packs, Search
        CCMenuItemSpriteExtra* search = nullptr;
        std::vector<CCMenuItemSpriteExtra*> row;
        for (auto id : {"featured-button", "lists-button", "paths-button", "map-packs-button", "search-button"}) {
            auto item = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID(id));
            if (!item || !item->isVisible()) continue;
            if (std::string(id) == "search-button") search = item;
            else row.push_back(item);
        }
        if (!search) {
            // an unusual Create page: don't touch it, put the button in a corner instead
            this->addCornerButton();
            return true;
        }

        std::sort(row.begin(), row.end(), [](auto* a, auto* b) { return a->getPositionX() < b->getPositionX(); });

        float rowY = search->getPositionY();
        float centerX = search->getPositionX();
        for (auto* item : row) centerX += item->getPositionX();
        centerX /= static_cast<float>(row.size() + 1);

        CCSize base = search->getContentSize();
        int count = static_cast<int>(row.size()) + 2; // + Trail + Search
        float gap = 4.f;
        float widest = std::max(base.width, 1.f);
        float k = std::min(1.f, 446.f / (count * widest + (count - 1) * gap));

        auto spr = ui::greenButton("Trail", "icon_trail.png", base, 0.98f, 0.023f);
        auto trail = CCMenuItemSpriteExtra::create(spr, this, menu_selector(TrailCreatorLayer::onTrail));
        trail->setID("trail-button"_spr);

        // Featured .. Map Packs, then Trail, then Search last
        std::vector<CCMenuItemSpriteExtra*> ordered = row;
        ordered.push_back(trail);
        ordered.push_back(search);

        float pitch = widest * k + gap;
        float startX = centerX - pitch * (count - 1) / 2.f;
        for (int i = 0; i < count; i++) {
            auto* item = ordered[i];
            if (item == trail) menu->addChild(trail);
            item->setScale(k);
            item->m_baseScale = k;
            item->setPosition({startX + pitch * i, rowY});
        }
        return true;
    }

    void addCornerButton() {
        auto winSize = CCDirector::get()->getWinSize();
        auto spr = ui::greenButton("Trail", "icon_trail.png", {70.f, 66.f}, 0.98f, 0.023f);
        auto item = CCMenuItemSpriteExtra::create(spr, this, menu_selector(TrailCreatorLayer::onTrail));
        item->setID("trail-button"_spr);
        auto menu = CCMenu::create();
        menu->setPosition({winSize.width - 45.f, 110.f});
        menu->addChild(item);
        this->addChild(menu);
    }
};

// ---------------------------------------------------------------- level cells in a trail

class $modify(TrailCell, LevelCell) {
    static void onModify(auto& self) {
        static_cast<void>(self.setHookPriority("LevelCell::loadCustomLevelCell", -42));
    }

    void onTrailStartpos(CCObject*) {
        if (!m_level) return;
        auto entry = deco::find(m_level->m_levelID.value());
        std::string name = entry ? entry->level.name : std::string(m_level->m_levelName);
        ui::openStartpos(m_level->m_levelID.value(), name);
    }

    // "Choose" mode of Custom Trail: this level becomes the goal
    void onTrailChoose(CCObject*) {
        if (!m_level) return;
        if (m_level->isPlatformer()) {
            Notification::create("That's a platformer. Pick a classic level.", NotificationIcon::Warning)->show();
            return;
        }
        if (m_level->m_autoLevel || m_level->m_stars.value() < 2) {
            Notification::create("Pick a rated level (2 or more stars).", NotificationIcon::Warning)->show();
            return;
        }
        choose::pick(m_level->m_levelID.value());
    }

    void loadCustomLevelCell() {
        LevelCell::loadCustomLevelCell();

        if (choose::active() && m_level && m_button) {
            if (auto spr = typeinfo_cast<ButtonSprite*>(m_button->getNormalImage())) spr->setString("Choose");
            m_button->setTarget(this, menu_selector(TrailCell::onTrailChoose));
            return;
        }

        if (!deco::active() || !m_level || !m_mainMenu || !m_button) return;
        auto entry = deco::find(m_level->m_levelID.value());
        if (!entry) return;
        if (m_mainMenu->getChildByID("trail-extra"_spr)) return;

        auto holder = CCNode::create();
        holder->setID("trail-extra"_spr);
        m_mainMenu->addChild(holder);

        float x = m_button->getPositionX();
        float y = m_button->getPositionY();

        // a small label and a small button, right above the View / Get It button
        auto text = fmt::format("#{}  {}", entry->index, ui::tierText(entry->level.rating));
        auto label = ui::fitLabel(text, "bigFont.fnt", 0.28f, 62.f);
        label->setPosition({x, y + 44.f});
        holder->addChild(label);

        // small on purpose: it must not crowd the View button or the stats next to it
        auto btn = ui::pillButton("Startpos", {52.f, 15.f}, {78, 96, 168}, this, menu_selector(TrailCell::onTrailStartpos), 0.3f);
        btn->setPosition({x, y + 29.f});
        m_mainMenu->addChild(btn);
        btn->setID("trail-startpos"_spr);
    }
};

// ---------------------------------------------------------------- the level page

class $modify(TrailInfoLayer, LevelInfoLayer) {
    void onTrailStartpos(CCObject*) {
        if (!m_level) return;
        auto name = saved::nameFor(m_level->m_levelID.value());
        ui::openStartpos(m_level->m_levelID.value(), name ? *name : std::string(m_level->m_levelName));
    }

    void onTrailSimilar(CCObject*) {
        similar::open(m_level);
    }

    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (!level) return true;
        auto menu = this->getChildByID("left-side-menu");
        if (!menu) return true;

        // Startpos shows for every demon you look up; other levels only get it when they are on one of your trails
        if (level->m_demon.value() != 0 || saved::nameFor(level->m_levelID.value())) {
            auto spr = CircleButtonSprite::createWithSprite(
                "icon_startpos.png"_spr, 1.0f, CircleBaseColor::Gray, CircleBaseSize::Medium);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(TrailInfoLayer::onTrailStartpos));
            btn->setID("startpos-button"_spr);
            menu->addChild(btn);
        }

        // every classic level gets the Yin Yang button (added after Startpos, so it sits above it)
        if (!level->isPlatformer()) {
            auto spr = CircleButtonSprite::createWithSprite(
                "icon_similar.png"_spr, 1.0f, CircleBaseColor::Gray, CircleBaseSize::Medium);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(TrailInfoLayer::onTrailSimilar));
            btn->setID("similar-button"_spr);
            menu->addChild(btn);
        }
        menu->updateLayout();
        return true;
    }
};

// ---------------------------------------------------------------- "Choose" mode banners

class $modify(ChooseSearchLayer, LevelSearchLayer) {
    bool init(int type) {
        if (!LevelSearchLayer::init(type)) return false;
        if (choose::active()) {
            auto size = CCDirector::get()->getWinSize();
            auto label = CCLabelBMFont::create("Pick the level to train for: press Choose on it", "goldFont.fnt");
            label->setScale(0.5f);
            label->setPosition({size.width / 2.f, size.height - 10.f});
            this->addChild(label, 50);
        }
        return true;
    }
};

class $modify(ChooseBrowserLayer, LevelBrowserLayer) {
    bool init(GJSearchObject* search) {
        if (!LevelBrowserLayer::init(search)) return false;
        if (choose::active()) {
            auto size = CCDirector::get()->getWinSize();
            auto label = CCLabelBMFont::create("Pick the level to train for: press Choose on it", "goldFont.fnt");
            label->setScale(0.5f);
            label->setPosition({size.width / 2.f, size.height - 10.f});
            this->addChild(label, 50);
        }
        return true;
    }
};
