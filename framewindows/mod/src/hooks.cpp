#include "Controller.hpp"
#include "UI.hpp"
#include "Macro.hpp"
#include "Recorder.hpp"
#include "AutoPath.hpp"
#include "FastLayout.hpp"
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/ShaderLayer.hpp>
#include <Geode/modify/CameraTriggerGameObject.hpp>
#include <Geode/modify/CCCircleWave.hpp>
#include <Geode/modify/RingObject.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <chrono>
#include <Geode/utils/string.hpp>
#include <Geode/binding/ButtonSprite.hpp>

using namespace geode::prelude;
using namespace cocos2d;

namespace {
float g_scheduler_left_over = 0.f;
void resetSchedulerDelta() { g_scheduler_left_over = 0.f; }
}

namespace {

static bool isPortalObject(GameObject* object) {
    if (!object) return false;
    if (object->m_objectID == 99 || object->m_objectID == 101) {
        return true;
    }
    switch (static_cast<int>(object->m_objectType)) {
        case 4:
        case 5:
        case 6:
        case 16:
        case 19:
        case 26:
        case 27:
        case 33:
        case 41:
        case 42:
            return true;
        default:
            return false;
    }
}

static int probeMode(GameObject* object) {
    if (!object) return -1;
    switch (static_cast<int>(object->m_objectType)) {
        case 5:  return 1;
        case 6:  return 0;
        case 16: return 2;
        case 19: return 3;
        case 26: return 5;
        case 27: return 6;
        case 33: return 7;
        case 41: return 4;
        default: return -1;
    }
}

static void setProbeMode(PlayerObject* probePlayer, int targetMode) {
    if (!probePlayer) return;
    if (probePlayer->m_isShip) probePlayer->toggleFlyMode(false, true);
    if (probePlayer->m_isBall) probePlayer->toggleRollMode(false, true);
    if (probePlayer->m_isBird) probePlayer->toggleBirdMode(false, true);
    if (probePlayer->m_isSwing) probePlayer->toggleSwingMode(false, true);
    if (probePlayer->m_isDart) probePlayer->toggleDartMode(false, true);
    if (probePlayer->m_isRobot) probePlayer->toggleRobotMode(false, true);
    if (probePlayer->m_isSpider) probePlayer->toggleSpiderMode(false, true);

    switch (targetMode) {
        case 1: probePlayer->toggleFlyMode(true, true); break;
        case 2: probePlayer->toggleRollMode(true, true); break;
        case 3: probePlayer->toggleBirdMode(true, true); break;
        case 4: probePlayer->toggleSwingMode(true, true); break;
        case 5: probePlayer->toggleDartMode(true, true); break;
        case 6: probePlayer->toggleRobotMode(true, true); break;
        case 7: probePlayer->toggleSpiderMode(true, true); break;
        default: break;
    }
    probePlayer->m_isDead = false;
}

static bool safeObject(PlayerObject* player, GameObject* object) {
    if (!object) return false;
    if (isPortalObject(object) || (player && player->m_isDart && object->m_objectID == 1755)) return true;
    switch (object->m_objectType) {
        case GameObjectType::Solid:
        case GameObjectType::Hazard:
        case GameObjectType::Slope:
        case GameObjectType::AnimatedHazard:
        case GameObjectType::Breakable:
        case GameObjectType::YellowJumpPad:
        case GameObjectType::PinkJumpPad:
        case GameObjectType::RedJumpPad:
        case GameObjectType::GravityPad:
        case GameObjectType::SpiderPad:
        case GameObjectType::YellowJumpRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing:
        case GameObjectType::GreenRing:
        case GameObjectType::GravityRing:
        case GameObjectType::DropRing:
        case GameObjectType::CustomRing:
        case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::SpiderOrb:
        case GameObjectType::TeleportOrb:
        case GameObjectType::CollisionObject:
            return true;
        default:
            return false;
    }
}

static bool resetActivation(GameObject* object) {
    if (!object) return false;
    if (isPortalObject(object)) return true;
    switch (object->m_objectType) {
        case GameObjectType::YellowJumpPad:
        case GameObjectType::PinkJumpPad:
        case GameObjectType::RedJumpPad:
        case GameObjectType::GravityPad:
        case GameObjectType::SpiderPad:
        case GameObjectType::YellowJumpRing:
        case GameObjectType::PinkJumpRing:
        case GameObjectType::RedJumpRing:
        case GameObjectType::GreenRing:
        case GameObjectType::GravityRing:
        case GameObjectType::DropRing:
        case GameObjectType::CustomRing:
        case GameObjectType::DashRing:
        case GameObjectType::GravityDashRing:
        case GameObjectType::SpiderOrb:
        case GameObjectType::TeleportOrb:
            return true;
        default:
            return false;
    }
}
}

class $modify(FrameWindowsScheduler, cocos2d::CCScheduler) {
    void update(float dt) {
        if (!Mod::get()->getSettingValue<bool>("lock-delta")) {
            return CCScheduler::update(dt);
        }
        int tps = Mod::get()->getSettingValue<int>("lock-delta-tps");
        if (tps < 10) tps = 10;
        if (tps > 240) tps = 240;
        const float new_dt = 1.f / static_cast<float>(tps);
        if (dt <= 0.f) {
            return CCScheduler::update(dt);
        }
        unsigned times = static_cast<unsigned>((dt + g_scheduler_left_over) / new_dt);
        if (times == 0) {
            g_scheduler_left_over += dt;
            return;
        }
        auto start = std::chrono::high_resolution_clock::now();
        for (unsigned i = 0; i < times; ++i) {
            CCScheduler::update(new_dt);
            if (std::chrono::high_resolution_clock::now() - start > std::chrono::milliseconds(33)) {
                times = i + 1;
                break;
            }
        }
        g_scheduler_left_over = std::max(0.f, g_scheduler_left_over + dt - new_dt * static_cast<float>(times));
    }
};

class $modify(FrameWindowsPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        NodeIDs::provideFor(this);
        resetSchedulerDelta();
        frame_windows::Controller::get().pauseStart(PlayLayer::get());
        addPauseSettingsButton();
    }

    void addPauseSettingsButton() {
        bool showBtn = true;
        try { showBtn = Mod::get()->getSettingValue<bool>("nan-pause-button"); } catch (...) {}
        if (!showBtn) return;
        if (this->getChildByIDRecursive("lasokar.frame-windows/settings-button")) return;
        auto* sprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        if (!sprite) sprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
        if (!sprite) sprite = CCSprite::createWithSpriteFrameName("GJ_playBtn2_001.png");
        if (!sprite) {
            const auto path = (Mod::get()->getResourcesDir() / "button.png").string();
            sprite = CCSprite::create(path.c_str());
        }
        if (!sprite) return;
        sprite->setScale(0.72f);
        auto* button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(FrameWindowsPauseLayer::openSettings)
        );
        if (!button) return;
        button->setID("lasokar.frame-windows/settings-button");

        // Prefer the standard pause-menu right button strip, then left strip, then fallback.
        CCMenu* menu = typeinfo_cast<CCMenu*>(this->getChildByID("right-button-menu"));
        if (!menu) menu = typeinfo_cast<CCMenu*>(this->getChildByID("left-button-menu"));
        if (!menu) menu = typeinfo_cast<CCMenu*>(this->getChildByIDRecursive("right-button-menu"));
        if (!menu) menu = typeinfo_cast<CCMenu*>(this->getChildByIDRecursive("left-button-menu"));
        if (menu) {
            menu->addChild(button);
            menu->updateLayout();
            return;
        }
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto* fallbackMenu = CCMenu::create();
        fallbackMenu->setID("frame-windows-pause-menu"_spr);
        fallbackMenu->setPosition({ winSize.width - 36.f, winSize.height / 2.f });
        fallbackMenu->addChild(button);
        this->addChild(fallbackMenu, 20);
    }

    void openSettings(CCObject*) {
        auto* layer = PlayLayer::get();
        if (layer && layer->m_level && layer->m_level->isPlatformer()) {
            FLAlertLayer::create(
                "Frame Windows",
                "Frame Windows doesn't work in platformer mode.",
                "OK"
            )->show();
            return;
        }
        openFrameWindowsPopup();
    }

    void onResume(CCObject* sender) {
        resetSchedulerDelta();
        frame_windows::Controller::get().pauseEnd(PlayLayer::get());
        PauseLayer::onResume(sender);
    }

    void onQuit(CCObject* sender) {
        PauseLayer::onQuit(sender);
    }

    void onRestart(CCObject* sender) {
        frame_windows::Controller::get().pauseEnd(PlayLayer::get());
        PauseLayer::onRestart(sender);
    }

    void onRestartFull(CCObject* sender) {
        frame_windows::Controller::get().pauseEnd(PlayLayer::get());
        PauseLayer::onRestartFull(sender);
    }
};

class $modify(FrameWindowsParticleQuad, CCParticleSystemQuad) {
    static CCParticleSystemQuad* create(char const* plistFile, bool idk) {
        auto* particle = CCParticleSystemQuad::create(plistFile, idk);
        if (!particle) return particle;
        if (Mod::get()->getSettingValue<bool>("hide-particles") ||
            Mod::get()->getSettingValue<bool>("layout-mode")) {
            particle->stopSystem();
            particle->setOpacity(0);
            particle->setVisible(false);
        }
        return particle;
    }
};

class $modify(FrameWindowsShaderLayer, ShaderLayer) {
    void performCalculations() {
        if (Mod::get()->getSettingValue<bool>("disable-shaders")) {
            m_state.m_usesShaders = false;
            return;
        }
        ShaderLayer::performCalculations();
    }
};

class $modify(FrameWindowsCameraTrigger, CameraTriggerGameObject) {
    void triggerObject(GJBaseGameLayer* p0, int p1, std::vector<int> const* p2) {
        if (Mod::get()->getSettingValue<bool>("disable-camera-move")) return;
        CameraTriggerGameObject::triggerObject(p0, p1, p2);
    }
};

class $modify(FrameWindowsCircleWave, CCCircleWave) {
    void draw() {
        if (Mod::get()->getSettingValue<bool>("no-effect-circles")) return;
        CCCircleWave::draw();
    }
};

class $modify(FrameWindowsPlayerObject, PlayerObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPre("PlayerObject::playDeathEffect", Priority::First);
        (void)self.setHookPriorityPre("PlayerObject::playerDestroyed", Priority::First);
        (void)self.setHookPriorityBeforePre("PlayerObject::playDeathEffect", "absolllute.megahack");
        (void)self.setHookPriorityBeforePre("PlayerObject::playerDestroyed", "absolllute.megahack");
    }

    bool pushButton(PlayerButton button) {
        auto& controller = frame_windows::Controller::get();
        if (!controller.beforeJump(this, button, true)) {
            return false;
        }

        const bool accepted = PlayerObject::pushButton(button);
        controller.afterJump(this, button, true, accepted);
        return accepted;
    }

    bool releaseButton(PlayerButton button) {
        auto& controller = frame_windows::Controller::get();
        if (!controller.beforeJump(this, button, false)) {
            return false;
        }

        const bool accepted = PlayerObject::releaseButton(button);
        controller.afterJump(this, button, false, accepted);
        return accepted;
    }

    void ringJump(RingObject* object, bool skipCheck) {
        PlayerObject::ringJump(object, skipCheck);
        frame_windows::Controller::get().jumpActive(this, object);
    }

    void incrementJumps() {
        frame_windows::Controller::get().jumpActive(this, nullptr);
        PlayerObject::incrementJumps();
    }

    void activateStreak() {
        auto& controller = frame_windows::Controller::get();
        if (Mod::get()->getSettingValue<bool>("hide-trails")) {
            // Preserve wave trail: run base, then stop only regular/ghost trails.
            PlayerObject::activateStreak();
            if (this->m_regularTrail) this->m_regularTrail->stopStroke();
            controller.stopTrail(this);
            return;
        }
        if (controller.skipGhosts(this)) {
            return;
        }
        if (controller.skipPlayerFx(this)) {
            controller.stopTrail(this);
            return;
        }
        PlayerObject::activateStreak();
    }

    void toggleGhostEffect(GhostType type) {
        auto& controller = frame_windows::Controller::get();
        if (Mod::get()->getSettingValue<bool>("hide-trails")) {
            PlayerObject::toggleGhostEffect(GhostType::Disabled);
            if (this->m_regularTrail) this->m_regularTrail->stopStroke();
            controller.stopTrail(this);
            return;
        }
        if (controller.skipGhosts(this)) {
            return;
        }
        if (controller.skipPlayerFx(this)) {
            controller.stopTrail(this);
            return;
        }
        PlayerObject::toggleGhostEffect(type);
    }

    void playerDestroyed(bool p0) {
        auto& controller = frame_windows::Controller::get();
        if (controller.probing() && controller.isProbe(this)) {
            controller.clearProbeHit();
            m_isDead = false;
            return;
        }
        PlayerObject::playerDestroyed(p0);
    }

    void playDeathEffect() {
        if (Mod::get()->getSettingValue<bool>("hide-death-effects")) return;
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::playDeathEffect();
    }

    void playSpawnEffect() {
        if (Mod::get()->getSettingValue<bool>("hide-spawn-effect")) return;
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::playSpawnEffect();
    }

    void spawnCircle() {
        if (Mod::get()->getSettingValue<bool>("hide-spawn-effect")) return;
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::spawnCircle();
    }

    void spawnDualCircle() {
        if (Mod::get()->getSettingValue<bool>("hide-spawn-effect")) return;
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::spawnDualCircle();
    }

    void spawnPortalCircle(cocos2d::ccColor3B color, float startRadius) {
        if (Mod::get()->getSettingValue<bool>("no-effect-circles")) return;
        PlayerObject::spawnPortalCircle(color, startRadius);
    }

    void playBumpEffect(int objectType, GameObject* object) {
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::playBumpEffect(objectType, object);
    }

    void playSpiderDashEffect(cocos2d::CCPoint from, cocos2d::CCPoint to) {
        if (frame_windows::Controller::get().skipPlayerFx(this)) {
            return;
        }
        PlayerObject::playSpiderDashEffect(from, to);
    }
};

class $modify(FrameWindowsRingObject, RingObject) {
    void spawnCircle() {
        if (Mod::get()->getSettingValue<bool>("no-effect-circles")) {
            return;
        }
        if (frame_windows::Controller::get().disableRings()) {
            return;
        }
        RingObject::spawnCircle();
    }
};

class $modify(FrameWindowsGroundLayer, GJGroundLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPre("GJGroundLayer::showGround", Priority::First);
        (void)self.setHookPriorityPre("GJGroundLayer::fadeInGround", Priority::First);
        (void)self.setHookPriorityPre("GJGroundLayer::fadeOutGround", Priority::First);
    }

    void showGround() {
        if (frame_windows::Controller::get().hideGround(this)) return;
        GJGroundLayer::showGround();
    }

    void fadeInGround(float duration) {
        if (frame_windows::Controller::get().hideGround(this)) return;
        GJGroundLayer::fadeInGround(duration);
    }

    void fadeOutGround(float duration) {
        if (frame_windows::Controller::get().hideGround(this)) return;
        GJGroundLayer::fadeOutGround(duration);
    }
};

class $modify(FrameWindowsBaseGameLayer, GJBaseGameLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPre("GJBaseGameLayer::updateDebugDraw", Priority::First);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& controller = frame_windows::Controller::get();
        if (!controller.preButton(this, down, button, isPlayer1)) {
            return;
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void update(float dt) override {
        GJBaseGameLayer::update(dt);
        frame_windows::Controller::get().afterUpdate(this);
    }

    void updateZoom(float p0, float p1, int p2, float p3, int p4, int p5) {
        if (Mod::get()->getSettingValue<bool>("disable-camera-zoom")) return;
        GJBaseGameLayer::updateZoom(p0, p1, p2, p3, p4, p5);
    }

    void updateDebugDraw() override {
        if (frame_windows::Controller::get().probing()) return;
        GJBaseGameLayer::updateDebugDraw();
    }

    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        auto& controller = frame_windows::Controller::get();
        const int result = GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
        if (!controller.probing()) {
            auto* layer = PlayLayer::get();
            if (layer && static_cast<GJBaseGameLayer*>(layer) == this) {
                controller.saveHist(layer, player);
            }
        }
        return result;
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int objectCount, float dt) {
        auto& controller = frame_windows::Controller::get();
        if (!controller.probing() || !controller.isProbe(player)) {
            GJBaseGameLayer::collisionCheckObjects(player, objects, objectCount, dt);
            return;
        }
        std::vector<GameObject*> filtered;
        std::vector<frame_windows::ActiveState> backups;
        if (!objects || objectCount <= 0) return;
        filtered.reserve(static_cast<std::size_t>(objectCount));
#ifndef GEODE_IS_ANDROID
        if (filtered.capacity() < static_cast<std::size_t>(objectCount)) {
            filtered.reserve(static_cast<std::size_t>(objectCount));
        }
#endif
        backups.reserve(16);

        const int safeCount = std::min<int>(objectCount, static_cast<int>(objects->size()));
        for (int i = 0; i < safeCount; ++i) {
            auto* object = objects->at(i);
            if (!safeObject(player, object)) continue;
            const int mode = probeMode(object);
            if (mode >= 0) {
                if (controller.usedPortal(object)) continue;
                if (player->getObjectRect().intersectsRect(object->getObjectRect())) {
                    setProbeMode(player, mode);
                    controller.addPortal(object);
                }
                continue;
            }

            const bool portal = isPortalObject(object);
            if (portal && controller.usedPortal(object)) continue;
            filtered.push_back(object);
            if (!resetActivation(object)) continue;
            auto* effect = geode::cast::typeinfo_cast<EffectGameObject*>(object);
            if (!effect) continue;
            backups.push_back({
                effect,
                effect->m_activated,
                effect->m_activatedByPlayer1,
                effect->m_activatedByPlayer2,
                portal,
            });
            effect->m_activated = false;
            effect->m_activatedByPlayer1 = false;
            effect->m_activatedByPlayer2 = false;
        }

        auto* const liveG1 = this->m_groundLayer;
        auto* const liveG2 = this->m_groundLayer2;
        const auto ground1State = frame_windows::GroundState::capture(liveG1);
        const auto ground2State = frame_windows::GroundState::capture(liveG2);
        const auto gameState = frame_windows::StateBackup::capture(this->m_gameState);
        const bool hideGroundState = this->m_hideGround;

        auto* const livePlayLayer = PlayLayer::get();
        auto* const liveObjects = (livePlayLayer &&
            static_cast<GJBaseGameLayer*>(livePlayLayer) == this)
                ? livePlayLayer->m_objectLayer : nullptr;
        const auto objectPos = liveObjects
            ? liveObjects->getPosition() : cocos2d::CCPoint{0.f, 0.f};
        const float objectScaleX = liveObjects ? liveObjects->getScaleX() : 1.f;
        const float objectScaleY = liveObjects ? liveObjects->getScaleY() : 1.f;
        const float objectAngle = liveObjects ? liveObjects->getRotation() : 0.f;
        const bool objectLayerVisible = liveObjects ? liveObjects->isVisible() : true;
        auto* const g1 = controller.probeG1();
        auto* const g2 = controller.probeG2();
        if (g1) this->m_groundLayer = g1;
        if (g2) this->m_groundLayer2 = g2;

        controller.clearProbeHit();
        GJBaseGameLayer::collisionCheckObjects(
            player,
            &filtered,
            static_cast<int>(filtered.size()),
            dt
        );
        controller.clearProbeHit();

        this->m_groundLayer = liveG1;
        this->m_groundLayer2 = liveG2;
        ground1State.restore();
        ground2State.restore();

        gameState.restore(this->m_gameState);
        this->m_hideGround = hideGroundState;
        if (liveObjects) {
            liveObjects->setPosition(objectPos);
            liveObjects->setScaleX(objectScaleX);
            liveObjects->setScaleY(objectScaleY);
            liveObjects->setRotation(objectAngle);
            liveObjects->setVisible(objectLayerVisible);
        }
        for (auto const& backup : backups) {
            const bool used = backup.object->m_activated ||
                backup.object->m_activatedByPlayer1 ||
                backup.object->m_activatedByPlayer2;
            if (backup.portal && used) controller.addPortal(backup.object);
            backup.object->m_activated = backup.activated;
            backup.object->m_activatedByPlayer1 = backup.p1;
            backup.object->m_activatedByPlayer2 = backup.p2;
        }
    }

    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (frame_windows::Controller::get().probing()) {
            return;
        }
        GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }

    void playExitDualEffect(PlayerObject* player) {
        auto& controller = frame_windows::Controller::get();
        if (controller.probing() && controller.isProbe(player)) return;
        GJBaseGameLayer::playExitDualEffect(player);
    }

    void lightningFlash(CCPoint from, CCPoint to, ccColor3B color, float lineWidth, float duration, int displacement, bool flash, float opacity) {
        if (Mod::get()->getSettingValue<bool>("no-effect-circles")) return;
        if (frame_windows::Controller::get().probing()) return;
        GJBaseGameLayer::lightningFlash(from, to, color, lineWidth, duration, displacement, flash, opacity);
    }

    void shakeCamera(float duration, float strength, float interval) {
        if (Mod::get()->getSettingValue<bool>("disable-camera-shake")) return;
        auto& controller = frame_windows::Controller::get();
        if (controller.skipFx(this)) {
            return;
        }
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }

    cocos2d::CCParticleSystemQuad* spawnParticle(
        char const* plist,
        int zOrder,
        cocos2d::tCCPositionType positionType,
        cocos2d::CCPoint position
    ) {
        auto* particle = GJBaseGameLayer::spawnParticle(plist, zOrder, positionType, position);
        if (particle && frame_windows::Controller::get().skipFx(this)) {
            particle->setVisible(false);
            particle->stopSystem();
        }
        return particle;
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& controller = frame_windows::Controller::get();
        controller.preCommands(this);
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        MacroPlayback::tick(this);
        controller.postCommands(this, dt);
    }
};

class $modify(FrameWindowsLevelTools, LevelTools) {
    static bool verifyLevelIntegrity(gd::string v1, int v2) {
        bool layout = false;
        try { layout = Mod::get()->getSettingValue<bool>("layout-mode"); } catch (...) {}
        if (layout) return true;
        return LevelTools::verifyLevelIntegrity(v1, v2);
    }
};

class $modify(FrameWindowsPlayLayer, PlayLayer) {
    struct Fields {
        bool autoMacroTried = false;
        int autoMacroAttempts = 0;
    };
    static void onModify(auto& self) {
        (void)self.setHookPriorityPre("PlayLayer::destroyPlayer", Priority::First);
        (void)self.setHookPriorityPre("PlayLayer::toggleGroundVisibility", Priority::First);
        (void)self.setHookPriorityBeforePre("PlayLayer::destroyPlayer", "absolllute.megahack");
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        auto& controller = frame_windows::Controller::get();
        const bool newSandbox = controller.makingSandbox();
        if (newSandbox) {
            controller.setSandbox(this);
        }
        resetSchedulerDelta();
        if (level && !newSandbox && Mod::get()->getSettingValue<bool>("layout-mode")) {
            // GDH-style Auto LDM: tell the game to load the level's LDM variant.
            level->m_lowDetailModeToggled = true;
            level->m_lowDetailMode = true;
        }

        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }

        if (newSandbox) {
            this->setVisible(false);
            return true;
        }

        controller.startLevel(this);
        if (Mod::get()->getSettingValue<bool>("auto-macro")) {
            this->scheduleOnce(schedule_selector(FrameWindowsPlayLayer::autoStartMacro), 0.75f);
        }

        return true;
    }

    void autoStartMacro(float) {
        if (m_fields->autoMacroTried) return;
        if (this != PlayLayer::get()) return;
        if (!Mod::get()->getSettingValue<bool>("auto-macro")) return;
        if (MacroRecorder::recording()) {
            Notification::create("Auto macro skipped: recording is still active", NotificationIcon::Warning, 2.0f)->show();
            m_fields->autoMacroTried = true;
            return;
        }
        if (MacroPlayback::playing()) { m_fields->autoMacroTried = true; return; }
        Notification::create("Detecting macro for this level...", NotificationIcon::Info, 1.2f)->show();
        std::string err;
        if (!MacroPlayback::loadLatest(&err)) {
            bool autoGen = true;
            try { autoGen = Mod::get()->getSettingValue<bool>("auto-generate-macro"); } catch (...) {}
            if (autoGen && !AutoPath::running()) {
                m_fields->autoMacroTried = true;
                Notification::create("No macro found: auto-generating with Auto Path...", NotificationIcon::Info, 2.0f)->show();
                AutoPath::start(this->m_level, true);
                return;
            }
            ++m_fields->autoMacroAttempts;
            if (m_fields->autoMacroAttempts < 3) {
                this->scheduleOnce(schedule_selector(FrameWindowsPlayLayer::autoStartMacro), 1.0f);
            } else {
                m_fields->autoMacroTried = true;
                Notification::create("Auto macro: " + err, NotificationIcon::Warning, 2.5f)->show();
            }
            return;
        }
        m_fields->autoMacroTried = true;
        MacroPlayback::start();
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        bool layout = false;
        try { layout = Mod::get()->getSettingValue<bool>("layout-mode"); } catch (...) {}
        if (!layout || !level || level->m_levelString.empty()) {
            return PlayLayer::init(level, dontCreateObjects);
        }
        std::string original = level->m_levelString;
        try {
            std::string modified = FastLayout::getModifiedString(original);
            if (!modified.empty()) level->m_levelString = std::move(modified);
        } catch (...) {}
        bool ok = PlayLayer::init(level, dontCreateObjects);
        level->m_levelString = std::move(original);
        return ok;
    }

    void addObject(GameObject* obj) {
        const bool layout = Mod::get()->getSettingValue<bool>("layout-mode");
        const bool noGlow = Mod::get()->getSettingValue<bool>("no-glow");
        if (obj && noGlow) obj->m_hasNoGlow = true;
        if (!layout || !obj) {
            PlayLayer::addObject(obj);
            return;
        }
        // Layout skeleton: always let PlayLayer register the object first, then hide/flatten.
        PlayLayer::addObject(obj);
        if (obj->m_isDecoration || obj->m_isDecoration2 ||
            obj->m_objectType == GameObjectType::Decoration || obj->m_objectID == 2065) {
            obj->setVisible(false);
            return;
        }
        frame_windows::Controller::get().applyLayoutObject(obj);
    }

    void playGravityEffect(bool flip) override {
        if (Mod::get()->getSettingValue<bool>("hide-portal-effect")) return;
        if (frame_windows::Controller::get().probing()) return;
        PlayLayer::playGravityEffect(flip);
    }

    void toggleGroundVisibility(bool visible) override {
        if (frame_windows::Controller::get().probing()) return;
        PlayLayer::toggleGroundVisibility(visible);
    }

    void spawnCircle() {
        if (frame_windows::Controller::get().probing()) return;
        PlayLayer::spawnCircle();
    }

    void playEndAnimationToPos(CCPoint position) {
        if (frame_windows::Controller::get().probing()) return;
        PlayLayer::playEndAnimationToPos(position);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) override {
        auto& controller = frame_windows::Controller::get();

        if (controller.probing() && controller.isProbe(player)) {
            controller.probeDeath(player, object);
            return;
        }

        if (controller.blockDeath(this, player)) {
            return;
        }

        const bool batchRun = controller.runningBatch(this);
        if (batchRun && controller.batchDead(this)) {
            return;
        }

        const bool claimed = controller.claimDeath(this, player);
        PlayLayer::destroyPlayer(player, object);
        if (claimed && controller.confirmDeath(this, player)) {
            if (batchRun && (controller.isClone(player) || controller.isSandbox(this))) {
                controller.markDeath(this, object);
            } else {
                controller.handleDeath(this, object);
            }
        }
    }

    void updateAttempts() {
        if (frame_windows::Controller::get().skipAttempts(this)) {
            return;
        }
        PlayLayer::updateAttempts();
    }

    void resetLevel() override {
        resetSchedulerDelta();
        auto& controller = frame_windows::Controller::get();
        if (controller.probing()) return;
        const bool internal = controller.internalReset();
        controller.beforeReset(this);
        PlayLayer::resetLevel();
        controller.onReset(this, internal);
    }

    void resetLevelFromStart() {
        auto& controller = frame_windows::Controller::get();
        if (controller.probing()) return;
        MacroRecorder::onFullRestart();
        const bool internal = controller.internalReset();
        controller.beforeReset(this);
        PlayLayer::resetLevelFromStart();
        controller.onReset(this, internal);
    }

    void postUpdate(float dt) override {
        auto& controller = frame_windows::Controller::get();
        if (!controller.batching()) {
            PlayLayer::postUpdate(dt);
        }

        controller.afterTick(this);
        controller.updateTrajectory(this);
    }

    void levelComplete() {
        auto& controller = frame_windows::Controller::get();
        if (controller.probing()) {
            controller.probeDone();
            return;
        }
        if (controller.completeLevel(this)) {
            PlayLayer::levelComplete();
        }
    }

    void pauseGame(bool unfocused) {
        resetSchedulerDelta();
        frame_windows::Controller::get().pauseStart(this);
        PlayLayer::pauseGame(unfocused);
    }

    void resume() {
        resetSchedulerDelta();
        frame_windows::Controller::get().pauseEnd(this);
        PlayLayer::resume();
    }

    void onQuit() {
        frame_windows::Controller::get().onQuit(this);
        PlayLayer::onQuit();
    }

    void onExit() override {
        frame_windows::Controller::get().onExit(this);
        PlayLayer::onExit();
    }
};

class $modify(FrameWindowsLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (this->getChildByID("frame-windows-layout-button")) return true;
        auto* menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setID("frame-windows-layout-menu"_spr);
        auto* spr = ButtonSprite::create("Layout");
        spr->setScale(0.55f);
        auto* btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(FrameWindowsLevelInfoLayer::onLayoutButton));
        btn->setID("frame-windows-layout-button");
        auto win = CCDirector::sharedDirector()->getWinSize();
        btn->setPosition({72.f, win.height * 0.25f});
        menu->addChild(btn);
        this->addChild(menu, 100);
        return true;
    }
    void onLayoutButton(CCObject*) {
        bool on = !Mod::get()->getSettingValue<bool>("layout-mode");
        Mod::get()->setSettingValue<bool>("layout-mode", on);
        Notification::create(on ? "Layout Mode ON" : "Layout Mode OFF", NotificationIcon::Info, 1.5f)->show();
    }
};
