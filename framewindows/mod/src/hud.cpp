#include "Controller.hpp"
#include <cmath>
#include <Geode/utils/string.hpp>
#include <system_error>
#include <fstream>

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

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
    const int index = static_cast<int>(std::min(12.0, std::ceil(frames - 1e-6)));

    auto* audio = FMODAudioEngine::get();
    if (!audio) return;
    if (!m_soundsReady) loadSfx();
    const auto filename = sfxPath(index);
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
    if (m_hud) {
        if (m_hud->getParent()) {
            m_hud->removeFromParentAndCleanup(true);
        }
        m_hud = nullptr;
    }
}

void Controller::resetHUD() {
    for (auto& row : m_counters) {
        row.count = 0;
        if (row.valueLabel) {
            row.valueLabel->stopAllActions();
            row.valueLabel->setString("0");
            row.valueLabel->setScale(.50f);
            row.valueLabel->setColor(row.baseColor);
        }
    }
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

    auto const buckets = bandsForPreset(windowMax());
    m_counters.reserve(buckets.size());

    // Jade Counter look: no panel, colored bold rows with labels left and
    // right-aligned counts, stacked from highest band down to 0-1.
    const float rowH = (buckets.size() > 10) ? 13.5f : 15.5f;
    const float textScale = (buckets.size() > 10) ? 0.46f : 0.52f;
    for (std::size_t i = 0; i < buckets.size(); ++i) {
        auto const& bucket = buckets[i];
        const float y = -rowH * static_cast<float>(i);
        const auto color = ringColor(static_cast<std::uint64_t>(bucket.maxFrames));

        if (auto* rangeLabel = cocos2d::CCLabelBMFont::create(
            fmt::format("{}:", bucket.label).c_str(), "bigFont.fnt"
        )) {
            rangeLabel->setAnchorPoint({0.f, .5f});
            rangeLabel->setPosition({0.f, y});
            rangeLabel->setScale(textScale);
            rangeLabel->setColor(color);
            rangeLabel->setOpacity(255);
            root->addChild(rangeLabel, 2);
        }

        auto* value = cocos2d::CCLabelBMFont::create("0", "bigFont.fnt");
        if (value) {
            value->setAnchorPoint({0.f, .5f});
            value->setPosition({88.f, y});
            value->setScale(textScale);
            value->setColor(color);
            value->setOpacity(255);
            root->addChild(value, 3);
        }

        m_counters.push_back({bucket, 0, value, color});
    }
}

void Controller::pulseHUD(double windowFrames) {
    if (!m_hud || windowFrames <= 0.0) return;
    const std::uint64_t wf = static_cast<std::uint64_t>(std::ceil(windowFrames - 1e-6));

    for (auto& row : m_counters) {
        if (wf < static_cast<std::uint64_t>(row.bucket.minFrames) ||
            wf > static_cast<std::uint64_t>(row.bucket.maxFrames)) {
            continue;
        }

        ++row.count;
        auto* value = row.valueLabel;
        if (!value) return;
        value->stopAllActions();
        const auto text = fmt::format("{}", row.count);
        value->setString(text.c_str());
        value->setColor(row.baseColor);
        return;
    }
}

cocos2d::ccColor3B Controller::ringColor(double windowFrames) const {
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
    return kPalette[std::min<std::uint64_t>(static_cast<std::uint64_t>(std::ceil(std::max(0.0, windowFrames) - 1e-6)), 17)];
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

    ring->drawCircle({0.f, 0.f}, 9.0f, clear, 5.0f, black, 96);
    ring->drawCircle({0.f, 0.f}, 9.0f, clear, 3.0f, colored, 96);
    marker->addChild(ring);

    const auto text = windowFrames <= 0.0
        ? std::string("X")
        : fmt::format("{:.3f}", windowFrames);
    if (auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "bigFont.fnt")) {
        label->setAnchorPoint({1.f, .5f});
        label->setPosition({-14.f, 0.f});
        label->setScale(.50f);
        label->setColor(color);
        label->setOpacity(255);
        marker->addChild(label, 1);
    }
    return marker;
}

void Controller::attachRing(
    PlayLayer* layer,
    cocos2d::CCPoint const& position,
    double windowFrames,
    bool withSound
) {
    if (!layer || !layer->m_objectLayer) return;

    pulseHUD(windowFrames);
    if (withSound) playSound(windowFrames);
    if (windowFrames <= 0.0) return;
    if (!showRings()) return;

    auto* marker = newRing(windowFrames);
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
    bool drawRelease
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
            !mergeSound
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
            !mergeSound
        );
    }

    if (mergeSound && soundFrames > 0) {
        playSound(static_cast<double>(soundFrames));
    }
}

}
