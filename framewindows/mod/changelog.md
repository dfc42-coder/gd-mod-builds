# 3.13.0
- xDBot-exact popup layout: left top Macro panel (Record/Play toggles, Save/Load/Edit buttons, Actions label), left bottom Render panel (Width/Height/br/FPS/Codec fields mapped to settings, folder/gear, Start/Stop preview toggle), right Settings rows with xDBot dots/arrows/separators/version/close.
- Fixed checkbox toggles needing a second click/confirmation by removing double toggle in callback.
- Auto-play fix: macro scan excludes window_counter_* result files and prefers real .gdr2/.slc/.cml/.txt replay files over JSON, so auto-play no longer loads NaNDL/results as a fake macro.
- Skip-useless/ghost clicks default on: removes clicks that don't affect survival, no marker/number/count for them; tap-mode press scanning keeps release fixed like NaN/Jade.
- NaN GD rows/colors remain default; preview render unchanged.

# 3.12.0
- Default NaN GD rows/colors, press-count default, preview respects releases.

# 3.11.0
- Playback preview render + NaN/Jade presets.

# 3.10.0
- Share package, alignment suggestions, marker shapes, dark panel HUD.

# 3.9.0
- Overflow N+, hide-zero, total, last-window, PLAY tag, decimals, alignment modes, 5s intro card, .wav imports, sessions.

# 3.8.0
- Alignment scan, intro card, breakdown, Hz, .scbf1.

# 3.7.0
- L* precision HUD, custom rows/sounds, recorder, normalize, auto path, sessions, FWC/NaNDL I/O, timeline.
