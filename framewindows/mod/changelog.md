# 3.21.0
- Applied patched review fixes from window-counter-v3.20.0-patched.zip:
  * Macro playback respects game variable 0010 flip controls and guards m_levelEndAnimationStarted; wraps handleButton with setReplayingInput guard.
  * Live probe scanning is skipped while MacroPlayback is playing, so probe mutations cannot desync/kill the live macro run; clicks recorded during playback are scanned after playback finishes.
  * Recording survives resets/deaths (Recorder::onReset no longer clears); afterJump records all manual inputs even before m_started/phase Recording, using rawFrame+1 to match macro playback convention.
  * Probe pathValid requires surviving m_scanNextInputFrame; useless-click compare only when same resolveFrame; split-substep canSplit guard prevents splitting when not grounded/flying/ring/robot; min substep 1e-5.
  * Queued toggle lambdas use geode::Ref to avoid use-after-free.
- Includes v3.20.0 toggle state fixes, v3.19.0 autosave-on-complete, v3.18.0 Gemini fixes, v3.17.0 crash fix.
