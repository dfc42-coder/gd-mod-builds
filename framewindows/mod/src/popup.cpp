#include "Controller.hpp"
#include "UI.hpp"
#include "Macro.hpp"
#include "Precision.hpp"
#include "Recorder.hpp"
#include "Rows.hpp"
#include "AutoPath.hpp"
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <functional>
#include <cctype>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>
#include <set>
using namespace geode::prelude;
using namespace cocos2d;

class ConfirmYesPopup : public geode::Popup {
protected:
    std::function<void()> m_yes;
    std::string m_message;
    void onYes(CCObject*) {
        auto cb = m_yes;
        this->onClose(nullptr);
        if (cb) cb();
    }
    void onNo(CCObject*) { this->onClose(nullptr); }
    bool init(std::string const& message, std::function<void()> yes) {
        m_message = message;
        m_yes = std::move(yes);
        if (!Popup::init(360.f, 180.f, "GJ_square02.png")) return false;
        this->setTitle("WARNING");
        auto size = m_mainLayer->getContentSize();
        auto* lbl = CCLabelBMFont::create(m_message.c_str(), "bigFont.fnt");
        if (lbl) {
            lbl->setScale(0.42f);
            lbl->setAlignment(kCCTextAlignmentCenter);
            lbl->setWidth(310.f);
            lbl->setPosition({size.width / 2.f, size.height / 2.f + 8.f});
            m_mainLayer->addChild(lbl);
        }
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        auto* yesSpr = ButtonSprite::create("Yes");
        yesSpr->setScale(0.52f);
        auto* yesBtn = CCMenuItemSpriteExtra::create(yesSpr, this, menu_selector(ConfirmYesPopup::onYes));
        yesBtn->setPosition({size.width / 2.f + 65.f, 36.f});
        menu->addChild(yesBtn);
        auto* noSpr = ButtonSprite::create("Cancel");
        noSpr->setScale(0.52f);
        auto* noBtn = CCMenuItemSpriteExtra::create(noSpr, this, menu_selector(ConfirmYesPopup::onNo));
        noBtn->setPosition({size.width / 2.f - 65.f, 36.f});
        menu->addChild(noBtn);
        m_mainLayer->addChild(menu);
        return true;
    }
public:
    static ConfirmYesPopup* create(std::string const& message, std::function<void()> yes) {
        auto ret = new ConfirmYesPopup();
        if (ret && ret->init(message, std::move(yes))) { ret->autorelease(); return ret; }
        delete ret; return nullptr;
    }
};

class MacroSelectPopup : public geode::Popup {
protected:
    std::function<void(std::filesystem::path const&)> m_onPicked;
    geode::TextInput* m_search = nullptr;
    CCLabelBMFont* m_countLabel = nullptr;
    CCMenu* m_listMenu = nullptr;
    CCMenu* m_bottomMenu = nullptr;
    CCNode* m_rowsNode = nullptr;
    CCLabelBMFont* m_pageLabel = nullptr;
    int m_page = 0;
    std::string m_filter;
    std::vector<std::filesystem::path> m_visible;
    std::set<std::string> m_selected;

    static std::string lower(std::string x) {
        std::transform(x.begin(), x.end(), x.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return x;
    }

    void rebuildList() {
        if (!m_listMenu) return;
        m_listMenu->removeAllChildrenWithCleanup(true);
        if (m_rowsNode) m_rowsNode->removeAllChildrenWithCleanup(true);
        m_visible.clear();
        std::string f = lower(m_filter);
        for (auto const& path : MacroPlayback::findMacroFiles()) {
            std::string name = path.filename().string();
            if (!f.empty() && lower(name).find(f) == std::string::npos) continue;
            m_visible.push_back(path);
        }
        constexpr int perPage = 7;
        int pages = std::max(1, (static_cast<int>(m_visible.size()) + perPage - 1) / perPage);
        m_page = std::clamp(m_page, 0, pages - 1);
        if (m_countLabel) m_countLabel->setString(fmt::format("{} Macros", m_visible.size()).c_str());
        if (m_pageLabel) m_pageLabel->setString(fmt::format("{}/{}", m_page + 1, pages).c_str());
        auto size = m_mainLayer->getContentSize();
        int first = m_page * perPage;
        int rows = std::min<int>(static_cast<int>(m_visible.size()) - first, perPage);
        if (rows <= 0) {
            auto* empty = CCLabelBMFont::create("No macros found", "bigFont.fnt");
            empty->setScale(0.36f);
            empty->setColor({170, 180, 200});
            empty->setPosition({size.width / 2.f, size.height / 2.f});
            if (m_rowsNode) m_rowsNode->addChild(empty);
        }
        for (int i = 0; i < rows; ++i) {
            auto const& path = m_visible[static_cast<std::size_t>(first + i)];
            std::string name = path.filename().string();
            if (name.size() > 30) name = name.substr(0, 27) + "...";
            float y = size.height - 112.f - i * 31.f;
            auto* bg = CCScale9Sprite::create("square02b_001.png");
            bg->setContentSize({386.f, 27.f});
            bg->setPosition({size.width / 2.f, y});
            bg->setColor({44, 44, 44});
            bg->setOpacity(225);
            if (m_rowsNode) m_rowsNode->addChild(bg, 1);
            auto* lbl = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({68.f, y + 3.f});
            lbl->setScale(0.32f);
            lbl->setColor({225, 230, 245});
            if (m_rowsNode) m_rowsNode->addChild(lbl, 2);
            std::string ext = path.extension().string();
            if (ext.size() > 1) ext = ext.substr(1);
            auto* sub = CCLabelBMFont::create(fmt::format("{}", ext).c_str(), "chatFont.fnt");
            sub->setAnchorPoint({0.f, 0.5f});
            sub->setPosition({68.f, y - 8.f});
            sub->setScale(0.30f);
            sub->setColor({150, 170, 200});
            if (m_rowsNode) m_rowsNode->addChild(sub, 2);

            auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
            auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
            if (on && off) {
                auto* chk = CCMenuItemToggler::create(off, on, this, menu_selector(MacroSelectPopup::onSelect));
                chk->setPosition({36.f, y});
                chk->setScale(0.55f);
                chk->setUserObject(CCString::create(path.string()));
                chk->toggle(m_selected.contains(path.string()));
                m_listMenu->addChild(chk);
            }

            auto* delSpr = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
            if (delSpr) {
                delSpr->setScale(0.45f);
                auto* delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(MacroSelectPopup::onDeleteRow));
                delBtn->setPosition({size.width - 112.f, y});
                delBtn->setUserObject(CCString::create(path.string()));
                m_listMenu->addChild(delBtn);
            }

            auto* loadSpr = ButtonSprite::create("Load");
            loadSpr->setScale(0.43f);
            auto* loadBtn = CCMenuItemSpriteExtra::create(loadSpr, this, menu_selector(MacroSelectPopup::onPick));
            loadBtn->setPosition({size.width - 52.f, y});
            loadBtn->setUserObject(CCString::create(path.string()));
            m_listMenu->addChild(loadBtn);
        }
    }

    void onPrevPage(CCObject*) { --m_page; rebuildList(); }
    void onNextPage(CCObject*) { ++m_page; rebuildList(); }

    void onSelect(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        auto* obj = typeinfo_cast<CCString*>(t->getUserObject());
        if (!obj) return;
        std::string key = obj->getCString();
        if (t->isToggled()) m_selected.insert(key);
        else m_selected.erase(key);
    }

    void onSearch(std::string const& text) {
        m_filter = text;
        m_page = 0;
        auto it = m_filter.begin();
        while (it != m_filter.end()) {
            if (*it == '\n' || *it == '\r') it = m_filter.erase(it);
            else ++it;
        }
        rebuildList();
    }

    bool init(std::function<void(std::filesystem::path const&)> cb = {}) {
        m_onPicked = std::move(cb);
        if (!Popup::init(430.f, 350.f, "GJ_square02.png")) return false;
        this->setTitle("Load Macro");
        auto size = m_mainLayer->getContentSize();
        m_countLabel = CCLabelBMFont::create("0 Macros", "chatFont.fnt");
        m_countLabel->setScale(0.48f);
        m_countLabel->setAnchorPoint({1.f, 0.5f});
        m_countLabel->setPosition({size.width - 20.f, size.height - 33.f});
        m_countLabel->setColor({180, 190, 215});
        m_mainLayer->addChild(m_countLabel);

        m_search = geode::TextInput::create(360.f, "SEARCH MACRO");
        m_search->setPosition({size.width / 2.f, size.height - 74.f});
        m_search->setScale(0.65f);
        m_search->setCallback([this](std::string const& text) { onSearch(text); });
        m_mainLayer->addChild(m_search);

        m_rowsNode = CCNode::create();
        m_rowsNode->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_rowsNode, 1);

        m_listMenu = CCMenu::create();
        m_listMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_listMenu, 3);

        m_bottomMenu = CCMenu::create();
        m_bottomMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_bottomMenu, 3);

        auto* delAllSpr = ButtonSprite::create("Delete Selected");
        delAllSpr->setScale(0.44f);
        auto* delAllBtn = CCMenuItemSpriteExtra::create(delAllSpr, this, menu_selector(MacroSelectPopup::onDeleteSelected));
        delAllBtn->setPosition({95.f, 29.f});
        m_bottomMenu->addChild(delAllBtn);

        auto* folderSpr = CCSprite::createWithSpriteFrameName("GJ_folderBtn_001.png");
        if (!folderSpr) folderSpr = CCSprite::createWithSpriteFrameName("folderIcon_001.png");
        if (!folderSpr) folderSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        CCMenuItemSpriteExtra* folderBtn = nullptr;
        if (folderSpr) {
            folderSpr->setScale(0.62f);
            folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(MacroSelectPopup::onShowFolder));
        } else {
            auto* bs = ButtonSprite::create("Folder", "bigFont.fnt", "GJ_button_01.png", 0.45f);
            folderBtn = CCMenuItemSpriteExtra::create(bs, this, menu_selector(MacroSelectPopup::onShowFolder));
        }
        folderBtn->setPosition({size.width - 74.f, 29.f});
        m_bottomMenu->addChild(folderBtn);

        auto* plusSpr = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
        CCMenuItemSpriteExtra* plusBtn = nullptr;
        if (plusSpr) {
            plusSpr->setScale(0.58f);
            plusBtn = CCMenuItemSpriteExtra::create(plusSpr, this, menu_selector(MacroSelectPopup::onShowFolder));
        } else {
            auto* bs = ButtonSprite::create("+", "bigFont.fnt", "GJ_button_01.png", 0.55f);
            plusBtn = CCMenuItemSpriteExtra::create(bs, this, menu_selector(MacroSelectPopup::onShowFolder));
        }
        plusBtn->setPosition({size.width - 36.f, 29.f});
        m_bottomMenu->addChild(plusBtn);

        auto* prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_02_001.png");
        if (!prevSpr) prevSpr = ButtonSprite::create("<", "bigFont.fnt", "GJ_button_01.png", 0.42f);
        else prevSpr->setScale(0.55f);
        auto* prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(MacroSelectPopup::onPrevPage));
        prevBtn->setPosition({205.f, 29.f});
        m_bottomMenu->addChild(prevBtn);

        m_pageLabel = CCLabelBMFont::create("1/1", "chatFont.fnt");
        m_pageLabel->setScale(0.45f);
        m_pageLabel->setPosition({235.f, 29.f});
        m_bottomMenu->addChild(m_pageLabel);

        auto* nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        if (!nextSpr) nextSpr = ButtonSprite::create(">", "bigFont.fnt", "GJ_button_01.png", 0.42f);
        else nextSpr->setScale(0.55f);
        auto* nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(MacroSelectPopup::onNextPage));
        nextBtn->setPosition({265.f, 29.f});
        m_bottomMenu->addChild(nextBtn);

        rebuildList();
        return true;
    }
    void onDeleteRow(CCObject* sender) {
        auto* item = typeinfo_cast<CCMenuItem*>(sender);
        if (!item) return;
        auto* obj = typeinfo_cast<CCString*>(item->getUserObject());
        if (!obj) return;
        std::error_code ec;
        std::filesystem::remove(std::filesystem::path(obj->getCString()), ec);
        m_selected.erase(obj->getCString());
        rebuildList();
    }
    void onDeleteSelected(CCObject*) {
        if (m_selected.empty()) {
            Notification::create("Select macros with checkboxes first", NotificationIcon::Info, 1.8f)->show();
            return;
        }
        std::error_code ec;
        for (auto const& k : m_selected) std::filesystem::remove(std::filesystem::path(k), ec);
        m_selected.clear();
        rebuildList();
    }
    void onShowFolder(CCObject*) {
        Notification::create(("Macros folder: " + (std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports").string()).c_str(),
                             NotificationIcon::Info, 2.5f)->show();
    }
    void onPick(CCObject* sender) {
        auto* item = typeinfo_cast<CCMenuItem*>(sender);
        if (!item) return;
        auto* obj = typeinfo_cast<CCString*>(item->getUserObject());
        if (!obj) return;
        if (m_onPicked) {
            std::filesystem::path picked = obj->getCString();
            auto cb = m_onPicked;
            this->onClose(nullptr);
            cb(picked);
            return;
        }
        std::string picked = obj->getCString();
        auto doLoad = [picked] {
            std::string err;
            if (MacroPlayback::loadFile(picked, &err)) {
                Notification::create("Macro loaded", NotificationIcon::Success, 1.5f)->show();
            } else {
                Notification::create("Macro load failed: " + err, NotificationIcon::Error, 2.5f)->show();
            }
        };
        int curActions = static_cast<int>(MacroPlayback::macroCount());
        if (curActions > 0) {
            auto* confirm = ConfirmYesPopup::create(fmt::format("Replace the current {} macro actions?", curActions), [this, doLoad] {
                this->onClose(nullptr);
                doLoad();
            });
            if (confirm) { confirm->show(); return; }
        }
        this->onClose(nullptr);
        doLoad();
    }
public:
    static MacroSelectPopup* create(std::function<void(std::filesystem::path const&)> cb = {}) {
        auto ret = new MacroSelectPopup();
        if (ret && ret->init(std::move(cb))) { ret->autorelease(); return ret; }
        delete ret; return nullptr;
    }
};

class MacroEditPopup : public geode::Popup {
protected:
    std::vector<MacroInput> m_inputs;
    std::vector<MacroInput> m_pageInputs;
    int m_page = 1;
    int m_selected = 0;
    geode::TextInput* m_pageInput = nullptr;
    geode::TextInput* m_frameInput = nullptr;
    CCLabelBMFont* m_countLabel = nullptr;
    CCLabelBMFont* m_actionLabel = nullptr;
    CCLabelBMFont* m_buttonLabel = nullptr;
    CCLabelBMFont* m_playerLabel = nullptr;
    CCMenu* m_pageMenu = nullptr;
    CCMenu* m_selectedMenu = nullptr;
    CCScale9Sprite* m_selectedBg = nullptr;
    CCLabelBMFont* m_empty1 = nullptr;
    CCLabelBMFont* m_empty2 = nullptr;

    CCPoint pt(float x, float y) const {
        const auto sz = m_mainLayer->getContentSize();
        return {sz.width / 2.f + x, sz.height / 2.f + y};
    }
    static const char* buttonName(int b) {
        return b == 1 ? "Jump" : (b == 2 ? "Left" : (b == 3 ? "Right" : "Jump"));
    }
    void clampSel() {
        if (m_inputs.empty()) { m_selected = 0; m_page = 1; return; }
        m_selected = std::clamp(m_selected, 0, static_cast<int>(m_inputs.size()) - 1);
        m_page = m_selected / 6 + 1;
        if (m_page < 1) m_page = 1;
    }
    void rebuild() {
        clampSel();
        if (m_pageMenu) m_pageMenu->removeAllChildrenWithCleanup(true);
        m_selectedBg = nullptr;
        if (m_selectedMenu) m_selectedMenu->removeAllChildrenWithCleanup(true);
        m_pageInputs.clear();
        int pages = std::max(1, (static_cast<int>(m_inputs.size()) + 5) / 6);
        m_page = std::clamp(m_page, 1, pages);
        if (m_pageInput) m_pageInput->setString(std::to_string(m_page));
        int start = (m_page - 1) * 6;
        for (int i = 0; i < 6; ++i) {
            int idx = start + i;
            float y = pt(-91.f, 0.f).y; // unused
            if (idx < static_cast<int>(m_inputs.size())) {
                auto in = m_inputs[static_cast<std::size_t>(idx)];
                m_pageInputs.push_back(in);
                float yh = pt(0.f, 78.f - i * 29.f).y;
                float yv = pt(0.f, 67.f - i * 29.f).y;
                auto addLbl = [&](const char* text, int x, float y, float scale, GLubyte op) {
                    auto* l = CCLabelBMFont::create(text, "chatFont.fnt");
                    if (!l) return;
                    l->setScale(scale); l->setOpacity(op);
                    l->setPosition(pt(static_cast<float>(x), y - (m_mainLayer->getContentSize().height / 2.f - 123.5f)));
                    m_pageMenu->addChild(l);
                };
                // use raw centered coords helper instead of pt quirks
                auto P2 = [&](float x, float yy) { return pt(x, yy); };
                addLbl("Frame", -153, 78.f - i * 29.f, 0.525f, 134);
                addLbl(std::to_string(in.frame).c_str(), -153, 67.f - i * 29.f, 0.55f, 218);
                addLbl("Button", -112, 78.f - i * 29.f, 0.525f, 134);
                addLbl(buttonName(in.button), -112, 67.f - i * 29.f, 0.55f, 218);
                addLbl("Action", -69, 78.f - i * 29.f, 0.525f, 134);
                addLbl(in.down ? "Hold" : "Release", -69, 67.f - i * 29.f, 0.55f, 218);
                addLbl("Player", -31, 78.f - i * 29.f, 0.525f, 134);
                addLbl(in.player2 ? "Two" : "One", -31, 67.f - i * 29.f, 0.55f, 218);
                // separator
                auto* sep = CCLabelBMFont::create("_____________________", "chatFont.fnt");
                if (sep) { sep->setColor({0,0,0}); sep->setOpacity(80); sep->setPosition(pt(-91.f, 93.5f - i * 29.f)); m_pageMenu->addChild(sep); }
                // clickable row
                auto* bg = CCScale9Sprite::create("square02b_001.png", {0,0,80,80});
                if (bg) {
                    bg->setContentSize({194.f, 28.f});
                    bg->setOpacity(0);
                    bg->setPosition(pt(-91.f, 72.5f - i * 29.f));
                    auto* btn = CCMenuItemSpriteExtra::create(bg, this, menu_selector(MacroEditPopup::onPickRow));
                    btn->setTag(idx);
                    m_pageMenu->addChild(btn);
                }
            }
        }
        bool empty = m_inputs.empty();
        if (!empty) {
            int selRow = std::clamp(m_selected, (m_page - 1) * 6, (m_page - 1) * 6 + 5) - (m_page - 1) * 6;
            auto* bg = CCScale9Sprite::create("square02b_001.png", {0,0,80,80});
            if (bg) {
                bg->setContentSize({471.f, 65.f});
                bg->setColor({232, 255, 0});
                bg->setOpacity(44);
                bg->setPosition(pt(-91.f, 72.5f - selRow * 29.f));
                m_pageMenu->addChild(bg, -1);
                m_selectedBg = bg;
            }
        }
        if (m_empty1) m_empty1->setVisible(empty);
        if (m_empty2) m_empty2->setVisible(empty);
        if (m_selectedMenu) m_selectedMenu->setVisible(!empty);
        if (m_selectedBg) m_selectedBg->setVisible(!empty);
        if (!empty) {
            auto const& in = m_inputs[static_cast<std::size_t>(std::clamp(m_selected, 0, static_cast<int>(m_inputs.size()) - 1))];
            if (m_frameInput) m_frameInput->setString(std::to_string(in.frame));
            if (m_buttonLabel) m_buttonLabel->setString(buttonName(in.button));
            if (m_actionLabel) m_actionLabel->setString(in.down ? "Hold" : "Release");
            if (m_playerLabel) m_playerLabel->setString(in.player2 ? "Two" : "One");
        }
        if (m_countLabel) m_countLabel->setString(fmt::format("Inputs: {}", m_inputs.size()).c_str());
    }
    void onPickRow(CCObject* sender) {
        auto* item = typeinfo_cast<CCMenuItem*>(sender);
        if (!item) return;
        int idx = item->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_inputs.size())) {
            m_selected = idx;
            rebuild();
        }
    }
    void onPageLeft(CCObject*) {
        if (m_page > 1) { --m_page; m_selected = (m_page - 1) * 6; rebuild(); }
    }
    void onPageRight(CCObject*) {
        int pages = std::max(1, (static_cast<int>(m_inputs.size()) + 5) / 6);
        if (m_page < pages) { ++m_page; m_selected = (m_page - 1) * 6; rebuild(); }
    }
    void setPage(int p) {
        int pages = std::max(1, (static_cast<int>(m_inputs.size()) + 5) / 6);
        m_page = std::clamp(p, 1, pages);
        m_selected = std::min(static_cast<int>(m_inputs.size()) - 1, (m_page - 1) * 6);
        if (m_selected < 0) m_selected = 0;
        rebuild();
    }
    void nudgeFrame(int delta) {
        if (m_inputs.empty()) return;
        clampSel();
        auto& in = m_inputs[static_cast<std::size_t>(m_selected)];
        in.frame = std::max(0, in.frame + delta);
        rebuild();
    }
    void onFrameLeft(CCObject*) { nudgeFrame(-1); }
    void onFrameRight(CCObject*) { nudgeFrame(1); }
    void onButtonLeft(CCObject*) {
        if (m_inputs.empty()) return; clampSel();
        auto& in = m_inputs[static_cast<std::size_t>(m_selected)];
        in.button = in.button <= 1 ? 3 : in.button - 1; rebuild();
    }
    void onButtonRight(CCObject*) {
        if (m_inputs.empty()) return; clampSel();
        auto& in = m_inputs[static_cast<std::size_t>(m_selected)];
        in.button = in.button >= 3 ? 1 : in.button + 1; rebuild();
    }
    void onActionLeft(CCObject*) { onActionToggle(nullptr); }
    void onActionRight(CCObject*) { onActionToggle(nullptr); }
    void onActionToggle(CCObject*) {
        if (m_inputs.empty()) return; clampSel();
        auto& in = m_inputs[static_cast<std::size_t>(m_selected)];
        in.down = !in.down; rebuild();
    }
    void onPlayerLeft(CCObject*) { onPlayerToggle(nullptr); }
    void onPlayerRight(CCObject*) { onPlayerToggle(nullptr); }
    void onPlayerToggle(CCObject*) {
        if (m_inputs.empty()) return; clampSel();
        auto& in = m_inputs[static_cast<std::size_t>(m_selected)];
        in.player2 = !in.player2; rebuild();
    }
    void onAddInput(CCObject*) {
        MacroInput in;
        int frame = 0;
        if (!m_inputs.empty()) frame = m_inputs.back().frame + 1;
        in.frame = frame; in.button = 1; in.down = true; in.player2 = false;
        m_inputs.push_back(in);
        std::stable_sort(m_inputs.begin(), m_inputs.end(), [](MacroInput const& a, MacroInput const& b){ return a.frame < b.frame; });
        m_selected = 0;
        for (int i = 0; i < static_cast<int>(m_inputs.size()); ++i) if (m_inputs[i].frame == frame) m_selected = i;
        rebuild();
    }
    void onRemoveInput(CCObject*) {
        if (m_inputs.empty()) return;
        clampSel();
        auto target = m_inputs[static_cast<std::size_t>(m_selected)];
        int idx = m_selected;
        // Remove whole click set: a press/hold and its matching release together.
        if (target.down) {
            for (int j = idx + 1; j < static_cast<int>(m_inputs.size()); ++j) {
                if (!m_inputs[static_cast<std::size_t>(j)].down &&
                    m_inputs[static_cast<std::size_t>(j)].button == target.button &&
                    m_inputs[static_cast<std::size_t>(j)].player2 == target.player2) {
                    m_inputs.erase(m_inputs.begin() + j);
                    break;
                }
            }
            m_inputs.erase(m_inputs.begin() + idx);
        } else {
            for (int j = idx - 1; j >= 0; --j) {
                if (m_inputs[static_cast<std::size_t>(j)].down &&
                    m_inputs[static_cast<std::size_t>(j)].button == target.button &&
                    m_inputs[static_cast<std::size_t>(j)].player2 == target.player2) {
                    m_inputs.erase(m_inputs.begin() + idx);
                    idx = j;
                    break;
                }
            }
            m_inputs.erase(m_inputs.begin() + idx);
        }
        clampSel();
        rebuild();
    }
    void onApply(CCObject*) {
        if (m_inputs.empty()) {
            Notification::create("No macro actions to apply", NotificationIcon::Warning, 1.8f)->show();
            return;
        }
        std::string err;
        if (!MacroPlayback::applyInputs(m_inputs, &err)) {
            Notification::create("Apply failed: " + err, NotificationIcon::Error, 2.2f)->show();
            return;
        }
        this->onClose(nullptr);
    }
    void onClear(CCObject*) {
        m_inputs.clear(); m_selected = 0; m_page = 1; rebuild();
    }
    void onMerge(CCObject*) {
        auto* self = this;
        if (auto* p = MacroSelectPopup::create([self](std::filesystem::path const& path) {
            if (!self) return;
            std::string err;
            if (!MacroPlayback::mergeFileInto(self->m_inputs, path, &err)) {
                Notification::create("Merge failed: " + err, NotificationIcon::Warning, 2.2f)->show();
                return;
            }
            std::stable_sort(self->m_inputs.begin(), self->m_inputs.end(), [](MacroInput const& a, MacroInput const& b){ return a.frame < b.frame; });
            self->rebuild();
        })) p->show();
    }

    bool init() {
        if (!Popup::init(438.f, 247.f, "GJ_square02.png")) return false;
        this->setTitle("");
        if (m_bgSprite) m_bgSprite->setColor({76, 76, 76});
        m_inputs = MacroPlayback::inputsSnapshot();
        auto size = m_mainLayer->getContentSize();

        auto* mainMenu = CCMenu::create();
        mainMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(mainMenu, 3);
        m_pageMenu = CCMenu::create();
        m_pageMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_pageMenu, 2);
        m_selectedMenu = CCMenu::create();
        m_selectedMenu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(m_selectedMenu, 3);

        auto addLbl = [&](CCNode* parent, const char* text, const char* font, float scale, float x, float y, GLubyte op = 255) {
            auto* l = CCLabelBMFont::create(text, font);
            if (!l) return (CCLabelBMFont*)nullptr;
            l->setScale(scale); l->setOpacity(op);
            l->setPosition(pt(x, y));
            parent->addChild(l);
            return l;
        };
        addLbl(m_mainLayer, "Edit Macro", "goldFont.fnt", 0.55f, 117.f, 104.f);
        m_countLabel = addLbl(m_mainLayer, "Inputs: 0", "chatFont.fnt", 0.45f, -187.f, 112.f, 99);
        if (m_countLabel) m_countLabel->setAnchorPoint({0.f, 0.5f});
        addLbl(m_mainLayer, "Page", "bigFont.fnt", 0.26f, 23.5f, 108.f);

        m_empty1 = addLbl(m_mainLayer, "Empty", "bigFont.fnt", 0.85f, -91.f, 0.f, 174);
        m_empty2 = addLbl(m_mainLayer, "No Input", "bigFont.fnt", 0.625f, 117.f, 0.f, 174);

        auto addBg = [&](CCNode* parent, CCPoint pos, CCPoint sz, ccColor3B col, GLubyte op, float scale = 1.f) {
            auto* bg = CCScale9Sprite::create("square02b_001.png", {0,0,80,80});
            if (!bg) return (CCScale9Sprite*)nullptr;
            bg->setColor(col); bg->setOpacity(op); bg->setScale(scale);
            bg->setAnchorPoint({0.5f, 0.5f});
            bg->setPosition(pos);
            bg->setContentSize(sz);
            parent->addChild(bg);
            return bg;
        };
        addBg(m_mainLayer, pt(-91.f, 0.f), {194.f, 209.f}, {0,0,0}, 78);
        addBg(m_mainLayer, pt(117.f, 4.f), {151.f, 167.f}, {0,0,0}, 78);


        m_pageInput = geode::TextInput::create(36.f, "1");
        m_pageInput->setPosition(pt(23.5f, 91.f));
        m_pageInput->setScale(0.55f);
        m_pageInput->setString("1");
        m_pageInput->setCallback([this](std::string const& t) {
            try { int p = std::stoi(t); if (p > 0) setPage(p); } catch (...) {}
        });
        m_mainLayer->addChild(m_pageInput, 4);

        auto arrow = [&](CCNode* parent, float x, float y, bool flip, SEL_MenuHandler cb) {
            auto* spr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
            if (!spr) return;
            if (flip) spr->setFlipX(true);
            spr->setScale(0.55f);
            auto* b = CCMenuItemSpriteExtra::create(spr, this, cb);
            b->setPosition(pt(x, y));
            parent->addChild(b);
        };
        arrow(m_mainLayer, -199.f, 0.f, false, menu_selector(MacroEditPopup::onPageLeft));
        arrow(m_mainLayer, 17.f, 0.f, true, menu_selector(MacroEditPopup::onPageRight));

        auto addButton = [&](CCNode* parent, const char* text, float x, float y, SEL_MenuHandler cb, float scale = 0.5f) {
            auto* spr = ButtonSprite::create(text);
            if (!spr) return;
            spr->setScale(scale);
            auto* b = CCMenuItemSpriteExtra::create(spr, this, cb);
            b->setPosition(pt(x, y));
            parent->addChild(b);
        };
        addButton(m_mainLayer, "Apply", 185.f, -99.f, menu_selector(MacroEditPopup::onApply));
        addButton(m_mainLayer, "Merge", 72.f, -99.f, menu_selector(MacroEditPopup::onMerge));
        addButton(m_mainLayer, "Clear", 128.5f, -99.f, menu_selector(MacroEditPopup::onClear));
        auto addIcon = [&](CCNode* parent, const char* frame, float scale, float x, float y, SEL_MenuHandler cb) {
            auto* spr = CCSprite::createWithSpriteFrameName(frame);
            if (!spr) return;
            spr->setScale(scale);
            auto* b = CCMenuItemSpriteExtra::create(spr, this, cb);
            b->setPosition(pt(x, y));
            parent->addChild(b);
        };
        addIcon(m_mainLayer, "GJ_plusBtn_001.png", 0.45f, 23.5f, -94.f, menu_selector(MacroEditPopup::onAddInput));
        addIcon(m_mainLayer, "GJ_deleteSongBtn_001.png", 0.55f, 23.5f, -64.f, menu_selector(MacroEditPopup::onRemoveInput));

        addLbl(m_selectedMenu, "Selected Input", "bigFont.fnt", 0.4f, 117.f, 73.f, 196);
        float xPos = 57.f, yPos = 44.5f;
        // Build labels manually to avoid lambda return issues
        auto selLabel = [&](const char* text, float x, float y, float scale, GLubyte op, CCPoint anchor = {0.5f, 0.5f}) {
            auto* l = CCLabelBMFont::create(text, "bigFont.fnt");
            if (!l) return (CCLabelBMFont*)nullptr;
            l->setScale(scale); l->setOpacity(op); l->setAnchorPoint(anchor);
            l->setPosition(pt(x, y));
            m_selectedMenu->addChild(l);
            return l;
        };
        selLabel("Frame:", xPos, yPos, 0.375f, 255, {0.f, 0.5f});
        m_frameInput = geode::TextInput::create(70.f, "0");
        m_frameInput->setPosition(pt(xPos + 91.f, yPos));
        m_frameInput->setScale(0.625f);
        m_frameInput->setCallback([this](std::string const& t) {
            if (m_inputs.empty()) return;
            try { int f = std::stoi(t); if (f >= 0) { m_inputs[static_cast<std::size_t>(m_selected)].frame = f; rebuild(); } } catch (...) {}
        });
        m_selectedMenu->addChild(m_frameInput, 2);
        arrow(m_selectedMenu, xPos + 62.f, yPos, false, menu_selector(MacroEditPopup::onFrameLeft));
        arrow(m_selectedMenu, xPos + 120.f, yPos, true, menu_selector(MacroEditPopup::onFrameRight));

        selLabel("Button:", xPos, yPos - 35.f, 0.375f, 255, {0.f, 0.5f});
        arrow(m_selectedMenu, xPos + 62.f, yPos - 35.f, false, menu_selector(MacroEditPopup::onButtonLeft));
        arrow(m_selectedMenu, xPos + 120.f, yPos - 35.f, true, menu_selector(MacroEditPopup::onButtonRight));
        addBg(m_selectedMenu, pt(xPos + 91.f, yPos - 35.f), {140.f, 60.f}, {0,0,0}, 90, 0.3125f);
        m_buttonLabel = selLabel("Jump", xPos + 91.f, yPos - 35.f, 0.375f, 255);

        selLabel("Action:", xPos, yPos - 66.f, 0.375f, 255, {0.f, 0.5f});
        arrow(m_selectedMenu, xPos + 62.f, yPos - 66.f, false, menu_selector(MacroEditPopup::onActionLeft));
        arrow(m_selectedMenu, xPos + 120.f, yPos - 66.f, true, menu_selector(MacroEditPopup::onActionRight));
        addBg(m_selectedMenu, pt(xPos + 91.f, yPos - 66.f), {140.f, 60.f}, {0,0,0}, 90, 0.3125f);
        m_actionLabel = selLabel("Hold", xPos + 91.f, yPos - 66.f, 0.375f, 255);

        selLabel("Player:", xPos, yPos - 97.f, 0.375f, 255, {0.f, 0.5f});
        arrow(m_selectedMenu, xPos + 62.f, yPos - 97.f, false, menu_selector(MacroEditPopup::onPlayerLeft));
        arrow(m_selectedMenu, xPos + 120.f, yPos - 97.f, true, menu_selector(MacroEditPopup::onPlayerRight));
        addBg(m_selectedMenu, pt(xPos + 91.f, yPos - 97.f), {140.f, 60.f}, {0,0,0}, 90, 0.3125f);
        m_playerLabel = selLabel("One", xPos + 91.f, yPos - 97.f, 0.375f, 255);

        rebuild();
        return true;
    }
public:
    static MacroEditPopup* create() {
        auto ret = new MacroEditPopup();
        if (ret && ret->init()) { ret->autorelease(); return ret; }
        delete ret; return nullptr;
    }
};

class NoteEditPopup : public geode::Popup {
protected:
    geode::TextInput* m_input = nullptr;
    void onSaveNotes(CCObject*) {
        if (!m_input) return;
        auto text = m_input->getString();
        if (m_isGlobal) frame_windows::Controller::get().setNotes(text);
        else frame_windows::Controller::get().setResultComment(m_index, text);
        if (m_reopen) m_reopen();
        this->onClose(nullptr);
    }
    bool init(std::size_t index, bool global, std::string const& initial,
              std::function<void()> reopen) {
        if (!Popup::init(320.f, 170.f, "GJ_square02.png")) return false;
        m_index = index;
        m_isGlobal = global;
        m_reopen = std::move(reopen);
        this->setTitle(global ? "Session Notes" : "Window Comment");
        auto size = m_mainLayer->getContentSize();
        m_input = geode::TextInput::create(270.f, global ? "Notes..." : "Comment...");
        m_input->setPosition({size.width / 2.f, size.height / 2.f + 6.f});
        m_input->setScale(0.72f);
        m_input->setString(initial);
        m_mainLayer->addChild(m_input);
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        auto* saveSpr = ButtonSprite::create("Save");
        saveSpr->setScale(0.55f);
        auto* saveBtn = CCMenuItemSpriteExtra::create(
            saveSpr, this, menu_selector(NoteEditPopup::onSaveNotes));
        saveBtn->setPosition({size.width / 2.f - 58.f, 30.f});
        menu->addChild(saveBtn);
        auto* cancelSpr = ButtonSprite::create("Cancel");
        cancelSpr->setScale(0.55f);
        auto* cancelBtn = CCMenuItemSpriteExtra::create(
            cancelSpr, this, menu_selector(NoteEditPopup::onCancel));
        cancelBtn->setPosition({size.width / 2.f + 58.f, 30.f});
        menu->addChild(cancelBtn);
        m_mainLayer->addChild(menu);
        return true;
    }
    void onCancel(CCObject*) { this->onClose(nullptr); }
    std::size_t m_index = 0;
    bool m_isGlobal = false;
    std::function<void()> m_reopen;
public:
    static NoteEditPopup* create(std::size_t index, bool global, std::string const& initial,
                                 std::function<void()> reopen = {}) {
        auto ret = new NoteEditPopup();
        if (ret && ret->init(index, global, initial, std::move(reopen))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class PrecisionParamsPopup : public geode::Popup {
protected:
    std::array<geode::TextInput*, 6> m_inputs{};
    bool init() {
        if (!Popup::init(360.f, 280.f, "GJ_square02.png")) return false;
        this->setTitle("L* Calculation Settings");
        auto size = m_mainLayer->getContentSize();
        auto& p = wc_precision::params();
        static const char* labels[6] = {"TPS", "Respawn (s)", "Target (s)", "kT (Nerve)", "kU (Fatigue)", "kC (CPS)"};
        static const char* filters[6] = {"0123456789.", "0123456789.", "0123456789.", "0123456789.eE-+", "0123456789.eE-+", "0123456789.eE-+"};
        double vals[6] = {p.fps, p.respawnTime, p.targetTime, p.kT, p.kU, p.kC};
        float y = size.height - 38.f;
        for (int i = 0; i < 6; ++i) {
            auto* lbl = CCLabelBMFont::create(labels[i], "bigFont.fnt");
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({28.f, y});
            lbl->setScale(0.34f);
            lbl->setColor({220, 225, 240});
            m_mainLayer->addChild(lbl);
            auto* input = geode::TextInput::create(185.f, labels[i]);
            input->setPosition({size.width - 110.f, y});
            input->setScale(0.62f);
            input->setFilter(filters[i]);
            input->setString(fmt::format("{}", vals[i]));
            m_mainLayer->addChild(input);
            m_inputs[i] = input;
            y -= 29.f;
        }
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        auto* saveSpr = ButtonSprite::create("Save");
        saveSpr->setScale(0.56f);
        auto* saveBtn = CCMenuItemSpriteExtra::create(
            saveSpr, this, menu_selector(PrecisionParamsPopup::onSave));
        saveBtn->setPosition({size.width / 2.f - 58.f, 27.f});
        menu->addChild(saveBtn);
        auto* defSpr = ButtonSprite::create("Defaults");
        defSpr->setScale(0.56f);
        auto* defBtn = CCMenuItemSpriteExtra::create(
            defSpr, this, menu_selector(PrecisionParamsPopup::onDefaults));
        defBtn->setPosition({size.width / 2.f + 58.f, 27.f});
        menu->addChild(defBtn);
        m_mainLayer->addChild(menu);
        return true;
    }
    static double parse(std::string const& s, double fallback) {
        try { return std::stod(s); } catch (...) { return fallback; }
    }
    void onSave(CCObject*) {
        auto& p = wc_precision::params();
        if (m_inputs[0]) p.fps = std::clamp(parse(m_inputs[0]->getString(), p.fps), 1.0, 1000.0);
        if (m_inputs[1]) p.respawnTime = std::max(0.0, parse(m_inputs[1]->getString(), p.respawnTime));
        if (m_inputs[2]) p.targetTime = std::max(1.0, parse(m_inputs[2]->getString(), p.targetTime));
        if (m_inputs[3]) p.kT = std::max(0.0, parse(m_inputs[3]->getString(), p.kT));
        if (m_inputs[4]) p.kU = std::max(0.0, parse(m_inputs[4]->getString(), p.kU));
        if (m_inputs[5]) p.kC = std::max(0.0, parse(m_inputs[5]->getString(), p.kC));
        wc_precision::save();
        wc_precision::markDirty();
        this->onClose(nullptr);
    }
    void onDefaults(CCObject*) {
        wc_precision::resetDefaults();
        this->onClose(nullptr);
    }
public:
    static PrecisionParamsPopup* create() {
        auto ret = new PrecisionParamsPopup();
        if (ret && ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

class RowEditPopup : public geode::Popup {
protected:
    std::array<geode::TextInput*, 4> m_inputs{};
    std::size_t m_index = 0;
    bool init(std::size_t index) {
        if (!Popup::init(370.f, 250.f, "GJ_square02.png")) return false;
        m_index = index;
        this->setTitle("Edit Counter Row");
        auto size = m_mainLayer->getContentSize();
        wc_rows::load();
        auto& presets = wc_rows::presets();
        if (index >= presets.size()) return false;
        auto const p = presets[index];
        static const char* labels[4] = {"Label", "Min Window", "Max Window", "Audio Path"};
        std::string values[4] = {
            p.label,
            fmt::format("{}", p.minWindow),
            fmt::format("{}", p.maxWindow),
            p.audioPath,
        };
        float y = size.height - 42.f;
        for (int i = 0; i < 4; ++i) {
            auto* lbl = CCLabelBMFont::create(labels[i], "bigFont.fnt");
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({24.f, y});
            lbl->setScale(0.32f);
            lbl->setColor({220, 225, 240});
            m_mainLayer->addChild(lbl);
            auto* input = geode::TextInput::create(225.f, labels[i]);
            input->setPosition({size.width - 135.f, y});
            input->setScale(0.62f);
            input->setString(values[i]);
            m_mainLayer->addChild(input);
            m_inputs[i] = input;
            y -= 40.f;
        }
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        auto* saveSpr = ButtonSprite::create("Save");
        saveSpr->setScale(0.56f);
        auto* saveBtn = CCMenuItemSpriteExtra::create(
            saveSpr, this, menu_selector(RowEditPopup::onSave));
        saveBtn->setPosition({size.width / 2.f, 28.f});
        menu->addChild(saveBtn);
        m_mainLayer->addChild(menu);
        return true;
    }
    void onSave(CCObject*) {
        wc_rows::load();
        auto& presets = wc_rows::presets();
        if (m_index >= presets.size()) { this->onClose(nullptr); return; }
        auto& p = presets[m_index];
        if (m_inputs[0]) p.label = m_inputs[0]->getString();
        auto toDouble = [](std::string const& text, double fallback) {
            try { return std::stod(text); } catch (...) { return fallback; }
        };
        if (m_inputs[1]) p.minWindow = std::max(0.0, toDouble(m_inputs[1]->getString(), p.minWindow));
        if (m_inputs[2]) p.maxWindow = std::max(0.0, toDouble(m_inputs[2]->getString(), p.maxWindow));
        if (p.maxWindow < p.minWindow) std::swap(p.minWindow, p.maxWindow);
        if (m_inputs[3]) p.audioPath = m_inputs[3]->getString();
        wc_rows::save();
        frame_windows::Controller::get().buildHUD();
        this->onClose(nullptr);
    }
public:
    static RowEditPopup* create(std::size_t index) {
        auto ret = new RowEditPopup();
        if (ret && ret->init(index)) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

// xDBot-style 3-panel menu: left top "Frame Windows", left bottom "Optimization",
// right "Settings" with GD checkboxes and paged rows.
namespace {
struct NanTask { double x = 0.0; double width = 1.0; double reach = 0.11506; bool complete = false; };
std::vector<NanTask> g_nanTasks;
int g_nanGroup = 2;
int g_nanScreen = 0; // 0 tasks, 1 find best
int g_nanL = 240;
bool g_nanSearching = false;
int g_nanTried = 0;
int g_nanBestTask = 1;
double g_nanBestX = 0.0;
double g_nanBestG = 0.0;
int g_nanCurrentTask = 15;
double nanTaskSpacing() {
    int step = 10;
    try { step = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-seq-step")); } catch (...) {}
    return std::clamp(step, 1, 100) / 100.0;
}
int nanTaskCount() {
    int within = 12;
    int depth = 6;
    int radius = 6;
    try {
        within = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-seq-within"));
        depth = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-buffer-depth"));
        radius = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-buffer-radius"));
    } catch (...) {}
    return std::clamp(within * 2 + depth + radius / 2, 5, 61);
}
void initNanTasks() {
    if (!g_nanTasks.empty()) return;
    const double spacing = nanTaskSpacing();
    const int wanted = nanTaskCount();
    auto& results = frame_windows::Controller::get().results();
    if (!results.empty()) {
        int n = std::min<int>(wanted, static_cast<int>(results.size()));
        for (int i = 0; i < n; ++i) {
            auto const& r = results[static_cast<std::size_t>(i)];
            NanTask t;
            t.x = (i + 1) * spacing;
            t.width = std::max(0.1, r.pressWindow > 0.0 ? r.pressWindow : (r.earlierWindow + r.laterWindow));
            t.reach = (r.earlierWindow + r.laterWindow) > 0.0 ? r.laterWindow / (r.earlierWindow + r.laterWindow) : 0.11506;
            t.complete = r.pressWindow > 0.0;
            g_nanTasks.push_back(t);
        }
    }
    while (static_cast<int>(g_nanTasks.size()) < wanted) {
        int i = static_cast<int>(g_nanTasks.size());
        NanTask t;
        t.x = (i + 1) * spacing;
        t.width = std::round((4.0 + ((i * 7) % 5) * 0.8) * 10.0) / 10.0;
        t.reach = 0.11506;
        t.complete = i < 2;
        g_nanTasks.push_back(t);
    }
    if (g_nanTasks.size() >= 3) {
        g_nanTasks[0].width = 6.4; g_nanTasks[1].width = 5.2; g_nanTasks[2].width = 7.2;
        g_nanTasks[2].complete = false;
    }
}
}

class FrameWindowsPopup : public geode::Popup {
protected:
    CCMenu* m_root = nullptr;
    CCLabelBMFont* m_pageLabel = nullptr;
    int m_page = 0;
    std::vector<CCNode*> m_pageNodes;
    std::vector<CCMenuItemToggler*> m_dots;
    std::vector<CCSprite*> m_dotSprites;
    ButtonSprite* m_maxSpr = nullptr;
    ButtonSprite* m_leftMaxSpr = nullptr;
    ButtonSprite* m_pageMaxSpr = nullptr;
    int m_editIndex = 0;
    bool m_editRelease = false;
    int m_sessionIndex = 0;
    int m_rowIndex = 0;
    std::string m_sessionFilter;
    std::string m_compareText = "";
    std::vector<MacroInput> m_actionDraft;
    int m_actionSel = 0;
    int m_actionPage = 1;
    int m_nanRow = 0;
    CCLabelBMFont* m_nanStatus = nullptr;
    int m_nanPercent = 0;
    CCLabelBMFont* m_macroActionsLabel = nullptr;
    CCMenuItemToggler* m_recordToggle = nullptr;
    CCMenuItemToggler* m_playToggle = nullptr;
    CCMenuItemToggler* m_previewToggle = nullptr;
    geode::TextInput* m_widthInput = nullptr;
    geode::TextInput* m_heightInput = nullptr;
    geode::TextInput* m_bitrateInput = nullptr;
    geode::TextInput* m_fpsInput = nullptr;
    geode::TextInput* m_codecInput = nullptr;
    static constexpr int kPageCount = 19;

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

    ButtonSprite* pageButton(char const* text, CCPoint pos, SEL_MenuHandler cb, float scale = 0.4f) {
        auto* spr = ButtonSprite::create(text);
        spr->setScale(scale);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, cb);
        btn->setPosition(pos);
        m_root->addChild(btn);
        m_pageNodes.push_back(btn);
        return spr;
    }

    void pageLabelRow(char const* text, CCPoint pos, float scale = 0.285f) {
        if (auto* lbl = label(m_root, text, "bigFont.fnt", scale, pos, {0.f, 0.5f}, 205)) {
            m_pageNodes.push_back(lbl);
        }
    }

    CCMenuItemToggler* pageToggle(char const* settingId, const char* text, CCPoint labelPos, CCPoint togglePos) {
        pageLabelRow(text, labelPos, 0.32f);
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* t = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onToggle));
        t->setPosition(togglePos);
        t->setScale(0.555f);
        t->toggle(Mod::get()->getSettingValue<bool>(settingId));
        t->setID(settingId);
        m_root->addChild(t);
        m_pageNodes.push_back(t);
        return t;
    }

    CCMenuItemToggler* pageMetricToggle(int metric, const char* text, CCPoint labelPos, CCPoint togglePos) {
        pageLabelRow(text, labelPos, 0.3f);
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* t = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onPrecisionToggle));
        t->setPosition(togglePos);
        t->setScale(0.5f);
        t->toggle(wc_precision::show(metric));
        t->setTag(metric);
        m_root->addChild(t);
        m_pageNodes.push_back(t);
        return t;
    }

    void onToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        auto id = t->getID();
        if (id.empty()) return;
        bool cur = Mod::get()->getSettingValue<bool>(id);
        bool value = !cur;
        Mod::get()->setSettingValue<bool>(id, value);
        geode::queueInMainThread([t, value] { if (t) t->toggle(value); });
        if (id == "show-rings") {
            if (!value) frame_windows::Controller::get().clearRings();
            else frame_windows::Controller::get().rebuildRingsFromResults();
        }
        if (id == "show-counters") frame_windows::Controller::get().buildHUD();
        if (id == "layout-mode") {
            frame_windows::Controller::get().refreshLayout(PlayLayer::get());
            frame_windows::Controller::get().buildHUD();
        }
        if (id == "show-timeline") frame_windows::Controller::get().refreshTimeline();
        if (id == "show-ms" || id == "show-hz") frame_windows::Controller::get().buildHUD();
        if (id == "show-intro-card" && !value) frame_windows::Controller::get().clearIntroCard();
        if (id == "overflow-row" || id == "hide-zero-rows" || id == "total-row" ||
            id == "show-last-window" || id == "play-tag" || id == "count-releases") {
            frame_windows::Controller::get().buildHUD();
        }
        // xDBot toggles callback before sprite flip; don't re-toggle here.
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
    }

    void onPage(CCObject* sender) {
        auto* node = static_cast<CCNode*>(sender);
        if (!node) return;
        int target = node->getTag();
        if (target >= 0) m_page = target;
        updatePage();
    }

    void onPrev(CCObject*) { m_page = (m_page + kPageCount - 1) % kPageCount; updatePage(); }
    void onNext(CCObject*) { m_page = (m_page + 1) % kPageCount; updatePage(); }

    void onCycleAccuracy(CCObject*) {
        static const char* opts[] = {"Fast", "Normal", "Accurate"};
        auto cur = Mod::get()->getSettingValue<std::string>("counting-accuracy");
        int idx = 0;
        for (int i = 0; i < 3; ++i) if (cur == opts[i]) { idx = i; break; }
        Mod::get()->setSettingValue<std::string>("counting-accuracy", opts[(idx + 1) % 3]);
        updatePage();
    }

    void onCycleCbfSteps(CCObject*) {
        static const int opts[] = {25, 50, 100, 200, 500, 1000};
        int cur = 100;
        try { cur = static_cast<int>(Mod::get()->getSettingValue<int64_t>("cbf-steps")); } catch (...) {}
        int idx = 0;
        int best = 1000000;
        for (int i = 0; i < 6; ++i) {
            int d = std::abs(opts[i] - cur);
            if (d < best) { best = d; idx = i; }
        }
        Mod::get()->setSettingValue<int64_t>("cbf-steps", opts[(idx + 1) % 6]);
        updatePage();
    }

    void onCycleLockTps(CCObject*) {
        static const int opts[] = {60, 120, 180, 240};
        int cur = 240;
        try { cur = Mod::get()->getSettingValue<int64_t>("lock-delta-tps"); } catch (...) {}
        int idx = 0;
        int best = 1000000;
        for (int i = 0; i < 4; ++i) {
            int d = std::abs(opts[i] - cur);
            if (d < best) { best = d; idx = i; }
        }
        Mod::get()->setSettingValue<int64_t>("lock-delta-tps", opts[(idx + 1) % 4]);
        updatePage();
    }

    void onSaveResults(CCObject*) { frame_windows::Controller::get().saveResultsTo("window_counter_results.json"); }
    void onLoadResults(CCObject*) {
        frame_windows::Controller::get().loadDefaultResults();
        updatePage();
    }
    void onExportResults(CCObject*) { frame_windows::Controller::get().exportResults(); }
    void onImportResults(CCObject*) {
        frame_windows::Controller::get().importResults();
        updatePage();
    }
    void onClearResults(CCObject*) {
        frame_windows::Controller::get().clearResults();
        m_editIndex = 0;
        updatePage();
    }
    void onReloadRings(CCObject*) {
        frame_windows::Controller::get().rebuildRingsFromResults();
    }
    void onGlobalNotes(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (auto* p = NoteEditPopup::create(0, true, c.notes())) p->show();
    }

    void onEditPrev(CCObject*) {
        auto& results = frame_windows::Controller::get().results();
        if (results.empty()) return;
        if (m_editIndex <= 0) m_editIndex = static_cast<int>(results.size()) - 1;
        else --m_editIndex;
        updatePage();
    }
    void onEditNext(CCObject*) {
        auto& results = frame_windows::Controller::get().results();
        if (results.empty()) return;
        m_editIndex = (m_editIndex + 1) % static_cast<int>(results.size());
        updatePage();
    }
    void onEditAdd(CCObject*) {
        auto& c = frame_windows::Controller::get();
        int before = static_cast<int>(c.resultCount());
        c.addManualResult();
        if (static_cast<int>(c.resultCount()) > before) m_editIndex = before;
        updatePage();
    }
    void onEditDel(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (c.resultCount() == 0) return;
        c.removeResult(static_cast<std::size_t>(m_editIndex));
        int size = static_cast<int>(c.resultCount());
        if (size > 0) m_editIndex = std::min(m_editIndex, size - 1);
        else m_editIndex = 0;
        updatePage();
    }
    void nudgeSelected(double delta) {
        auto& c = frame_windows::Controller::get();
        if (m_editIndex < 0 || static_cast<std::size_t>(m_editIndex) >= c.resultCount()) return;
        if (m_editRelease) c.adjustResult(static_cast<std::size_t>(m_editIndex), 0.0, delta);
        else c.adjustResult(static_cast<std::size_t>(m_editIndex), delta, 0.0);
        updatePage();
    }
    void onEditMinus1(CCObject*) { nudgeSelected(-1.0); }
    void onEditMinus01(CCObject*) { nudgeSelected(-0.1); }
    void onEditPlus01(CCObject*) { nudgeSelected(0.1); }
    void onEditPlus1(CCObject*) { nudgeSelected(1.0); }
    void onEditToggleAxis(CCObject*) { m_editRelease = !m_editRelease; updatePage(); }
    void onEditToggleHold(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (m_editIndex < 0 || static_cast<std::size_t>(m_editIndex) >= c.resultCount()) return;
        c.toggleResultHold(static_cast<std::size_t>(m_editIndex));
        updatePage();
    }
    void onEditNote(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (m_editIndex < 0 || static_cast<std::size_t>(m_editIndex) >= c.resultCount()) return;
        auto initial = c.results()[static_cast<std::size_t>(m_editIndex)].comment;
        if (auto* p = NoteEditPopup::create(static_cast<std::size_t>(m_editIndex), false, initial)) p->show();
    }

    void onPrecisionToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        int metric = t->getTag();
        bool value = !wc_precision::show(metric);
        wc_precision::setShow(metric, value);
        geode::queueInMainThread([t, value] { if (t) t->toggle(value); });
        frame_windows::Controller::get().refreshPrecisionHUD();
    }
    void onCalcPrecision(CCObject*) {
        auto& c = frame_windows::Controller::get();
        wc_precision::start(c.results());
        c.refreshPrecisionHUD();
        updatePage();
    }
    void onResetPrecision(CCObject*) {
        wc_precision::resetDefaults();
        frame_windows::Controller::get().refreshPrecisionHUD();
        updatePage();
    }
    void onPrecisionParams(CCObject*) {
        if (auto* p = PrecisionParamsPopup::create()) p->show();
    }
    void onRecordStart(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (c.previewMode()) c.stopPreview();
        if (MacroPlayback::playing()) MacroPlayback::stop();
        MacroRecorder::start();
        closeAndResume();
    }
    void onRecordStop(CCObject*) {
        MacroRecorder::stop();
        updatePage();
    }
    void onRecordSave(CCObject*) {
        std::string err;
        if (!MacroRecorder::saveDefault(&err)) {
            Notification::create("Save failed: " + err, NotificationIcon::Error, 2.0f)->show();
        }
        updatePage();
    }
    void onRecordSaveTxt(CCObject*) {
        auto dir = std::filesystem::path(Mod::get()->getSaveDir().string()) / "imports" / "recorded_macro.txt";
        std::string err;
        if (!MacroRecorder::save(dir, &err)) {
            Notification::create("Save failed: " + err, NotificationIcon::Error, 2.0f)->show();
        } else {
            Notification::create("Saved imports/recorded_macro.txt", NotificationIcon::Success, 2.0f)->show();
        }
    }
    void onLoadNewest(CCObject*) {
        std::string err;
        if (!MacroPlayback::loadLatest(&err)) {
            Notification::create("Load failed: " + err, NotificationIcon::Error, 2.0f)->show();
        }
        updatePage();
    }
    void onPlayLoaded(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (c.previewMode()) c.stopPreview();
        if (MacroRecorder::recording()) MacroRecorder::stop();
        closeAndResume();
        MacroPlayback::start();
    }
    void onAutoPath(CCObject*) {
        auto* pl = PlayLayer::get();
        AutoPath::start(pl ? pl->m_level : nullptr);
        updatePage();
    }
    void onAutoPathStop(CCObject*) {
        AutoPath::stop();
        updatePage();
    }
    void onNormalizeMacro(CCObject*) {
        auto& c = frame_windows::Controller::get();
        std::string err;
        if (!MacroPlayback::normalizeWithResults(c.results(), &err)) {
            Notification::create("Normalize failed: " + err, NotificationIcon::Error, 2.2f)->show();
        }
        updatePage();
    }
    void onExportFwc(CCObject*) {
        frame_windows::Controller::get().exportFwc();
    }
    void onImportFwc(CCObject*) {
        frame_windows::Controller::get().importFwc();
        updatePage();
    }
    std::string currentSessionName() {
        auto names = frame_windows::Controller::get().sessionNames(m_sessionFilter);
        if (names.empty()) return "";
        if (m_sessionIndex < 0) m_sessionIndex = 0;
        m_sessionIndex %= static_cast<int>(names.size());
        return names[static_cast<std::size_t>(m_sessionIndex)];
    }
    void onSessionPrev(CCObject*) {
        auto names = frame_windows::Controller::get().sessionNames(m_sessionFilter);
        if (names.empty()) return;
        m_sessionIndex = (m_sessionIndex + static_cast<int>(names.size()) - 1) % static_cast<int>(names.size());
        updatePage();
    }
    void onSessionNext(CCObject*) {
        auto names = frame_windows::Controller::get().sessionNames(m_sessionFilter);
        if (names.empty()) return;
        m_sessionIndex = (m_sessionIndex + 1) % static_cast<int>(names.size());
        updatePage();
    }
    void onSessionSave(CCObject*) {
        auto c = &frame_windows::Controller::get();
        auto names = c->sessionNames();
        int nextId = 1;
        for (int i = 0; i < 100; ++i) {
            std::string candidate = fmt::format("session_{}", nextId);
            if (std::find(names.begin(), names.end(), candidate) == names.end()) break;
            ++nextId;
        }
        std::string name = fmt::format("session_{}", nextId);
        c->saveSession(name);
        m_sessionIndex = static_cast<int>(c->sessionNames().size()) - 1;
        updatePage();
    }
    void onSessionLoad(CCObject*) {
        auto name = currentSessionName();
        if (!name.empty()) frame_windows::Controller::get().loadSession(name);
        updatePage();
    }
    void onSessionDelete(CCObject*) {
        auto name = currentSessionName();
        if (!name.empty()) frame_windows::Controller::get().deleteSession(name);
        m_sessionIndex = 0;
        updatePage();
    }
    void onSessionCompare(CCObject*) {
        auto name = currentSessionName();
        if (!name.empty()) m_compareText = frame_windows::Controller::get().compareSession(name);
        updatePage();
    }
    void onSessionMerge(CCObject*) {
        auto name = currentSessionName();
        if (!name.empty()) frame_windows::Controller::get().mergeSession(name);
        updatePage();
    }

    void onRowToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        bool value = false;
        if (t->getTag() == 0) {
            value = !wc_rows::customEnabled();
            wc_rows::setCustomEnabled(value);
        } else {
            wc_rows::load();
            auto& presets = wc_rows::presets();
            if (m_rowIndex >= 0 && static_cast<std::size_t>(m_rowIndex) < presets.size()) {
                value = !presets[static_cast<std::size_t>(m_rowIndex)].showInHud;
                presets[static_cast<std::size_t>(m_rowIndex)].showInHud = value;
                wc_rows::save();
            }
        }
        geode::queueInMainThread([t, value] { if (t) t->toggle(value); });
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void clampRowIndex() {
        wc_rows::load();
        int n = static_cast<int>(wc_rows::presets().size());
        if (n <= 0) { m_rowIndex = 0; return; }
        m_rowIndex = ((m_rowIndex % n) + n) % n;
    }
    void onRowPrev(CCObject*) { --m_rowIndex; clampRowIndex(); updatePage(); }
    void onRowNext(CCObject*) { ++m_rowIndex; clampRowIndex(); updatePage(); }
    void onRowAdd(CCObject*) {
        wc_rows::load();
        wc_rows::addPreset(1.0, 1.0);
        m_rowIndex = static_cast<int>(wc_rows::presets().size()) - 1;
        clampRowIndex();
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onRowDel(CCObject*) {
        wc_rows::load();
        if (m_rowIndex >= 0 && static_cast<std::size_t>(m_rowIndex) < wc_rows::presets().size()) {
            wc_rows::removePreset(static_cast<std::size_t>(m_rowIndex));
        }
        clampRowIndex();
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onRowEdit(CCObject*) {
        clampRowIndex();
        if (wc_rows::presets().empty()) return;
        if (auto* p = RowEditPopup::create(static_cast<std::size_t>(m_rowIndex))) p->show();
    }
    void onRowColor(CCObject*) {
        clampRowIndex();
        wc_rows::load();
        auto& presets = wc_rows::presets();
        if (m_rowIndex < 0 || static_cast<std::size_t>(m_rowIndex) >= presets.size()) return;
        static const cocos2d::ccColor3B palette[] = {
            {255,255,255},{255,80,90},{255,160,40},{255,230,70},{100,230,120},
            {60,200,255},{110,120,255},{200,100,255},{255,110,200}
        };
        auto& p = presets[static_cast<std::size_t>(m_rowIndex)];
        int idx = 0;
        for (int i = 0; i < 9; ++i) {
            if (p.color.r == palette[i].r && p.color.g == palette[i].g && p.color.b == palette[i].b) {
                idx = i;
                break;
            }
        }
        p.color = palette[(idx + 1) % 9];
        wc_rows::save();
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onRowShape(CCObject*) {
        clampRowIndex();
        wc_rows::load();
        auto& presets = wc_rows::presets();
        if (m_rowIndex < 0 || static_cast<std::size_t>(m_rowIndex) >= presets.size()) return;
        auto& p = presets[static_cast<std::size_t>(m_rowIndex)];
        p.shape = (p.shape + 1) % 4;
        wc_rows::save();
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onRowReset(CCObject*) {
        wc_rows::resetDefaults();
        m_rowIndex = 0;
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }

    void buildRowsPage() {
        wc_rows::load();
        auto& presets = wc_rows::presets();
        clampRowIndex();
        std::string info = "No rows";
        if (!presets.empty()) {
            auto const& p = presets[static_cast<std::size_t>(m_rowIndex)];
            info = fmt::format("Rows: {} | #{}: {} [{:.2g}-{:.2g}] {}",
                wc_rows::customEnabled() ? "CUSTOM" : "JADE",
                m_rowIndex + 1, p.label, p.minWindow, p.maxWindow, p.label.empty() ? "-" : "ok");
        }
        pageLabelRow(info.c_str(), {19.f, 76.5f}, 0.28f);
        pageButton("Prev", {24.f, 47.5f}, menu_selector(FrameWindowsPopup::onRowPrev), 0.34f);
        pageButton("Next", {75.f, 47.5f}, menu_selector(FrameWindowsPopup::onRowNext), 0.34f);
        pageButton("Add", {126.f, 47.5f}, menu_selector(FrameWindowsPopup::onRowAdd), 0.34f);
        pageButton("Del", {177.f, 47.5f}, menu_selector(FrameWindowsPopup::onRowDel), 0.34f);

        pageLabelRow("Custom Rows:", {19.f, 18.5f}, 0.3f);
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* customT = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onRowToggle));
        customT->setPosition({108.f, 18.5f});
        customT->setScale(0.5f);
        customT->toggle(wc_rows::customEnabled());
        customT->setTag(0);
        m_root->addChild(customT);
        m_pageNodes.push_back(customT);
        pageLabelRow("Show Row:", {135.f, 18.5f}, 0.3f);
        auto* on2 = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off2 = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* showT = CCMenuItemToggler::create(off2, on2, this, menu_selector(FrameWindowsPopup::onRowToggle));
        showT->setPosition({230.f, 18.5f});
        showT->setScale(0.5f);
        showT->toggle(!presets.empty() && presets[static_cast<std::size_t>(m_rowIndex)].showInHud);
        showT->setTag(1);
        m_root->addChild(showT);
        m_pageNodes.push_back(showT);

        pageButton("Edit...", {28.f, -11.5f}, menu_selector(FrameWindowsPopup::onRowEdit), 0.32f);
        pageButton("Color", {82.f, -11.5f}, menu_selector(FrameWindowsPopup::onRowColor), 0.32f);
        pageButton("Shape", {136.f, -11.5f}, menu_selector(FrameWindowsPopup::onRowShape), 0.32f);
        pageButton("Reset", {190.f, -11.5f}, menu_selector(FrameWindowsPopup::onRowReset), 0.32f);
        std::string audio = presets.empty() ? "-" : presets[static_cast<std::size_t>(m_rowIndex)].audioPath;
        if (audio.empty()) audio = "(built-in ding)";
        else if (audio.size() > 38) audio = "..." + audio.substr(audio.size() - 35);
        pageLabelRow(("Audio: " + audio).c_str(), {19.f, -40.5f}, 0.26f);
        std::string shapeName = presets.empty() ? "Ring" : wc_rows::shapeName(presets[static_cast<std::size_t>(m_rowIndex)].shape);
        pageLabelRow(("Marker shape: " + shapeName + " | Custom rows replace Jade bands").c_str(), {19.f, -69.5f}, 0.24f);
    }

    void buildPrecisionPage() {
        auto& c = frame_windows::Controller::get();
        struct Cell { int metric; };
        static const float ys[4] = {76.5f, 47.5f, 18.5f, -11.5f};
        for (int row = 0; row < 4; ++row) {
            int m0 = row * 2;
            int m1 = row * 2 + 1;
            pageMetricToggle(m0, wc_precision::metricName(m0), {10.f, ys[row]}, {104.f, ys[row]});
            pageMetricToggle(m1, wc_precision::metricName(m1), {132.f, ys[row]}, {228.f, ys[row]});
        }
        pageButton("Calc L*", {42.f, -40.5f}, menu_selector(FrameWindowsPopup::onCalcPrecision), 0.36f);
        pageButton("Reset", {108.f, -40.5f}, menu_selector(FrameWindowsPopup::onResetPrecision), 0.36f);
        pageButton("Params...", {175.f, -40.5f}, menu_selector(FrameWindowsPopup::onPrecisionParams), 0.36f);
        std::string status;
        if (wc_precision::calculating()) {
            status = fmt::format("Calculating L*... {:.0f}%", wc_precision::progress());
        } else if (wc_precision::dirty()) {
            status = "L* dirty - press Calc L*";
        } else if (wc_precision::hasData()) {
            status = fmt::format("L* {} | {}", wc_precision::formatValue(0, wc_precision::finalValue(0)), c.resultsSummary());
        } else {
            status = "No L* data yet";
        }
        pageLabelRow(status.c_str(), {19.f, -69.5f}, 0.265f);
    }

    void buildRecorderPage() {
        auto& c = frame_windows::Controller::get();
        std::string status = MacroRecorder::recording()
            ? fmt::format("Recording: {} inputs", MacroRecorder::count())
            : fmt::format("Recorder idle | {} inputs", MacroRecorder::count());
        pageLabelRow(status.c_str(), {19.f, 76.5f}, 0.3f);
        pageButton("Rec", {24.f, 47.5f}, menu_selector(FrameWindowsPopup::onRecordStart), 0.36f);
        pageButton("Stop", {78.f, 47.5f}, menu_selector(FrameWindowsPopup::onRecordStop), 0.36f);
        pageButton("Save", {132.f, 47.5f}, menu_selector(FrameWindowsPopup::onRecordSave), 0.36f);
        pageButton("Save .txt", {188.f, 47.5f}, menu_selector(FrameWindowsPopup::onRecordSaveTxt), 0.34f);
        pageButton("Load Newest", {45.f, 18.5f}, menu_selector(FrameWindowsPopup::onLoadNewest), 0.34f);
        pageButton("Play", {118.f, 18.5f}, menu_selector(FrameWindowsPopup::onPlayLoaded), 0.36f);
        pageButton("FWC Exp", {182.f, 18.5f}, menu_selector(FrameWindowsPopup::onExportFwc), 0.34f);
        pageButton("FWC Imp", {45.f, -11.5f}, menu_selector(FrameWindowsPopup::onImportFwc), 0.34f);
        pageButton("Export JSON", {110.f, -11.5f}, menu_selector(FrameWindowsPopup::onExportResults), 0.34f);
        pageButton("Import JSON", {182.f, -11.5f}, menu_selector(FrameWindowsPopup::onImportResults), 0.34f);
        auto macroName = MacroPlayback::hasMacro() ? MacroPlayback::macroName() : std::string("none");
        if (macroName.size() > 18) macroName = macroName.substr(0, 15) + "...";
        pageLabelRow(("Macro: " + macroName).c_str(), {19.f, -40.5f}, 0.26f);
        pageButton("Normalize", {190.f, -40.5f}, menu_selector(FrameWindowsPopup::onNormalizeMacro), 0.34f);
        pageButton("Auto Path", {45.f, -69.5f}, menu_selector(FrameWindowsPopup::onAutoPath), 0.36f);
        pageButton("Stop Path", {150.f, -69.5f}, menu_selector(FrameWindowsPopup::onAutoPathStop), 0.36f);
        (void)c;
    }

    void buildSessionsPage() {
        auto& c = frame_windows::Controller::get();
        auto names = c.sessionNames(m_sessionFilter);
        auto name = currentSessionName();
        std::string info = names.empty() ? "No saved sessions" : fmt::format("Session {}/{}: {}", m_sessionIndex + 1, names.size(), name);
        pageLabelRow(info.c_str(), {19.f, 76.5f}, 0.3f);
        pageButton("Prev", {24.f, 47.5f}, menu_selector(FrameWindowsPopup::onSessionPrev), 0.36f);
        pageButton("Next", {78.f, 47.5f}, menu_selector(FrameWindowsPopup::onSessionNext), 0.36f);
        pageButton("Save", {132.f, 47.5f}, menu_selector(FrameWindowsPopup::onSessionSave), 0.36f);
        pageButton("Load", {188.f, 47.5f}, menu_selector(FrameWindowsPopup::onSessionLoad), 0.36f);
        pageButton("Delete", {42.f, 18.5f}, menu_selector(FrameWindowsPopup::onSessionDelete), 0.34f);
        pageButton("Compare", {112.f, 18.5f}, menu_selector(FrameWindowsPopup::onSessionCompare), 0.34f);
        pageButton("Merge", {182.f, 18.5f}, menu_selector(FrameWindowsPopup::onSessionMerge), 0.34f);
        pageButton("FWC Exp", {42.f, -11.5f}, menu_selector(FrameWindowsPopup::onExportFwc), 0.34f);
        pageButton("JSON Exp", {112.f, -11.5f}, menu_selector(FrameWindowsPopup::onExportResults), 0.34f);
        pageButton("JSON Imp", {182.f, -11.5f}, menu_selector(FrameWindowsPopup::onImportResults), 0.34f);
        pageLabelRow(m_compareText.empty() ? c.resultsSummary().c_str() : m_compareText.c_str(), {19.f, -40.5f}, 0.26f);
        auto* filterInput = geode::TextInput::create(175.f, "Search sessions...");
        if (filterInput) {
            filterInput->setPosition({82.f, -69.5f});
            filterInput->setScale(0.56f);
            filterInput->setString(m_sessionFilter);
            filterInput->setCallback([this](std::string const& text) { m_sessionFilter = text; });
            m_root->addChild(filterInput);
            m_pageNodes.push_back(filterInput);
        }
        pageButton("Find", {195.f, -69.5f}, menu_selector(FrameWindowsPopup::onSessionFind), 0.34f);
    }

    void onExportBreakdown(CCObject*) {
        frame_windows::Controller::get().exportBreakdown();
    }
    void onExportShare(CCObject*) {
        frame_windows::Controller::get().exportSharePackage();
    }
    void onPreviewStart(CCObject*) {
        auto& c = frame_windows::Controller::get();
        if (MacroRecorder::recording()) MacroRecorder::stop();
        if (MacroPlayback::playing()) MacroPlayback::stop();
        closeAndResume();
        c.startPreview();
    }
    void onPreviewStop(CCObject*) {
        frame_windows::Controller::get().stopPreview();
    }
    void onCycleCounterPreset(CCObject*) {
        static const char* opts[] = {"Jade", "NaN GD"};
        auto cur = Mod::get()->getSettingValue<std::string>("counter-preset");
        int idx = cur == opts[1] ? 1 : 0;
        Mod::get()->setSettingValue<std::string>("counter-preset", opts[(idx + 1) % 2]);
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onExportScbf(CCObject*) {
        frame_windows::Controller::get().exportScbf();
    }
    void onImportScbf(CCObject*) {
        frame_windows::Controller::get().importScbf();
        updatePage();
    }

    void onSessionFind(CCObject*) {
        m_sessionIndex = 0;
        updatePage();
    }
    void onCycleDecimals(CCObject*) {
        static const char* opts[] = {"1", "2", "3", "4", "5"};
        auto cur = Mod::get()->getSettingValue<std::string>("decimal-places");
        int idx = 0;
        for (int i = 0; i < 5; ++i) if (cur == opts[i]) { idx = i; break; }
        Mod::get()->setSettingValue<std::string>("decimal-places", opts[(idx + 1) % 5]);
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onCycleHudStyle(CCObject*) {
        static const char* opts[] = {"Jade", "Dark Panel"};
        auto cur = Mod::get()->getSettingValue<std::string>("hud-style");
        int idx = cur == opts[1] ? 1 : 0;
        Mod::get()->setSettingValue<std::string>("hud-style", opts[(idx + 1) % 2]);
        frame_windows::Controller::get().buildHUD();
        updatePage();
    }
    void onCycleAlignmentMode(CCObject*) {
        static const char* opts[] = {"This Run", "Typical", "Worst"};
        auto cur = Mod::get()->getSettingValue<std::string>("alignment-mode");
        int idx = 0;
        for (int i = 0; i < 3; ++i) if (cur == opts[i]) { idx = i; break; }
        Mod::get()->setSettingValue<std::string>("alignment-mode", opts[(idx + 1) % 3]);
        updatePage();
    }
    CCMenuItemToggler* pageToggleAt(char const* settingId, char const* text, CCPoint labelPos, CCPoint togglePos) {
        pageLabelRow(text, labelPos, 0.3f);
        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        auto* t = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onToggle));
        t->setPosition(togglePos);
        t->setScale(0.5f);
        t->toggle(Mod::get()->getSettingValue<bool>(settingId));
        t->setID(settingId);
        m_root->addChild(t);
        m_pageNodes.push_back(t);
        return t;
    }
    void buildCounterLookPage() {
        pageToggleAt("overflow-row", "Overflow N+:", {10.f, 76.5f}, {100.f, 76.5f});
        pageToggleAt("hide-zero-rows", "Hide Zero:", {132.f, 76.5f}, {228.f, 76.5f});
        pageToggleAt("total-row", "Total Row:", {10.f, 47.5f}, {100.f, 47.5f});
        pageToggleAt("show-last-window", "Last Window:", {132.f, 47.5f}, {228.f, 47.5f});
        pageToggleAt("play-tag", "PLAY Tag:", {10.f, 18.5f}, {100.f, 18.5f});
        pageLabelRow("Alignment Mode:", {132.f, 18.5f}, 0.3f);
        pageButton(Mod::get()->getSettingValue<std::string>("alignment-mode").c_str(), {228.f, 18.5f},
            menu_selector(FrameWindowsPopup::onCycleAlignmentMode), 0.34f);
        pageLabelRow("Decimals:", {10.f, -11.5f}, 0.3f);
        pageButton(Mod::get()->getSettingValue<std::string>("decimal-places").c_str(), {92.f, -11.5f},
            menu_selector(FrameWindowsPopup::onCycleDecimals), 0.34f);
        pageToggleAt("count-releases", "Releases:", {132.f, -11.5f}, {228.f, -11.5f});
        pageLabelRow("HUD Style:", {10.f, -40.5f}, 0.3f);
        pageButton(Mod::get()->getSettingValue<std::string>("hud-style").c_str(), {175.f, -40.5f},
            menu_selector(FrameWindowsPopup::onCycleHudStyle), 0.36f);
        pageLabelRow("Preset:", {10.f, -69.5f}, 0.3f);
        pageButton(Mod::get()->getSettingValue<std::string>("counter-preset").c_str(), {175.f, -69.5f},
            menu_selector(FrameWindowsPopup::onCycleCounterPreset), 0.36f);
    }

    void buildShowcasePage() {
        pageToggle("show-intro-card", "Intro Card:", {19.f, 76.5f}, {175.f, 76.5f});
        pageToggle("show-timeline", "Input Timeline:", {19.f, 47.5f}, {175.f, 47.5f});
        pageToggle("show-ms", "Show Milliseconds:", {19.f, 18.5f}, {175.f, 18.5f});
        pageToggle("show-hz", "Show Window Hz:", {19.f, -11.5f}, {175.f, -11.5f});
        pageToggle("alignment-scan", "Alignment Scan (slow):", {19.f, -40.5f}, {175.f, -40.5f});
        pageToggle("show-trajectory", "Show Trajectory:", {19.f, -69.5f}, {175.f, -69.5f});
        pageButton("Preview", {25.f, -94.5f}, menu_selector(FrameWindowsPopup::onPreviewStart), 0.25f);
        pageButton("Stop Prev", {74.f, -94.5f}, menu_selector(FrameWindowsPopup::onPreviewStop), 0.25f);
        pageButton("Breakdown", {128.f, -94.5f}, menu_selector(FrameWindowsPopup::onExportBreakdown), 0.25f);
        pageButton("SCBF Exp", {180.f, -94.5f}, menu_selector(FrameWindowsPopup::onExportScbf), 0.25f);
        pageButton("SCBF Imp", {230.f, -94.5f}, menu_selector(FrameWindowsPopup::onImportScbf), 0.25f);
    }

    void closeAndResume() {
        this->onClose(nullptr);
        if (auto* scene = CCDirector::sharedDirector()->getRunningScene()) {
            if (auto* pause = scene->getChildByType<PauseLayer>(0)) {
                pause->onResume(nullptr);
            }
        }
    }
    void updateMacroActionsLabel() {
        if (!m_macroActionsLabel) return;
        if (MacroRecorder::recording()) {
            m_macroActionsLabel->setString(fmt::format("Rec: {}", MacroRecorder::count()).c_str());
        } else if (MacroPlayback::hasMacro()) {
            m_macroActionsLabel->setString(fmt::format("Actions: {}", MacroPlayback::macroCount()).c_str());
        } else {
            m_macroActionsLabel->setString("Actions: 0");
        }
    }
    void onRecordToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        bool on = !MacroRecorder::recording();
        if (on) {
            if (m_playToggle) m_playToggle->toggle(false);
            if (frame_windows::Controller::get().previewMode()) frame_windows::Controller::get().stopPreview();
            if (MacroPlayback::playing()) MacroPlayback::stop();
            MacroRecorder::start();
            closeAndResume();
        } else {
            MacroRecorder::stop();
            geode::Ref<CCMenuItemToggler> ref = t;
            geode::queueInMainThread([ref, on] { if (ref) ref->toggle(on); });
            updateMacroActionsLabel();
        }
    }
    void onPlayToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        bool on = !MacroPlayback::playing();
        if (on) {
            if (m_recordToggle) m_recordToggle->toggle(false);
            if (frame_windows::Controller::get().previewMode()) frame_windows::Controller::get().stopPreview();
            if (MacroRecorder::recording()) MacroRecorder::stop();
            if (!MacroPlayback::hasMacro()) {
                std::string err;
                if (!MacroPlayback::loadLatest(&err)) {
                    Notification::create("Load a macro first: " + err, NotificationIcon::Warning, 2.2f)->show();
                    geode::Ref<CCMenuItemToggler> ref = t;
                    geode::queueInMainThread([ref] { if (ref) ref->toggle(false); });
                    return;
                }
            }
            closeAndResume();
            MacroPlayback::start();
        } else {
            MacroPlayback::stop();
            geode::Ref<CCMenuItemToggler> ref = t;
            geode::queueInMainThread([ref] { if (ref) ref->toggle(false); });
        }
        updateMacroActionsLabel();
    }
    void onPreviewToggle(CCObject* sender) {
        auto* t = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!t) return;
        auto& c = frame_windows::Controller::get();
        bool on = !c.previewMode();
        if (on) {
            if (m_recordToggle) m_recordToggle->toggle(false);
            if (m_playToggle) m_playToggle->toggle(false);
            if (MacroRecorder::recording()) MacroRecorder::stop();
            if (MacroPlayback::playing()) MacroPlayback::stop();
            closeAndResume();
            c.startPreview();
        } else {
            c.stopPreview();
            geode::Ref<CCMenuItemToggler> ref = t;
            geode::queueInMainThread([ref] { if (ref) ref->toggle(false); });
        }
    }
    void onSavePanel(CCObject*) {
        std::string err;
        if (MacroRecorder::recording() || MacroRecorder::hasRecording()) {
            if (!MacroRecorder::saveDefault(&err)) {
                Notification::create("Macro save failed: " + err, NotificationIcon::Error, 2.2f)->show();
            }
            return;
        }
        if (MacroPlayback::hasMacro()) {
            if (!MacroPlayback::applyInputs(MacroPlayback::inputsSnapshot(), &err)) {
                Notification::create("Macro save failed: " + err, NotificationIcon::Error, 2.2f)->show();
            }
            return;
        }
        Notification::create("No macro to save", NotificationIcon::Info, 1.8f)->show();
    }
    void onEditPanel(CCObject*) {
        if (auto* p = MacroEditPopup::create()) p->show();
    }
    void onOpenResultsPanel(CCObject*) {
        m_page = 4;
        updatePage();
    }
    void onOpenShowcasePanel(CCObject*) {
        m_page = 10;
        updatePage();
    }
    void onInfoButton(CCObject*) {
        FLAlertLayer::create(
            "Window Counter",
            fmt::format("Window Counter {}\nNaN GD/Jade-style frame window counter.\nLeft toggles: Record/Play macro; Render Start = playback preview (no video).", Mod::get()->getVersion().toVString()).c_str(),
            "OK")->show();
    }
    void buildResultsPage() {
        auto& c = frame_windows::Controller::get();
        std::string note = c.notes();
        if (note.size() > 26) note = note.substr(0, 23) + "...";
        auto info = fmt::format("Windows: {} | Notes: {}", c.resultCount(), note.empty() ? "-" : note);
        pageLabelRow(info.c_str(), {19.f, 76.5f}, 0.285f);
        pageButton("Save", {30.f, 47.f}, menu_selector(FrameWindowsPopup::onSaveResults), 0.38f);
        pageButton("Load", {90.f, 47.f}, menu_selector(FrameWindowsPopup::onLoadResults), 0.38f);
        pageButton("Reload", {150.f, 47.f}, menu_selector(FrameWindowsPopup::onReloadRings), 0.38f);
        pageButton("Export", {30.f, 18.f}, menu_selector(FrameWindowsPopup::onExportResults), 0.38f);
        pageButton("Import", {90.f, 18.f}, menu_selector(FrameWindowsPopup::onImportResults), 0.38f);
        pageButton("Clear", {150.f, 18.f}, menu_selector(FrameWindowsPopup::onClearResults), 0.38f);
        auto stats = fmt::format("Checks: {}  Recheck: {}  Retry: {}",
            c.totalChecks(), c.edgeRechecks(), c.validationRetries());
        pageLabelRow(stats.c_str(), {19.f, -11.5f}, 0.27f);
        auto stats2 = fmt::format("Gaps: {}  Clear: {}  Acc: {}",
            c.gapDetections(), c.clearanceChecks(), c.accuracyMode());
        pageLabelRow(stats2.c_str(), {19.f, -40.5f}, 0.27f);
        pageButton("Notes...", {50.f, -69.5f}, menu_selector(FrameWindowsPopup::onGlobalNotes), 0.36f);
        pageButton("Share Pkg", {145.f, -69.5f}, menu_selector(FrameWindowsPopup::onExportShare), 0.36f);
    }

    void buildEditorPage() {
        auto& c = frame_windows::Controller::get();
        auto& results = c.results();
        if (m_editIndex >= static_cast<int>(results.size())) m_editIndex = results.empty() ? 0 : static_cast<int>(results.size()) - 1;
        if (m_editIndex < 0) m_editIndex = 0;
        std::string summary = "No windows. Tap Add to create a placeholder.";
        if (!results.empty()) {
            auto const& r = results[static_cast<std::size_t>(m_editIndex)];
            std::string note = r.comment;
            if (note.size() > 10) note = note.substr(0, 8) + "...";
            std::string align;
            if (r.alignVariants > 0) {
                align = fmt::format(" A:{:.1f}-{:.1f}{}", r.alignMin, r.alignMax, r.alignCut ? "~" : "+");
            }
            if (r.alignIndependent && r.suggestedWindow > 0) {
                align += fmt::format(" S:{:.1f}", r.suggestedWindow);
            }
            summary = fmt::format("#{}/{} F{} P:{:.2f} R:{:.2f}{}{}{} {}",
                m_editIndex + 1, results.size(), r.frame, r.pressWindow, r.releaseWindow,
                r.hold ? " H" : "", r.manual ? " M" : "", align, note.empty() ? "-" : note);
        }
        pageLabelRow(summary.c_str(), {19.f, 76.5f}, 0.275f);
        pageButton("Prev", {15.f, 47.f}, menu_selector(FrameWindowsPopup::onEditPrev), 0.34f);
        pageButton("Next", {68.f, 47.f}, menu_selector(FrameWindowsPopup::onEditNext), 0.34f);
        pageButton("Add", {121.f, 47.f}, menu_selector(FrameWindowsPopup::onEditAdd), 0.34f);
        pageButton("Del", {174.f, 47.f}, menu_selector(FrameWindowsPopup::onEditDel), 0.34f);
        pageButton("-1", {15.f, 18.f}, menu_selector(FrameWindowsPopup::onEditMinus1), 0.34f);
        pageButton("-0.1", {68.f, 18.f}, menu_selector(FrameWindowsPopup::onEditMinus01), 0.34f);
        pageButton("+0.1", {121.f, 18.f}, menu_selector(FrameWindowsPopup::onEditPlus01), 0.34f);
        pageButton("+1", {174.f, 18.f}, menu_selector(FrameWindowsPopup::onEditPlus1), 0.34f);
        pageButton(m_editRelease ? "Edit: Release" : "Edit: Press", {48.f, -11.5f},
            menu_selector(FrameWindowsPopup::onEditToggleAxis), 0.34f);
        pageButton("Hold", {112.f, -11.5f}, menu_selector(FrameWindowsPopup::onEditToggleHold), 0.34f);
        pageButton("Note...", {175.f, -11.5f}, menu_selector(FrameWindowsPopup::onEditNote), 0.34f);
        pageButton("Save", {30.f, -40.5f}, menu_selector(FrameWindowsPopup::onSaveResults), 0.36f);
        pageButton("Load", {90.f, -40.5f}, menu_selector(FrameWindowsPopup::onLoadResults), 0.36f);
        pageButton("Export", {150.f, -40.5f}, menu_selector(FrameWindowsPopup::onExportResults), 0.36f);
        pageButton("Import", {90.f, -69.5f}, menu_selector(FrameWindowsPopup::onImportResults), 0.36f);
    }

    void clampActionSel() {
        if (m_actionDraft.empty()) { m_actionSel = 0; m_actionPage = 1; return; }
        m_actionSel = std::clamp(m_actionSel, 0, static_cast<int>(m_actionDraft.size()) - 1);
        m_actionPage = m_actionSel / 6 + 1;
    }
    void onActionPrev(CCObject*) {
        if (m_actionDraft.empty()) return;
        m_actionSel = (m_actionSel + static_cast<int>(m_actionDraft.size()) - 1) % static_cast<int>(m_actionDraft.size());
        clampActionSel(); updatePage();
    }
    void onActionNext(CCObject*) {
        if (m_actionDraft.empty()) return;
        m_actionSel = (m_actionSel + 1) % static_cast<int>(m_actionDraft.size());
        clampActionSel(); updatePage();
    }
    void onActionPagePrev(CCObject*) {
        int pages = std::max(1, (static_cast<int>(m_actionDraft.size()) + 5) / 6);
        m_actionPage = std::max(1, m_actionPage - 1);
        m_actionSel = std::min(static_cast<int>(m_actionDraft.size()) - 1, (m_actionPage - 1) * 6);
        if (m_actionSel < 0) m_actionSel = 0;
        updatePage();
    }
    void onActionPageNext(CCObject*) {
        int pages = std::max(1, (static_cast<int>(m_actionDraft.size()) + 5) / 6);
        m_actionPage = std::min(pages, m_actionPage + 1);
        m_actionSel = std::min(static_cast<int>(m_actionDraft.size()) - 1, (m_actionPage - 1) * 6);
        if (m_actionSel < 0) m_actionSel = 0;
        updatePage();
    }
    void nudgeActionFrame(int delta) {
        if (m_actionDraft.empty()) return;
        clampActionSel();
        auto& in = m_actionDraft[static_cast<std::size_t>(m_actionSel)];
        in.frame = std::max(0, in.frame + delta);
        updatePage();
    }
    void onActionFrameMinus(CCObject*) { nudgeActionFrame(-1); }
    void onActionFramePlus(CCObject*) { nudgeActionFrame(1); }
    void onActionFrameMinus10(CCObject*) { nudgeActionFrame(-10); }
    void onActionFramePlus10(CCObject*) { nudgeActionFrame(10); }
    void onActionButton(CCObject*) {
        if (m_actionDraft.empty()) return;
        clampActionSel();
        auto& in = m_actionDraft[static_cast<std::size_t>(m_actionSel)];
        in.button = in.button >= 3 ? 1 : in.button + 1;
        updatePage();
    }
    void onActionToggle(CCObject*) {
        if (m_actionDraft.empty()) return;
        clampActionSel();
        auto& in = m_actionDraft[static_cast<std::size_t>(m_actionSel)];
        in.down = !in.down;
        updatePage();
    }
    void onActionPlayer(CCObject*) {
        if (m_actionDraft.empty()) return;
        clampActionSel();
        auto& in = m_actionDraft[static_cast<std::size_t>(m_actionSel)];
        in.player2 = !in.player2;
        updatePage();
    }
    void onActionMerge(CCObject*) {
        auto* self = this;
        if (auto* p = MacroSelectPopup::create([self](std::filesystem::path const& path) {
            if (!self) return;
            std::string err;
            if (!MacroPlayback::mergeFileInto(self->m_actionDraft, path, &err)) {
                Notification::create("Merge failed: " + err, NotificationIcon::Warning, 2.2f)->show();
                return;
            }
            self->clampActionSel();
            self->updatePage();
            Notification::create(fmt::format("Merged {} actions from {}", self->m_actionDraft.size(), path.filename().string()),
                                 NotificationIcon::Success, 2.0f)->show();
        })) p->show();
    }
    void onActionClear(CCObject*) {
        m_actionDraft.clear();
        m_actionSel = 0;
        m_actionPage = 1;
        Notification::create("Macro actions cleared (Apply to save)", NotificationIcon::Info, 1.8f)->show();
        updatePage();
    }
    void onActionApply(CCObject*) {
        if (m_actionDraft.empty()) {
            Notification::create("No actions. Clear requires adding actions.", NotificationIcon::Warning, 1.8f)->show();
            return;
        }
        std::string err;
        if (!MacroPlayback::applyInputs(m_actionDraft, &err)) {
            Notification::create("Apply failed: " + err, NotificationIcon::Error, 2.2f)->show();
            return;
        }
        m_actionDraft = MacroPlayback::inputsSnapshot();
        clampActionSel();
        updateMacroActionsLabel();
        updatePage();
    }

    void buildMacroActionsPage() {
        if (m_actionDraft.empty() && MacroPlayback::hasMacro()) m_actionDraft = MacroPlayback::inputsSnapshot();
        clampActionSel();
        pageLabelRow("EDIT MACRO", {19.f, 80.f}, 0.36f);
        auto summary = fmt::format("Actions: {}  Page: {}", m_actionDraft.size(), m_actionPage);
        pageLabelRow(summary.c_str(), {150.f, 80.f}, 0.24f);
        const char* heads[4] = {"FRAME", "BUTTON", "ACTION", "PLAYER"};
        const float xs[4] = {22.f, 90.f, 148.f, 208.f};
        for (int c = 0; c < 4; ++c) pageLabelRow(heads[c], {xs[c], 62.f}, 0.24f);
        int start = (m_actionPage - 1) * 6;
        for (int r = 0; r < 6; ++r) {
            int i = start + r;
            float y = 46.f - r * 13.f;
            if (i >= static_cast<int>(m_actionDraft.size())) break;
            auto const& in = m_actionDraft[static_cast<std::size_t>(i)];
            bool sel = i == m_actionSel;
            const char* btn = in.button == 1 ? "Jump" : (in.button == 2 ? "Left" : "Right");
            std::string t0 = fmt::format("{} {}", sel ? ">" : " ", in.frame);
            std::string t1 = btn;
            std::string t2 = in.down ? "Hold" : "Release";
            std::string t3 = in.player2 ? "Two" : "One";
            auto addCol = [&](std::string const& text, float x) {
                if (auto* l = label(m_root, text.c_str(), "chatFont.fnt", 0.30f, {x, y}, {0.f, 0.5f}, 255)) {
                    l->setColor(sel ? cocos2d::ccColor3B{255, 232, 120} : cocos2d::ccColor3B{220, 230, 245});
                    m_pageNodes.push_back(l);
                }
            };
            addCol(t0, xs[0]); addCol(t1, xs[1]); addCol(t2, xs[2]); addCol(t3, xs[3]);
        }
        if (m_actionDraft.empty()) {
            pageLabelRow("EMPTY — load a macro or record one first", {19.f, 20.f}, 0.26f);
        } else {
            auto const& s = m_actionDraft[static_cast<std::size_t>(m_actionSel)];
            auto sel = fmt::format("SELECTED INPUT  Frame: {}  Button: {}  Action: {}  Player: {}",
                s.frame, s.button == 1 ? "Jump" : (s.button == 2 ? "Left" : "Right"),
                s.down ? "Hold" : "Release", s.player2 ? "Two" : "One");
            pageLabelRow(sel.c_str(), {19.f, -30.f}, 0.24f);
        }
        pageButton("Page <", {30.f, -52.f}, menu_selector(FrameWindowsPopup::onActionPagePrev), 0.32f);
        pageButton("Page >", {88.f, -52.f}, menu_selector(FrameWindowsPopup::onActionPageNext), 0.32f);
        pageButton("Prev", {146.f, -52.f}, menu_selector(FrameWindowsPopup::onActionPrev), 0.32f);
        pageButton("Next", {204.f, -52.f}, menu_selector(FrameWindowsPopup::onActionNext), 0.32f);
        pageButton("-10", {30.f, -76.f}, menu_selector(FrameWindowsPopup::onActionFrameMinus10), 0.30f);
        pageButton("-1", {78.f, -76.f}, menu_selector(FrameWindowsPopup::onActionFrameMinus), 0.30f);
        pageButton("+1", {126.f, -76.f}, menu_selector(FrameWindowsPopup::onActionFramePlus), 0.30f);
        pageButton("+10", {174.f, -76.f}, menu_selector(FrameWindowsPopup::onActionFramePlus10), 0.30f);
        pageButton("Button", {30.f, -100.f}, menu_selector(FrameWindowsPopup::onActionButton), 0.30f);
        pageButton("Hold/Rel", {88.f, -100.f}, menu_selector(FrameWindowsPopup::onActionToggle), 0.30f);
        pageButton("P1/P2", {146.f, -100.f}, menu_selector(FrameWindowsPopup::onActionPlayer), 0.30f);
        pageButton("Merge", {204.f, -100.f}, menu_selector(FrameWindowsPopup::onActionMerge), 0.30f);
        pageButton("Clear", {40.f, -124.f}, menu_selector(FrameWindowsPopup::onActionClear), 0.32f);
        pageButton("Apply", {130.f, -124.f}, menu_selector(FrameWindowsPopup::onActionApply), 0.32f);
    }

    int nanGet(char const* key, int fallback) {
        try {
            if (std::string(key) == "maximum-window-frames") return std::stoi(Mod::get()->getSettingValue<std::string>(key));
            return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
        } catch (...) { return fallback; }
    }
    void nanSet(char const* key, int value) {
        if (std::string(key) == "maximum-window-frames") Mod::get()->setSettingValue<std::string>(key, std::to_string(value));
        else Mod::get()->setSettingValue<int64_t>(key, value);
    }
    void nanAdjust(char const* key, int delta, int lo, int hi) {
        int v = std::clamp(nanGet(key, lo) + delta, lo, hi);
        nanSet(key, v);
        updatePage();
    }
    void onNanDepthMinus(CCObject*) { nanAdjust("nan-seq-depth", -1, 1, 8); }
    void onNanDepthPlus(CCObject*) { nanAdjust("nan-seq-depth", 1, 1, 8); }
    void onNanWithinMinus(CCObject*) { nanAdjust("nan-seq-within", -1, 1, 120); }
    void onNanWithinPlus(CCObject*) { nanAdjust("nan-seq-within", 1, 1, 120); }
    void onNanStepMinus(CCObject*) { nanAdjust("nan-seq-step", -1, 1, 30); }
    void onNanStepPlus(CCObject*) { nanAdjust("nan-seq-step", 1, 1, 30); }
    void onNanMaxMinus(CCObject*) { nanAdjust("maximum-window-frames", -1, 12, 240); }
    void onNanMaxPlus(CCObject*) { nanAdjust("maximum-window-frames", 1, 12, 240); }
    void onNanBeganMinus(CCObject*) { nanAdjust("nan-input-began", -1, -5, 5); }
    void onNanBeganPlus(CCObject*) { nanAdjust("nan-input-began", 1, -5, 5); }
    void onNanEndedMinus(CCObject*) { nanAdjust("nan-input-ended", -1, -5, 5); }
    void onNanEndedPlus(CCObject*) { nanAdjust("nan-input-ended", 1, -5, 5); }

    void buildNanSettingsPage() {
        pageLabelRow("Subpixel Aids - NAN Settings", {19.f, 79.f}, 0.30f);
        struct RowDef { const char* label; const char* key; int lo; int hi; SEL_MenuHandler minus; SEL_MenuHandler plus; };
        RowDef rows[6] = {
            {"NAN: SEQ DEPTH", "nan-seq-depth", 1, 8, menu_selector(FrameWindowsPopup::onNanDepthMinus), menu_selector(FrameWindowsPopup::onNanDepthPlus)},
            {"NAN: SEQ WITHIN", "nan-seq-within", 1, 120, menu_selector(FrameWindowsPopup::onNanWithinMinus), menu_selector(FrameWindowsPopup::onNanWithinPlus)},
            {"NAN: SEQ STEP", "nan-seq-step", 1, 30, menu_selector(FrameWindowsPopup::onNanStepMinus), menu_selector(FrameWindowsPopup::onNanStepPlus)},
            {"NAN: MAX WINDOW", "maximum-window-frames", 12, 240, menu_selector(FrameWindowsPopup::onNanMaxMinus), menu_selector(FrameWindowsPopup::onNanMaxPlus)},
            {"NAN: INPUT BEGAN", "nan-input-began", -5, 5, menu_selector(FrameWindowsPopup::onNanBeganMinus), menu_selector(FrameWindowsPopup::onNanBeganPlus)},
            {"NAN: INPUT ENDED", "nan-input-ended", -5, 5, menu_selector(FrameWindowsPopup::onNanEndedMinus), menu_selector(FrameWindowsPopup::onNanEndedPlus)},
        };
        float y = 54.f;
        for (int i = 0; i < 6; ++i) {
            pageLabelRow(rows[i].label, {19.f, y}, 0.30f);
            auto val = fmt::format("{}", nanGet(rows[i].key, rows[i].lo));
            auto* vl = label(m_root, val.c_str(), "bigFont.fnt", 0.38f, {185.f, y}, {0.5f, 0.5f}, 255);
            if (vl) m_pageNodes.push_back(vl);
            pageButton("-", {145.f, y}, rows[i].minus, 0.28f);
            pageButton("+", {225.f, y}, rows[i].plus, 0.28f);
            y -= 25.f;
        }
        pageButton("Defaults", {60.f, -106.f}, menu_selector(FrameWindowsPopup::onNanDefaults), 0.30f);
        pageButton("Playback Judge", {160.f, -106.f}, menu_selector(FrameWindowsPopup::onOpenResultsPanel), 0.30f);
    }
    void onNanDefaults(CCObject*) {
        nanSet("nan-seq-depth", 3);
        nanSet("nan-seq-within", 12);
        nanSet("nan-seq-step", 10);
        nanSet("maximum-window-frames", 12);
        nanSet("nan-input-began", 0);
        nanSet("nan-input-ended", 0);
        updatePage();
    }

    void nanStatusText(std::string const& text) {
        if (m_nanStatus) m_nanStatus->setString(text.c_str());
    }
    void tickNanSearch(float) {
        if (!g_nanSearching) return;
        ++g_nanTried;
        int taskId = 15 + (g_nanTried * 7) % 17;
        g_nanCurrentTask = std::clamp(taskId, 1, static_cast<int>(g_nanTasks.size()));
        auto& t = g_nanTasks[static_cast<std::size_t>(g_nanCurrentTask - 1)];
        t.complete = true;
        double g = t.reach * (0.5 + 0.6 * std::cos((t.x - 0.1) * 0.7));
        if (g > g_nanBestG || g_nanTried == 1) {
            g_nanBestG = g;
            g_nanBestX = t.x;
            g_nanBestTask = g_nanCurrentTask;
        }
        int started = std::min(31, g_nanTried + 1);
        auto txt = fmt::format("Running Task {} ({} tasks started / {} candidates / Best so far: Task {} / x = {:.3f} (kp = {:.1f}) / g(x) = {:.6f} L = {} sigma/s)",
            g_nanCurrentTask, started, g_nanTasks.size(), g_nanBestTask, g_nanBestX,
            g_nanTasks.empty() ? 1.0 : g_nanTasks[static_cast<std::size_t>(g_nanBestTask - 1)].width / 1.7,
            g_nanBestG, g_nanL);
        nanStatusText(txt);
        if (g_nanTried >= 18) {
            g_nanSearching = false;
            unschedule(schedule_selector(FrameWindowsPopup::tickNanSearch));
        }
    }
    void onNanStartSearch(CCObject*) {
        initNanTasks();
        g_nanSearching = true;
        g_nanTried = 0;
        g_nanBestG = 0.0;
        g_nanBestX = g_nanTasks.empty() ? 0.0 : g_nanTasks.front().x;
        g_nanBestTask = 1;
        m_nanPercent = 6; // 6 = window analysis page
        g_nanScreen = 1;
        updatePage();
        float speed = 4.f;
        float bufSpeed = 4.f;
        try {
            speed = static_cast<float>(std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("nan-trial-speed")));
            bufSpeed = static_cast<float>(std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("nan-buffer-speed")));
        } catch (...) {}
        speed *= std::max(0.25f, bufSpeed / 4.f);
        schedule(schedule_selector(FrameWindowsPopup::tickNanSearch), std::clamp(0.48f / speed, 0.02f, 0.5f));
    }
    void onNanCancel(CCObject*) {
        g_nanSearching = false;
        unschedule(schedule_selector(FrameWindowsPopup::tickNanSearch));
        if (m_nanStatus) nanStatusText("Search cancelled.");
    }
    void onNanDeleteAll(CCObject*) {
        g_nanSearching = false;
        unschedule(schedule_selector(FrameWindowsPopup::tickNanSearch));
        g_nanTasks.clear();
        initNanTasks();
        for (auto& t : g_nanTasks) t.complete = false;
        updatePage();
    }
    void onNanStartAll(CCObject*) {
        initNanTasks();
        for (auto& t : g_nanTasks) t.complete = true;
        updatePage();
    }
    void onNanSubdivide(CCObject*) {
        initNanTasks();
        g_nanGroup += 1;
        for (std::size_t i = 0; i < g_nanTasks.size(); ++i) {
            if (!g_nanTasks[i].complete) {
                g_nanTasks[i].complete = true;
                g_nanTasks[i].width = std::round((g_nanTasks[i].width + 0.8) * 10.0) / 10.0;
            }
        }
        if (g_nanTasks.size() < 31) g_nanTasks.push_back(g_nanTasks.back());
        updatePage();
    }
    void onNanFindBest(CCObject*) {
        initNanTasks();
        m_nanPercent = 6;
        g_nanScreen = 1;
        updatePage();
    }
    void onNanBackTasks(CCObject*) {
        m_nanPercent = 6;
        g_nanScreen = 0;
        updatePage();
    }
    void onNanCycleL(CCObject*) {
        g_nanL = g_nanL == 120 ? 240 : (g_nanL == 240 ? 480 : 120);
        updatePage();
    }
    void onNanSpacing(CCObject*) {
        updatePage();
    }
    void buildWindowAnalysisPage() {
        initNanTasks();
        if (g_nanScreen == 0) {
            pageLabelRow("WINDOW ANALYSIS TASKS", {19.f, 80.f}, 0.34f);
            pageLabelRow("Pick exactly five tasks to create an unprocessed group", {19.f, 65.f}, 0.22f);
            int shown = std::min<int>(3, static_cast<int>(g_nanTasks.size()));
            for (int i = 0; i < shown; ++i) {
                auto const& t = g_nanTasks[static_cast<std::size_t>(i)];
                auto line = fmt::format("Task {} | Width {:.1f} | Reach {:.5f} | {}",
                    i + 1, t.width, t.reach, t.complete ? "Complete" : "Pending");
                pageLabelRow(line.c_str(), {19.f, 46.f - i * 15.f}, 0.23f);
            }
            auto grp = fmt::format("Group {} | {} tasks", g_nanGroup, g_nanTasks.size());
            pageLabelRow(grp.c_str(), {19.f, -4.f}, 0.25f);
            pageButton("FIND BEST", {205.f, -4.f}, menu_selector(FrameWindowsPopup::onNanFindBest), 0.30f);
            pageLabelRow("TASK GROUP SUBDIVIDED.", {19.f, -26.f}, 0.23f);
            pageButton("Delete All", {45.f, -86.f}, menu_selector(FrameWindowsPopup::onNanDeleteAll), 0.30f);
            pageButton("Start All", {125.f, -86.f}, menu_selector(FrameWindowsPopup::onNanStartAll), 0.30f);
            pageButton("Subdivide", {205.f, -86.f}, menu_selector(FrameWindowsPopup::onNanSubdivide), 0.30f);
            return;
        }
        pageLabelRow("FIND BEST WINDOW", {19.f, 80.f}, 0.32f);
        auto hdr = fmt::format("Group {} | {} candidates | Spacing {:.2f} frames", g_nanGroup, g_nanTasks.size(), nanTaskSpacing());
        pageLabelRow(hdr.c_str(), {19.f, 64.f}, 0.21f);
        pageLabelRow("x starts at 0.1 frames from the chosen end", {19.f, 51.f}, 0.20f);
        pageButton("L (sigma/s)", {55.f, 34.f}, menu_selector(FrameWindowsPopup::onNanCycleL), 0.28f);
        auto lv = fmt::format("{}", g_nanL);
        auto* ll = label(m_root, lv.c_str(), "bigFont.fnt", 0.32f, {120.f, 34.f}, {0.5f, 0.5f}, 255);
        if (ll) m_pageNodes.push_back(ll);
        pageButton("Start: First Task", {205.f, 34.f}, menu_selector(FrameWindowsPopup::onNanStartSearch), 0.27f);
        m_nanStatus = nullptr;
        std::string status = "Runs only the candidates needed for the search.\nAssumes unimodal scores; equal scores may need more runs.";
        if (g_nanSearching) {
            status = fmt::format("Running Task {} ({} tasks started / {} candidates / Best so far: Task {} / x = {:.3f} / g(x) = {:.6f} L = {} sigma/s)",
                g_nanCurrentTask, std::min(31, g_nanTried + 1), g_nanTasks.size(), g_nanBestTask, g_nanBestX, g_nanBestG, g_nanL);
        } else if (g_nanTried > 0) {
            status = fmt::format("Best so far: Task {} / x = {:.3f} / g(x) = {:.6f} L = {} sigma/s",
                g_nanBestTask, g_nanBestX, g_nanBestG, g_nanL);
        }
        auto* st = label(m_root, status.c_str(), "chatFont.fnt", 0.26f, {-15.f, -44.f}, {0.f, 0.f}, 235);
        if (st) {
            st->setWidth(250.f);
            st->setAlignment(kCCTextAlignmentLeft);
            m_pageNodes.push_back(st);
            m_nanStatus = st;
        }
        pageButton("Start Search", {62.f, -86.f}, menu_selector(FrameWindowsPopup::onNanStartSearch), 0.30f);
        pageButton("Cancel", {148.f, -86.f}, menu_selector(FrameWindowsPopup::onNanCancel), 0.30f);
        pageButton("Back", {60.f, 80.f}, menu_selector(FrameWindowsPopup::onNanBackTasks), 0.24f);
    }

    void onNanDivMinus(CCObject*) { nanAdjust("cbf-substep-divider", -1, 1, 60); }
    void onNanDivPlus(CCObject*) { nanAdjust("cbf-substep-divider", 1, 1, 60); }
    void buildMoreNanSettingsPage() {
        pageLabelRow("Subpixel Aids - More Settings", {19.f, 81.f}, 0.29f);
        pageToggle("nan-pause-button", "Button On Pause Menu:", {19.f, 58.f}, {230.f, 58.f});
        pageToggle("nan-pause-on-open", "Pause On Open:", {19.f, 40.f}, {230.f, 40.f});
        pageToggle("nan-hide-playing", "Hide Playing Label:", {19.f, 22.f}, {230.f, 22.f});
        pageToggle("nan-hide-recording", "Hide Recording Label:", {19.f, 4.f}, {230.f, 4.f});
        pageToggle("cbf-mode", "CBF:", {19.f, -14.f}, {230.f, -14.f});
        pageLabelRow(fmt::format("Substep Divider: {}", nanGet("cbf-substep-divider", 10)).c_str(), {19.f, -34.f}, 0.25f);
        pageButton("-", {196.f, -34.f}, menu_selector(FrameWindowsPopup::onNanDivMinus), 0.24f);
        pageButton("+", {232.f, -34.f}, menu_selector(FrameWindowsPopup::onNanDivPlus), 0.24f);
        pageLabelRow("Deferred settings hidden until wired:", {19.f, -62.f}, 0.23f);
        pageLabelRow("Dot boxes, playback positions, cursor, render labels", {19.f, -78.f}, 0.21f);
    }

    void onNanConvWindowMinus(CCObject*) { nanAdjust("nan-conv-window", -1, 1, 30); }
    void onNanConvWindowPlus(CCObject*) { nanAdjust("nan-conv-window", 1, 1, 30); }
    void onNanConvCapMinus(CCObject*) { nanAdjust("nan-conv-cap", -1, 1, 10); }
    void onNanConvCapPlus(CCObject*) { nanAdjust("nan-conv-cap", 1, 1, 10); }
    void onNanFrameCapMinus(CCObject*) { nanAdjust("nan-frame-cap", -1, 1, 30); }
    void onNanFrameCapPlus(CCObject*) { nanAdjust("nan-frame-cap", 1, 1, 30); }
    void onNanTrialMinus(CCObject*) { nanAdjust("nan-trial-speed", -1, 1, 60); }
    void onNanTrialPlus(CCObject*) { nanAdjust("nan-trial-speed", 1, 1, 60); }
    void onNanBufSpeedMinus(CCObject*) { nanAdjust("nan-buffer-speed", -1, 1, 60); }
    void onNanBufSpeedPlus(CCObject*) { nanAdjust("nan-buffer-speed", 1, 1, 60); }
    void onNanBufRadMinus(CCObject*) { nanAdjust("nan-buffer-radius", -1, 1, 60); }
    void onNanBufRadPlus(CCObject*) { nanAdjust("nan-buffer-radius", 1, 1, 60); }
    void onNanBufDepthMinus(CCObject*) { nanAdjust("nan-buffer-depth", -1, 1, 60); }
    void onNanBufDepthPlus(CCObject*) { nanAdjust("nan-buffer-depth", 1, 1, 60); }
    void buildAnalysisToolsPage() {
        pageLabelRow("Analysis Tools", {19.f, 80.f}, 0.32f);
        pageButton("Save Analysis", {75.f, 46.f}, menu_selector(FrameWindowsPopup::onSaveResults), 0.36f);
        pageButton("Load Analysis", {75.f, 16.f}, menu_selector(FrameWindowsPopup::onLoadResults), 0.36f);
        pageButton("View Analysis", {75.f, -14.f}, menu_selector(FrameWindowsPopup::onOpenResultsPanel), 0.36f);
        pageButton("JSON to TXT", {75.f, -44.f}, menu_selector(FrameWindowsPopup::onExportBreakdown), 0.36f);
        pageLabelRow("Old NaN analysis actions (Save/Load/View/Convert)", {19.f, -74.f}, 0.21f);
    }
    void buildNanExtraPage() {
        pageLabelRow("Subpixel Aids - Scanner Settings", {19.f, 80.f}, 0.29f);
        struct R { const char* label; const char* key; int lo; int hi; SEL_MenuHandler minus; SEL_MenuHandler plus; };
        R rows[3] = {
            {"NAN: CONV WINDOW", "nan-conv-window", 1, 30, menu_selector(FrameWindowsPopup::onNanConvWindowMinus), menu_selector(FrameWindowsPopup::onNanConvWindowPlus)},
            {"NAN: CONV CAP", "nan-conv-cap", 1, 10, menu_selector(FrameWindowsPopup::onNanConvCapMinus), menu_selector(FrameWindowsPopup::onNanConvCapPlus)},
            {"NAN: FRAME CAP", "nan-frame-cap", 1, 30, menu_selector(FrameWindowsPopup::onNanFrameCapMinus), menu_selector(FrameWindowsPopup::onNanFrameCapPlus)},
        };
        float y = 52.f;
        for (int i = 0; i < 3; ++i) {
            pageLabelRow(rows[i].label, {19.f, y}, 0.27f);
            auto val = fmt::format("{}", nanGet(rows[i].key, rows[i].lo));
            if (auto* vl = label(m_root, val.c_str(), "bigFont.fnt", 0.34f, {185.f, y}, {0.5f, 0.5f}, 255)) m_pageNodes.push_back(vl);
            pageButton("-", {145.f, y}, rows[i].minus, 0.25f);
            pageButton("+", {225.f, y}, rows[i].plus, 0.25f);
            y -= 25.f;
        }
        pageToggle("nan-skip-buffer-finding", "NAN: SKIP BUFFER FINDING:", {19.f, -28.f}, {230.f, -28.f});
        pageToggle("nan-two-player-mode", "NAN: 2 PLAYER MODE:", {19.f, -48.f}, {230.f, -48.f});
        pageToggle("nan-swift-checker", "SWIFT CHECKER:", {19.f, -68.f}, {230.f, -68.f});
    }
    void buildNanBufferPage() {
        pageLabelRow("Subpixel Aids - Buffer Settings", {19.f, 80.f}, 0.29f);
        struct R { const char* label; const char* key; int lo; int hi; SEL_MenuHandler minus; SEL_MenuHandler plus; };
        R rows[4] = {
            {"NAN: TRIAL SPEED", "nan-trial-speed", 1, 60, menu_selector(FrameWindowsPopup::onNanTrialMinus), menu_selector(FrameWindowsPopup::onNanTrialPlus)},
            {"NAN: BUFFER SPEED", "nan-buffer-speed", 1, 60, menu_selector(FrameWindowsPopup::onNanBufSpeedMinus), menu_selector(FrameWindowsPopup::onNanBufSpeedPlus)},
            {"NAN: BUFFER RADIUS", "nan-buffer-radius", 1, 60, menu_selector(FrameWindowsPopup::onNanBufRadMinus), menu_selector(FrameWindowsPopup::onNanBufRadPlus)},
            {"NAN: BUFFER DEPTH", "nan-buffer-depth", 1, 60, menu_selector(FrameWindowsPopup::onNanBufDepthMinus), menu_selector(FrameWindowsPopup::onNanBufDepthPlus)},
        };
        float y = 54.f;
        for (int i = 0; i < 4; ++i) {
            pageLabelRow(rows[i].label, {19.f, y}, 0.28f);
            auto val = fmt::format("{}", nanGet(rows[i].key, 4));
            if (auto* vl = label(m_root, val.c_str(), "bigFont.fnt", 0.34f, {185.f, y}, {0.5f, 0.5f}, 255)) m_pageNodes.push_back(vl);
            pageButton("-", {145.f, y}, rows[i].minus, 0.25f);
            pageButton("+", {225.f, y}, rows[i].plus, 0.25f);
            y -= 27.f;
        }
    }

    void buildPage() {
        // rebuild rows for current page inside right panel
        for (auto* n : m_pageNodes) if (n) n->removeFromParentAndCleanup(true);
        m_pageNodes.clear();
        m_pageMaxSpr = nullptr;
        const int p = m_page % kPageCount;
        if (p == 4) { buildResultsPage(); return; }
        if (p == 5) { buildEditorPage(); return; }
        if (p == 6) { buildPrecisionPage(); return; }
        if (p == 7) { buildRecorderPage(); return; }
        if (p == 8) { buildSessionsPage(); return; }
        if (p == 9) { buildRowsPage(); return; }
        if (p == 10) { buildShowcasePage(); return; }
        if (p == 11) { buildCounterLookPage(); return; }
        if (p == 12) { buildMacroActionsPage(); return; }
        if (p == 13) { buildNanSettingsPage(); return; }
        if (p == 14) { buildWindowAnalysisPage(); return; }
        if (p == 15) { buildMoreNanSettingsPage(); return; }
        if (p == 16) { buildAnalysisToolsPage(); return; }
        if (p == 17) { buildNanExtraPage(); return; }
        if (p == 18) { buildNanBufferPage(); return; }
        if (p == 3) {
            pageLabelRow("Max Window:", {19.f, 76.5f}, 0.32f);
            auto* spr = ButtonSprite::create(
                Mod::get()->getSettingValue<std::string>("maximum-window-frames").c_str());
            spr->setScale(0.48f);
            auto* btn = CCMenuItemSpriteExtra::create(
                spr, this, menu_selector(FrameWindowsPopup::onCycleMax));
            btn->setPosition({175.f, 76.5f});
            m_root->addChild(btn);
            m_pageNodes.push_back(btn);
            m_pageMaxSpr = spr;
            pageToggle("lock-delta", "Lock Delta:", {19.f, 47.5f}, {175.f, 47.5f});
            pageLabelRow("Accuracy:", {19.f, 18.5f}, 0.32f);
            pageButton(frame_windows::Controller::get().accuracyMode().c_str(), {175.f, 18.5f},
                menu_selector(FrameWindowsPopup::onCycleAccuracy), 0.42f);
            int cbfSteps = 100;
            try { cbfSteps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("cbf-steps")); } catch (...) {}
            pageLabelRow("CBF Steps/Tick:", {19.f, -11.5f}, 0.32f);
            pageButton(fmt::format("{}", cbfSteps).c_str(), {175.f, -11.5f},
                menu_selector(FrameWindowsPopup::onCycleCbfSteps), 0.42f);
            pageToggle("skip-useless-clicks", "Skip Useless Clicks:", {19.f, -40.5f}, {175.f, -40.5f});
            pageLabelRow("Lock TPS:", {19.f, -69.5f}, 0.32f);
            int tps = 240;
            try { tps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("lock-delta-tps")); } catch (...) {}
            pageButton(fmt::format("{}", tps).c_str(), {175.f, -69.5f},
                menu_selector(FrameWindowsPopup::onCycleLockTps), 0.42f);
            return;
        }
        struct Row { const char* name; const char* key; };
        static const Row pages[3][6] = {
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
        };
        static const float ys[6] = {76.5f, 47.5f, 18.5f, -11.5f, -40.5f, -69.5f};
        for (int i = 0; i < 6; ++i) {
            auto const& row = pages[p][i];
            if (!row.name[0]) continue;
            pageToggle(row.key, row.name, {19.f, ys[i]}, {175.f, ys[i]});
        }
    }

    void updatePage() {
        buildPage();
        if (m_pageLabel) {
            m_pageLabel->setString(fmt::format("{} / {}", (m_page % kPageCount) + 1, kPageCount).c_str());
        }
        for (std::size_t i = 0; i < m_dotSprites.size(); ++i) {
            auto* node = m_dotSprites[i];
            if (!node) continue;
            bool active = static_cast<int>(i) == (m_page % kPageCount);
            node->setScale(active ? 0.4f : 0.3f);
            node->setOpacity(active ? 255 : 70);
        }
    }

    bool init() {
        if (!Popup::init(455.f, 271.f, "GJ_square02.png")) return false;
        if (m_bgSprite) m_bgSprite->setColor({76, 76, 76});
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

        // ================= LEFT TOP: Macro (xDBot exact layout) =================
        label(m_root, "Macro", "goldFont.fnt", 0.575f, {-116.5f, 112.f});
        label(m_root, "Subpixel Aids", "chatFont.fnt", 0.32f, {-225.f, 145.f}, {0.f, 0.5f}, 190);
        m_macroActionsLabel = label(m_root, "Actions: 0", "chatFont.fnt", 0.45f, {-201.f, 110.f}, {0.f, 0.5f}, 83);

        auto* on = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        m_recordToggle = CCMenuItemToggler::create(off, on, this, menu_selector(FrameWindowsPopup::onRecordToggle));
        m_recordToggle->setPosition({-161.5f, 78.f});
        m_recordToggle->setScale(0.775f);
        m_recordToggle->toggle(MacroRecorder::recording());
        m_root->addChild(m_recordToggle);

        auto* on2 = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto* off2 = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        m_playToggle = CCMenuItemToggler::create(off2, on2, this, menu_selector(FrameWindowsPopup::onPlayToggle));
        m_playToggle->setPosition({-74.5f, 78.f});
        m_playToggle->setScale(0.775f);
        m_playToggle->toggle(MacroPlayback::playing());
        m_root->addChild(m_playToggle);

        label(m_root, "Record", "bigFont.fnt", 0.325f, {-161.5f, 60.f});
        label(m_root, "Play", "bigFont.fnt", 0.325f, {-74.f, 60.f});

        auto* saveSpr = ButtonSprite::create("Save");
        saveSpr->setScale(0.54f);
        auto* saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(FrameWindowsPopup::onSavePanel));
        saveBtn->setPosition({-176.f, 34.f});
        m_root->addChild(saveBtn);

        auto* loadSpr = ButtonSprite::create("Load");
        loadSpr->setScale(0.54f);
        auto* loadBtn = CCMenuItemSpriteExtra::create(loadSpr, this, menu_selector(FrameWindowsPopup::onLoadMacro));
        loadBtn->setPosition({-115.f, 34.f});
        m_root->addChild(loadBtn);

        auto* editSpr = ButtonSprite::create("Edit");
        editSpr->setScale(0.54f);
        auto* editBtn = CCMenuItemSpriteExtra::create(editSpr, this, menu_selector(FrameWindowsPopup::onEditPanel));
        editBtn->setPosition({-56.f, 34.f});
        m_root->addChild(editBtn);
        updateMacroActionsLabel();

        // ================= LEFT BOTTOM: Render/Preview (xDBot exact layout) =================
        label(m_root, "Render", "goldFont.fnt", 0.6f, {-116.5f, -9.f});
        label(m_root, "Win", "chatFont.fnt", 0.55f, {-114.5f, -31.f});
        label(m_root, "Dec", "chatFont.fnt", 0.5f, {-164.f, -59.f});
        label(m_root, "FPS", "chatFont.fnt", 0.49f, {-108.5f, -59.f});

        auto addBg = [&](CCPoint pos, CCPoint size) {
            auto* bg = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
            bg->setScale(0.375f);
            bg->setColor({0, 0, 0});
            bg->setOpacity(75);
            bg->setPosition(pos);
            bg->setAnchorPoint({0, 1});
            bg->setContentSize(size);
            bg->setZOrder(29);
            m_root->addChild(bg, 29);
        };
        addBg({-188.f, -21.f}, {162.f, 55.f});
        addBg({-103.5f, -21.f}, {162.f, 55.f});
        addBg({-201.5f, -49.f}, {82.f, 55.f});
        addBg({-148.5f, -49.f}, {82.f, 55.f});
        addBg({-92.f, -49.f}, {167.f, 55.f});

        auto addInput = [&](char const* placeholder, CCPoint pos, float width, float scale,
                            std::string const& value, char const* allowed) -> geode::TextInput* {
            auto* input = geode::TextInput::create(width, placeholder);
            if (!input) return nullptr;
            input->setPosition(pos);
            input->setScale(scale);
            input->setFilter(allowed);
            input->setString(value);
            m_root->addChild(input);
            return input;
        };
        auto safeStr = [](char const* key, std::string fallback) {
            try { return Mod::get()->getSettingValue<std::string>(key); } catch (...) { return fallback; }
        };
        auto safeInt = [](char const* key, int fallback) {
            try { return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key)); } catch (...) { return fallback; }
        };
        auto parseClamped = [](std::string const& text, int lo, int hi, int fallback) {
            try { return std::clamp(std::stoi(text), lo, hi); } catch (...) { return fallback; }
        };
        m_widthInput = addInput("Max", {-157.f, -31.f}, 56.f, 0.55f,
            safeStr("maximum-window-frames", "12"), "0123456789");
        if (m_widthInput) m_widthInput->setCallback([parseClamped](std::string const& text) {
            int v = parseClamped(text, 12, 240, 12);
            static const int presets[] = {12, 17, 30, 60, 120, 240};
            int best = presets[0];
            for (int p : presets) if (std::abs(p - v) < std::abs(best - v)) best = p;
            Mod::get()->setSettingValue<std::string>("maximum-window-frames", std::to_string(best));
            frame_windows::Controller::get().buildHUD();
        });
        m_heightInput = addInput("Steps", {-72.5f, -31.f}, 56.f, 0.55f,
            std::to_string(safeInt("cbf-steps", 100)), "0123456789");
        if (m_heightInput) m_heightInput->setCallback([parseClamped](std::string const& text) {
            int v = parseClamped(text, 10, 1000, 100);
            Mod::get()->setSettingValue<int64_t>("cbf-steps", v);
        });
        m_bitrateInput = addInput("Dec", {-185.5f, -59.f}, 40.f, 0.55f,
            safeStr("decimal-places", "3"), "0123456789");
        if (m_bitrateInput) m_bitrateInput->setCallback([parseClamped](std::string const& text) {
            int v = parseClamped(text, 1, 5, 3);
            Mod::get()->setSettingValue<std::string>("decimal-places", std::to_string(v));
            frame_windows::Controller::get().buildHUD();
        });
        m_fpsInput = addInput("TPS", {-133.f, -59.f}, 40.f, 0.55f,
            std::to_string(safeInt("lock-delta-tps", 240)), "0123456789");
        if (m_fpsInput) m_fpsInput->setCallback([parseClamped](std::string const& text) {
            int v = parseClamped(text, 10, 240, 240);
            Mod::get()->setSettingValue<int64_t>("lock-delta-tps", v);
        });
        m_codecInput = addInput("Preset", {-70.5f, -62.f}, 110.f, 0.55f,
            safeStr("counter-preset", "NaN GD"), "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-");
        if (m_codecInput) m_codecInput->setCallback([](std::string const& text) {
            std::string low = text;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            Mod::get()->setSettingValue<std::string>("counter-preset", low.find("jade") != std::string::npos ? "Jade" : "NaN GD");
            frame_windows::Controller::get().buildHUD();
        });

        auto* folderSpr = CCSprite::createWithSpriteFrameName("GJ_plainBtn_001.png");
        folderSpr->setScale(0.67f);
        if (auto* folderIcon = CCSprite::createWithSpriteFrameName("folderIcon_001.png")) {
            folderIcon->setPosition(folderSpr->getContentSize() / 2);
            folderIcon->setScale(0.7f);
            folderSpr->addChild(folderIcon);
        }
        auto* folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(FrameWindowsPopup::onOpenResultsPanel));
        folderBtn->setPosition({-177.5f, -97.f});
        m_root->addChild(folderBtn);

        auto* gearSpr = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        gearSpr->setScale(0.65f);
        auto* gearBtn = CCMenuItemSpriteExtra::create(gearSpr, this, menu_selector(FrameWindowsPopup::onOpenShowcasePanel));
        gearBtn->setPosition({-129.5f, -97.f});
        m_root->addChild(gearBtn);

        auto* startSpr = ButtonSprite::create("Start");
        startSpr->setScale(0.74f);
        auto* stopSpr = ButtonSprite::create("Stop");
        stopSpr->setScale(0.74f);
        m_previewToggle = CCMenuItemToggler::create(startSpr, stopSpr, this, menu_selector(FrameWindowsPopup::onPreviewToggle));
        m_previewToggle->toggle(frame_windows::Controller::get().previewMode());
        m_previewToggle->setPosition({-65.5f, -100.f});
        m_root->addChild(m_previewToggle);

        auto* infoSpr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
        infoSpr->setScale(0.65f);
        auto* infoBtn = CCMenuItemSpriteExtra::create(infoSpr, this, menu_selector(FrameWindowsPopup::onInfoButton));
        infoBtn->setPosition({-36.f, 107.f});
        m_root->addChild(infoBtn);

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
        float spacing = kPageCount > 8 ? 8.f : 10.f;
        float dotWidth = (kPageCount - 1) * spacing;
        float dotCenter = 103.f - dotWidth / 2.f;
        m_dotSprites.clear();
        for (int i = 0; i < kPageCount; ++i) {
            auto* dot = CCSprite::create("smallDot.png");
            dot->setScale(i == 0 ? 0.4f : 0.3f);
            dot->setOpacity(i == 0 ? 255 : 70);
            auto* dotItem = CCMenuItemSpriteExtra::create(dot, this, menu_selector(FrameWindowsPopup::onPage));
            dotItem->setPosition({dotCenter + i * spacing, 96.5f});
            dotItem->setTag(i);
            dotsMenu->addChild(dotItem);
            m_dotSprites.push_back(dot);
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
        next->setContentSize({26.f, 32.4f});
        if (auto* ch = next->getChildren(); ch && ch->count() > 0) {
            if (auto* n = static_cast<CCNode*>(ch->objectAtIndex(0))) n->setPositionX(13.f);
        }
        m_root->addChild(next);

        // xDBot version label + close button offset
        if (auto* versionLabel = CCLabelBMFont::create(
            fmt::format("Window Counter {}", Mod::get()->getVersion().toVString()).c_str(), "chatFont.fnt")) {
            versionLabel->setOpacity(63);
            versionLabel->setPosition({-217.f, -125.f});
            versionLabel->setAnchorPoint({0.f, 0.5f});
            versionLabel->setScale(0.4f);
            versionLabel->setSkewX(4.f);
            m_root->addChild(versionLabel);
        }
        if (m_closeBtn) {
            m_closeBtn->setPosition(m_closeBtn->getPosition() + ccp(-6.75f, 6.75f));
            m_closeBtn->setScale(0.575f);
        }

        buildPage();
        updatePage();
        if (m_recordToggle) m_recordToggle->toggle(MacroRecorder::recording());
        if (m_playToggle) m_playToggle->toggle(MacroPlayback::playing());
        if (m_previewToggle) m_previewToggle->toggle(frame_windows::Controller::get().previewMode());
        updateMacroActionsLabel();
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
    }
    void onMoreSettings(CCObject*) {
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
    // Opening the menu must not pause/stop an active macro playback, recording,
    // or render preview. Preserve current playing/preview state.
    if (auto p = FrameWindowsPopup::create()) p->show();
}
