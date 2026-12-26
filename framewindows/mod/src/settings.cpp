#include "Controller.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;
using namespace cocos2d;


static void applyCbfMode(bool enable) {
    auto* mod = Mod::get();
    const char* targetId = nullptr;
    if (Loader::get()->isModLoaded("syzzi.click_between_frames")) targetId = "syzzi.click_between_frames";
    if (!targetId) return;
    auto* target = Loader::get()->getLoadedMod(targetId);
    if (!target) return;

    if (enable) {
        if (!mod->getSavedValue<bool>("cbf2-saved-valid", false)) {
            mod->setSavedValue<bool>("cbf2-saved-valid", true);
            bool oldSoft = true;
            try { oldSoft = target->getSettingValue<bool>("soft-toggle"); } catch (...) {}
            mod->setSavedValue<bool>("cbf2-saved-soft-toggle", oldSoft);
            bool hasBefore = false;
            bool oldBefore = true;
            try { oldBefore = target->getSettingValue<bool>("before-frame"); hasBefore = true; } catch (...) {}
            if (hasBefore) {
                mod->setSavedValue<bool>("cbf2-saved-before-valid", true);
                mod->setSavedValue<bool>("cbf2-saved-before-frame", oldBefore);
            }
        }
        bool hasCos = false;
        bool oldCos = false;
        try { oldCos = target->getSettingValue<bool>("click-on-steps"); hasCos = true; } catch (...) {}
        if (hasCos && !mod->getSavedValue<bool>("cbf2-saved-cos-valid", false)) {
            mod->setSavedValue<bool>("cbf2-saved-cos-valid", true);
            mod->setSavedValue<bool>("cbf2-saved-cos", oldCos);
        }
        target->setSettingValue<bool>("soft-toggle", false);
        if (hasCos) target->setSettingValue<bool>("click-on-steps", false);
        if (mod->getSavedValue<bool>("cbf2-saved-before-valid", false)) {
            target->setSettingValue<bool>("before-frame", false);
        }
        Notification::create("CBF Frame Window Mode ON", NotificationIcon::Info, 1.5f)->show();
    } else if (mod->getSavedValue<bool>("cbf2-saved-valid", false)) {
        target->setSettingValue<bool>("soft-toggle", mod->getSavedValue<bool>("cbf2-saved-soft-toggle", true));
        if (mod->getSavedValue<bool>("cbf2-saved-before-valid", false)) {
            target->setSettingValue<bool>("before-frame", mod->getSavedValue<bool>("cbf2-saved-before-frame", true));
        }
        if (mod->getSavedValue<bool>("cbf2-saved-cos-valid", false)) {
            try { target->setSettingValue<bool>("click-on-steps", mod->getSavedValue<bool>("cbf2-saved-cos", false)); } catch (...) {}
        }
        mod->setSavedValue<bool>("cbf2-saved-valid", false);
        mod->setSavedValue<bool>("cbf2-saved-before-valid", false);
        mod->setSavedValue<bool>("cbf2-saved-cos-valid", false);
        Notification::create("CBF Frame Window Mode OFF", NotificationIcon::Info, 1.5f)->show();
    }
}

$on_mod(Loaded) {
    auto* mod = Mod::get();
    if (!mod->getSavedValue<bool>("native-settings-migrated", false)) {
        mod->setSettingValue<bool>("show-rings", mod->getSavedValue<bool>("show-rings", true));
        mod->setSettingValue<bool>("show-counters", mod->getSavedValue<bool>("show-counters", true));
        mod->setSettingValue<bool>("ding-sounds", mod->getSavedValue<bool>("ding-sounds", true));

        const auto previousMax = mod->getSavedValue<std::int64_t>(
            "maximum-window-frames", frame_windows::kDefaultMax
        );
        mod->setSettingValue<std::string>(
            "maximum-window-frames",
            std::to_string(frame_windows::Controller::get().snapLimit(previousMax))
        );
        mod->setSavedValue<bool>("native-settings-migrated", true);
    }

    listenForSettingChanges<bool>("show-rings", [](bool enabled) {
        if (!enabled) frame_windows::Controller::get().clearRings();
    });
    listenForSettingChanges<bool>("show-counters", [](bool) {
        frame_windows::Controller::get().buildHUD();
    });
    listenForSettingChanges<std::string>("maximum-window-frames", [](std::string) {
        frame_windows::Controller::get().buildHUD();
    });
    listenForSettingChanges<bool>("layout-mode", [](bool) {
        auto c = &frame_windows::Controller::get();
        c->refreshLayout(PlayLayer::get());
        c->buildHUD();
    });
    listenForSettingChanges<bool>("hide-trails", [](bool) {});
    listenForSettingChanges<bool>("disable-camera-shake", [](bool) {});
    listenForSettingChanges<bool>("hide-death-effects", [](bool) {});
    listenForSettingChanges<bool>("hide-spawn-effect", [](bool) {});
    listenForSettingChanges<bool>("hide-portal-effect", [](bool) {});
    listenForSettingChanges<bool>("hide-particles", [](bool) {});
    listenForSettingChanges<bool>("disable-shaders", [](bool) {});
    listenForSettingChanges<bool>("disable-camera-move", [](bool) {});
    listenForSettingChanges<bool>("disable-camera-zoom", [](bool) {});
    listenForSettingChanges<bool>("no-glow", [](bool) {});
    listenForSettingChanges<bool>("no-effect-circles", [](bool) {});
    listenForSettingChanges<bool>("lock-delta", [](bool) {});
    listenForSettingChanges<int64_t>("lock-delta-tps", [](int64_t) {});
    listenForSettingChanges<bool>("optimize-measuring", [](bool) {});
    listenForSettingChanges<bool>("cbf-mode", [](bool enabled) { applyCbfMode(enabled); });
    try {
        if (Mod::get()->getSettingValue<bool>("cbf-mode")) applyCbfMode(true);
    } catch (...) {}
}
