# 3.35.0
- Macro playback robustness: allowMacroPlayback no longer blocked by started/attemptDone/levelDone/scanning; only blocks for layer mismatch, death/end, probing/batching/replaying/resetting, or non-Recording phase. preButton always allows macro playback inputs (m_macroPlayingInput). Added playback diagnostics notifications: "Playback blocked: <reason>", "Playback active at frame X", and first "Playback input N: down/up btn P1/P2 at frame".
- Includes v3.34 playback verification after inputs, v3.33 practice checkpoint recording, v3.32 start ordering, etc.
