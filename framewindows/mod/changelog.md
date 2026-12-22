# 3.25.0
- Critical reviewer fixes: MacroPlayback stops immediately on player death/level end before allowMacroPlayback gate, releases held buttons, stops preview; resetAll stops playback on exit/level change.
- Failed-attempt results cleared on non-internal reset/retry (unless preview active), preventing duplicate/cross-attempt windows.
- Recorder only records during active Recording attempt after started/not attemptDone and only accepted inputs.
- Next-input survival horizon only applied while MacroPlayback::playing() (loaded/stopped macro no longer corrupts live counting).
- Preview validates PlayLayer and playback start; legacy Recorder/Play/Preview page buttons mutually exclusive + close/resume; Show Rings on rebuilds rings; normalizeWithResults offset/used fix.
- Includes v3.24.0 recorder/ordering/preview fixes and earlier patches.
