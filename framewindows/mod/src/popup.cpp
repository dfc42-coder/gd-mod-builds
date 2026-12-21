#include "Controller.hpp"
#include "UI.hpp"
#include "Macro.hpp"
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>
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
            "Folders: frame-windows/imports, pathfinder, window.counter, Download", "chatFont.fnt");
        hint->setScale(0.38f);
        hint->setPosition({size.width / 2.f, size.height - 42.f});
        hint->setColor({170, 180, 205});
        m_mainLayer->addChild(hint);

        if (files.empty()) {
            auto* none = CCLabelBMFont::create(
                "No macros found. Put .gdr2 / .gdr / .txt in imports or use Pathfinder Export.", "bigFont.fnt");
            none->setScale(0.32f);
            none->setAlignment(kCCTextAlignmentCenter);
            none->setPosition({size.width / 2.f, size.height / 2.f - 10.f});
            none->setColor({220, 220, 230});
            none->setWidth(340.f);
            m_mainLayer->addChild(none);
            return true;
        }

        int maxRows = 9;
        int rows = std::min<int>(static_cast<int>(files.size()), maxRows);
        for (int i = 0; i < rows; ++i) {
            auto const& path = files[i];
            std::string name = path.filename().string();
            if (name.size() > 32) name = name.substr(0, 29) + "...";
            auto* bg = CCScale9Sprite::create("square02b_001.png");
            bg->setContentSize({350.f, 28.f});
            bg->setPosition({size.width / 2.f, size.height - 68.f - i * 32.f});
            bg->setColor({38, 42, 58});
            bg->setOpacity(230);
            m_mainLayer->addChild(bg, 1);
            auto* lbl = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({32.f, size.height - 68.f - i * 32.f});
            lbl->setScale(0.36f);
            lbl->setColor({225, 230, 245});
            m_mainLayer->addChild(lbl, 2);
            auto* loadSpr = ButtonSprite::create("Load");
            loadSpr->setScale(0.45f);
            auto* loadBtn = CCMenuItemSpriteExtra::create(
                loadSpr, this, menu_selector(MacroSelectPopup::onPick));
            loadBtn->setPosition({size.width - 56.f, size.height - 68.f - i * 32.f});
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
            if (auto* parent = this->getParent()) (void)parent;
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

// xDBot-style 3-panel menu: left top "Frame Windows", left bottom "Optimization",
// right "Settings" with GD checkboxes and paged rows.
class FrameWindowsPopup : public geode::Popup {
protected:
    CCMenu* m_root = nullptr;
    CCLabelBMFont* m_pageLabel = nullptr;
    int m_page = 0;
    std::vector<CCNode*> m_pageNodes;
    std::vector<CCMenuItemToggler*> m_dots;
    ButtonSprite* m_maxSpr = nullptr;
    ButtonSprite* m_leftMaxSpr = nullptr;
    ButtonSprite* m_pageMaxSpr = nullptr;

    static CCLabelBMFont* label(CCNode* parent, const char* text, const char* font, float scale, CCPoint pos, CCPoint anchor = {0.5f, 0.5f}, GLubyte opacity = 255) {
        auto* l = CCLabelBMFont::create(text, font);
        if (!l) return nullptr;
        l->setScale(scale);
        l->setPosition(pos);
        l->setAnchorPoint(anchor);
        l->setOpacity(opacity);
        parent->addChild(l);
        return l;
    }

    static CCScale9Sprite* panel(CCNode* parent, CCPoint pos, CCPoint size, bool anchorTopLeft = true) {
        auto* bg = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        if (!bg) return nullptr;
        bg->setScale(0.7f);
        bg->setColor({0, 0, 0});
        bg->setOpacity(75);
        bg->setContentSize(size);
        if (anchorTopLeft) bg->setAnchorPoint({0, 1});
        bg->setPosition(pos);
        parent->addChild(bg);
        return bg;
    }

    CCMenuItemToggler* checkbox(CCNode* parent, char const* settingId, char const* text, CCPoint labelPos, CCPoint togglePos, float labelScale = 0.325f) {
        auto* lbl = label(parent, text, "bigFont.fnt", labelScale, labelPos, {0.f, 0.5f}, 200);
        (void)lbl;
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* t = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onToggle));
        t->setPosition(togglePos);
        t->setScale(0.555f);
        t->toggle(Mod::get()->getSettingValue<bool>(settingId));
        t->setID(settingId);
        m_root->addChild(t);
        return t;
    }

    ButtonSprite* smallButton(char const* text, CCPoint pos, SEL_MenuHandler cb) {
        auto* spr = ButtonSprite::create(text);
        spr->setScale(0.54f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, cb);
        btn->setPosition(pos);
        m_root->addChild(btn);
        return spr;
    }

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
        if (!m_root) return;
        auto* children = m_root->getChildren();
        if (!children) return;
        for (unsigned int i = 0; i < children->count(); ++i) {
            if (auto* t = typeinfo_cast<CCMenuItemToggler*>(children->objectAtIndex(i))) {
                auto id = t->getID();
                if (id.empty()) continue;
                bool want = Mod::get()->getSettingValue<bool>(id);
                if (t->isToggled() != want) t->toggle(want);
            }
        }
        auto cur = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
        if (m_leftMaxSpr) m_leftMaxSpr->setString(cur.c_str());
        if (m_pageMaxSpr) m_pageMaxSpr->setString(cur.c_str());
    }

    void onCycleMax(CCObject*) {
        static const char* opts[] = {"12","17","30","60","120","240"};
        auto cur = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
        int idx = 0;
        for (int i = 0; i < 6; ++i) if (cur == opts[i]) { idx = i; break; }
        auto next = opts[(idx + 1) % 6];
        Mod::get()->setSettingValue<std::string>("maximum-window-frames", next);
        if (m_leftMaxSpr) m_leftMaxSpr->setString(next);
        if (m_pageMaxSpr) m_pageMaxSpr->setString(next);
        frame_windows::Controller::get().buildHUD();
        syncToggles();
    }

    void onPage(CCObject* sender) {
        auto* node = static_cast<CCNode*>(sender);
        if (!node) return;
        int target = node->getTag();
        if (target >= 0) m_page = target;
        updatePage();
    }

    void onPrev(CCObject*) { m_page = (m_page + 3) % 4; updatePage(); }
    void onNext(CCObject*) { m_page = (m_page + 1) % 4; updatePage(); }

    void buildPage() {
        // rebuild rows for current page inside right panel
        for (auto* n : m_pageNodes) if (n) n->removeFromParentAndCleanup(true);
        m_pageNodes.clear();
        m_pageMaxSpr = nullptr;
        struct Row { const char* name; const char* key; };
        static const Row pages[4][6] = {
            {
                {"Show Rings:", "show-rings"},
                {"Show Counters:", "show-counters"},
                {"Ding Sounds:", "ding-sounds"},
                {"Hide Trails / Ghosts:", "hide-trails"},
                {"Auto Load + Play Macro:", "auto-macro"},
                {"CBF Frame Window Mode:", "cbf-mode"},
            },
            {
                {"Layout Mode:", "layout-mode"},
                {"Optimize Measuring:", "optimize-measuring"},
                {"Hide Particles:", "hide-particles"},
                {"Disable Shaders:", "disable-shaders"},
                {"Disable Glow:", "no-glow"},
                {"No Effect Circles / Flashes:", "no-effect-circles"},
            },
            {
                {"Disable Camera Shake:", "disable-camera-shake"},
                {"Disable Camera Move:", "disable-camera-move"},
                {"Disable Camera Zoom:", "disable-camera-zoom"},
                {"Hide Death Effects:", "hide-death-effects"},
                {"Hide Spawn Effect:", "hide-spawn-effect"},
                {"Hide Portal Effect:", "hide-portal-effect"},
            },
            {
                {"Max Window:", ""},
                {"Lock Delta (240 TPS):", "lock-delta"},
                {"", ""},
                {"", ""},
                {"", ""},
                {"", ""},
            },
        };
        static const float ys[6] = {76.5f, 47.5f, 18.5f, -11.5f, -40.5f, -69.5f};
        int p = m_page % 4;
        for (int i = 0; i < 6; ++i) {
            auto const& row = pages[p][i];
            if (!row.name[0]) continue;
            if (row.key[0]) {
                auto* lbl = label(m_root, row.name, "bigFont.fnt", 0.325f, {19.f, ys[i]}, {0.f, 0.5f}, 200);
                if (lbl) m_pageNodes.push_back(lbl);
                auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
                auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
                auto* t = CCMenuItemToggler::create(
                    off, on, this, menu_selector(FrameWindowsPopup::onToggle));
                t->setPosition({175.f, ys[i]});
                t->setScale(0.555f);
                t->toggle(Mod::get()->getSettingValue<bool>(row.key));
                t->setID(row.key);
                m_root->addChild(t);
                m_pageNodes.push_back(t);
            } else {
                auto* lbl = label(m_root, row.name, "bigFont.fnt", 0.325f, {19.f, ys[i]}, {0.f, 0.5f}, 200);
                if (lbl) m_pageNodes.push_back(lbl);
                auto* spr = ButtonSprite::create(
                    Mod::get()->getSettingValue<std::string>("maximum-window-frames").c_str());
                spr->setScale(0.48f);
                auto* btn = CCMenuItemSpriteExtra::create(
                    spr, this, menu_selector(FrameWindowsPopup::onCycleMax));
                btn->setPosition({175.f, ys[i]});
                m_root->addChild(btn);
                m_pageNodes.push_back(btn);
                m_pageMaxSpr = spr;
            }
        }
    }

    void updatePage() {
        buildPage();
        if (m_pageLabel) {
            m_pageLabel->setString(fmt::format("{} / 4", (m_page % 4) + 1).c_str());
        }
        if (auto* dots = m_root ? m_root->getChildByID("page-dots") : nullptr) {
            unsigned int idx = 0;
            for (unsigned int i = 0; i < dots->getChildrenCount(); ++i) {
                auto* node = typeinfo_cast<CCSprite*>(dots->getChildByIndex(i));
                if (!node) continue;
                bool active = static_cast<int>(idx) == (m_page % 4);
                node->setScale(active ? 0.4f : 0.3f);
                node->setOpacity(active ? 255 : 70);
                ++idx;
            }
        }
    }

    bool init() {
        if (!Popup::init(455.f, 271.f, "GJ_square02.png")) return false;
        this->setID("window-counter-popup"_spr);
        auto size = m_mainLayer->getContentSize();
        m_root = CCMenu::create();
        m_root->setPosition(size / 2.f);
        m_root->setID("xdbot-root");
        m_mainLayer->addChild(m_root, 1);

        // ---- 3 dark panels identical geometry to xDBot ----
        panel(m_root, {-212.f, 121.f}, {275.f, 151.f});
        panel(m_root, {-212.f, 0.f}, {275.f, 169.f});
        panel(m_root, {103.f, 2.f}, {313.f, 339.f}, false);

        // ================= LEFT TOP: Frame Windows =================
        label(m_root, "Window Counter", "goldFont.fnt", 0.52f, {-116.5f, 112.f});
        label(m_root, "xDBot UI", "chatFont.fnt", 0.42f, {-201.f, 109.f}, {0.f, 0.5f}, 120);

        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* ringT = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onToggle));
        ringT->setPosition({-161.5f, 78.f});
        ringT->setScale(0.775f);
        ringT->toggle(Mod::get()->getSettingValue<bool>("show-rings"));
        ringT->setID("show-rings");
        m_root->addChild(ringT);

        auto* on2 = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off2 = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* cntT = CCMenuItemToggler::create(off2, on2, this, menu_selector(FrameWindowsPopup::onToggle));
        cntT->setPosition({-74.5f, 78.f});
        cntT->setScale(0.775f);
        cntT->toggle(Mod::get()->getSettingValue<bool>("show-counters"));
        cntT->setID("show-counters");
        m_root->addChild(cntT);

        label(m_root, "Rings", "bigFont.fnt", 0.325f, {-161.5f, 60.f});
        label(m_root, "Counters", "bigFont.fnt", 0.325f, {-74.5f, 60.f});

        auto* loadSpr = ButtonSprite::create("Load");
        loadSpr->setScale(0.54f);
        auto* loadBtn = CCMenuItemSpriteExtra::create(
            loadSpr, this, menu_selector(FrameWindowsPopup::onLoadMacro));
        loadBtn->setPosition({-176.f, 34.f});
        m_root->addChild(loadBtn);

        auto* playSpr = ButtonSprite::create("Play");
        playSpr->setScale(0.54f);
        auto* playBtn = CCMenuItemSpriteExtra::create(
            playSpr, this, menu_selector(FrameWindowsPopup::onPlayMacro));
        playBtn->setPosition({-115.f, 34.f});
        m_root->addChild(playBtn);

        auto* stopSpr = ButtonSprite::create("Stop");
        stopSpr->setScale(0.54f);
        auto* stopBtn = CCMenuItemSpriteExtra::create(
            stopSpr, this, menu_selector(FrameWindowsPopup::onStopMacro));
        stopBtn->setPosition({-54.f, 34.f});
        m_root->addChild(stopBtn);

        auto macroText = MacroPlayback::hasMacro()
            ? fmt::format("Macro: {} ({} inputs)", MacroPlayback::macroName(), MacroPlayback::macroCount())
            : std::string("Macro: none loaded");
        label(m_root, macroText.c_str(), "chatFont.fnt", 0.34f, {-198.f, 14.f}, {0.f, 0.5f}, 140);

        // ================= LEFT BOTTOM: Optimization =================
        label(m_root, "Optimization", "goldFont.fnt", 0.56f, {-116.5f, -9.f});
        struct OptRow { const char* name; const char* key; };
        static const OptRow opts[4] = {
            {"Layout Mode:", "layout-mode"},
            {"Optimize Measuring:", "optimize-measuring"},
            {"Hide Trails:", "hide-trails"},
            {"No Camera Shake:", "disable-camera-shake"},
        };
        static const float oy[4] = {-41.f, -62.f, -83.f, -104.f};
        for (int i = 0; i < 4; ++i) {
            label(m_root, opts[i].name, "bigFont.fnt", 0.265f, {-198.f, oy[i]}, {0.f, 0.5f}, 190);
            auto* o = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
            auto* f = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
            auto* t = CCMenuItemToggler::create(f, o, this, menu_selector(FrameWindowsPopup::onToggle));
            t->setPosition({-48.f, oy[i]});
            t->setScale(0.47f);
            t->toggle(Mod::get()->getSettingValue<bool>(opts[i].key));
            t->setID(opts[i].key);
            m_root->addChild(t);
        }

        // ================= RIGHT: Settings =================
        label(m_root, "Settings", "goldFont.fnt", 0.7f, {103.f, 111.f});

        // xDBot settings panel separators (chatFont underscores)
        for (int i = 0; i < 7; ++i) {
            if (auto* div = CCLabelBMFont::create("_______________________", "chatFont.fnt")) {
                div->setPosition({103.f, 97.f - i * 29.f});
                div->setColor({0, 0, 0});
                div->setOpacity(80);
                m_root->addChild(div, 0);
            }
        }
        // xDBot page dots centered around x=103, y=96.5
        auto* dotsMenu = CCMenu::create();
        dotsMenu->setPosition({0.f, 0.f});
        dotsMenu->setID("page-dots");
        m_root->addChild(dotsMenu);
        for (int i = 0; i < 4; ++i) {
            auto* dot = CCSprite::create("smallDot.png");
            dot->setPosition({88.f + i * 10.f, 96.5f});
            dot->setScale(i == 0 ? 0.4f : 0.3f);
            dot->setOpacity(i == 0 ? 255 : 70);
            dotsMenu->addChild(dot);
        }
        // xDBot side arrows: left (-5,0), right flipped at (209,4.3)
        auto* prev = CCMenuItemSpriteExtra::create(
            CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"),
            this, menu_selector(FrameWindowsPopup::onPrev));
        prev->setScale(0.58f);
        prev->setPosition({-5.f, 0.f});
        m_root->addChild(prev);
        auto* nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        nextSpr->setScaleX(-0.58f);
        nextSpr->setScaleY(0.58f);
        auto* next = CCMenuItemSpriteExtra::create(
            nextSpr, this, menu_selector(FrameWindowsPopup::onNext));
        next->setPosition({209.f, 4.3f});
        m_root->addChild(next);

        auto* resetSpr = ButtonSprite::create("Recount");
        resetSpr->setScale(0.54f);
        auto* resetBtn = CCMenuItemSpriteExtra::create(
            resetSpr, this, menu_selector(FrameWindowsPopup::onRecount));
        resetBtn->setPosition({40.f, -100.f});
        m_root->addChild(resetBtn);

        auto* closeSpr = ButtonSprite::create("Close");
        closeSpr->setScale(0.54f);
        auto* closeBtn = CCMenuItemSpriteExtra::create(
            closeSpr, this, menu_selector(FrameWindowsPopup::onClosePopup));
        closeBtn->setPosition({148.f, -100.f});
        m_root->addChild(closeBtn);

        buildPage();
        updatePage();
        return true;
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

    void onToggleSounds(CCObject*) {
        bool v = !Mod::get()->getSettingValue<bool>("ding-sounds");
        Mod::get()->setSettingValue<bool>("ding-sounds", v);
        syncToggles();
    }
    void onMoreSettings(CCObject*) {
        auto* pl = PlayLayer::get();
        if (pl) frame_windows::Controller::get().pauseEnd(pl);
        geode::openSettingsPopup(Mod::get());
    }
    void onRecount(CCObject*) {
        frame_windows::Controller::get().buildHUD();
    }
    void onClosePopup(CCObject*) {
        this->onClose(nullptr);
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
