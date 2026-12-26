#include "Controller.hpp"
#include "Macro.hpp"

using namespace geode::prelude;
using namespace cocos2d;

namespace frame_windows {

SpriteBackup SpriteBackup::capture(cocos2d::CCSprite* sprite) {
    SpriteBackup state;
    state.sprite = sprite;
    if (!sprite) return state;
    state.visible = sprite->isVisible();
    state.opacity = sprite->getOpacity();
    state.position = sprite->getPosition();
    state.scaleX = sprite->getScaleX();
    state.scaleY = sprite->getScaleY();
    return state;
}

void SpriteBackup::restore() const {
    if (!sprite) return;
    sprite->setVisible(visible);
    sprite->setOpacity(opacity);
    sprite->setPosition(position);
    sprite->setScaleX(scaleX);
    sprite->setScaleY(scaleY);
}

GroundState GroundState::capture(GJGroundLayer* layer) {
    GroundState state;
    state.layer = layer;
    if (!layer) return state;
    state.visible = layer->isVisible();
    state.position = layer->getPosition();
    state.scaleX = layer->getScaleX();
    state.scaleY = layer->getScaleY();
    state.showGround = layer->m_showGround;
    state.showGround1 = layer->m_showGround1;
    state.showGround2 = layer->m_showGround2;
    state.ground1 = SpriteBackup::capture(layer->m_ground1Sprite);
    state.ground2 = SpriteBackup::capture(layer->m_ground2Sprite);
    state.line = SpriteBackup::capture(layer->m_lineSprite);
    return state;
}

void GroundState::restore() const {
    if (!layer) return;
    layer->setVisible(visible);
    layer->setPosition(position);
    layer->setScaleX(scaleX);
    layer->setScaleY(scaleY);
    layer->m_showGround = showGround;
    layer->m_showGround1 = showGround1;
    layer->m_showGround2 = showGround2;
    ground1.restore();
    ground2.restore();
    line.restore();
}


PlayerObject* Controller::newProbe(PlayLayer* layer) {
    if (!layer || !m_probeLayer) return nullptr;
    auto* player = PlayerObject::create(1, 1, layer, m_probeLayer, true);
    if (!player) return nullptr;
    stopTrail(player);
    player->stopParticles();
    player->setVisible(false);
    player->setOpacity(0);
    m_probeLayer->addChild(player, -100000);
    return player;
}

void Controller::clearHist() {
    for (auto& playerHistory : m_history) {
        for (auto& slot : playerHistory) {
            for (auto* ring : slot.touchingRings) {
                if (ring) ring->release();
            }
            slot.touchingRings.clear();
            if (slot.state) slot.state->release();
            slot.state = nullptr;
            slot.frame = -1;
            slot.held = {};
            slot.totalTime = 0.0;
            slot.valid = false;
        }
    }
}

void Controller::dropProbe() {
    m_probing = false;
    m_probePlayer = nullptr;
    m_ring = nullptr;
    m_portals.clear();
    auto* probeLayer = m_probeLayer;
    m_probeLayer = nullptr;
    stopTrail(m_probeP1);
    stopTrail(m_probeP2);
    m_probeP1 = nullptr;
    m_probeP2 = nullptr;
    m_probeG1 = nullptr;
    m_probeG2 = nullptr;
    m_ground1 = nullptr;
    m_ground2 = nullptr;
    if (probeLayer) {
        probeLayer->stopAllActions();
        probeLayer->unscheduleAllSelectors();
        if (auto* ch = probeLayer->getChildren()) {
            for (unsigned int i = 0; i < ch->count(); ++i) {
                if (auto* child = static_cast<CCNode*>(ch->objectAtIndex(i))) {
                    child->stopAllActions();
                    child->unscheduleAllSelectors();
                }
            }
        }
        if (probeLayer->getParent()) {
            probeLayer->removeFromParentAndCleanup(false);
        }
        probeLayer->removeAllChildrenWithCleanup(true);
        probeLayer->release();
    }
    clearHist();
    m_lastHistFrame = {-1, -1};
}

void Controller::setupProbe(PlayLayer* layer) {
    if (!layer || !layer->m_objectLayer || m_probeLayer || m_platformer) return;
    dropProbe();
    m_probeLayer = CCLayer::create();
    if (!m_probeLayer) return;
    m_probeLayer->retain();
    m_probeLayer->setVisible(false);
    m_probeLayer->setID("frame-windows-realtime-scratch"_spr);
    layer->m_objectLayer->addChild(m_probeLayer, -1000000);

    m_probeG1 = GJGroundLayer::create(1, 0);
    m_probeG2 = GJGroundLayer::create(1, 0);
    if (m_probeG1) {
        m_probeG1->setVisible(false);
        m_probeLayer->addChild(m_probeG1);
    }
    if (m_probeG2) {
        m_probeG2->setVisible(false);
        m_probeLayer->addChild(m_probeG2);
    }

    m_probeP1 = newProbe(layer);
    m_probeP2 = newProbe(layer);

    m_lastHistFrame = {-1, -1};
    if (layer->m_player1) saveHist(layer, layer->m_player1);
    if (layer->m_player2) saveHist(layer, layer->m_player2);

}

void Controller::saveHist(PlayLayer* layer, PlayerObject* player) {
    if (!layer || layer != m_level || !player || m_probing ||
        m_platformer || m_phase != Phase::Recording) return;
    int index = -1;
    if (player == layer->m_player1) index = 0;
    else if (player == layer->m_player2) index = 1;
    else return;

    if (!m_probeLayer) return;

    const auto frame = rawFrame(layer);
    if (m_lastHistFrame[index] == frame) return;
    auto& slot = m_history[index][static_cast<std::size_t>(frame % kHistSize)];
    if (!slot.state) {
        slot.state = PlayerCheckpoint::create();
        if (slot.state) slot.state->retain();
    }
    if (!slot.state) return;
    player->saveToCheckpoint(slot.state);
    slot.frame = frame;
    slot.totalTime = player->m_totalTime;
    slot.valid = true;
    for (int button = static_cast<int>(PlayerButton::Jump);
         button <= static_cast<int>(PlayerButton::Right); ++button) {
        slot.held[button] = player->m_holdingButtons[button];
    }

    for (auto* oldRing : slot.touchingRings) {
        if (oldRing) oldRing->release();
    }
    slot.touchingRings.clear();
    if (player->m_touchingRings) {
        const auto count = player->m_touchingRings->count();
        slot.touchingRings.reserve(count);
        for (unsigned int i = 0; i < count; ++i) {
            if (auto* ring = typeinfo_cast<RingObject*>(player->m_touchingRings->objectAtIndex(i))) {
                ring->retain();
                slot.touchingRings.push_back(ring);
            }
        }
    }
    slot.touchedRings = player->m_touchedRings;
    slot.ringRelatedSet = player->m_usedRings;
    slot.touchedRing = player->m_touchedRing;
    slot.touchedCustomRing = player->m_touchedCustomRing;
    slot.stateRingJump = player->m_stateRingJump;
    slot.stateRingJump2 = player->m_stateRingJump2;
    slot.ringJumpRelated = player->m_ringJumpRelated;

    m_lastHistFrame[index] = frame;
}

History const* Controller::findHist(bool player1, std::int64_t desiredFrame) const {
    if (desiredFrame < 0) desiredFrame = 0;
    const int index = player1 ? 0 : 1;
    const auto maxBack = std::min<std::int64_t>(desiredFrame, static_cast<std::int64_t>(kHistSize - 1));
    for (std::int64_t back = 0; back <= maxBack; ++back) {
        const auto frame = desiredFrame - back;
        auto const& slot = m_history[index][static_cast<std::size_t>(frame % kHistSize)];
        if (slot.valid && slot.frame == frame && slot.state) return &slot;
    }
    return nullptr;
}

bool Controller::probeReady(PlayerObject* player) const {
    if (!player || isFlight(player)) return false;
    const bool grounded =
        player->m_stateOnGround != 0 ||
        player->m_isOnGround2 ||
        player->m_isOnGround3 ||
        player->m_isOnGround4 ||
        player->m_lastGroundObject != nullptr;
    return grounded && std::abs(player->getYVelocity()) < 0.05;
}

void Controller::probeInput(PlayerObject* probe, InputEvent const& event, bool pressEvent) {
    if (!probe) return;
    if (pressEvent) m_probeDown = true;
    m_replayingInput = true;
    const auto button = event.button;
    if (event.down) probe->pushButton(button);
    else probe->releaseButton(button);
    m_replayingInput = false;
    if (pressEvent && !m_probeJumped &&
        (isFlight(probe) || isUfo(probe))) {
        m_probeJumped = true;
        m_probeJumpAt = m_probeAt;
        m_probeRingJump = false;
    }
}

PathState Controller::runPath(
    PlayLayer* layer,
    ClickJob const& job,
    ScanAxis axis,
    int offset,
    bool removeTarget,
    std::int64_t stopAt,
    bool isBaseline
) {
    PathState result;
    if (!layer || !m_probeLayer) return result;
    auto* probe = job.player1 ? m_probeP1 : m_probeP2;
    if (!probe) return result;

    const bool bufferedRing = ringBuffered(job);
    const bool cubePress = axis == ScanAxis::Press &&
        job.try_holding && job.holdReady &&
        job.heldFrames >= 1;

    const auto pressAt = pressFrameOf(job);
    const auto releaseAt = releaseFrameOf(job);
    const double fracShift = m_fracShift;
    std::int64_t targetPress = pressAt;
    std::int64_t targetRelease = releaseAt;
    double pressTime = static_cast<double>(pressAt);
    double releaseTime = static_cast<double>(releaseAt);
    if (!removeTarget) {
        if (axis == ScanAxis::Release) {
            if (releaseAt < pressAt) return result;
            targetRelease = releaseAt + offset;
            if (targetRelease < targetPress) return result;
            releaseTime = static_cast<double>(releaseAt) + static_cast<double>(offset) + fracShift;
        } else {
            targetPress = std::max<std::int64_t>(0, pressAt + offset);
            pressTime = std::max(0.0, static_cast<double>(pressAt) + static_cast<double>(offset) + fracShift);
            if (cubePress) {
                targetRelease = targetPress + job.heldFrames;
                releaseTime = pressTime + static_cast<double>(job.heldFrames);
            } else if (!job.keepHold || releaseAt < pressAt) {
                targetRelease = -1;
            } else if (job.releaseFixed) {
                // Tap modes (cube/ball/UFO/spider/swing): move the press alone
                // with the release fixed, matching NaN/Jade counting; if the
                // press reaches/passes its release, move the release along.
                targetRelease = releaseAt;
                if (targetRelease <= targetPress) {
                    targetRelease = targetPress + std::max<std::int64_t>(1, releaseAt - pressAt);
                }
                releaseTime = static_cast<double>(targetRelease);
            } else {
                const auto holdFrames = releaseAt - pressAt;
                targetRelease = targetPress + holdFrames;
                releaseTime = pressTime + static_cast<double>(holdFrames);
            }
        }
    }

    result.targetPressAt = removeTarget ? -1 : targetPress;
    result.targetReleaseAt = removeTarget ? -1 : targetRelease;

    std::int64_t earliest = pressAt;
    if (axis == ScanAxis::Release && !removeTarget && releaseAt >= pressAt) {
        earliest = std::min(releaseAt, targetRelease);
    } else if (!removeTarget) {
        earliest = std::min(earliest, targetPress);
    }
    const auto desiredSource = std::max<std::int64_t>(0, earliest - 1);
    auto const* source = findHist(job.player1,
        m_sourceOverride >= 0 ? m_sourceOverride : desiredSource);
    if (!source || !source->state) return result;

    const bool oldDebugDraw = layer->m_isDebugDrawEnabled;
    const bool oldHitboxOff = layer->m_disablePlayerHitbox;
    const bool oldHitboxes = layer->m_hitboxesOnDeath;
    const bool oldDead = layer->m_playerDied;
    auto* oldDebugNode = layer->m_debugDrawNode;
    const bool oldDebugVisible =
        oldDebugNode ? oldDebugNode->isVisible() : false;

    auto* const liveGround1 = layer->m_groundLayer;
    auto* const liveGround2 = layer->m_groundLayer2;
    m_ground1 = liveGround1;
    m_ground2 = liveGround2;
    const auto savedGround1 = GroundState::capture(liveGround1);
    const auto savedGround2 = GroundState::capture(liveGround2);

    const auto oldState = StateBackup::capture(layer->m_gameState);
    const bool oldHideGround = layer->m_hideGround;

    auto* const objectLayer = layer->m_objectLayer;
    const auto savedLayerPos = objectLayer
        ? objectLayer->getPosition() : cocos2d::CCPoint{0.f, 0.f};
    const float oldScaleX = objectLayer ? objectLayer->getScaleX() : 1.f;
    const float oldScaleY = objectLayer ? objectLayer->getScaleY() : 1.f;
    const float oldAngle = objectLayer ? objectLayer->getRotation() : 0.f;
    const bool oldVisible = objectLayer ? objectLayer->isVisible() : true;

    m_probing = true;

    if (m_probeG1) layer->m_groundLayer = m_probeG1;
    if (m_probeG2) layer->m_groundLayer2 = m_probeG2;
    clearProbeHit();
    m_probeDead = false;
    m_probeDone = false;
    m_probeHit = nullptr;
    m_probeDeath = -1;
    m_probePlayer = probe;
    m_probeDown = false;
    m_probeJumped = false;
    m_probeJumpAt = -1;
    m_probeRingJump = false;
    m_ring = nullptr;
    m_portals.clear();

    probe->loadFromCheckpoint(source->state);
    syncMode(probe, source->state);
    probe->m_totalTime = source->totalTime;
    for (int button = static_cast<int>(PlayerButton::Jump);
         button <= static_cast<int>(PlayerButton::Right); ++button) {
        probe->m_holdingButtons[button] = source->held[button];
    }

    const bool alreadyActive = axis == ScanAxis::Release &&
        job.activated && job.activationFrame >= 0 &&
        source->frame >= job.activationFrame;
    if (bufferedRing && !alreadyActive) {
        probe->m_holdingButtons[static_cast<int>(PlayerButton::Jump)] = false;
        probe->m_jumpBuffered = false;
        probe->m_wasJumpBuffered = false;
    }

    const bool holdWave = axis == ScanAxis::Release &&
        !removeTarget && targetRelease >= 0 && probe->m_isDart;
    if (holdWave) {
        m_replayingInput = true;
        probe->m_holdingButtons[static_cast<int>(PlayerButton::Jump)] = false;
        probe->pushButton(PlayerButton::Jump);
        m_replayingInput = false;
        probe->m_holdingButtons[static_cast<int>(PlayerButton::Jump)] = true;
    }
    probe->m_isDead = false;
    probe->setVisible(false);
    probe->setOpacity(0);

    probe->resetTouchedRings(false);
    if (probe->m_touchingRings) {
        probe->m_touchingRings->removeAllObjects();
        for (auto* ring : source->touchingRings) {
            if (ring) probe->m_touchingRings->addObject(ring);
        }
    }
    probe->m_touchedRings = source->touchedRings;
    probe->m_usedRings = source->ringRelatedSet;
    probe->m_touchedRing = source->touchedRing;
    probe->m_touchedCustomRing = source->touchedCustomRing;
    probe->m_stateRingJump = source->stateRingJump;
    probe->m_stateRingJump2 = source->stateRingJump2;
    probe->m_ringJumpRelated = source->ringJumpRelated;

    probe->resetCollisionLog(false);
    result.started = true;

    if (axis == ScanAxis::Release && source->frame >= job.pressFrame) {
        m_probeDown = true;
    }
    if (alreadyActive) {
        m_probeDown = true;
        m_probeJumped = true;
        m_probeJumpAt = job.activationFrame;
        m_probeRingJump = job.fromRing;
        m_ring = job.activationRing;
        result.activationFrame = job.activationFrame;
        result.activationPos = job.activationPos;
    }

    m_probeEvents.clear();
    if (m_probeEvents.capacity() < m_events.size()) m_probeEvents.reserve(m_events.size());
    auto& playback = m_probeEvents;

    auto cutoffOrder = job.pressOrder;
    if (!cubePress && (axis == ScanAxis::Release || job.keepHold) &&
        job.releaseOrder != kNoOrder) {
        cutoffOrder = job.releaseOrder;
    }
    for (auto event : m_events) {
        if (event.order > cutoffOrder) continue;
        if (event.player2 == job.player1) continue; 
        const bool isPress = event.order == job.pressOrder;
        const bool isRelease =
            job.releaseOrder != kNoOrder &&
            event.order == job.releaseOrder;
        const bool moveRelease = isRelease && !isPress;
        if (isPress && removeTarget) continue;
        if (moveRelease && (removeTarget || cubePress ||
            (axis == ScanAxis::Press && !job.keepHold))) continue;
        if (isPress) { event.frame = targetPress; event.exactTime = pressTime; }
        if (moveRelease) { event.frame = targetRelease; event.exactTime = releaseTime; }
        if (event.exactTime == 0.0) event.exactTime = static_cast<double>(event.frame);
        if (event.exactTime > static_cast<double>(source->frame)) playback.push_back(event);
    }
    if (cubePress && !removeTarget && targetRelease >= 0) {
        InputEvent fakeRelease;
        fakeRelease.frame = targetRelease;
        fakeRelease.exactTime = releaseTime;
        fakeRelease.button = static_cast<PlayerButton>(job.button);
        fakeRelease.down = false;
        fakeRelease.player2 = !job.player1;
        fakeRelease.order = job.pressOrder + 1;
        if (fakeRelease.exactTime > static_cast<double>(source->frame)) playback.push_back(fakeRelease);
    }
    std::stable_sort(playback.begin(), playback.end(), [](InputEvent const& a, InputEvent const& b) {
        if (a.exactTime != b.exactTime) return a.exactTime < b.exactTime;
        return a.order < b.order;
    });

    std::size_t playbackIndex = 0;
    std::int64_t now = source->frame;
    const auto groundEnd = cubePress
        ? kCubeLimit
        : kGroundMax;
    auto jumpDeadline =
        std::max(targetPress, targetRelease >= 0 ? targetRelease : targetPress) + groundEnd;
    if (m_scanNextInputFrame > 0) {
        jumpDeadline = std::max(jumpDeadline, m_scanNextInputFrame + 30);
    }
    std::int64_t hardStop = stopAt >= 0 ? stopAt : jumpDeadline;
    std::int64_t minEnd = -1;
    int settledFrames = 0;
    bool flying = false;
    if (alreadyActive) {
        flying = isFlight(probe);
        const auto effectStart = std::max<std::int64_t>(
            targetRelease >= 0 ? targetRelease : targetPress,
            result.activationFrame
        );
        minEnd = effectStart + kReleaseDelay;
        if (stopAt < 0) {
            hardStop = effectStart + (
                flying ? kFlightMax : groundEnd
            );
        }
    }
    if (m_scanNextInputFrame > 0) {
        hardStop = std::max(hardStop, m_scanNextInputFrame + 30);
    }
    const auto safetyStop = std::max<std::int64_t>(
        std::max(hardStop, stopAt),
        source->frame + (cubePress ? kHoldLimit : kProbeLimit) + kPadding
    );
    constexpr float playerStep = 60.f / static_cast<float>(kPhysicsHz);
    constexpr float timeStep = 1.f / static_cast<float>(kPhysicsHz);
    // Mirrors Input Timing / CBF's PlayerObject::update step splitting:
    // each substep advances the player by its exact fractional delta, then
    // runs collision/rotation/action updates for that substep with the CBF
    // collision-delta rule (0dt for split non-slope, full step for slopes).
    auto probeSubStep = [&](double fraction) {
        if (fraction <= 0.0) return;
        const float pf = static_cast<float>(fraction);
        const float pStep = playerStep * pf;
        const float tStep = timeStep * pf;
        const bool partial = pf < 0.999999f;
        probe->m_totalTime += tStep;
        probe->updateInternalActions(tStep);
        probe->update(pStep);
        clearProbeHit();
        if (!m_probeDead) {
            float collisionDt = pStep;
            bool ignoreDamage = false;
            if (partial) {
                collisionDt = (probe->m_isOnSlope && !probe->m_isDart) ? pStep : 0.f;
                ignoreDamage = true;
            }
            layer->checkCollisions(probe, collisionDt, ignoreDamage);
        }
        clearProbeHit();
        probe->m_isDead = false;
        if (!m_probeDead) {
            probe->updateRotation(tStep);
            if (partial) probe->resetCollisionLog(false);
            probe->updateSpecial(tStep);
        }
        probe->m_isDead = false;
    };

    while (!m_probeDead && !m_probeDone && now < safetyStop) {
        ++now;
        m_probeAt = now;

        if (holdWave && now < targetRelease) {
            probe->m_holdingButtons[static_cast<int>(PlayerButton::Jump)] = true;
        }

        double consumed = 0.0;
        while (consumed < 1.0 - 1e-9 && !m_probeDead) {
            double nextAt = 1.0;
            if (playbackIndex < playback.size()) {
                const double et = playback[playbackIndex].exactTime - static_cast<double>(now);
                if (et <= consumed + 1e-9) nextAt = consumed;
                else if (et < 1.0 - 1e-9) nextAt = et;
            }
            bool releaseThisTick = false;
            for (std::size_t pi = playbackIndex; pi < playback.size(); ++pi) {
                if (playback[pi].exactTime >= static_cast<double>(now) + 1.0 - 1e-9) break;
                if (!playback[pi].down) { releaseThisTick = true; break; }
            }
            const bool canSplit =
                probe->m_isOnGround ||
                probe->m_isDashing ||
                probe->m_isDart || probe->m_isBird || probe->m_isShip || probe->m_isSwing ||
                (probe->m_touchingRings && probe->m_touchingRings->count() > 0) ||
                (probe->m_isRobot && releaseThisTick);
            if (!canSplit && nextAt < 1.0 - 1e-9) {
                nextAt = 1.0;
            }
            if (nextAt > consumed + 1e-9) {
                probeSubStep(std::max(1e-5, nextAt - consumed));
                consumed = nextAt;
            }
            while (playbackIndex < playback.size() &&
                   playback[playbackIndex].exactTime < static_cast<double>(now) + 1.0 - 1e-9 &&
                   playback[playbackIndex].exactTime <= static_cast<double>(now) + consumed + 1e-9) {
                auto const& event = playback[playbackIndex];
                probeInput(probe, event, event.order == job.pressOrder);
                ++playbackIndex;
            }
            if (m_probeDead) break;
            if (consumed < 1.0 - 1e-9 && nextAt >= 1.0 - 1e-9) {
                probeSubStep(1.0 - consumed);
                consumed = 1.0;
            }
        }
        if (m_probeDead) break;

        if (m_probeJumped && result.activationFrame < 0) {
            result.activationFrame = m_probeJumpAt >= 0
                ? m_probeJumpAt
                : now;
            result.activationPos = probe->getPosition();
            flying = isFlight(probe);
            const auto effectStart = std::max<std::int64_t>(
                targetRelease >= 0 ? targetRelease : targetPress,
                result.activationFrame
            );
            minEnd = effectStart + kReleaseDelay;
            if (stopAt < 0) {
                hardStop = effectStart + (
                    flying ? kFlightMax : groundEnd
                );
            }
            if (m_scanNextInputFrame > 0) {
                hardStop = std::max(hardStop, m_scanNextInputFrame + 30);
            }
        }

        if (m_probeJumped && stopAt < 0) {
            const bool nowFlying =
                isFlight(probe);
            if (nowFlying != flying) {
                flying = nowFlying;
                hardStop = now + (
                    flying ? kFlightMax : groundEnd
                );
                if (m_scanNextInputFrame > 0) {
                    hardStop = std::max(hardStop, m_scanNextInputFrame + 30);
                }
                settledFrames = 0;
            }
        }

        if (stopAt >= 0) {
            if (now >= stopAt) break;
            continue;
        }

        if (!m_probeJumped) {
            if (now >= jumpDeadline) break;
            continue;
        }
        if (minEnd >= 0 && now < minEnd) continue;
        if (flying) {
            if (now >= hardStop) break;
            continue;
        }
        if (m_scanNextInputFrame > 0 && now < m_scanNextInputFrame) {
            settledFrames = 0;
        } else if (probeReady(probe)) {
            ++settledFrames;
            if (settledFrames >= kGroundSteps) break;
        } else {
            settledFrames = 0;
        }
        if (now >= hardStop) break;
    }

    result.activated = m_probeJumped;
    result.fromRing = m_probeRingJump;
    result.activationRing = m_ring;
    result.died = m_probeDead;
    result.deathFrame = m_probeDeath;
    result.deathObject = m_probeHit;
    result.resolveFrame = result.died ? result.deathFrame : now;
    result.finalPosition = probe->getPosition();
    result.survivedHorizon = !result.died && result.activated &&
        (m_probeDone || stopAt < 0 || now >= stopAt);

    layer->m_groundLayer = liveGround1;
    layer->m_groundLayer2 = liveGround2;
    savedGround1.restore();
    savedGround2.restore();

    oldState.restore(layer->m_gameState);
    layer->m_hideGround = oldHideGround;
    if (objectLayer) {
        objectLayer->setPosition(savedLayerPos);
        objectLayer->setScaleX(oldScaleX);
        objectLayer->setScaleY(oldScaleY);
        objectLayer->setRotation(oldAngle);
        objectLayer->setVisible(oldVisible);
    }
    m_ground1 = nullptr;
    m_ground2 = nullptr;

    layer->m_isDebugDrawEnabled = oldDebugDraw;
    layer->m_disablePlayerHitbox = oldHitboxOff;
    layer->m_hitboxesOnDeath = oldHitboxes;
    layer->m_playerDied = oldDead;
    if (oldDebugNode && layer->m_debugDrawNode == oldDebugNode) {
        oldDebugNode->setVisible(oldDebugVisible);
    }

    m_probing = false;
    m_probePlayer = nullptr;
    m_probeDown = false;
    m_portals.clear();
    probe->m_isDead = false;
    probe->setVisible(false);
    return result;
}

bool Controller::sameJump(
    ClickJob const& job,
    PathState const& result
) const {
    if (!result.started || !result.activated || result.activationFrame < 0) return false;
    if (!job.fromRing) return true;
    if (!result.fromRing) return false;

    if (result.targetPressAt >= 0 && result.activationFrame != result.targetPressAt) {
        return false;
    }
    if (job.activationRing && result.activationRing && job.activationRing != result.activationRing) {
        return false;
    }
    return true;
}

float Controller::releasePct(
    ClickJob const& job,
    PathState const& result
) const {
    const auto origin = job.activated ? job.activationPos : job.pressPos;
    return std::abs(result.finalPosition.x - origin.x);
}

bool Controller::pickCubeHold(PlayLayer* layer, ClickJob& job) {
    if (!job.try_holding) return false;
    if (job.holdReady) return job.holdSafe;
    job.holdReady = true; 
    job.holdSafe = false;
    job.needsRelease = false;
    if (!layer || !job.activated) return false;

    float bestProgress = -1.f;
    int bestDelay = 1;
    bool bestSafe = false;
    bool gotUsable = false;
    bool seen[kMaxLimit + 1] = {};
    int coarseBest = 1;

    for (int i = 0; i < kHoldCount + 2 * kHoldRefine + 1; ++i) {
        if (i == kHoldCount) {
            if (!gotUsable) break;
            coarseBest = bestDelay;
        }
        const int delay = i < kHoldCount
            ? kHoldSteps[i]
            : coarseBest + i - kHoldCount - kHoldRefine;
        if (delay < 1 || delay > static_cast<int>(kMaxLimit) || seen[delay]) continue;
        seen[delay] = true;

        ClickJob trial = job;
        trial.heldFrames = delay;
        trial.holdReady = true;
        trial.holdSafe = false;
        const PathState result = runPath(layer, trial, ScanAxis::Press, 0, false, -1, false);
        if (!sameJump(trial, result)) continue;

        const bool safe = !result.died;
        const float progress = releasePct(trial, result);
        bool better = !gotUsable || (safe && !bestSafe);
        if (gotUsable && safe == bestSafe) {
            better = progress > bestProgress + kReleaseTol ||
                (std::abs(progress - bestProgress) <= kReleaseTol && delay < bestDelay);
        }
        if (!better) continue;
        bestDelay = delay;
        bestProgress = progress;
        bestSafe = safe;
        gotUsable = true;
    }

    job.heldFrames = bestDelay;
    job.holdSafe = gotUsable && bestSafe;
    job.needsRelease = !job.holdSafe;
    return job.holdSafe;
}

bool Controller::pathValid(
    ClickJob const& job,
    PathState const& baseline,
    PathState const& candidate,
    ScanAxis axis
) const {
    if (!sameJump(job, candidate)) return false;

    if (job.fromRing && baseline.targetPressAt >= 0 && candidate.targetPressAt >= 0) {
        if (!candidate.fromRing) return false;
        const auto baselineDelay = std::max<std::int64_t>(
            0, baseline.activationFrame - baseline.targetPressAt
        );
        const auto holdDelay = std::max<std::int64_t>(
            0, candidate.activationFrame - candidate.targetPressAt
        );
        if (holdDelay > baselineDelay) {
            return false;
        }
    }

    std::int64_t frameShift = 0;
    std::int64_t baseFrame = pressFrameOf(job);
    if (axis == ScanAxis::Release &&
        baseline.targetReleaseAt >= 0 && candidate.targetReleaseAt >= 0) {
        frameShift = candidate.targetReleaseAt - baseline.targetReleaseAt;
        baseFrame = baseline.targetReleaseAt;
    }
    const auto sameEnd = baseline.resolveFrame + frameShift;
    const auto sameDeath = baseline.died
        ? baseline.deathFrame + frameShift
        : baseline.deathFrame;

    if (!candidate.died) {
        if (m_scanNextInputFrame > 0 && candidate.resolveFrame < m_scanNextInputFrame) {
            return false;
        }
        return candidate.survivedHorizon || candidate.resolveFrame >= sameEnd;
    }
    if (!baseline.died) return false;
    if (candidate.deathFrame >= sameDeath) return true;
    const bool sameObject = candidate.deathObject && baseline.deathObject &&
        candidate.deathObject == baseline.deathObject;

    const bool deathMatches = sameObject ||
        (axis == ScanAxis::Release && job.ignoreHit);
    if (!deathMatches || sameDeath <= baseFrame + frameShift) return false;
    const auto compareFrames = std::max<std::int64_t>(
        1, baseline.resolveFrame - baseFrame
    );
    const auto earlyBy = sameDeath - candidate.deathFrame;
    return earlyBy < compareFrames * kDeathTol;
}

bool Controller::checkRange(
    PlayLayer* layer,
    ClickJob const& job,
    PathState const& baseline,
    ScanAxis axis,
    bool earlier,
    int depth,
    std::uint64_t& checks
) {
    ++checks;
    const int offset = earlier ? -depth : depth;
    std::int64_t stop = baseline.resolveFrame;
    if (axis == ScanAxis::Release && baseline.targetReleaseAt >= 0) {
        stop += offset;
    }
    if (m_scanNextInputFrame > 0) stop = std::max(stop, m_scanNextInputFrame);
    PathState result = runPath(layer, job, axis, offset, false, stop, false);
    return pathValid(job, baseline, result, axis);
}

int Controller::scanDepth(
    PlayLayer* layer,
    ClickJob const& job,
    PathState const& baseline,
    ScanAxis axis,
    bool earlier,
    int maxDepth,
    std::uint64_t& checks
) {
    if (maxDepth <= 0) return 0;
    if (earlier) {
        const auto legal = axis == ScanAxis::Release
            ? releaseFrameOf(job) - pressFrameOf(job)
            : pressFrameOf(job);
        if (legal <= 0) return 0;
        if (legal < maxDepth) maxDepth = static_cast<int>(legal);
    }
    int lo = 0;
    int probe = 1;
    while (probe <= maxDepth) {
        if (checkRange(layer, job, baseline, axis, earlier, probe, checks)) {
            lo = probe;
            if (probe == maxDepth) return maxDepth;
            probe = std::max(probe + 1, probe > maxDepth / 2 ? maxDepth : probe * 2);
            continue;
        }

        int hi = probe;
        while (hi - lo > 1) {
            const int mid = lo + (hi - lo) / 2;
            if (checkRange(layer, job, baseline, axis, earlier, mid, checks)) lo = mid;
            else hi = mid;
        }
        return lo;
    }
    return lo;
}

void Controller::scanRoute(
    PlayLayer* layer,
    ClickJob const& job,
    PathState const& baseline,
    ScanAxis axis,
    double& windowFrames,
    std::uint64_t& checks,
    bool& hitLimit,
    double* earlierOut,
    double* laterOut,
    bool* disconnectedOut,
    double* gapOut,
    double* seg1StartOut,
    double* seg1EndOut,
    double* seg2StartOut,
    double* seg2EndOut
) {
    windowFrames = 0.0;
    checks = 1;
    hitLimit = false;
    if (earlierOut) *earlierOut = 0.0;
    if (laterOut) *laterOut = 0.0;
    int maxWindow = windowMax();
    try {
        int frameCap = static_cast<int>(Mod::get()->getSettingValue<int64_t>("nan-frame-cap"));
        if (frameCap > 1) maxWindow = std::min(maxWindow, std::clamp(frameCap, 2, 60));
    } catch (...) {}
    m_fracShift = 0.0;

    const bool usedCbf = cbfPrecision();
    const std::string acc = accuracyMode();
    const bool swiftChecker = [] { try { return Mod::get()->getSettingValue<bool>("nan-swift-checker"); } catch (...) { return true; } }();
    const bool fastMode = acc == "Fast";
    const bool accurateMode = acc == "Accurate";
    int repeats = accurateMode ? 3 : (fastMode ? 1 : 2);
    int maxRetries = accurateMode ? 2 : (fastMode ? 0 : 1);
    if (swiftChecker && !accurateMode) { repeats = 1; maxRetries = 0; }
    m_checkRepeats = repeats;

    auto checkAt = [&](bool earlier, int depth, double frac) -> bool {
        if (depth < 0) return false;
        m_fracShift = frac;
        const bool ok = checkRange(layer, job, baseline, axis, earlier, depth, checks);
        m_fracShift = 0.0;
        return ok;
    };

    // Majority/repeat validation for a single boundary probe. Fast uses one
    // shot; Normal re-checks once; Accurate requires best-of-three agreement.
    auto stableCheck = [&](bool earlier, int depth, double frac = 0.0) -> bool {
        ++m_edgeRechecks;
        const bool first = checkAt(earlier, depth, frac);
        if (repeats <= 1) return first;
        int yes = first ? 1 : 0;
        int no = first ? 0 : 1;
        for (int r = 1; r < repeats; ++r) {
            const bool value = checkAt(earlier, depth, frac);
            if (value != first) ++m_validationRetries;
            if (value) ++yes; else ++no;
        }
        return yes >= no;
    };

    auto scanEdge = [&](bool earlier, int maxDepth) -> int {
        if (maxDepth <= 0) return 0;
        int edge = scanDepth(layer, job, baseline, axis, earlier, maxDepth, checks);
        if (fastMode) return edge;
        for (int attempt = 0; attempt <= maxRetries; ++attempt) {
            bool consistent = true;
            if (edge > 0 && !stableCheck(earlier, edge)) {
                consistent = false;
            }
            if (edge < maxDepth && stableCheck(earlier, edge + 1)) {
                // Passing past the reported edge = sawtooth/gap in boundary.
                ++m_gapDetections;
                consistent = false;
            }
            if (accurateMode && edge > 1 && !stableCheck(earlier, edge - 1)) {
                ++m_gapDetections;
                consistent = false;
            }
            if (accurateMode && edge < maxDepth && edge + 1 < maxDepth &&
                !stableCheck(earlier, edge + 2)) {
                // Recovery/clearance: beyond the edge must stay closed.
                ++m_clearanceChecks;
            }
            if (consistent) break;
            if (attempt == maxRetries) break;
            ++m_validationRetries;
            edge = scanDepth(layer, job, baseline, axis, earlier, maxDepth, checks);
        }
        return edge;
    };

    int earlyPass = scanEdge(true, maxWindow);
    int passed = 1 + earlyPass;
    if ((usedCbf ? earlyPass : passed) > maxWindow) {
        hitLimit = true;
        return;
    }
    const int lateNeed = maxWindow - passed + 1;
    int latePass = scanEdge(false, lateNeed);
    passed += latePass;
    if ((usedCbf ? (earlyPass + latePass) : passed) > maxWindow) {
        hitLimit = true;
        return;
    }

    double earlyExtra = 0.0;
    double lateExtra = 0.0;
    if (usedCbf) {
        int cbfSteps = 100;
        try { cbfSteps = Mod::get()->getSettingValue<int64_t>("cbf-steps"); } catch (...) {}
        if (cbfSteps < 10) cbfSteps = 10;
        if (cbfSteps > 1000) cbfSteps = 1000;
        int fracIters = 0;
        int res = 1;
        while (res < cbfSteps && fracIters < 12) { res <<= 1; ++fracIters; }
        if (fastMode) fracIters = std::max(2, fracIters - 2);
        else if (accurateMode) fracIters = std::min(12, fracIters + 2);
        auto fracPass = [&](bool earlier, int depth) -> double {
            // Antic-style CBF polling: binary-search to ~1/cbfSteps of a frame
            // (default 100 steps/tick at 240 TPS = 24000 Hz).
            double lo = 0.0, hi = 1.0;
            for (int iter = 0; iter < fracIters; ++iter) {
                const double mid = (lo + hi) * 0.5;
                if (checkAt(earlier, depth, earlier ? -mid : mid)) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            m_fracShift = 0.0;
            return lo;
        };
        if (earlyPass < maxWindow) earlyExtra = fracPass(true, earlyPass);
        const double usedForLate = usedCbf
            ? static_cast<double>(earlyPass + latePass) + earlyExtra
            : static_cast<double>(passed);
        if (latePass < lateNeed && usedForLate < static_cast<double>(maxWindow)) {
            lateExtra = fracPass(false, latePass);
        }
        if (!fastMode) {
            // Edge re-check + fractional clearance around the CBF boundary.
            const double eps = 1.0 / static_cast<double>(std::max(64, 1 << std::min(fracIters, 12)));
            if (earlyPass < maxWindow && (earlyExtra > 0.0 || accurateMode)) {
                ++m_clearanceChecks;
                const bool inside = earlyExtra <= eps
                    ? true
                    : stableCheck(true, earlyPass, -std::max(0.0, earlyExtra - eps));
                const bool outside = earlyExtra >= 1.0 - eps
                    ? true
                    : !stableCheck(true, earlyPass, -(earlyExtra + eps));
                if (!inside || !outside) ++m_gapDetections;
            }
            if (latePass < lateNeed && (lateExtra > 0.0 || accurateMode)) {
                ++m_clearanceChecks;
                const bool inside = lateExtra <= eps
                    ? true
                    : stableCheck(false, latePass, std::max(0.0, lateExtra - eps));
                const bool outside = lateExtra >= 1.0 - eps
                    ? true
                    : !stableCheck(false, latePass, lateExtra + eps);
                if (!inside || !outside) ++m_gapDetections;
            }
            if (accurateMode) {
                ++m_clearanceChecks;
                if (!stableCheck(true, 0, 0.0)) ++m_validationRetries;
            }
        }
    }
    if (disconnectedOut) {
        *disconnectedOut = false;
        if (gapOut) *gapOut = 0.0;
        if (seg1StartOut) *seg1StartOut = 0.0;
        if (seg1EndOut) *seg1EndOut = 0.0;
        if (seg2StartOut) *seg2StartOut = 0.0;
        if (seg2EndOut) *seg2EndOut = 0.0;
        if (!fastMode && (earlyPass + latePass) >= 2) {
            const int lo = -static_cast<int>(earlyPass) - 1;
            const int hi = static_cast<int>(latePass) + 1;
            std::vector<std::pair<int, int>> runs;
            bool inRun = false;
            int runStart = 0, runEnd = 0;
            for (int off = lo; off <= hi; ++off) {
                bool ok = false;
                if (off == 0) ok = true;
                else if (off < 0) ok = checkAt(true, -off, 0.0);
                else ok = checkAt(false, off, 0.0);
                if (ok) {
                    if (!inRun) { inRun = true; runStart = off; }
                    runEnd = off;
                } else if (inRun) {
                    inRun = false;
                    runs.push_back({runStart, runEnd});
                }
            }
            if (inRun) runs.push_back({runStart, runEnd});
            std::vector<std::pair<int, int>> substantial;
            for (auto const& r : runs) if (r.second - r.first + 1 >= 1) substantial.push_back(r);
            if (substantial.size() >= 2) {
                int best1 = 0, best2 = 1;
                int w1 = substantial[0].second - substantial[0].first + 1;
                int w2 = substantial[1].second - substantial[1].first + 1;
                if (w2 > w1) { std::swap(best1, best2); std::swap(w1, w2); }
                for (int i = 2; i < static_cast<int>(substantial.size()); ++i) {
                    int w = substantial[i].second - substantial[i].first + 1;
                    if (w > w1) { best2 = best1; w2 = w1; best1 = i; w1 = w; }
                    else if (w > w2) { best2 = i; w2 = w; }
                }
                if (substantial[best2].first < substantial[best1].first) std::swap(best1, best2);
                *disconnectedOut = true;
                double s1 = substantial[best1].first;
                double e1 = substantial[best1].second + 1.0;
                double s2 = substantial[best2].first;
                double e2 = substantial[best2].second + 1.0;
                if (gapOut) *gapOut = std::max(0.0, s2 - e1);
                if (seg1StartOut) *seg1StartOut = s1;
                if (seg1EndOut) *seg1EndOut = e1;
                if (seg2StartOut) *seg2StartOut = s2;
                if (seg2EndOut) *seg2EndOut = e2;
            }
        }
    }
    if (earlierOut) *earlierOut = static_cast<double>(earlyPass) + earlyExtra;
    if (laterOut) *laterOut = static_cast<double>(latePass) + lateExtra;
    if (usedCbf) {
        // CBF window is the continuous valid interval width: earlier distance
        // + later distance (no extra baseline frame; 1 frame > 0.5+0.5 = 1.0).
        windowFrames = (static_cast<double>(earlyPass) + earlyExtra) +
                       (static_cast<double>(latePass) + lateExtra);
    } else {
        windowFrames = static_cast<double>(1 + earlyPass + latePass);
    }
    if (windowFrames > static_cast<double>(maxWindow)) {
        hitLimit = true;
    }
}

bool Controller::scanClick(PlayLayer* layer, ClickJob& job) {
    if (!layer || layer != m_level || m_platformer || m_resetting ||
        !job.canScan || !job.activated) {
        return false;
    }
    if (!job.player1) {
        bool twoPlayer = false;
        try { twoPlayer = Mod::get()->getSettingValue<bool>("nan-two-player-mode"); } catch (...) {}
        if (!twoPlayer) { job.pressDone = true; job.releaseDone = true; return false; }
    }
    if (m_dynamicLevel) {
        if (!m_dynamicWarned) {
            m_dynamicWarned = true;
            Notification::create("Dynamic triggers detected: using real-engine checkpointed replay fallback", NotificationIcon::Info, 2.5f)->show();
        }
        if (m_scanNextInputFrame < 0 && MacroPlayback::activeAttempt()) {
            auto macroInputs = MacroPlayback::inputsSnapshot();
            int frameOffset = 0;
            try { frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
            const std::int64_t after = std::max(pressFrameOf(job), releaseFrameOf(job) >= 0 ? releaseFrameOf(job) : pressFrameOf(job));
            for (auto const& in : macroInputs) {
                if (in.player2 == job.player1) continue;
                int f = std::max(0, in.frame + std::clamp(frameOffset, -1, 1) - 1);
                if (f > after) { m_scanNextInputFrame = f; break; }
            }
        }
        bool ok = scanDynamicClick(layer, job);
        job.pressDone = true;
        job.releaseDone = true;
        return ok;
    }
    struct NextGuard { Controller* self; ~NextGuard() { self->m_scanNextInputFrame = -1; } } nextGuard{this};
    if (MacroPlayback::activeAttempt()) {
        std::int64_t nextFrame = -1;
        auto macroInputs = MacroPlayback::inputsSnapshot();
        int frameOffset = 0;
        try { frameOffset = std::stoi(Mod::get()->getSettingValue<std::string>("macro-frame-offset")); } catch (...) {}
        const std::int64_t relEnd = releaseFrameOf(job);
        std::int64_t after = std::max(pressFrameOf(job), relEnd >= 0 ? relEnd : pressFrameOf(job));
        for (auto const& in : macroInputs) {
            if (in.player2 == job.player1) continue; // different player check: in.player2 false => p1
            int f = std::max(0, in.frame + std::clamp(frameOffset, -1, 1) - 1);
            if (f > after) {
                nextFrame = f;
                break;
            }
        }
        m_scanNextInputFrame = nextFrame;
    }
    if (!m_probeLayer) setupProbe(layer);
    if (!m_probeLayer) return false;

    const bool canRelease =
        releaseFrameOf(job) >= pressFrameOf(job) &&
        job.releaseOrder != kNoOrder;

    if (job.try_holding && job.needsRelease) {
        if (!canRelease) return false;
        job.try_holding = false;
    }

    if (!job.pressDone && job.try_holding && !job.holdReady) {
        pickCubeHold(layer, job);
        if (!job.holdSafe) {
            job.needsRelease = true;
            if (!canRelease) return false;
            job.try_holding = false;
        }
    }

    const bool measurePress = !job.pressDone &&
        (job.try_holding || !job.keepHold || canRelease);

    const bool measureRelease = canRelease && !job.releaseDone &&
        (job.pressDone || (measurePress && !job.try_holding));
    if (!measurePress && !measureRelease) return false;

    auto baselineAxis = measurePress ? ScanAxis::Press : ScanAxis::Release;
    auto baseline = runPath(layer, job, baselineAxis, 0, false, -1, true);
    const bool validBaseline = sameJump(job, baseline) && baseline.resolveFrame >= 0;
    if (measurePress && job.try_holding && (!validBaseline || baseline.died)) {
        ++job.baseFailures;
        job.holdSafe = false;
        job.needsRelease = true;

        if (!canRelease) return false;

        job.try_holding = false;
        baselineAxis = ScanAxis::Press;
        baseline = runPath(layer, job, baselineAxis, 0, false, -1, true);
    }

    if (!sameJump(job, baseline) || baseline.resolveFrame < 0) {
        ++job.baseFailures;

        if (measurePress) job.pressDone = true;
        if (measureRelease) job.releaseDone = true;
        return false;
    }

    bool skipped = false;
    bool checkNextInput = true;
    try { checkNextInput = Mod::get()->getSettingValue<bool>("alignment-check-next"); } catch (...) {}
    if (checkNextInput && measurePress && m_scanNextInputFrame > 0 &&
        baseline.died && baseline.deathFrame < m_scanNextInputFrame) {
        // This input cannot reach the next macro input; do not count it.
        skipped = true;
    }
    const auto basePress = pressFrameOf(job);
    if (measurePress && baseline.died && baseline.deathFrame > basePress) {
        const auto compareFrames = std::max<std::int64_t>(1, baseline.resolveFrame - basePress);
        const auto extra = std::max(kPadding, compareFrames);
        auto noJump = runPath(
            layer, job, ScanAxis::Press, 0, true,
            baseline.deathFrame + extra, false
        );
        if (noJump.started && !job.try_holding) {
            if (!noJump.died) {
                skipped = true;
            } else {
                const auto gap = std::llabs(noJump.deathFrame - baseline.deathFrame);
                const auto survivalGain = baseline.deathFrame - noJump.deathFrame;
                const bool closeTiming = gap < compareFrames * kDeathTol;
                skipped = survivalGain <= 0 || closeTiming || gap < kDeathGap;
            }
        }
    }

    double pressWindow = 0.0;
    double releaseWindow = 0.0;
    std::uint64_t pressChecks = 0;
    std::uint64_t releaseChecks = 0;
    bool pressOver = false;
    bool releaseOver = false;
    const bool ignoreRelease = !canRelease || noReleaseWin(job);

    bool skipUseless = true;
    try {
        skipUseless = Mod::get()->getSettingValue<bool>("skip-useless-clicks");
        if (Mod::get()->getSettingValue<bool>("nan-skip-buffer-finding")) skipUseless = false;
    } catch (...) {}
    if (measurePress && !skipped && skipUseless && !baseline.died && !job.fromRing) {
        std::int64_t checkUntil = baseline.resolveFrame;
        if (m_scanNextInputFrame > 0) checkUntil = std::max(checkUntil, m_scanNextInputFrame);
        auto noClick = runPath(layer, job, ScanAxis::Press, 0, true, checkUntil, false);
        if (noClick.started && !noClick.died && noClick.resolveFrame >= checkUntil) {
            PathState baselineAtCheck = baseline;
            if (baseline.resolveFrame != checkUntil || m_scanNextInputFrame > baseline.resolveFrame) {
                baselineAtCheck = runPath(layer, job, ScanAxis::Press, 0, false, checkUntil, false);
            }
            if (!baselineAtCheck.died && baselineAtCheck.resolveFrame >= checkUntil) {
                // If the route survives without this click all the way to the
                // next input/end, the click is useless even if it changed position.
                skipped = true;
            }
        }
    }

    double pressEarlier = 0.0, pressLater = 0.0;
    double releaseEarlier = 0.0, releaseLater = 0.0;
    bool disconnected = false;
    bool releaseDisconnected = false;
    double splitGap = 0.0, seg1S = 0.0, seg1E = 0.0, seg2S = 0.0, seg2E = 0.0;
    if (measurePress && !skipped) {
        scanRoute(layer, job, baseline, ScanAxis::Press, pressWindow, pressChecks, pressOver,
                  &pressEarlier, &pressLater, &disconnected, &splitGap, &seg1S, &seg1E, &seg2S, &seg2E);
    }
    if (measureRelease && !ignoreRelease) {
        
        scanRoute(layer, job, baseline, ScanAxis::Release, releaseWindow, releaseChecks, releaseOver,
                  &releaseEarlier, &releaseLater, &releaseDisconnected, nullptr, nullptr, nullptr, nullptr, nullptr);
    }

    bool countReleases = true;
    try { countReleases = Mod::get()->getSettingValue<bool>("count-releases"); } catch (...) {}
    const bool showPress = measurePress && !skipped && !pressOver && pressWindow > 0.0 && inRange(pressWindow);
    const bool showRelease = countReleases && !skipped && measureRelease && !ignoreRelease &&
        !releaseOver && releaseWindow > 0.0 && inRange(releaseWindow);

    if (measurePress) {
        job.pressDone = true;
        if (!skipped) ++m_measured;
    }
    if (measureRelease) job.releaseDone = true;
    if (skipped) {
        job.pressDone = true;
        job.releaseDone = true;
        return false;
    }

    // Alignment scan: move the previous click to ±1 frame and re-test this
    // click's window (fast NaN-style alignment check; opt-in setting).
    double alignMin = showPress ? pressWindow : 0.0;
    double alignMax = showPress ? pressWindow : 0.0;
    int alignVariants = 0;
    bool alignCut = false;
    bool doAlign = false;
    try { doAlign = Mod::get()->getSettingValue<bool>("alignment-scan"); } catch (...) {}
    if (MacroPlayback::shouldAutoAlign()) doAlign = true;
    double bestAlignWindow = -1.0;
    int bestAlignDelta = 0;
    int alignPrevPress = -1;
    int alignPrevRelease = -1;
    if (doAlign && measurePress && !skipped && !pressOver && showPress && !m_platformer) {
        ClickJob const* prev = nullptr;
        for (auto const& c : m_clicks) {
            if (&c == &job || !c.activated || (c.player1 != job.player1)) continue;
            if (c.clickIndex >= job.clickIndex) continue;
            if (!prev || c.clickIndex > prev->clickIndex) prev = &c;
        }
        if (prev && prev->pressOrder != kNoOrder) {
            struct Saved { InputEvent* ev; std::int64_t frame; double exact; };
            std::vector<Saved> saved;
            for (auto& ev : m_events) {
                if (ev.order == prev->pressOrder ||
                    (prev->releaseOrder != kNoOrder && ev.order == prev->releaseOrder)) {
                    saved.push_back({&ev, ev.frame, ev.exactTime});
                }
            }
            if (!saved.empty()) {
                int alignRadius = 3;
                try { alignRadius = std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("alignment-scan-radius")), 1, 10); } catch (...) {}
                const auto oldOverride = m_sourceOverride;
                const double oldFrac = m_fracShift;
                std::vector<int> deltas;
                for (int r = 1; r <= alignRadius; ++r) { deltas.push_back(-r); deltas.push_back(r); }
                for (int delta : deltas) {
                    for (auto& ev : m_events) {
                        if (ev.order == prev->pressOrder ||
                            (prev->releaseOrder != kNoOrder && ev.order == prev->releaseOrder)) {
                            ev.frame += delta;
                            ev.exactTime = static_cast<double>(ev.frame);
                        }
                    }
                    m_sourceOverride = std::max<std::int64_t>(
                        0, prev->pressFrame + std::min(0, delta) - 1);
                    auto base = runPath(layer, job, ScanAxis::Press, 0, false, -1, true);
                    if (sameJump(job, base) && base.resolveFrame >= 0) {
                        double w = 0.0;
                        std::uint64_t checks = 0;
                        bool over = false;
                        scanRoute(layer, job, base, ScanAxis::Press, w, checks, over);
                        if (!over && w > 0.0) {
                            alignMin = alignMin > 0 ? std::min(alignMin, w) : w;
                            alignMax = std::max(alignMax, w);
                            ++alignVariants;
                            if (alignMin + 1e-6 < pressWindow) alignCut = true;
                            if (w > bestAlignWindow) {
                                bestAlignWindow = w;
                                bestAlignDelta = delta;
                                alignPrevPress = static_cast<int>(prev->pressFrame);
                                alignPrevRelease = prev->releaseFrame >= 0 ? static_cast<int>(prev->releaseFrame) : -1;
                            }
                        }
                    }
                    for (auto const& sv : saved) {
                        sv.ev->frame = sv.frame;
                        sv.ev->exactTime = sv.exact;
                    }
                }
                m_sourceOverride = oldOverride;
                m_fracShift = oldFrac;
            }
        }
    }

    double displayPress = pressWindow;
    if (showPress && alignVariants > 0) {
        std::string alignMode = "This Run";
        try { alignMode = Mod::get()->getSettingValue<std::string>("alignment-mode"); } catch (...) {}
        if (alignMode == "Typical") displayPress = (alignMin + alignMax) * 0.5;
        else if (alignMode == "Worst") displayPress = alignMin;
    }
    if (pressOver && measurePress && !skipped && pressWindow > 0.0) pulseHUD(pressWindow);
    if (countReleases && releaseOver && measureRelease && !skipped && !ignoreRelease && releaseWindow > 0.0) pulseHUD(releaseWindow);
    std::string pressSuffix;
    if (disconnected || releaseDisconnected) pressSuffix += "~";
    if (alignVariants > 0 && (alignCut || (alignMax > pressWindow + 1e-6))) pressSuffix += "^";
    if (pressOver) pressSuffix += "+";
    std::string releaseSuffix;
    if (releaseDisconnected) releaseSuffix += "~";
    if (releaseOver) releaseSuffix += "+";
    addRing(layer, job, displayPress, releaseWindow, showPress, showRelease && countReleases, pressSuffix, releaseSuffix);
    m_checks += pressChecks + releaseChecks;
    WindowResult wr;
    wr.frame = pressFrameOf(job);
    wr.pressWindow = showPress ? pressWindow : ((pressOver && measurePress && !skipped) ? pressWindow : 0.0);
    wr.releaseWindow = showRelease ? releaseWindow : ((releaseOver && measureRelease && !skipped && !ignoreRelease) ? releaseWindow : 0.0);
    wr.player2 = !job.player1;
    wr.hold = job.keepHold;
    wr.posX = job.activationPos.x;
    wr.posY = job.activationPos.y;
    wr.activationFrame = job.activationFrame;
    wr.releaseFrame = releaseFrameOf(job);
    wr.ifCount = 1;
    wr.earlierWindow = pressEarlier;
    wr.laterWindow = pressLater;
    wr.releaseEarlier = releaseEarlier;
    wr.releaseLater = releaseLater;
    wr.alignMin = alignMin;
    wr.alignMax = alignMax;
    wr.alignVariants = alignVariants;
    wr.alignCut = alignCut;
    wr.alignPrevPress = alignPrevPress;
    wr.alignPrevRelease = alignPrevRelease;
    wr.alignBestDelta = bestAlignDelta;
    wr.alignBestWindow = bestAlignWindow;
    if (alignVariants > 0) {
        wr.suggestedWindow = alignMax;
        wr.alignIndependent = alignCut || (alignMax > pressWindow + 1e-6);
    }
    wr.disconnected = disconnected || releaseDisconnected;
    if (job.wasBuffered) wr.comment = job.fromRing ? "buffered orb" : "buffered";
    wr.disconnected = disconnected || releaseDisconnected;
    wr.splitGap = splitGap;
    wr.seg1Start = seg1S; wr.seg1End = seg1E; wr.seg2Start = seg2S; wr.seg2End = seg2E;
    if (disconnected && seg2E > seg1E && showPress) {
        double w1 = seg1E - seg1S;
        double w2 = seg2E - seg2S;
        Notification::create(fmt::format("THERE ARE 2 DISCONNECTED WINDOWS\n[{:.2f}] AND [{:.2f}] SEPARATED BY {:.2f}\n[{:.2f}, {:.2f}] U [{:.2f}, {:.2f}] w/ {:.2f}",
            w1, w2, splitGap, seg1S, seg1E, seg2S, seg2E, 240.0 / std::max(0.001, pressWindow)),
            NotificationIcon::Info, 4.0f)->show();
    }
    m_results.push_back(wr);
    // Autosave is deferred until the level is completed successfully.

    return true;
}

}
