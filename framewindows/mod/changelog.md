# 3.18.0
- Gemini review fixes: ring-pointer retain/release in history, onExit cleanup always runs even if paused, probe layer children stop actions/selectors, collisionCheckObjects safe per-call vectors + bounds guard, particle hide no longer zeroes capacity.
- Counting fixes: macro-input next-frame converted to 0-indexed raw frames; CBF late-edge maxWindow guard uses continuous width; useless-click skip compares trajectory and extends to next input; effective TPS used for ms/Hz display instead of hardcoded 240.
- Auto-play: Pathfinder latest.gdr2 preferred specifically; excludes results/nandl/settings/breakdown/render/share JSON and window.counter/exports; Play toggle unchecks on load failure; Preview toggle unchecks Record/Play and closes popup.
- xDBot UI: clickable page dots, removed duplicate CBF Mode on counting page (replaced with Skip Useless Clicks), left Render fields relabeled to Max/Steps/Dec/TPS/Preset while keeping xDBot positions.

# 3.17.0
- Fixed dropProbe SIGSEGV crash; macro playback timing; CBF window math; alignment-aware next-input survival; xDBot layout/toggles; auto macro source filter; skip useless clicks.
