# 3.22.0
- Split replay flags: m_replayingInput (probe/batch only) vs m_macroPlayingInput (MacroPlayback tick only skips MacroRecorder::record, still records m_events/m_clicks so windows count).
- MacroPlayback passes !in.player2 directly; GD handleButton itself applies game variable "0010" (no double flip). Added macro-frame-offset setting (-1/0/+1) for Pathfinder/xDBot frame convention tweaks.
- Restored live scanClicks during macro playback so history ring (>17s) doesn't wrap and drop early clicks; kept exact-tick macro input guard.
- Recording: onFullRestart clears recording (full level restart); normal death preserves inputs.
- Useless-click skip re-runs baseline to checkUntil timestamp before comparing position.
- Includes v3.21.0 patched review fixes, v3.20 toggle fixes, v3.19 autosave-on-complete, v3.18 Gemini fixes.
