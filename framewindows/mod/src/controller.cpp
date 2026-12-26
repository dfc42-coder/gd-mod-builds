#include "Controller.hpp"
#include "Macro.hpp"
#include "Precision.hpp"
#include "Recorder.hpp"
#include <fstream>
#include <cmath>
#include <cmath>
#include <matjson.hpp>

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

void Controller::startLevel(PlayLayer* layer) {
    if (!layer) return;

    if (m_level && m_level != layer) {
        undoClones(m_level);
        showWorld(m_level);
        unmuteAudio();
    }

    resetAll();
    m_level = layer;
    loadSfx();
    m_phase = Phase::Recording;

    m_platformer = layer->m_level && layer->m_level->isPlatformer();

    m_started = false;
    m_clockReady = false;

    if (m_loadedSession) {
        m_loadedSession = false;
    } else {
        m_results.clear();
    }
    m_edgeRechecks = 0;
    m_validationRetries = 0;
    m_gapDetections = 0;
    m_clearanceChecks = 0;
    m_scanChecks = 0;
    if (!m_platformer) setupProbe(layer);
    buildHUD();
    buildPrecisionHUD();
    refreshLayout(layer);
    rebuildRingsFromResults();
}

bool Controller::layoutMode() const {
    return Mod::get()->getSettingValue<bool>("layout-mode");
}

bool Controller::optimizeMeasuring() const {
    return Mod::get()->getSettingValue<bool>("optimize-measuring");
}

bool Controller::cbfPrecision() const {
    if (Mod::get()->getSettingValue<bool>("cbf-mode")) return true;
    // Only actual Click Between Frames enables CBF precision.
    // input.timing is a predictive buffer mod, not CBF.
    if (Loader::get()->isModLoaded("syzzi.click_between_frames")) {
        auto* mod = Loader::get()->getLoadedMod("syzzi.click_between_frames");
        if (mod) {
            bool disabled = true;
            bool clickOnSteps = false;
            try { disabled = mod->getSettingValue<bool>("soft-toggle"); } catch (...) {}
            try { clickOnSteps = mod->getSettingValue<bool>("click-on-steps"); } catch (...) {}
            if (!disabled && !clickOnSteps) return true;
        }
    }
    return false;
}

void Controller::applyLayoutObject(GameObject* obj) {
    if (!obj) return;
    obj->m_hasNoGlow = true;
    // Hide non-gameplay decoration / art objects for a clean layout skeleton.
    bool deco = obj->m_isDecoration || obj->m_isDecoration2 ||
                obj->m_objectType == GameObjectType::Decoration ||
                obj->m_objectID == 2065;
    if (deco) {
        obj->setVisible(false);
        return;
    }
    // Flat grayscale skeleton palette so gameplay objects remain readable.
    obj->setColor({205, 210, 220});
    obj->setOpacity(255);
}

void Controller::refreshLayout(PlayLayer* layer) {
    if (!layer) return;
    const bool on = layoutMode();
    layer->m_lowDetailMode = on;
    layer->m_extraLDM = on;
    if (on) {
        // Layout skeleton: default background/ground/middleground to black/null.
        if (layer->m_background) {
            layer->m_background->setColor({0, 0, 0});
            layer->m_background->setOpacity(255);
            layer->m_background->setVisible(false);
        }
        if (layer->m_groundLayer) layer->m_groundLayer->setVisible(false);
        if (layer->m_groundLayer2) layer->m_groundLayer2->setVisible(false);
        if (layer->m_middleground) layer->m_middleground->setVisible(false);
    } else {
        if (layer->m_background) layer->m_background->setVisible(true);
        if (layer->m_groundLayer) layer->m_groundLayer->setVisible(true);
        if (layer->m_groundLayer2) layer->m_groundLayer2->setVisible(true);
        if (layer->m_middleground) layer->m_middleground->setVisible(true);
    }
    if (layer->m_objectLayer) {
        auto* children = layer->m_objectLayer->getChildren();
        if (children) {
            for (unsigned int i = 0; i < children->count(); ++i) {
                auto* obj = typeinfo_cast<GameObject*>(children->objectAtIndex(i));
                if (!obj) continue;
                if (on) {
                    applyLayoutObject(obj);
                } else {
                    obj->setVisible(true);
                }
            }
        }
    }
}

bool Controller::showRings() const {
    return Mod::get()->getSettingValue<bool>("show-rings");
}

bool Controller::countersOn() const {
    return Mod::get()->getSettingValue<bool>("show-counters");
}

bool Controller::soundsOn() const {
    return Mod::get()->getSettingValue<bool>("ding-sounds");
}

bool Controller::batching() const {
    return m_batching;
}

bool Controller::makingSandbox() const {
    return m_makingBox;
}

void Controller::setSandbox(PlayLayer* layer) {
    if (m_makingBox) {
        m_sandbox = layer;
    }
}

bool Controller::isSandbox(PlayLayer* layer) const {
    return layer && layer == m_sandbox;
}

bool Controller::skipFx(GJBaseGameLayer* layer) const {
    if (layoutMode()) return true;
    if (!optimizeMeasuring()) return false;
    if (m_probing && activeLayer(layer)) return true;
    return m_batching && m_runningBatch && activeLayer(layer);
}

bool Controller::skipEffects() const {
    if (layoutMode()) return true;
    if (!optimizeMeasuring()) return false;
    return m_probing ||
        (m_batching && m_runningBatch && m_boxStarted);
}

void Controller::stopTrail(PlayerObject* player) {
    if (!player) return;
    auto* trail = player->m_ghostTrail;
    if (!trail) return;
    trail->stopTrail();
    trail->unscheduleAllSelectors();
}

bool Controller::isClone(PlayerObject* player) const {
    return player && m_hasClones &&
        (player == m_cloneP1 || player == m_cloneP2);
}

bool Controller::isProbe(PlayerObject* player) const {
    return player && (player == m_probeP1 || player == m_probeP2);
}

bool Controller::probing() const {
    return m_probing;
}

void Controller::clearProbeHit() {
    if (!m_probing || !m_level) return;

    m_level->m_isDebugDrawEnabled = false;
    m_level->m_hitboxesOnDeath = false;
    m_level->m_playerDied = false;
    if (m_level->m_debugDrawNode) m_level->m_debugDrawNode->setVisible(false);
}

bool Controller::hideGround(GJGroundLayer* ground) const {
    if (!m_probing || !m_level || !ground) return false;

    return ground == m_ground1 || ground == m_ground2 ||
        ground == m_level->m_groundLayer || ground == m_level->m_groundLayer2;
}

GJGroundLayer* Controller::probeG1() const { return m_probeG1; }

GJGroundLayer* Controller::probeG2() const { return m_probeG2; }

bool Controller::usedPortal(GameObject* object) const {
    return object && std::find(
        m_portals.begin(),
        m_portals.end(),
        object
    ) != m_portals.end();
}

void Controller::addPortal(GameObject* object) {
    if (!object || usedPortal(object)) return;
    m_portals.push_back(object);
}

void Controller::probeDeath(PlayerObject* player, GameObject* object) {
    if (!m_probing || !isProbe(player)) return;

    clearProbeHit();
    m_probeDead = true;
    m_probeHit = object;
    m_probeDeath = m_probeAt;
    if (player) player->m_isDead = false;
    clearProbeHit();
}

void Controller::probeDone() {
    if (m_probing) m_probeDone = true;
}

std::string Controller::macroPlaybackBlockReason(PlayLayer* layer) const {
    if (!layer) return "no layer";
    if (layer != m_level) return "layer mismatch";
    if (layer->m_player1 && layer->m_player1->m_isDead) return "player dead";
    if (layer->m_levelEndAnimationStarted) return "level ended";
    if (m_probing) return "probing";
    if (m_batching) return "batching";
    if (m_replayingInput) return "replaying input";
    if (m_resetting) return "resetting";
    if (m_phase != Phase::Recording) return fmt::format("phase={}", static_cast<int>(m_phase));
    return "";
}

bool Controller::allowMacroPlayback(PlayLayer* layer) const {
    return macroPlaybackBlockReason(layer).empty();
}

void Controller::prepareMacroPlayback(PlayLayer* layer) {
    if (!layer) return;
    if (m_level != layer) {
        resetAll();
        m_level = layer;
    }
    m_phase = Phase::Recording;
    m_attemptDone = false;
    m_levelDone = false;
    m_alrDied = false;
    m_scanning = false;
    m_probing = false;
    m_batching = false;
    m_replayingInput = false;
    m_macroPlayingInput = false;
    m_platformer = layer->m_level && layer->m_level->isPlatformer();
}

bool Controller::skipGhosts(PlayerObject* player) const {
    if (!player || !m_level) return false;
    if (!m_levelDone && !m_blockRestarts) return false;

    return player == m_level->m_player1 || player == m_level->m_player2;
}

bool Controller::skipPlayerFx(PlayerObject* player) const {
    if (!player) return false;
    if (m_probing && isProbe(player)) return true;
    if (!m_batching || !m_runningBatch) return false;
    if (isClone(player)) return true;

    return m_sandbox &&
        (player == m_sandbox->m_player1 || player == m_sandbox->m_player2);
}

bool Controller::disableRings() const {
    return m_probing || (m_batching && m_runningBatch &&
        (m_hasClones || m_sandbox != nullptr));
}

bool Controller::skipAttempts(PlayLayer* layer) const {
    const bool scannerLayer = layer && (layer == m_level || layer == m_sandbox);
    return scannerLayer && (m_batching || m_internalReset || m_makingBox);
}

std::int64_t Controller::snapLimit(std::int64_t frames) const {
    auto best = kPresets[0];
    auto bestDistance = std::llabs(frames - best);
    for (auto preset : kPresets) {
        const auto distance = std::llabs(frames - preset);
        if (distance < bestDistance) {
            best = preset;
            bestDistance = distance;
        }
    }
    return best;
}

int Controller::windowMax() const {
    
    const auto selected = Mod::get()->getSettingValue<std::string>("maximum-window-frames");
    for (auto preset : kPresets) {
        if (selected == std::to_string(preset)) return preset;
    }
    return kDefaultMax;
}

bool Controller::inRange(double frames) const {
    return frames <= static_cast<double>(windowMax());
}

bool Controller::pastLimit() const {
    return static_cast<std::int64_t>(m_passedFrames) > windowMax();
}

bool Controller::runningBatch(PlayLayer* layer) const {
    return m_batching && m_runningBatch && layer && layer == m_level;
}

bool Controller::batchDead(PlayLayer* layer) const {
    return runningBatch(layer) && (m_alrDied || m_resolved);
}

void Controller::markDeath(PlayLayer* layer, GameObject* deathObject) {
    if (!runningBatch(layer) || m_resolved) return;

    m_resolved = true;
    m_completed = false;
    m_deathAt = rawFrame(layer);
    m_hit = deathObject;
}

void Controller::confirmJump(
    ClickJob& job,
    std::int64_t activationFrame,
    cocos2d::CCPoint const& activationPos,
    bool fromRing,
    bool wasBuffered,
    RingObject* ring,
    bool try_holding
) {
    if (job.activated) {
        if (fromRing) {
            job.fromRing = true;
            job.activationFrame = activationFrame;
            job.activationPos = activationPos;
            if (ring) job.activationRing = ring;
        }
        if (wasBuffered) job.wasBuffered = true;
        job.try_holding = job.try_holding || try_holding;
        return;
    }

    job.activationFrame = activationFrame;
    job.activationPos = activationPos;
    job.activated = true;
    job.fromRing = fromRing;
    job.wasBuffered = wasBuffered || activationFrame > job.pressFrame;
    job.activationRing = ring;
    job.try_holding = try_holding;
    job.clickIndex = ++m_jumpCount;

    if (m_firstDown < 0) {
        m_firstDown = job.pressFrame;
        m_firstBtn = job.button;
        m_firstP1 = job.player1;
        if (job.releaseFrame >= 0) m_firstUp = job.releaseFrame;

    }

}

void Controller::jumpActive(PlayerObject* player, RingObject* ring) {
    const bool fromRing = ring != nullptr;
    if (player && m_probing && player == m_probePlayer) {
        if (!m_probeDown) return;
        if (!m_probeJumped) {
            m_probeJumped = true;
            m_probeJumpAt = m_probeAt;
            m_probeRingJump = fromRing;
            m_ring = ring;
        } else if (fromRing && m_probeJumpAt == m_probeAt) {
            m_probeRingJump = true;
            m_ring = ring;
        }
        return;
    }
    if (!player || !m_level || !m_started || m_platformer) return;

    bool isPlayer1 = false;
    if (player == m_level->m_player1) {
        isPlayer1 = true;
    } else if (player == m_level->m_player2) {
        isPlayer1 = false;
    } else {
        return;
    }

    const auto activationFrame = rawFrame(m_level);
    const auto activationPos = player->getPosition();
    const bool wasBuffered = player->m_jumpBuffered || player->m_wasJumpBuffered;
    const bool try_holding = canHoldCube(player);

    if (m_scanning && m_batching && m_runningBatch) {
        if (isPlayer1 == m_firstP1 &&
            m_firstPressed &&
            !m_jumped) {
            m_jumped = true;
            m_jumpAt = activationFrame;
            m_jumpPos = activationPos;
            m_ringJump = fromRing;
        }
        return;
    }

    if (m_batching || m_replayingInput || m_phase != Phase::Recording || m_attemptDone) {
        return;
    }

    if (fromRing) {
        for (auto it = m_clicks.rbegin(); it != m_clicks.rend(); ++it) {
            if (!it->activated || it->player1 != isPlayer1) continue;
            if (it->activationFrame < activationFrame) break;
            if (it->activationFrame != activationFrame) continue;
            confirmJump(
                *it, activationFrame, activationPos, true, wasBuffered, ring, try_holding
            );
            return;
        }
    }

    for (auto it = m_clicks.rbegin(); it != m_clicks.rend(); ++it) {
        if (it->activated || it->player1 != isPlayer1) continue;
        if (it->pressFrame > activationFrame) continue;
        confirmJump(*it, activationFrame, activationPos, fromRing, wasBuffered, ring, try_holding);
        return;
    }

    if (!m_sendingJump || m_jumpP1 != isPlayer1) {
        return;
    }

    for (auto& pending : m_jumps) {
        if (pending.player1 == isPlayer1 && pending.frame == activationFrame) {
            if (fromRing) {
                pending.fromRing = true;
                pending.ring = ring;
                pending.position = activationPos;
            }
            if (wasBuffered) pending.wasBuffered = true;
            pending.try_holding = pending.try_holding || try_holding;
            return;
        }
    }

    JumpEvent pending;
    pending.frame = activationFrame;
    pending.player1 = isPlayer1;
    pending.position = activationPos;
    pending.fromRing = fromRing;
    pending.wasBuffered = wasBuffered;
    pending.ring = ring;
    pending.try_holding = try_holding;
    m_jumps.push_back(pending);
    while (m_jumps.size() > 8) {
        m_jumps.pop_front();
    }
}

void Controller::applyJump(ClickJob& job) {
    for (auto it = m_jumps.begin(); it != m_jumps.end(); ++it) {
        if (it->player1 != job.player1) continue;
        if (it->frame < job.pressFrame || it->frame > job.pressFrame + 1) continue;
        const auto frame = it->frame;
        const auto position = it->position;
        const bool fromRing = it->fromRing;
        const bool wasBuffered = it->wasBuffered;
        auto* ring = it->ring;
        const bool try_holding = it->try_holding;
        m_jumps.erase(it);
        confirmJump(job, frame, position, fromRing, wasBuffered, ring, try_holding);
        return;
    }
}

bool Controller::preButton(GJBaseGameLayer* base, bool, int, bool) {
    if (!activeLayer(base)) return true;
    if (m_macroPlayingInput) return true;
    if (m_replayingInput) return true;

    if (m_phase == Phase::Restarting || m_phase == Phase::Earlier || m_phase == Phase::Later) {
        return false;
    }
    return true;
}

bool Controller::beforeJump(PlayerObject* player, PlayerButton button, bool down) {
    if (!player || !m_level) return true;

    bool isPlayer1 = false;
    if (player == m_level->m_player1) {
        isPlayer1 = true;
    } else if (player == m_level->m_player2) {
        isPlayer1 = false;
    } else {
        return true;
    }

    if (m_replayingInput) return true;
    if (m_platformer) return true;

    if (m_phase == Phase::Restarting || m_phase == Phase::Earlier || m_phase == Phase::Later) {
        return false;
    }

    if (m_phase != Phase::Recording || m_attemptDone) {
        return true;
    }
    if (!m_started) {
        if (!m_level || !m_level->isGameplayActive()) return true;
        m_started = true;
        startClock(m_level);
    }

    if (down && button == PlayerButton::Jump) {
        m_sendingJump = true;
        m_jumpP1 = isPlayer1;
    }
    return true;
}

void Controller::afterJump(
    PlayerObject* player,
    PlayerButton button,
    bool down,
    bool accepted
) {
    m_sendingJump = false;

    if (!player || !m_level || m_replayingInput || m_platformer) return;

    bool isPlayer1 = false;
    if (player == m_level->m_player1) {
        isPlayer1 = true;
    } else if (player == m_level->m_player2) {
        isPlayer1 = false;
    } else {
        return;
    }

    const auto atFrame = rawFrame(m_level);
    if (MacroRecorder::recording() && !m_macroPlayingInput && !m_attemptDone) {
        int frameOffset = 0;
        try { frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
        MacroRecorder::record(static_cast<int>(atFrame) + 1 - std::clamp(frameOffset, -1, 1),
                              down, static_cast<int>(button), !isPlayer1);
    }
    if (m_phase != Phase::Recording || m_attemptDone) return;
    if (!m_started) {
        if (!m_level || !m_level->isGameplayActive()) return;
        m_started = true;
        startClock(m_level);
    }

    InputEvent event;
    event.frame = atFrame;
    event.button = button;
    event.down = down;
    event.player2 = !isPlayer1;
    event.order = m_orderCounter++;
    m_events.push_back(event);

    if (button == PlayerButton::Jump && down) {
        ClickJob job;

        job.pressFrame = atFrame;
        job.pressOrder = event.order;
        job.button = static_cast<int>(button);
        job.player1 = isPlayer1;
        job.canScan = true;
        job.pressPos = player->getPosition();

        job.keepHold = true;
        job.releaseFixed = !(player->m_isShip || player->m_isDart || player->m_isRobot);
        job.ignoreHit = player->m_isShip || player->m_isDart;
        applyJump(job);

        if (!job.activated && accepted &&
            (isFlight(player) || isUfo(player))) {
            confirmJump(job, atFrame, player->getPosition(), false, false, nullptr, false);
        }

        m_clicks.push_back(job);
    } else if (button == PlayerButton::Jump && !down) {
        for (auto it = m_clicks.rbegin(); it != m_clicks.rend(); ++it) {
            if (it->releaseFrame >= 0) continue;
            if (it->button != static_cast<int>(button) || it->player1 != isPlayer1) continue;
            it->releaseFrame = atFrame;
            it->releaseOrder = event.order;
            it->releasePos = player->getPosition();

            it->ignoreHit =
                it->ignoreHit || player->m_isShip || player->m_isDart;
            if (it->clickIndex == 1) {
                m_firstUp = atFrame;
            }
            break;
        }
    }
}

void Controller::preCommands(GJBaseGameLayer* base) {
    if (!activeLayer(base)) return;
    if (m_phase != Phase::Earlier && m_phase != Phase::Later) return;
    if (m_attemptDone || !m_clockReady) return;

    auto* layer = static_cast<PlayLayer*>(base);
    m_lastFrame = frame(layer);

    if (m_lastFrame < m_replayStart) {
        return;
    }
    m_replayStarted = true;

    while (m_playAt < m_replay.size() &&
           m_replay[m_playAt].frame <= m_lastFrame) {
        auto const& event = m_replay[m_playAt];


        const bool targetPress = pressEvent(event);
        if (targetPress) {
            m_firstPressed = true;
            m_pressAt = m_lastFrame;
        }

        m_replayingInput = true;
        base->handleButton(
            event.down,
            static_cast<int>(event.button),
            !event.player2
        );
        m_replayingInput = false;

        if (targetPress && m_scanning && !m_jumped) {
            auto* targetPlayer = m_firstP1 ? layer->m_player1 : layer->m_player2;
            if (targetPlayer &&
                (isFlight(targetPlayer) || isUfo(targetPlayer))) {
                m_jumped = true;
                m_jumpAt = m_lastFrame;
                m_jumpPos = targetPlayer->getPosition();
                m_ringJump = false;
            }
        }


        ++m_playAt;
    }
}

void Controller::postCommands(GJBaseGameLayer* base, float) {
    if (!activeLayer(base) || !m_clockReady) return;
    auto* layer = static_cast<PlayLayer*>(base);
    m_lastFrame = frame(layer);

}

bool Controller::blockDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || layer != m_level || !player) return false;
    if (m_resetting || m_phase != Phase::Earlier) return false;
    if (m_attemptDone || m_firstPressed) return false;
    if (player != layer->m_player1 && player != layer->m_player2) return false;

    ++m_earlyDeaths;

    return true;
}

bool Controller::claimDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || layer != m_level || !player) return false;
    if (m_alrDied || m_attemptDone || m_resetting) return false;
    if (player != layer->m_player1 && player != layer->m_player2) return false;

    if (m_phase == Phase::Recording && m_firstDown < 0) return false;
    if (m_phase != Phase::Recording &&
        m_phase != Phase::Earlier && m_phase != Phase::Later) return false;

    m_alrDied = true;
    return true;
}

bool Controller::confirmDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || layer != m_level || !player) return false;
    const bool confirmed = player->m_isDead || layer->m_playerDied;
    if (!confirmed) {
        m_alrDied = false;

    }
    return confirmed;
}

void Controller::handleDeath(PlayLayer* layer, GameObject* deathObject) {
    if (!layer || layer != m_level || m_attemptDone) return;

    const auto deathFrame = frame(layer);
    m_lastFrame = deathFrame;
    m_attemptDone = true;

    if (m_phase == Phase::Recording) {
        m_baseDeath = deathFrame;
        m_baseEnd = deathFrame;
        m_baseObject = deathObject;

        for (auto& job : m_clicks) {
            if (!job.canScan) continue;
            if (!job.pressDone) job.pressDone = true;
            if (!job.releaseDone) job.releaseDone = true;
            job.canScan = false;
        }

        return;
    }

    if (m_phase == Phase::Earlier && !m_firstPressed) {
        queueRun(Phase::Earlier, m_offset);
        return;
    }

    ++m_checks;
    const auto resolvedPhase = m_phase;
    const auto offsetAt = m_offset;
    const bool passed = passes(deathFrame, deathObject, false);
    if (passed) {
        ++m_passedFrames;
    }

    if (passed && pastLimit()) {
        m_overLimit = true;

        endAxis();
        return;
    }

    if (resolvedPhase == Phase::Earlier) {
        if (passed && canMoveBack(offsetAt - 1)) {
            queueRun(Phase::Earlier, offsetAt - 1);
        } else {
            queueRun(Phase::Later, 1);
        }
        return;
    }

    if (resolvedPhase != Phase::Later) return;
    if (!passed) {
        endAxis();
    } else {
        queueRun(Phase::Later, offsetAt + 1);
    }
}

void Controller::finishLevel(PlayLayer* layer) {
    if (!layer || layer != m_level || m_levelDone) return;
    m_levelDone = true;
    m_blockRestarts = true;

    m_scanning = false;
    m_probing = false;
    m_probePlayer = nullptr;
    m_probeDown = false;
    m_probeJumped = false;
    m_ring = nullptr;
    m_jumps.clear();
    m_sendingJump = false;
    m_clockReady = false;
    m_started = false;

    dropProbe();
    dropSandbox(layer);
    clearRings();

    bool anyPrecision = false;
    for (int i = 0; i < wc_precision::kMetricCount; ++i) {
        if (wc_precision::show(i)) { anyPrecision = true; break; }
    }
    if (anyPrecision && !m_results.empty()) wc_precision::start(m_results);

    clearSnaps();
}

bool Controller::completeLevel(PlayLayer* layer) {
    if (!layer || layer != m_level) return true;

    if (m_batching && m_runningBatch) {
        if (m_resolved) {
            return false;
        }
        if (m_phase == Phase::Earlier && !m_firstPressed) {
            ++m_earlyWins;
            return false;
        }
        m_resolved = true;
        m_completed = true;
        m_deathAt = rawFrame(layer);
        m_hit = nullptr;
        return false;
    }
    if (m_phase == Phase::Idle || m_phase == Phase::Finished) {
        finishLevel(layer);
        return true;
    }
    if (m_phase == Phase::Restarting) return false;
    if (m_attemptDone) return false;

    if (m_phase == Phase::Recording) {
        if (m_firstDown < 0) {
            finishLevel(layer);
            return true;
        }

        m_attemptDone = true;
        m_baseEnd = frame(layer);
        m_baseDeath = kFinishFrame;
        m_baseObject = nullptr;

        if (MacroRecorder::recording() && MacroRecorder::hasRecording()) {
            MacroRecorder::stop(); // auto-save completed recording as playable macro
        }
        if (!m_results.empty()) {
            saveResults();
            saveSession("autosave", false);
            Notification::create(fmt::format("Level complete: autosaved {} windows", m_results.size()),
                                 NotificationIcon::Success, 2.0f)->show();
        }

        finishLevel(layer);
        return true;
    }

    if (m_phase != Phase::Earlier && m_phase != Phase::Later) return false;
    if (m_phase == Phase::Earlier && !m_firstPressed) {
        ++m_earlyWins;
        return false;
    }

    m_attemptDone = true;
    ++m_checks;
    ++m_passedFrames;

    if (pastLimit()) {
        m_overLimit = true;
        endAxis();
        return false;
    }

    if (m_phase == Phase::Later) {
        queueRun(Phase::Later, m_offset + 1);
    } else if (canMoveBack(m_offset - 1)) {
        queueRun(Phase::Earlier, m_offset - 1);
    } else {
        queueRun(Phase::Later, 1);
    }
    return false;
}

void Controller::beforeReset(PlayLayer* layer) {
    if (layer != m_level) return;

    if (m_resetDepth == 0) {
        m_blockRestarts = m_levelDone;
    }
    ++m_resetDepth;
    m_resetting = true;

    if (m_internalReset) return;
    m_scanning = false;
    m_probing = false;
    m_probePlayer = nullptr;
    m_probeDown = false;
    m_probeJumped = false;
    m_ring = nullptr;
    m_jumps.clear();
    m_sendingJump = false;
    if (!m_blockRestarts) dropProbe();
}

void Controller::onReset(PlayLayer* layer, bool internal) {
    if (layer != m_level) return;
    if (!internal) clearTrajectory();

    if (m_resetDepth > 0) --m_resetDepth;
    m_resetting = m_resetDepth > 0;

    if (!m_resetting) {
        m_levelDone = false;
        m_blockRestarts = false;
    }

    if (internal) {
        m_alrDied = false;
        m_firstPressed = false;
        m_pressAt = -1;
        m_playAt = 0;
        m_clockReady = false;
        m_replayStarted = false;
        m_lastFrame = 0;
        return;
    }

    if (layer->m_isPracticeMode) {
        const double t = std::max(0.0, static_cast<double>(layer->m_gameState.m_levelTime));
        const int resetFrame = static_cast<int>(std::floor(t * 240.0 + 1e-7)) + 1;
        MacroRecorder::onPracticeReset(resetFrame);
    } else {
        MacroRecorder::onReset();
    }

    if (m_phase == Phase::Recording) {
        if (!internal && !m_previewMode) {
            m_results.clear();
            m_loadedSession = false;
        }
        resetBase(layer);

        return;
    }

    if (m_phase == Phase::Restarting || m_phase == Phase::Earlier || m_phase == Phase::Later) {
        stop(layer);
    }
}

void Controller::afterTick(PlayLayer* layer) {
    if (layer != m_level) return;

    if (m_levelDone) return;
    if (m_batching) {
        if (m_scanning) return;
        stepBatch(layer);
        return;
    }

    if (m_phase == Phase::Recording && !m_started &&
        layer->m_player1 && layer->isGameplayActive()) {
        m_started = true;
        startClock(layer);
    }
    bool recordFixes = true;
    int fixLimit = 240;
    try {
        recordFixes = Mod::get()->getSettingValue<bool>("frame-fixes");
        fixLimit = static_cast<int>(Mod::get()->getSettingValue<int64_t>("frame-fixes-limit"));
    } catch (...) {}
    if (recordFixes && MacroRecorder::recording() && !m_macroPlayingInput && m_started && !m_attemptDone && !m_probing && !m_batching) {
        int offset = 0;
        try { offset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
        int off = std::clamp(offset, -1, 1);
        int f = static_cast<int>(rawFrame(layer)) + 1 - off;
        auto const& fixes = MacroRecorder::fixes();
        int minGap = std::max(1, 240 / std::clamp(fixLimit, 1, 240));
        if (fixes.empty() || f - fixes.back().frame >= minGap) {
            MacroRecorder::recordFrameFix(f, layer->m_player1, layer->m_player2);
        }
    }
    if (m_phase == Phase::Recording && m_started && !m_attemptDone && !m_probeLayer) {
        setupProbe(layer);
    }

    if (m_platformer) return;

    if (!m_previewMode && !m_batching) MacroPlayback::maybeAutoNormalize(m_results);
    moveRings(layer);
    updatePrecisionHUD(layer);
    updateTimeline(layer);
    updatePreview(layer);
    updateIntroCard(layer);
    if (m_playTag) {
        bool showTag = false;
        try {
            bool hidePlaying = Mod::get()->getSettingValue<bool>("nan-hide-playing");
            showTag = Mod::get()->getSettingValue<bool>("play-tag") && MacroPlayback::playing() && !hidePlaying;
        } catch (...) {}
        m_playTag->setVisible(showTag);
    }
    if (!m_hud && countersOn()) buildHUD();

    if (m_phase == Phase::Restarting && m_restartDelay > 0) {
        --m_restartDelay;
        if (m_restartDelay == 0 && !m_loadQueued) {
            m_loadQueued = true;
            auto* expectedLayer = m_level;
            geode::queueInMainThread([expectedLayer] {
                Controller::get().loadCheckpoint(expectedLayer);
            });
        }
    }

    if (m_finishing) {
        m_finishing = false;
        idle();
    }
}

void Controller::onQuit(PlayLayer* layer) {
    if (layer != m_level) return;
    undoClones(layer);
    showWorld(layer);
    unmuteAudio();
    resetAll();
}

void Controller::onExit(PlayLayer* layer) {
    if (layer != m_level) return;
    undoClones(layer);
    showWorld(layer);
    unmuteAudio();
    resetAll();
}

bool Controller::internalReset() const {
    return m_internalReset;
}


void Controller::clearTrajectory() {
    m_trajP1.clear();
    m_trajP2.clear();
    if (m_trajectory) {
        if (m_trajectory->getParent()) m_trajectory->removeFromParentAndCleanup(false);
        m_trajectory->release();
        m_trajectory = nullptr;
    }
}

void Controller::updateTrajectory(PlayLayer* layer) {
    if (!layer || layer != m_level) return;
    bool on = false;
    try { on = Mod::get()->getSettingValue<bool>("show-trajectory"); } catch (...) {}
    if (!on || m_platformer || layer->m_isPaused) {
        if (m_trajectory) m_trajectory->setVisible(false);
        return;
    }
    if (!layer->m_objectLayer) return;
    if (!m_trajectory || m_trajectory->getParent() != layer->m_objectLayer) {
        if (m_trajectory) {
            if (m_trajectory->getParent()) m_trajectory->removeFromParentAndCleanup(false);
            m_trajectory->release();
            m_trajectory = nullptr;
        }
        m_trajectory = cocos2d::CCDrawNode::create();
        if (!m_trajectory) return;
        m_trajectory->retain();
        layer->m_objectLayer->addChild(m_trajectory, 999999);
    }
    m_trajectory->setVisible(true);
    auto addPoint = [](PlayerObject* p, std::vector<cocos2d::CCPoint>& pts) {
        if (!p) return;
        auto pos = p->getPosition();
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y)) return;
        if (pts.empty()) { pts.push_back(pos); return; }
        float dx = pos.x - pts.back().x;
        float dy = pos.y - pts.back().y;
        float d2 = dx * dx + dy * dy;
        if (std::isfinite(d2) && d2 > 4.f && d2 < 1.0e12f) pts.push_back(pos);
        if (pts.size() > 1400) pts.erase(pts.begin(), pts.begin() + 300);
    };
    addPoint(layer->m_player1, m_trajP1);
    addPoint(layer->m_player2, m_trajP2);
    m_trajectory->clear();
    auto drawPath = [&](std::vector<cocos2d::CCPoint> const& pts, cocos2d::ccColor4F col, float width) {
        for (std::size_t i = 1; i < pts.size(); ++i) {
            m_trajectory->drawSegment(pts[i - 1], pts[i], width, col);
        }
    };
    drawPath(m_trajP2, {1.f, 0.82f, 0.18f, 0.85f}, 2.0f);
    drawPath(m_trajP1, {0.35f, 0.9f, 1.f, 0.9f}, 2.0f);
}

void Controller::clearHitboxes() {
    if (m_hitboxDraw) {
        if (m_hitboxDraw->getParent()) m_hitboxDraw->removeFromParentAndCleanup(false);
        m_hitboxDraw->release();
        m_hitboxDraw = nullptr;
    }
}

void Controller::updateHitboxes(PlayLayer* layer) {
    if (!layer || layer != m_level) return;
    bool on = false;
    try { on = Mod::get()->getSettingValue<bool>("show-hitboxes"); } catch (...) {}
    if (!on || m_platformer) {
        if (m_hitboxDraw) m_hitboxDraw->setVisible(false);
        return;
    }
    if (!layer->m_objectLayer) return;
    if (!m_hitboxDraw || m_hitboxDraw->getParent() != layer->m_objectLayer) {
        clearHitboxes();
        m_hitboxDraw = cocos2d::CCDrawNode::create();
        if (!m_hitboxDraw) return;
        m_hitboxDraw->retain();
        layer->m_objectLayer->addChild(m_hitboxDraw, 999998);
    }
    m_hitboxDraw->setVisible(true);
    m_hitboxDraw->clear();
    auto drawRect = [&](cocos2d::CCRect const& r, cocos2d::ccColor4F outer, cocos2d::ccColor4F inner) {
        cocos2d::CCPoint a{r.getMinX(), r.getMinY()};
        cocos2d::CCPoint b{r.getMaxX(), r.getMinY()};
        cocos2d::CCPoint c{r.getMaxX(), r.getMaxY()};
        cocos2d::CCPoint d{r.getMinX(), r.getMaxY()};
        m_hitboxDraw->drawSegment(a, b, 2.0f, outer);
        m_hitboxDraw->drawSegment(b, c, 2.0f, outer);
        m_hitboxDraw->drawSegment(c, d, 2.0f, outer);
        m_hitboxDraw->drawSegment(d, a, 2.0f, outer);
        auto mid = cocos2d::CCPoint{(a.x + c.x) * 0.5f, (a.y + c.y) * 0.5f};
        cocos2d::CCPoint ia{mid.x + (a.x - mid.x) * 0.6f, mid.y + (a.y - mid.y) * 0.6f};
        cocos2d::CCPoint ib{mid.x + (b.x - mid.x) * 0.6f, mid.y + (b.y - mid.y) * 0.6f};
        cocos2d::CCPoint ic{mid.x + (c.x - mid.x) * 0.6f, mid.y + (c.y - mid.y) * 0.6f};
        cocos2d::CCPoint id{mid.x + (d.x - mid.x) * 0.6f, mid.y + (d.y - mid.y) * 0.6f};
        m_hitboxDraw->drawSegment(ia, ib, 1.5f, inner);
        m_hitboxDraw->drawSegment(ib, ic, 1.5f, inner);
        m_hitboxDraw->drawSegment(ic, id, 1.5f, inner);
        m_hitboxDraw->drawSegment(id, ia, 1.5f, inner);
    };
    auto drawPlayer = [&](PlayerObject* p) {
        if (!p) return;
        auto r = p->getObjectRect();
        drawRect(r, {1.f, 0.15f, 0.15f, 1.f}, {0.15f, 0.45f, 1.f, 1.f});
    };
    drawPlayer(layer->m_player1);
    if (layer->m_gameState.m_isDualMode) drawPlayer(layer->m_player2);
}

void Controller::pauseStart(PlayLayer* layer) {
    if (layer && layer == m_level) {
        m_paused = true;
    }
}

void Controller::attachPausedHUD(cocos2d::CCNode* host) {
    if (!host) return;
    if (m_hud && m_hud->getParent() != host) {
        m_hud->retain();
        m_hud->removeFromParentAndCleanup(false);
        host->addChild(m_hud, 1000000);
        m_hud->release();
    }
    if (m_precisionHud && m_precisionHud->getParent() != host) {
        m_precisionHud->retain();
        m_precisionHud->removeFromParentAndCleanup(false);
        host->addChild(m_precisionHud, 1000001);
        m_precisionHud->release();
    }
}

void Controller::pauseEnd(PlayLayer* layer) {
    if (!layer || layer == m_level) m_paused = false;
    if (m_level && (!layer || layer == m_level)) {
        if (m_hud && m_hud->getParent() != m_level) {
            m_hud->retain();
            m_hud->removeFromParentAndCleanup(false);
            m_level->addChild(m_hud, 1000002);
            m_hud->release();
        }
        if (m_precisionHud && m_precisionHud->getParent() != m_level) {
            m_precisionHud->retain();
            m_precisionHud->removeFromParentAndCleanup(false);
            m_level->addChild(m_precisionHud, 1000002);
            m_precisionHud->release();
        }
    }
}

void Controller::afterUpdate(GJBaseGameLayer* base) {
    if (!base || m_paused || m_probing || m_batching || !m_level) return;
    if (static_cast<GJBaseGameLayer*>(m_level) != base) return;
    if (m_platformer || m_resetting ||
        m_phase != Phase::Recording || !m_started || m_attemptDone) return;
    scanClicks(m_level);
}

bool Controller::activeLayer(GJBaseGameLayer* layer) const {
    return m_level && static_cast<GJBaseGameLayer*>(m_level) == layer;
}

}
