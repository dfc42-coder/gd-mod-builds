# 3.68.0
- Recording now creates a new timestamped macro JSON + gdr2 per recording instead of overwriting recorded_macro.json; preserves previous recordings and shows the new path.
- AutoPath wave support: denser click toggles over shorter horizon for wave, more search attempts, 35s deadline, safe empty guard; also post-route simplification removes useless click sets only when the simplified route still reaches the end (fixes fake/redundant orb clicks).
- Pause fixes: reset scheduler delta on pause/resume, skip controller afterUpdate while paused, preserve menu state toggles when opening after pause, removed premature pauseEnd from More Settings.
- xDBot UI background now neutral dark gray instead of blue-tinted; Load Macro rows neutral dark gray too. Includes Load Macro UI cleanup/paging/texture fallbacks and Layout Mode reset crash fix.
