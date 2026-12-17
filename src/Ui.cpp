#include "Ui.hpp"
#include "Types.hpp"
#include "GdFetch.hpp"
#include "Timer.hpp"
#include "Draw.hpp"
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    ccColor3B s_background = {0, 102, 255};
}

ccColor3B ui::background() { return s_background; }
void ui::setBackground(ccColor3B color) { s_background = color; }

CCLabelBMFont* ui::fitLabel(std::string const& text, char const* font, float scale, float maxWidth) {
    auto label = CCLabelBMFont::create(text.c_str(), font);
    float width = label->getContentSize().width;
    if (width > 0.f && width * scale > maxWidth) {
        scale = maxWidth / width;
    }
    label->setScale(scale);
    return label;
}

CCMenuItemSpriteExtra* ui::textButton(char const* text, int width, CCObject* target, SEL_MenuHandler selector,
                                      char const* texture, float scale, float height) {
    auto spr = ButtonSprite::create(text, width, true, "goldFont.fnt", texture, height, scale);
    return CCMenuItemSpriteExtra::create(spr, target, selector);
}

CCMenuItemSpriteExtra* ui::pillButton(char const* text, CCSize size, ccColor3B color, CCObject* target,
                                      SEL_MenuHandler selector, float textScale) {
    auto holder = CCNode::create();
    holder->setContentSize(size);
    holder->setAnchorPoint({0.5f, 0.5f});
    float w = size.width, h = size.height;
    float r = std::min(h * 0.3f, 7.f);
    auto d = CCDrawNode::create();
    auto darker = [](GLubyte v) { return static_cast<GLubyte>(v * 0.6f); };
    ccColor3B base{darker(color.r), darker(color.g), darker(color.b)};
    draw::roundRect(d, 0.f, 0.f, w, h, r, draw::col(0, 0, 0));                                   // the black edge
    draw::roundRect(d, 1.5f, 1.5f, w - 1.5f, h - 1.5f, r - 1.f, draw::col3(base));               // the darker lower lip
    draw::roundRect(d, 1.5f, 3.6f, w - 1.5f, h - 1.5f, r - 1.f, draw::col3(color));              // the face
    draw::roundRect(d, 3.5f, h * 0.52f, w - 3.5f, h - 3.5f, std::max(1.f, r - 2.f), draw::soft(255, 255, 255, 40)); // a little shine
    holder->addChild(d, 0);
    auto label = CCLabelBMFont::create(text, "goldFont.fnt");
    float lw = std::max(1.f, label->getContentSize().width);
    float k = std::min(textScale, (w - 10.f) / lw);
    label->setScale(k);
    label->setPosition({w / 2.f, h / 2.f + 1.5f});
    holder->addChild(label, 3);
    return CCMenuItemSpriteExtra::create(holder, target, selector);
}

CCNode* ui::roundPanel(CCSize size, ccColor3B color, GLubyte opacity, float radius) {
    // drawn around its own centre, like the stretched pictures it replaces
    auto node = CCNode::create();
    node->setContentSize(size);
    auto d = CCDrawNode::create();
    draw::roundRect(d, -size.width / 2.f, -size.height / 2.f, size.width / 2.f, size.height / 2.f, radius,
                    draw::col(color.r, color.g, color.b, opacity));
    node->addChild(d);
    return node;
}

void ui::rowOf(std::vector<CCNode*> const& items, float cx, float y, float gap) {
    float total = 0.f;
    for (auto* n : items) total += n->getContentSize().width * n->getScaleX();
    if (!items.empty()) total += gap * static_cast<float>(items.size() - 1);
    float x = cx - total / 2.f;
    for (auto* n : items) {
        float w = n->getContentSize().width * n->getScaleX();
        n->setPosition({x + w / 2.f, y});
        x += w + gap;
    }
}

CCNode* ui::greenButton(char const* label, char const* iconFile, CCSize size, float fit, float dropFraction) {
    auto holder = CCNode::create();
    holder->setContentSize(size);
    holder->setAnchorPoint({0.5f, 0.5f});
    float shrink = fit / 0.98f;
    float drop = size.height * dropFraction;

    // fit the base art inside `size`, keeping its proportions
    if (auto base = CCSprite::create("trail_button.png"_spr)) {
        auto bs = base->getContentSize();
        // the art has a soft shadow around it, so fit it a touch larger than the box
        float k = fit * std::min(size.width / bs.width, size.height / bs.height);
        base->setScale(k);
        base->setPosition({size.width / 2.f, size.height / 2.f - drop});
        holder->addChild(base);
    }

    if (auto icon = CCSprite::create(fmt::format("{}/{}", Mod::get()->getID(), iconFile).c_str())) {
        auto is = icon->getContentSize();
        float k = (size.height * 0.60f * shrink) / is.height;
        icon->setScale(k);
        icon->setPosition({size.width / 2.f, size.height * (0.5f + 0.105f * shrink) - drop});
        holder->addChild(icon, 1);
    }

    // the name sits above the darker strip at the bottom, a bit smaller than before
    auto text = fitLabel(label, "bigFont.fnt", 0.44f * (size.width / 84.f) * shrink, size.width * 0.78f * shrink);
    text->setPosition({size.width / 2.f, size.height * (0.5f - 0.31f * shrink + 0.06f) - drop});
    holder->addChild(text, 2);
    return holder;
}

void ui::addFrame(CCLayer* layer) {
    auto winSize = CCDirector::get()->getWinSize();

    auto bg = createLayerBG();
    bg->setColor(s_background);
    bg->setZOrder(-10);
    bg->setID("background");
    layer->addChild(bg);

    auto left = CCSprite::createWithSpriteFrameName("GJ_sideArt_001.png");
    left->setAnchorPoint({0.f, 0.f});
    left->setID("left-corner");
    layer->addChild(left);

    auto right = CCSprite::createWithSpriteFrameName("GJ_sideArt_001.png");
    right->setAnchorPoint({1.f, 0.f});
    right->setPosition({winSize.width, 0.f});
    right->setFlipX(true);
    right->setID("right-corner");
    layer->addChild(right);
}

CCMenu* ui::addBackButton(CCLayer* layer, SEL_MenuHandler selector) {
    auto winSize = CCDirector::get()->getWinSize();
    auto spr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    auto btn = CCMenuItemSpriteExtra::create(spr, layer, selector);
    auto menu = CCMenu::create();
    menu->addChild(btn);
    menu->setPosition({25.f, winSize.height - 25.f});
    menu->setZOrder(5);
    menu->setID("back-menu");
    layer->addChild(menu);
    return menu;
}

LoadingCircle* ui::busy(CCNode* parent) {
    auto circle = LoadingCircle::create();
    circle->m_parentLayer = parent ? typeinfo_cast<CCLayer*>(parent) : nullptr;
    circle->show();
    return circle;
}

void ui::openLevelSearch(std::string const& query) {
    auto search = GJSearchObject::create(SearchType::Search, query);
    auto scene = LevelBrowserLayer::scene(search);
    CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, scene));
}

namespace {
    void openIdList(std::vector<int> const& ids) {
        std::vector<std::string> strs;
        for (size_t i = 0; i < ids.size() && i < 40; i++) strs.push_back(std::to_string(ids[i]));
        auto search = GJSearchObject::create(SearchType::Type19, string::join(strs, ","));
        auto scene = LevelBrowserLayer::scene(search);
        CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, scene));
    }

    bool sameSong(gdfetch::Info const& a, gdfetch::Info const& b) {
        if (a.songId != 0 || b.songId != 0) return a.songId == b.songId;
        return a.audioTrack == b.audioTrack;
    }
}

void ui::openStartpos(int levelId, std::string const& name) {
    std::string query = name + " st";
    Ref<LoadingCircle> circle = ui::busy(nullptr);

    // first: which song does the real level use?
    gdfetch::run({levelId}, [levelId, query, circle](bool ok, gdfetch::Result info) {
        auto me = info.find(levelId);
        bool haveSong = ok && me != info.end();
        gdfetch::Info target = haveSong ? me->second : gdfetch::Info{};

        gdfetch::search(query, [levelId, query, circle, haveSong, target](bool found, std::vector<gdfetch::Info> levels) {
            circle->fadeAndRemove();
            if (typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene())) return;

            std::vector<int> ids;
            if (found && haveSong) {
                for (auto const& lvl : levels) {
                    if (lvl.id == levelId) continue;
                    if (sameSong(lvl, target)) ids.push_back(lvl.id);
                }
            }
            if (!ids.empty()) {
                openIdList(ids);
                return;
            }
            if (found && haveSong) {
                Notification::create("No startpos copy with the same song found, showing every result", NotificationIcon::Warning)->show();
            }
            ui::openLevelSearch(query);
        });
    });
}

void ui::showError(std::string const& message) {
    FLAlertLayer::create("Trail", message, "OK")->show();
}

namespace {
    std::string starName(int stars) {
        if (stars <= 2) return "Easy";
        if (stars == 3) return "Normal";
        if (stars <= 5) return "Hard";
        if (stars <= 7) return "Harder";
        return "Insane";
    }
}

std::string ui::tierText(double rating) {
    if (rating <= 0.0) return "-";
    if (levelscale::isDemon(rating)) return fmt::format("Tier {:.1f}", levelscale::tierOf(rating));
    int stars = std::clamp(static_cast<int>(std::lround(rating)), 2, 9);
    return fmt::format("{} - {} stars", starName(stars), stars);
}

std::string ui::tierNumber(double rating) {
    if (rating <= 0.0) return "-";
    if (levelscale::isDemon(rating)) return fmt::format("{:.1f}", levelscale::tierOf(rating));
    return std::to_string(std::clamp(static_cast<int>(std::lround(rating)), 2, 9));
}

std::string ui::tierShort(double rating) {
    if (rating <= 0.0) return "-";
    if (levelscale::isDemon(rating)) return fmt::format("Tier {:.1f}", levelscale::tierOf(rating));
    return fmt::format("{} stars", std::clamp(static_cast<int>(std::lround(rating)), 2, 9));
}

ccColor3B ui::tierColor(double rating) {
    struct Stop { double at; int r, g, b; };
    if (!levelscale::isDemon(rating)) {
        static Stop const stars[] = {
            {2.0, 90, 205, 245}, {3.0, 110, 225, 90}, {4.5, 245, 225, 70},
            {6.5, 250, 150, 50}, {9.0, 240, 75, 95},
        };
        if (rating <= stars[0].at) return {90, 205, 245};
        for (size_t i = 1; i < std::size(stars); i++) {
            if (rating <= stars[i].at) {
                double t = (rating - stars[i - 1].at) / (stars[i].at - stars[i - 1].at);
                auto mix = [&](int a, int b) { return static_cast<GLubyte>(a + (b - a) * t); };
                return {mix(stars[i - 1].r, stars[i].r), mix(stars[i - 1].g, stars[i].g), mix(stars[i - 1].b, stars[i].b)};
            }
        }
        return {240, 75, 95};
    }
    double tier = levelscale::tierOf(rating);
    static Stop const stops[] = {
        {1.0, 110, 230, 60}, {9.0, 255, 224, 50}, {17.0, 255, 140, 40},
        {25.0, 238, 60, 52}, {33.0, 190, 60, 220}, {39.0, 120, 70, 255},
    };
    if (tier <= stops[0].at) return {110, 230, 60};
    for (size_t i = 1; i < std::size(stops); i++) {
        if (tier <= stops[i].at) {
            double t = (tier - stops[i - 1].at) / (stops[i].at - stops[i - 1].at);
            auto mix = [&](int a, int b) { return static_cast<GLubyte>(a + (b - a) * t); };
            return {mix(stops[i - 1].r, stops[i].r), mix(stops[i - 1].g, stops[i].g), mix(stops[i - 1].b, stops[i].b)};
        }
    }
    return {120, 70, 255};
}

namespace {
    struct Rank { double from; char const* name; };
    // The ranks, from the bottom up. `from` is where the rank starts on the scale in Types.hpp.
    Rank const kRanks[] = {
        {0.0, "Fire"},
        {2.0, "Ice"},
        {4.0, "Poison"},
        {6.0, "Shadow"},
        {8.0, "Lava"},
        {10.0, "Earth"},
        {16.0, "Blood"},
        {21.0, "Metal"},
        {26.0, "Light"},
        {31.0, "Soul"},
        {36.0, "Void"},
        {41.0, "Cosmos"},
        {46.0, "Eternity"},
    };
}

int ui::rankCount() { return static_cast<int>(std::size(kRanks)); }

int ui::rankIndex(double rating) {
    int index = 0;
    for (int i = 0; i < rankCount(); i++) {
        if (rating >= kRanks[i].from) index = i;
    }
    return index;
}

std::string ui::rankName(int index) {
    index = std::clamp(index, 0, rankCount() - 1);
    return kRanks[index].name;
}

double ui::rankFrom(int index) {
    index = std::clamp(index, 0, rankCount() - 1);
    return kRanks[index].from;
}

std::string ui::tierName(double rating) {
    return rankName(rankIndex(rating));
}

void ui::pushLayer(CCLayer* layer) {
    // never swap screens while the game is still fading between two others
    if (typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene())) {
        Ref<CCLayer> keep = layer;
        timer::after(0.2f, [keep]() { ui::pushLayer(keep); });
        return;
    }
    auto scene = CCScene::create();
    scene->addChild(layer);
    CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, scene));
}

void ui::replaceLayer(CCLayer* layer) {
    if (typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene())) {
        Ref<CCLayer> keep = layer;
        timer::after(0.2f, [keep]() { ui::replaceLayer(keep); });
        return;
    }
    auto scene = CCScene::create();
    scene->addChild(layer);
    CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, scene));
}

void ui::popLayer() {
    CCDirector::get()->popSceneWithTransition(0.5f, PopTransition::kPopTransitionFade);
}

ui::Bar ui::makeBar(float width, ccColor3B color) {
    Bar out;
    out.node = CCNode::create();

    auto back = CCSprite::create("GJ_progressBar_001.png");
    if (!back) {
        out.node->setContentSize({width, 10.f});
        return out;
    }
    out.texture = back->getContentSize();
    float scale = width / out.texture.width;
    out.node->setContentSize({width, out.texture.height * scale});
    out.node->setScale(1.f);

    back->setColor({0, 0, 0});
    back->setOpacity(125);
    back->setScale(scale);
    back->setPosition({width / 2.f, out.texture.height * scale / 2.f});
    out.node->addChild(back);

    out.fill = CCSprite::create("GJ_progressBar_001.png");
    out.fill->setColor(color);
    out.fill->setAnchorPoint({0.f, 0.5f});
    out.fill->setScaleX(0.992f * scale);
    out.fill->setScaleY(0.86f * scale);
    out.fill->setPosition({1.36f * scale, out.texture.height * scale / 2.f});
    out.node->addChild(out.fill, 1);
    setBar(out, 0.f);
    return out;
}

void ui::setBar(Bar& bar, float fraction) {
    if (!bar.fill) return;
    fraction = std::clamp(fraction, 0.f, 1.f);
    if (fraction <= 0.f) {
        bar.fill->setVisible(false);
        return;
    }
    bar.fill->setVisible(true);
    bar.fill->setTextureRect({0.f, 0.f, bar.texture.width * fraction, bar.texture.height});
}

CCMenuItemSpriteExtra* ui::settingsButton(CCObject* target, SEL_MenuHandler selector, float scale) {
    CCSprite* spr = nullptr;
    for (auto name : {"GJ_optionsBtn02_001.png", "GJ_optionsBtn_001.png"}) {
        spr = CCSprite::createWithSpriteFrameName(name);
        if (spr) break;
    }
    if (!spr) return ui::textButton("Settings", 70, target, selector, "GJ_button_04.png", 0.55f, 24.f);
    spr->setScale(scale);
    return CCMenuItemSpriteExtra::create(spr, target, selector);
}

void ui::openSettings() {
    geode::openSettingsPopup(Mod::get());
}

ccColor3B ui::rankColorFor(int index) {
    static ccColor3B const colors[] = {
        {255, 128, 40},   // Fire
        {120, 216, 255},  // Ice
        {132, 224, 60},   // Poison
        {150, 96, 220},   // Shadow
        {255, 84, 40},    // Lava
        {176, 124, 70},   // Earth
        {214, 36, 60},    // Blood
        {170, 184, 204},  // Metal
        {255, 240, 130},  // Light
        {80, 232, 220},   // Soul
        {120, 70, 230},   // Void
        {90, 140, 255},   // Cosmos
        {255, 206, 70},   // Eternity
    };
    return colors[std::clamp(index, 0, static_cast<int>(std::size(colors)) - 1)];
}
