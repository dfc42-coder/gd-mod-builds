#include "Controller.hpp"
#include "Precision.hpp"
#include "Rows.hpp"
#include "Macro.hpp"
#include <cmath>
#include <Geode/utils/string.hpp>
#include <system_error>
#include <fstream>

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

namespace {
double effectiveTps() {
    try {
        if (Mod::get()->getSettingValue<bool>("lock-delta")) {
            int tps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("lock-delta-tps"));
            if (tps >= 10 && tps <= 240) return static_cast<double>(tps);
        }
    } catch (...) {}
    return 240.0;
}
int windowDecimals() {
    try {
        auto s = Mod::get()->getSettingValue<std::string>("decimal-places");
        return std::clamp(std::atoi(s.c_str()), 1, 5);
    } catch (...) { return 3; }
}
std::string formatWindowFrames(double frames, std::string const& suffix = "") {
    if (frames <= 0.0) return "X";
    int dec = windowDecimals();
    return fmt::format("{:.{}f}{}", frames, dec, suffix);
}

struct NaNPresetRow { Band band; cocos2d::ccColor3B color; };
const std::array<NaNPresetRow, 7>& nanPresetRows() {
    // Jade/NaN GD palette: tight = red, wide = purple/blue.
    static const std::array<NaNPresetRow, 7> rows = {{
        {{9, 12, "9-12"}, {0x78, 0x77, 0xFE}},
        {{7, 8, "7-8"}, {0x8D, 0xC7, 0xFE}},
        {{5, 6, "5-6"}, {0x8B, 0xFE, 0x8B}},
        {{4, 4, "4"}, {0xFE, 0xFE, 0xFE}},
        {{3, 3, "3"}, {0xFD, 0xFE, 0x78}},
        {{2, 2, "2"}, {0xFF, 0xB3, 0x55}},
        {{1, 1, "1"}, {0xFE, 0x4F, 0x50}},
    }};
    return rows;
}
cocos2d::ccColor3B nanPresetColor(double windowFrames) {
    int w = std::max(1, static_cast<int>(std::floor(std::max(0.0, windowFrames) + 1e-6)));
    if (w <= 1) return {0xFE, 0x4F, 0x50};
    if (w == 2) return {0xFF, 0xB3, 0x55};
    if (w == 3) return {0xFD, 0xFE, 0x78};
    if (w == 4) return {0xFE, 0xFE, 0xFE};
    if (w <= 6) return {0x8B, 0xFE, 0x8B};
    if (w <= 8) return {0x8D, 0xC7, 0xFE};
    if (w <= 12) return {0x78, 0x77, 0xFE};
    return {255, 255, 255};
}
}

void Controller::clearRings() {
    for (auto const& entry : m_markers) {
        auto* marker = entry.node;
        if (!marker) continue;
        if (marker->getParent()) marker->removeFromParentAndCleanup(true);
        marker->release();
    }
    m_markers.clear();
}

cocos2d::CCPoint Controller::ringPos(PlayLayer* layer, cocos2d::CCPoint position) const {
    if (!layer || !layer->m_objectLayer) return position;
    const auto world = layer->m_objectLayer->convertToWorldSpace(position);
    return layer->convertToNodeSpace(world);
}

void Controller::moveRings(PlayLayer* layer) {
    if (!layer || layer != m_level || !layer->m_objectLayer) return;
    for (auto const& entry : m_markers) {
        if (!entry.node) continue;
        entry.node->setPosition(ringPos(layer, entry.worldPosition));
        entry.node->setRotation(0.f);
        entry.node->setScaleX(1.f);
        entry.node->setScaleY(1.f);
    }
}

std::string Controller::sfxPath(int index) const {
    auto path = (Mod::get()->getResourcesDir() / fmt::format("frame{}.mp3", index)).string();
    std::ifstream file(path);
    return file.good() ? path : std::string{};
}

void Controller::loadSfx() {
    if (m_soundsReady) return;
    auto* audio = FMODAudioEngine::get();
    if (!audio) return;
    bool found = false;
    for (int index = 1; index <= 12; ++index) {
        const auto filename = sfxPath(index);
        if (filename.empty()) continue;
        audio->preloadEffect(filename.c_str());
        found = true;
    }
    m_soundsReady = found;
}

int Controller::soundId() {
    constexpr std::uint32_t kBase = 0x51000000u;
    constexpr std::uint32_t kMask = 0x00ffffffu;
    m_soundSerial = (m_soundSerial + 1u) & kMask;
    if (m_soundSerial == 0u) m_soundSerial = 1u;
    return static_cast<int>(kBase | m_soundSerial);
}

void Controller::playSound(double frames) {
    if (frames == 0 || !soundsOn()) return;
    const int index = std::max(1, static_cast<int>(std::min(12.0, std::floor(std::max(0.0, frames) + 1e-6))));

    auto* audio = FMODAudioEngine::get();
    if (!audio) return;
    std::string filename = wc_rows::audioFor(frames);
    if (filename.empty()) {
        if (!m_soundsReady) loadSfx();
        filename = sfxPath(index);
    }
    if (filename.empty()) return;

    const int channelID = audio->getNextChannelID();
    const int uniqueID = soundId();

    audio->playEffectAdvanced(
        filename.c_str(),
        1.f,   
        0.f,
        0.5f,  
        1.f,   
        false,
        false,
        0,
        0,
        0,
        0,
        false,
        uniqueID,
        false, 
        false,
        channelID,
        uniqueID,
        0.f,   
        0
    );
}

void Controller::clearHUD() {
    m_counters.clear();
    m_lastWindowLabel = nullptr;
    m_playTag = nullptr;
    if (m_hud) {
        if (m_hud->getParent()) {
            m_hud->removeFromParentAndCleanup(true);
        }
        m_hud = nullptr;
    }
}

void Controller::resetHUD() {
    bool hideZero = false;
    try { hideZero = Mod::get()->getSettingValue<bool>("hide-zero-rows"); } catch (...) {}
    for (auto& row : m_counters) {
        row.count = 0;
        if (row.valueLabel) {
            row.valueLabel->stopAllActions();
            row.valueLabel->setString("0");
            row.valueLabel->setScale(row.baseScale);
            row.valueLabel->setColor(row.baseColor);
            if (!row.total) row.valueLabel->setVisible(!hideZero);
        }
        if (row.rangeLabel && !row.total) row.rangeLabel->setVisible(!hideZero);
    }
    if (m_lastWindowLabel) m_lastWindowLabel->setString("");
}

void Controller::buildHUD() {
    clearHUD();
    if (!m_level || !countersOn() || m_platformer) return;

    auto* root = cocos2d::CCNode::create();
    if (!root) return;

    const auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
    root->setPosition({9.f, winSize.height - 10.f});
    root->setID("frame-windows-counter-hud"_spr);
    m_level->addChild(root, 1000002);
    m_hud = root;

    bool overflowRow = false, hideZero = false, totalRow = false, lastRow = false, playTag = false;
    try {
        overflowRow = Mod::get()->getSettingValue<bool>("overflow-row");
        hideZero = Mod::get()->getSettingValue<bool>("hide-zero-rows");
        totalRow = Mod::get()->getSettingValue<bool>("total-row");
        lastRow = Mod::get()->getSettingValue<bool>("show-last-window");
        playTag = Mod::get()->getSettingValue<bool>("play-tag");
    } catch (...) {}

    std::vector<Band> buckets;
    std::vector<cocos2d::ccColor3B> colors;
    if (wc_rows::customEnabled()) {
        for (auto const& p : wc_rows::presets()) {
            if (!p.showInHud) continue;
            std::string label = p.label;
            if (label.empty()) {
                label = p.minWindow == p.maxWindow
                    ? fmt::format("{:.0f}", p.minWindow)
                    : fmt::format("{:.0f}-{:.0f}", p.minWindow, p.maxWindow);
            }
            buckets.push_back({
                static_cast<std::int64_t>(std::llround(p.minWindow)),
                static_cast<std::int64_t>(std::llround(p.maxWindow)),
                label
            });
            colors.push_back(p.color);
        }
    } else {
        std::string preset = "NaN GD";
        try { preset = Mod::get()->getSettingValue<std::string>("counter-preset"); } catch (...) {}
        if (preset == "NaN GD") {
            for (auto const& row : nanPresetRows()) {
                buckets.push_back(row.band);
                colors.push_back(row.color);
            }
        } else {
            buckets = bandsForPreset(windowMax());
            colors.reserve(buckets.size());
            for (auto const& b : buckets) colors.push_back(ringColor(static_cast<double>(b.maxFrames)));
        }
    }
    if (buckets.empty()) {
        root->removeFromParentAndCleanup(true);
        m_hud = nullptr;
        return;
    }

    std::int64_t maxBand = 0;
    for (auto const& b : buckets) maxBand = std::max(maxBand, b.maxFrames);
    bool ascending = buckets.front().minFrames <= buckets.back().minFrames;
    if (overflowRow && maxBand > 0) {
        Band ov{maxBand + 1, 999999, fmt::format("{}+", maxBand)};
        cocos2d::ccColor3B ovColor{255, 255, 255};
        if (ascending) {
            buckets.push_back(ov);
            colors.push_back(ovColor);
        } else {
            buckets.insert(buckets.begin(), ov);
            colors.insert(colors.begin(), ovColor);
        }
    }
    if (totalRow) {
        buckets.push_back(Band{-1, -1, "Total"});
        colors.push_back(cocos2d::ccColor3B{255, 255, 255});
    }

    m_counters.reserve(buckets.size());
    const float rowH = (buckets.size() > 10) ? 13.5f : 15.5f;
    const float textScale = (buckets.size() > 10) ? 0.46f : 0.52f;
    std::string hudStyle = "Jade";
    try { hudStyle = Mod::get()->getSettingValue<std::string>("hud-style"); } catch (...) {}
    if (hudStyle == "Dark Panel") {
        if (auto* bg = CCScale9Sprite::create("square02b_001.png")) {
            bool detail = lastRow;
            try { detail = detail || Mod::get()->getSettingValue<bool>("show-ms") || Mod::get()->getSettingValue<bool>("show-hz"); } catch (...) {}
            bg->setContentSize({146.f, rowH * static_cast<float>(buckets.size()) + 14.f + (detail ? 14.f : 0.f)});
            bg->setAnchorPoint({0.f, 1.f});
            bg->setPosition({-7.f, 11.f});
            bg->setColor({0, 0, 0});
            bg->setOpacity(155);
            root->addChild(bg, 0);
        }
    }
    for (std::size_t i = 0; i < buckets.size(); ++i) {
        auto const& bucket = buckets[i];
        const bool isTotal = bucket.minFrames < 0;
        const bool isOverflow = !isTotal && bucket.maxFrames >= 999999;
        const float y = -rowH * static_cast<float>(i);
        const auto color = i < colors.size() ? colors[i] : ringColor(static_cast<std::uint64_t>(std::max<std::int64_t>(0, bucket.maxFrames)));
        cocos2d::CCLabelBMFont* rangeLabel = nullptr;
        if (auto* lbl = cocos2d::CCLabelBMFont::create(
            fmt::format("{}:", bucket.label).c_str(), "bigFont.fnt"
        )) {
            lbl->setAnchorPoint({0.f, .5f});
            lbl->setPosition({0.f, y});
            lbl->setScale(textScale);
            lbl->setColor(color);
            lbl->setOpacity(255);
            if (hideZero && !isTotal) lbl->setVisible(false);
            root->addChild(lbl, 2);
            rangeLabel = lbl;
        }
        auto* value = cocos2d::CCLabelBMFont::create("0", "bigFont.fnt");
        if (value) {
            value->setAnchorPoint({0.f, .5f});
            value->setPosition({88.f, y});
            value->setScale(textScale);
            value->setColor(color);
            value->setOpacity(255);
            if (hideZero && !isTotal) value->setVisible(false);
            root->addChild(value, 3);
        }
        m_counters.push_back({bucket, 0, value, color, rangeLabel, isTotal, isOverflow, textScale});
    }

    bool showMs = false, showHz = false;
    try {
        showMs = Mod::get()->getSettingValue<bool>("show-ms");
        showHz = Mod::get()->getSettingValue<bool>("show-hz");
    } catch (...) {}
    float bottomY = -rowH * static_cast<float>(m_counters.size()) - 4.f;
    if (lastRow || showMs || showHz) {
        auto* lbl = cocos2d::CCLabelBMFont::create("Last: -", "bigFont.fnt");
        if (lbl) {
            lbl->setAnchorPoint({0.f, 0.5f});
            lbl->setPosition({0.f, bottomY});
            lbl->setScale(0.34f);
            lbl->setColor({220, 230, 245});
            lbl->setOpacity(210);
            root->addChild(lbl, 3);
            m_lastWindowLabel = lbl;
            bottomY -= 13.f;
        }
    }
    if (playTag) {
        auto* tag = cocos2d::CCLabelBMFont::create("PLAY", "bigFont.fnt");
        if (tag) {
            tag->setAnchorPoint({0.f, 0.5f});
            tag->setPosition({122.f, 0.f});
            tag->setScale(0.34f);
            tag->setColor({120, 255, 160});
            tag->setOpacity(230);
            tag->setVisible(false);
            root->addChild(tag, 4);
            m_playTag = tag;
        }
    }
}

void Controller::pulseHUD(double windowFrames) {
    if (!m_hud || windowFrames <= 0.0) return;
    const std::uint64_t wf = static_cast<std::uint64_t>(std::max(1.0, std::floor(windowFrames + 1e-6)));
    bool hideZero = false;
    try { hideZero = Mod::get()->getSettingValue<bool>("hide-zero-rows"); } catch (...) {}

    if (m_lastWindowLabel) {
        bool showMs = false, showHz = false;
        try {
            showMs = Mod::get()->getSettingValue<bool>("show-ms");
            showHz = Mod::get()->getSettingValue<bool>("show-hz");
        } catch (...) {}
        std::string text = fmt::format("Last: {}f", formatWindowFrames(windowFrames));
        if (showMs) text += fmt::format(" ({:.1f}ms)", windowFrames * 1000.0 / effectiveTps());
        if (showHz) text += fmt::format(" ({:.1f}Hz)", effectiveTps() / std::max(0.001, windowFrames));
        m_lastWindowLabel->setString(text.c_str());
    }

    bool matched = false;
    for (auto& row : m_counters) {
        if (row.total) continue;
        if (wf < static_cast<std::uint64_t>(std::max<std::int64_t>(0, row.bucket.minFrames)) ||
            wf > static_cast<std::uint64_t>(std::max<std::int64_t>(0, row.bucket.maxFrames))) {
            continue;
        }
        matched = true;
        ++row.count;
        if (hideZero) {
            if (row.rangeLabel) row.rangeLabel->setVisible(true);
            if (row.valueLabel) row.valueLabel->setVisible(true);
        }
        auto* value = row.valueLabel;
        if (value) {
            value->stopAllActions();
            const auto text = fmt::format("{}", row.count);
            value->setString(text.c_str());
            value->setColor(row.baseColor);
            value->setScale(row.baseScale * 1.20f);
            value->runAction(cocos2d::CCScaleTo::create(0.12f, row.baseScale));
        }
        break;
    }
    (void)matched;
    for (auto& row : m_counters) {
        if (!row.total) continue;
        ++row.count;
        if (auto* value = row.valueLabel) {
            value->stopAllActions();
            const auto text = fmt::format("{}", row.count);
            value->setString(text.c_str());
            value->setColor(row.baseColor);
            value->setScale(row.baseScale * 1.20f);
            value->runAction(cocos2d::CCScaleTo::create(0.12f, row.baseScale));
        }
    }
}

cocos2d::ccColor3B Controller::ringColor(double windowFrames) const {
    cocos2d::ccColor3B custom{255, 255, 255};
    if (wc_rows::colorFor(windowFrames, custom)) return custom;
    if (!wc_rows::customEnabled()) {
        std::string preset = "NaN GD";
        try { preset = Mod::get()->getSettingValue<std::string>("counter-preset"); } catch (...) {}
        if (preset == "NaN GD") return nanPresetColor(windowFrames);
    }
    static const cocos2d::ccColor3B kPalette[] = {
        {0xFF, 0x3B, 0x5C}, // 0 red/pink
        {0xFF, 0x4D, 0x6A}, // 0-1 red/pink
        {0xFF, 0x3B, 0x30}, // 1-2 red
        {0xFF, 0x9F, 0x1C}, // 2-3 orange
        {0xFF, 0xE6, 0x00}, // 3-4 yellow
        {0xFF, 0xFF, 0xFF}, // 4-5 white
        {0x27, 0xD8, 0xC8}, // 5-6 teal/cyan
        {0x2E, 0xE6, 0x7E}, // 6-7 green
        {0x25, 0xC8, 0xFF}, // 7-8 cyan
        {0x2F, 0x9B, 0xFF}, // 8-9 blue
        {0x5B, 0x6B, 0xFF}, // 9-10 indigo
        {0x9B, 0x5C, 0xFF}, // 10-11 purple
        {0xD0, 0x5C, 0xFF}, // 11-12 violet
        {0xFF, 0x5C, 0xE6}, // 12-13 magenta
        {0xFF, 0x70, 0xB8}, // 13-14 pink
        {0xFF, 0x8A, 0x7A}, // 14-15 coral
        {0xFF, 0xC4, 0x6B}, // 15-16 gold
        {0xFF, 0xF0, 0x8A}, // 16-17 pale yellow
    };
    return kPalette[std::min<std::uint64_t>(static_cast<std::uint64_t>(std::max(1.0, std::floor(std::max(0.0, windowFrames) + 1e-6))), 17)];
}

cocos2d::CCNode* Controller::newRing(double windowFrames) {
    auto* marker = cocos2d::CCNode::create();
    auto* ring = cocos2d::CCDrawNode::create();
    if (!marker || !ring) return nullptr;

    const auto color = ringColor(windowFrames);
    const cocos2d::ccColor4F clear{0.f, 0.f, 0.f, 0.f};
    const cocos2d::ccColor4F black{0.f, 0.f, 0.f, 1.f};
    const cocos2d::ccColor4F colored{
        color.r / 255.f,
        color.g / 255.f,
        color.b / 255.f,
        1.f
    };

    const int shape = wc_rows::shapeFor(windowFrames);
    if (shape == 0) {
        ring->drawCircle({0.f, 0.f}, 9.0f, clear, 5.0f, black, 96);
        ring->drawCircle({0.f, 0.f}, 9.0f, clear, 3.0f, colored, 96);
    } else {
        std::vector<cocos2d::CCPoint> pts;
        if (shape == 1) {
            pts = {{0.f, 9.f}, {9.f, 0.f}, {0.f, -9.f}, {-9.f, 0.f}};
        } else if (shape == 2) {
            pts = {{-8.f, 8.f}, {8.f, 8.f}, {8.f, -8.f}, {-8.f, -8.f}};
        } else {
            pts = {{0.f, 9.f}, {8.5f, -7.f}, {-8.5f, -7.f}};
        }
        for (std::size_t i = 0; i < pts.size(); ++i) {
            auto a = pts[i];
            auto b = pts[(i + 1) % pts.size()];
            ring->drawSegment(a, b, 5.0f, black);
            ring->drawSegment(a, b, 3.0f, colored);
        }
    }
    marker->addChild(ring);

    std::string text = formatWindowFrames(windowFrames);
    if (auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt")) {
        label->setAnchorPoint({1.f, .5f});
        label->setPosition({-14.f, 0.f});
        label->setScale(.50f);
        label->setColor(color);
        label->setOpacity(255);
        label->setTag(77);
        marker->addChild(label, 1);
    }
    return marker;
}

void Controller::attachRing(
    PlayLayer* layer,
    cocos2d::CCPoint const& position,
    double windowFrames,
    bool withSound,
    std::string const& suffix
) {
    if (!layer || !layer->m_objectLayer) return;

    pulseHUD(windowFrames);
    if (withSound) playSound(windowFrames);
    if (windowFrames <= 0.0) return;
    if (!showRings()) return;

    auto* marker = newRing(windowFrames);
    if (marker && !suffix.empty()) {
        if (auto* lbl = marker->getChildByTag(77)) {
            if (auto* l = typeinfo_cast<cocos2d::CCLabelBMFont*>(lbl)) l->setString(formatWindowFrames(windowFrames, suffix).c_str());
        }
    }
    if (!marker) return;
    marker->retain();
    layer->addChild(marker, 1000000);
    m_markers.push_back({marker, position});
    moveRings(layer);
}

void Controller::addRing(
    PlayLayer* layer,
    ClickJob const& job,
    double pressWindow,
    double releaseWindow,
    bool drawPress,
    bool drawRelease,
    std::string const& pressSuffix,
    std::string const& releaseSuffix
) {
    if (!layer || !layer->m_objectLayer) return;

    const bool mergeSound = drawPress && drawRelease;
    double soundFrames = 0;
    if (mergeSound) {
        if (pressWindow > 0) soundFrames = pressWindow;
        if (releaseWindow > 0 && (soundFrames == 0 || releaseWindow < soundFrames)) {
            soundFrames = releaseWindow;
        }
    }

    if (drawPress) {
        attachRing(
            layer,
            job.activationPos,
            pressWindow,
            !mergeSound,
            pressSuffix
        );
    }

    if (drawRelease) {
        const auto releasePos =
            releaseFrameOf(job) != job.releaseFrame
                ? job.activationPos
                : job.releasePos;
        attachRing(
            layer,
            releasePos,
            releaseWindow,
            !mergeSound,
            releaseSuffix
        );
    }

    if (mergeSound && soundFrames > 0) {
        playSound(static_cast<double>(soundFrames));
    }
}

}

namespace frame_windows {

void Controller::clearPrecisionHUD() {
    for (auto*& lbl : m_precisionLabels) lbl = nullptr;
    m_precisionProgress = nullptr;
    if (m_precisionHud) {
        if (m_precisionHud->getParent()) m_precisionHud->removeFromParentAndCleanup(true);
        m_precisionHud = nullptr;
    }
}

void Controller::buildPrecisionHUD() {
    clearPrecisionHUD();
    if (!m_level) return;
    bool any = false;
    for (int i = 0; i < wc_precision::kMetricCount; ++i) {
        if (wc_precision::show(i)) { any = true; break; }
    }
    if (!any && !wc_precision::calculating() && !wc_precision::dirty()) return;

    auto* root = cocos2d::CCNode::create();
    if (!root) return;
    root->setPosition({9.f, 10.f});
    root->setID("window-counter-precision-hud"_spr);
    m_level->addChild(root, 1000002);
    m_precisionHud = root;

    int row = 0;
    for (int i = 0; i < wc_precision::kMetricCount; ++i) {
        if (!wc_precision::show(i)) continue;
        auto* lbl = cocos2d::CCLabelBMFont::create(
            fmt::format("{}: --", wc_precision::metricName(i)).c_str(), "bigFont.fnt");
        if (!lbl) continue;
        lbl->setAnchorPoint({0.f, 0.f});
        lbl->setPosition({0.f, static_cast<float>(row) * 12.f});
        lbl->setScale(0.3f);
        lbl->setColor({255, 255, 255});
        lbl->setOpacity(220);
        root->addChild(lbl);
        m_precisionLabels[static_cast<std::size_t>(i)] = lbl;
        ++row;
    }
    m_precisionProgress = cocos2d::CCLabelBMFont::create("", "bigFont.fnt");
    if (m_precisionProgress) {
        m_precisionProgress->setAnchorPoint({0.f, 0.f});
        m_precisionProgress->setPosition({0.f, static_cast<float>(row) * 12.f});
        m_precisionProgress->setScale(0.28f);
        m_precisionProgress->setColor({255, 220, 120});
        m_precisionProgress->setOpacity(200);
        root->addChild(m_precisionProgress);
    }
}

void Controller::refreshPrecisionHUD() {
    buildPrecisionHUD();
}

void Controller::updatePrecisionHUD(PlayLayer* layer) {
    if (!layer || layer != m_level) return;
    bool any = false;
    for (int i = 0; i < wc_precision::kMetricCount; ++i) {
        if (wc_precision::show(i)) { any = true; break; }
    }
    if (!any && !wc_precision::calculating() && !wc_precision::dirty()) {
        if (m_precisionHud) clearPrecisionHUD();
        return;
    }
    if (!m_precisionHud) buildPrecisionHUD();
    if (!m_precisionHud) return;
    if (m_precisionProgress) {
        if (wc_precision::calculating()) {
            m_precisionProgress->setString(fmt::format("Calculating L*... {:.0f}%", wc_precision::progress()).c_str());
        } else if (wc_precision::dirty()) {
            m_precisionProgress->setString("L* dirty (Calc in menu)");
        } else {
            m_precisionProgress->setString("");
        }
    }
    std::array<double, wc_precision::kMetricCount> values{};
    auto ok = wc_precision::valuesAtFrame(static_cast<int>(rawFrame(layer)), values);
    for (int i = 0; i < wc_precision::kMetricCount; ++i) {
        auto* lbl = m_precisionLabels[static_cast<std::size_t>(i)];
        if (!lbl) continue;
        std::string text = fmt::format("{}: {}", wc_precision::metricName(i),
            ok[i] ? wc_precision::formatValue(i, values[i]) : std::string("--"));
        lbl->setString(text.c_str());
    }
}

void Controller::clearTimeline() {
    m_timelineDraw = nullptr;
    m_timelineLabel = nullptr;
    if (m_timelineNode) {
        if (m_timelineNode->getParent()) m_timelineNode->removeFromParentAndCleanup(true);
        m_timelineNode = nullptr;
    }
}

void Controller::refreshTimeline() {
    if (!Mod::get()->getSettingValue<bool>("show-timeline")) clearTimeline();
}

void Controller::updateTimeline(PlayLayer* layer) {
    if (!layer || layer != m_level) return;
    if (!Mod::get()->getSettingValue<bool>("show-timeline")) {
        if (m_timelineNode) clearTimeline();
        return;
    }
    if (!m_timelineNode) {
        auto* node = cocos2d::CCNode::create();
        if (!node) return;
        auto win = cocos2d::CCDirector::sharedDirector()->getWinSize();
        node->setPosition({win.width / 2.f, 58.f});
        node->setID("window-counter-timeline"_spr);
        auto* bg = cocos2d::CCDrawNode::create();
        if (bg) {
            cocos2d::ccColor4F fill{0.f, 0.f, 0.f, 0.35f};
            cocos2d::ccColor4F border{1.f, 1.f, 1.f, 0.25f};
            bg->drawSegment({-150.f, -4.f}, {150.f, -4.f}, 2.f, fill);
            bg->drawSegment({-150.f, 26.f}, {150.f, 26.f}, 2.f, fill);
            bg->drawSegment({-150.f, -4.f}, {-150.f, 26.f}, 1.f, border);
            bg->drawSegment({150.f, -4.f}, {150.f, 26.f}, 1.f, border);
            node->addChild(bg, 0);
        }
        m_timelineDraw = cocos2d::CCDrawNode::create();
        if (m_timelineDraw) {
            m_timelineDraw->setPosition({0.f, 0.f});
            node->addChild(m_timelineDraw, 1);
        }
        m_timelineLabel = cocos2d::CCLabelBMFont::create("", "bigFont.fnt");
        if (m_timelineLabel) {
            m_timelineLabel->setPosition({0.f, 34.f});
            m_timelineLabel->setScale(0.28f);
            m_timelineLabel->setOpacity(200);
            node->addChild(m_timelineLabel, 2);
        }
        layer->addChild(node, 1000001);
        m_timelineNode = node;
    }
    if (!m_timelineDraw) return;
    m_timelineDraw->clear();

    const auto now = static_cast<std::int64_t>(rawFrame(layer));
    constexpr float halfWidth = 140.f;
    constexpr float lineH = 22.f;
    const double visibleHalf = 120.0;
    const float pxPerFrame = static_cast<float>(halfWidth / visibleHalf);
    std::int64_t minF = now - static_cast<std::int64_t>(visibleHalf);
    std::int64_t maxF = now + static_cast<std::int64_t>(visibleHalf);

    bool hit = false;
    WindowResult const* hitResult = nullptr;
    for (auto const& r : m_results) {
        if (r.frame < minF || r.frame > maxF) continue;
        const float x = static_cast<float>(r.frame - now) * pxPerFrame;
        double fw = r.pressWindow > 0 ? r.pressWindow : r.releaseWindow;
        auto color3 = ringColor(fw <= 0 ? 0.0 : fw);
        cocos2d::ccColor4F col{color3.r / 255.f, color3.g / 255.f, color3.b / 255.f, 1.f};
        if (r.frame == now) { hit = true; hitResult = &r; }
        m_timelineDraw->drawSegment({x, 0.f}, {x, lineH}, r.frame == now ? 1.4f : 0.8f, col);
    }
    // Current frame cursor
    m_timelineDraw->drawSegment({0.f, -2.f}, {0.f, lineH + 2.f}, 1.0f, cocos2d::ccColor4F{1.f, 1.f, 1.f, 0.85f});
    if (m_timelineLabel) {
        if (hit && hitResult) {
            double fw = hitResult->pressWindow > 0 ? hitResult->pressWindow : hitResult->releaseWindow;
            std::string extra = Mod::get()->getSettingValue<bool>("show-ms")
                ? fmt::format(" ({:.1f}ms)", fw * 1000.0 / effectiveTps()) : "";
            m_timelineLabel->setString(fmt::format("Frame {}  Window {}f{}", hitResult->frame, formatWindowFrames(fw), extra).c_str());
        } else {
            m_timelineLabel->setString(fmt::format("Frame {}", now).c_str());
        }
    }
}

}

namespace frame_windows {

void Controller::clearIntroCard() {
    if (m_introNode) {
        if (m_introNode->getParent()) m_introNode->removeFromParentAndCleanup(true);
        m_introNode = nullptr;
    }
    m_introFrames = 0;
    m_introSeconds = 0.f;
}

void Controller::updateIntroCard(PlayLayer* layer) {
    if (!layer || layer != m_level) return;
    bool enabled = false;
    try { enabled = Mod::get()->getSettingValue<bool>("show-intro-card"); } catch (...) {}
    if (!enabled) {
        if (m_introNode) clearIntroCard();
        return;
    }
    if (!m_introNode) {
        auto win = cocos2d::CCDirector::sharedDirector()->getWinSize();
        auto* root = cocos2d::CCNode::create();
        if (!root) return;
        root->setPosition({win.width / 2.f, win.height / 2.f + 40.f});
        root->setID("window-counter-intro-card"_spr);
        if (auto* bg = CCScale9Sprite::create("square02b_001.png")) {
            bg->setContentSize({350.f, 126.f});
            bg->setColor({0, 0, 0});
            bg->setOpacity(165);
            root->addChild(bg, 0);
        }
        auto addLine = [&](std::string const& text, float y, float scale, cocos2d::ccColor3B color) {
            auto* lbl = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
            if (!lbl) return;
            lbl->setPosition({0.f, y});
            lbl->setScale(scale);
            lbl->setColor(color);
            lbl->setOpacity(235);
            root->addChild(lbl, 1);
        };
        addLine("WINDOW COUNTER", 42.f, 0.56f, {255, 208, 80});
        addLine(fmt::format("Macro: {}", MacroPlayback::hasMacro() ? MacroPlayback::macroName() : std::string("none")), 20.f, 0.30f, {225, 232, 245});
        addLine(resultsSummary(), -2.f, 0.30f, {150, 220, 255});
        std::string prec = "L*: --";
        if (wc_precision::hasData()) {
            prec = fmt::format("L* {} sigma/s", wc_precision::formatValue(0, wc_precision::finalValue(0)));
        }
        addLine(prec, -24.f, 0.32f, {140, 255, 180});
        int cbfSteps = 100;
        try { cbfSteps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("cbf-steps")); } catch (...) {}
        std::string foot = fmt::format("Accuracy: {} | CBF {} Hz | Windows: {}", accuracyMode(),
                                       cbfSteps * 240, m_results.size());
        addLine(foot, -46.f, 0.25f, {185, 195, 215});
        layer->addChild(root, 1000003);
        m_introNode = root;
        m_introFrames = 0;
        m_introSeconds = 0.f;
        return;
    }
    ++m_introFrames;
    float dt = 1.f / 60.f;
    try {
        auto d = cocos2d::CCDirector::sharedDirector()->getActualDeltaTime();
        if (d > 0.f && d < 0.25f) dt = d;
    } catch (...) {}
    m_introSeconds += dt;
    if (m_introSeconds > 5.0f) clearIntroCard();
}

}
