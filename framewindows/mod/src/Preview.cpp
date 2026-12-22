#include "Controller.hpp"
#include "Macro.hpp"
#include <Geode/ui/Notification.hpp>
#include <algorithm>

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

bool Controller::previewMode() const { return m_previewMode; }

void Controller::startPreview() {
    if (m_results.empty()) loadDefaultResults(false);
    if (m_results.empty()) {
        Notification::create("No counted windows to preview (load or count first)", NotificationIcon::Warning, 2.2f)->show();
        return;
    }
    if (!PlayLayer::get()) {
        Notification::create("Enter a level first", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    if (!MacroPlayback::hasMacro()) {
        std::string err;
        if (!MacroPlayback::loadLatest(&err)) {
            Notification::create("Preview needs a loaded macro: " + err, NotificationIcon::Warning, 2.2f)->show();
            return;
        }
    }
    m_previewMode = true;
    m_previewEvents.clear();
    m_previewEventIndex = 0;
    m_previewLastFrame = -1;
    bool countReleases = false;
    try { countReleases = Mod::get()->getSettingValue<bool>("count-releases"); } catch (...) {}
    for (auto const& r : m_results) {
        if (r.pressWindow > 0.0) {
            m_previewEvents.push_back({r.frame, r.pressWindow, r.posX, r.posY});
        }
        if (countReleases && r.releaseWindow > 0.0 && r.releaseFrame >= 0) {
            m_previewEvents.push_back({r.releaseFrame, r.releaseWindow, r.posX, r.posY});
        }
    }
    std::stable_sort(m_previewEvents.begin(), m_previewEvents.end(), [](PreviewEvent const& a, PreviewEvent const& b) {
        return a.frame < b.frame;
    });
    resetHUD();
    clearRings();
    MacroPlayback::start();
    if (!MacroPlayback::playing()) {
        m_previewMode = false;
        m_previewEvents.clear();
        Notification::create("Preview failed to start playback", NotificationIcon::Warning, 2.0f)->show();
        return;
    }
    Notification::create(fmt::format("Preview playback: {} counted windows", m_results.size()), NotificationIcon::Info, 2.0f)->show();
}

void Controller::stopPreview() {
    if (!m_previewMode) return;
    m_previewMode = false;
    m_previewEvents.clear();
    m_previewEventIndex = 0;
    m_previewLastFrame = -1;
    if (MacroPlayback::playing()) MacroPlayback::stop();
    clearRings();
    resetHUD();
    Notification::create("Preview stopped", NotificationIcon::Info, 1.5f)->show();
}

void Controller::updatePreview(PlayLayer* layer) {
    if (!m_previewMode || !layer || layer != m_level) return;
    if (m_platformer || m_resetting) return;
    const auto cur = rawFrame(layer);
    if (m_previewLastFrame >= 0 && cur < m_previewLastFrame) {
        m_previewEventIndex = 0;
        resetHUD();
        clearRings();
    }
    m_previewLastFrame = cur;
    while (m_previewEventIndex < m_previewEvents.size() &&
           m_previewEvents[m_previewEventIndex].frame <= cur) {
        auto const& e = m_previewEvents[m_previewEventIndex++];
        if (e.window <= 0.0) continue;
        if (e.x == 0.f && e.y == 0.f) {
            pulseHUD(e.window);
            playSound(e.window);
        } else {
            attachRing(layer, {e.x, e.y}, e.window, true);
        }
    }
}

}
