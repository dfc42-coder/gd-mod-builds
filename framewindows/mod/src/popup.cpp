#include "Controller.hpp"
#include "UI.hpp"
#include "Macro.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Notification.hpp>
using namespace geode::prelude;
using namespace cocos2d;

class MacroSelectPopup : public geode::Popup {
protected:
    bool init() {
        if (!Popup::init(400.f, 280.f, "GJ_square02.png")) return false;
        this->setTitle("Select Macro");
        auto size = m_mainLayer->getContentSize();
        auto files = MacroPlayback::findMacroFiles();
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu, 2);
        auto* hint = CCLabelBMFont::create(
            "imports / pathfinder / window.counter / xdbot / Download", "chatFont.fnt");
        hint->setScale(0.42f);
        hint->setPosition({size.width / 2.f, size.height - 42.f});
        hint->setColor({190, 200, 225});
        m_mainLayer->addChild(hint);
        if (files.empty()) {
            auto* none = CCLabelBMFont::create(
                "No macros found.\nPut .gdr2 / .gdr / .txt in imports or Pathfinder Export.", "bigFont.fnt");
            none->setScale(0.36f);
            none->setAlignment(kCCTextAlignmentCenter);
            none->setPosition({size.width / 2.f, size.height / 2.f - 10.f});
            none->setColor({225, 230, 240});
            none->setWidth(350.f);
            m_mainLayer->addChild(none);
            return true;
        }
        int rows = std::min<int>(static_cast<int>(files.size()), 8);
        for (int i = 0; i < rows; ++i) {
            auto const& path = files[i];
            std::string name = path.filename().string();
            if (name.size() > 30) name = name.substr(0, 27) + "...";
            auto* bg = CCScale9Sprite::create("square02b_001.png");
            bg->setContentSize({350.f, 30.f});
            bg->setPosition({size.width / 2.f, size.height - 68.f - i * 34.f});
            bg->setColor({18, 20, 28});
            bg->setOpacity(210);
            m_mainLayer->addChild(bg, 1);
            auto* lbl = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({34.f, size.height - 68.f - i * 34.f});
            lbl->setScale(0.40f);
            lbl->setColor({230, 235, 250});
            m_mainLayer->addChild(lbl, 2);
            auto* loadSpr = ButtonSprite::create("Load");
            loadSpr->setScale(0.55f);
            auto* loadBtn = CCMenuItemSpriteExtra::create(
                loadSpr, this, menu_selector(MacroSelectPopup::onPick));
            loadBtn->setPosition({size.width - 58.f, size.height - 68.f - i * 34.f});
            loadBtn->setUserObject(CCString::create(path.string()));
            menu->addChild(loadBtn);
        }
        return true;
    }
    void onPick(CCObject* sender) {
        auto* item = typeinfo_cast<CCMenuItem*>(sender);
        if (!item) return;
        auto* obj = typeinfo_cast<CCString*>(item->getUserObject());
        if (!obj) return;
        std::string err;
        if (MacroPlayback::loadFile(obj->getCString(), &err)) {
            this->onClose(nullptr);
        } else {
            Notification::create("Macro load failed: " + err, NotificationIcon::Error, 2.5f)->show();
        }
    }
public:
    static MacroSelectPopup* create() {
        auto ret = new MacroSelectPopup();
        if (ret && ret->init()) { ret->autorelease(); return ret; }
        delete ret; return nullptr;
    }
};

class FrameWindowsPopup : public geode::Popup {
protected:
    enum Tab { Macro = 0, Options = 1, Perf = 2 };
    int m_tab = Macro;
    CCMenu* m_root = nullptr;
    CCMenu* m_tabMenu = nullptr;
    CCNode* m_content = nullptr;
    ButtonSprite* m_maxSpr = nullptr;
    std::vector<CCMenuItemToggler*> m_toggles;

    static CCLabelBMFont* makeLabel(CCNode* parent, const char* text, const char* font, float scale,
                                    CCPoint pos, CCPoint anchor = {0.5f, 0.5f}, GLubyte opacity = 255) {
        auto* l = CCLabelBMFont::create(text, font);
        if (!l) return nullptr;
        l->setScale(scale); l->setPosition(pos); l->setAnchorPoint(anchor);
        l->setOpacity(opacity); parent->addChild(l);
        return l;
    }
    ButtonSprite* makeTabButton(const char* text, float x, bool active, SEL_MenuHandler cb) {
        auto* spr = ButtonSprite::create(text, "bigFont.fnt",
            active ? "GJ_button_02.png" : "GJ_button_01.png", 0.62f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, cb);
        btn->setPosition({x, 226.f});
        m_tabMenu->addChild(btn);
        return spr;
    }
    void addToggleRow(float y, const char* labelText, const char* settingId) {
        makeLabel(m_content, labelText, "bigFont.fnt", 0.43f, {38.f, y}, {0.f, 0.5f}, 235);
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* t = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onToggle));
        t->setPosition({398.f, y});
        t->setScale(0.72f);
        t->toggle(Mod::get()->getSettingValue<bool>(settingId));
        t->setID(settingId);
        m_content->addChild(t);
        m_toggles.push_back(t);
    }

    void rebuild() {
        if (m_content) m_content->removeFromParentAndCleanup(true);
        m_content = CCMenu::create();
        m_content->setPosition({0.f, 0.f});
        m_root->addChild(m_content, 2);
        m_toggles.clear();
        m_maxSpr = nullptr;

        if (m_tab == Macro) {
            auto macroText = MacroPlayback::hasMacro()
                ? fmt::format("Macro: {} ({} inputs)", MacroPlayback::macroName(), MacroPlayback::macroCount())
                : std::string("No macro loaded — tap Load");
            makeLabel(m_content, macroText.c_str(), "chatFont.fnt", 0.46f, {227.f, 200.f}, {0.5f, 0.5f}, 230);

            auto* loadSpr = ButtonSprite::create("Load"); loadSpr->setScale(0.72f);
            auto* loadBtn = CCMenuItemSpriteExtra::create(loadSpr, this, menu_selector(FrameWindowsPopup::onLoadMacro));
            loadBtn->setPosition({135.f, 168.f}); m_content->addChild(loadBtn);
            auto* playSpr = ButtonSprite::create("Play"); playSpr->setScale(0.72f);
            auto* playBtn = CCMenuItemSpriteExtra::create(playSpr, this, menu_selector(FrameWindowsPopup::onPlayMacro));
            playBtn->setPosition({227.f, 168.f}); m_content->addChild(playBtn);
            auto* stopSpr = ButtonSprite::create("Stop"); stopSpr->setScale(0.72f);
            auto* stopBtn = CCMenuItemSpriteExtra::create(stopSpr, this, menu_selector(FrameWindowsPopup::onStopMacro));
            stopBtn->setPosition({319.f, 168.f}); m_content->addChild(stopBtn);

            addToggleRow(140.f, "Auto Load + Play on Entry", "auto-macro");
            addToggleRow(117.f, "Show Rings", "show-rings");
            addToggleRow(94.f, "Show Counters", "show-counters");
            addToggleRow(71.f, "Ding Sounds", "ding-sounds");

            makeLabel(m_content, "Max Window", "bigFont.fnt", 0.43f, {38.f, 44.f}, {0.f, 0.5f}, 235);
            auto cur = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
            m_maxSpr = ButtonSprite::create(cur.c_str()); m_maxSpr->setScale(0.68f);
            auto* maxBtn = CCMenuItemSpriteExtra::create(m_maxSpr, this, menu_selector(FrameWindowsPopup::onCycleMax));
            maxBtn->setPosition({330.f, 44.f}); m_content->addChild(maxBtn);
            makeLabel(m_content, "tap to cycle 12 / 17 / 30 / 60 / 120 / 240", "chatFont.fnt", 0.38f,
                      {330.f, 30.f}, {0.5f, 0.5f}, 150);
        } else if (m_tab == Options) {
            float y = 192.f;
            auto row = [&](const char* text, const char* key) {
                addToggleRow(y, text, key);
                y -= 23.f;
            };
            row("Show Rings", "show-rings");
            row("Show Counters", "show-counters");
            row("Ding Sounds", "ding-sounds");
            row("Hide Trails / Ghosts", "hide-trails");
            row("Hide Death Effects", "hide-death-effects");
            row("Hide Spawn Effect", "hide-spawn-effect");
            row("Hide Portal Effect", "hide-portal-effect");
            row("CBF Frame Window Mode", "cbf-mode");
            makeLabel(m_content, "Display & effect toggles apply live.", "chatFont.fnt", 0.34f,
                      {227.f, 10.f}, {0.5f, 0.5f}, 150);
        } else {
            float y = 190.f;
            auto row = [&](const char* text, const char* key) {
                addToggleRow(y, text, key);
                y -= 18.5f;
            };
            row("Layout Mode (LDM + no decorations)", "layout-mode");
            row("Optimize Measuring", "optimize-measuring");
            row("Hide Particles (GDH)", "hide-particles");
            row("Disable Shaders (GDH)", "disable-shaders");
            row("Disable Glow (GDH)", "no-glow");
            row("No Effect Circles / Flashes (GDH)", "no-effect-circles");
            row("No Camera Shake", "disable-camera-shake");
            row("No Camera Move Triggers", "disable-camera-move");
            row("No Camera Zoom Triggers", "disable-camera-zoom");
            row("Lock Delta (fixed 240 TPS)", "lock-delta");
            makeLabel(m_content, "Performance & camera options apply live.", "chatFont.fnt", 0.32f,
                      {227.f, 8.f}, {0.5f, 0.5f}, 150);
        }

        syncToggles();
    }

    void switchTab(Tab tab) {
        if (m_tab == tab) return;
        m_tab = tab;
        rebuildTabs();
        rebuild();
    }
    void rebuildTabs() {
        if (m_tabMenu) m_tabMenu->removeFromParentAndCleanup(true);
        m_tabMenu = CCMenu::create();
        m_tabMenu->setPosition({0.f, 0.f});
        m_root->addChild(m_tabMenu, 5);
        makeTabButton("MACRO", 110.f, m_tab == Macro, menu_selector(FrameWindowsPopup::onTabMacro));
        makeTabButton("OPTIONS", 227.f, m_tab == Options, menu_selector(FrameWindowsPopup::onTabOptions));
        makeTabButton("PERF", 344.f, m_tab == Perf, menu_selector(FrameWindowsPopup::onTabPerf));
    }

    void onTabMacro(CCObject*) { switchTab(Macro); }
    void onTabOptions(CCObject*) { switchTab(Options); }
    void onTabPerf(CCObject*) { switchTab(Perf); }

    void onToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        auto id = t->getID();
        if (id.empty()) return;
        bool value = !t->isToggled();
        Mod::get()->setSettingValue<bool>(id, value);
        if (id == "show-rings" && !value) frame_windows::Controller::get().clearRings();
        if (id == "show-counters") frame_windows::Controller::get().buildHUD();
        if (id == "layout-mode") {
            frame_windows::Controller::get().refreshLayout(PlayLayer::get());
            frame_windows::Controller::get().buildHUD();
        }
        syncToggles();
    }
    void syncToggles() {
        for (auto* t : m_toggles) {
            if (!t) continue;
            auto id = t->getID();
            if (id.empty()) continue;
            bool want = Mod::get()->getSettingValue<bool>(id);
            if (t->isToggled() != want) t->toggle(want);
        }
        if (m_maxSpr) {
            auto cur = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
            m_maxSpr->setString(cur.c_str());
        }
    }
    void onCycleMax(CCObject*) {
        static const char* opts[] = {"12","17","30","60","120","240"};
        auto cur = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
        int idx = 0;
        for (int i = 0; i < 6; ++i) if (cur == opts[i]) { idx = i; break; }
        auto next = opts[(idx + 1) % 6];
        Mod::get()->setSettingValue<std::string>("maximum-window-frames", next);
        if (m_maxSpr) m_maxSpr->setString(next);
        frame_windows::Controller::get().buildHUD();
        syncToggles();
    }
    void onLoadMacro(CCObject*) {
        if (auto* p = MacroSelectPopup::create()) p->show();
    }
    void onPlayMacro(CCObject*) {
        this->onClose(nullptr);
        MacroPlayback::start();
    }
    void onStopMacro(CCObject*) {
        MacroPlayback::stop();
    }

    bool init() {
        if (!Popup::init(455.f, 275.f, "GJ_square02.png")) return false;
        this->setID("window-counter-popup"_spr);

        if (auto* dark = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80})) {
            dark->setContentSize({430.f, 252.f});
            dark->setColor({16, 18, 26});
            dark->setOpacity(185);
            dark->setPosition(m_mainLayer->getContentSize() / 2.f);
            m_mainLayer->addChild(dark, -1);
        }
        auto size = m_mainLayer->getContentSize();
        m_root = CCMenu::create();
        m_root->setPosition({0.f, 0.f});
        m_root->setID("wc-root");
        m_mainLayer->addChild(m_root, 1);

        makeLabel(m_root, "WINDOW COUNTER", "goldFont.fnt", 0.62f, {227.f, 251.f});
        makeLabel(m_root, "real-engine frame window counter", "chatFont.fnt", 0.36f,
                  {227.f, 237.f}, {0.5f, 0.5f}, 145);

        rebuildTabs();
        rebuild();
        return true;
    }
public:
    static FrameWindowsPopup* create() {
        auto ret = new FrameWindowsPopup();
        if (ret && ret->init()) { ret->autorelease(); return ret; }
        delete ret; return nullptr;
    }
};

void openFrameWindowsPopup() {
    if (auto p = FrameWindowsPopup::create()) p->show();
}
