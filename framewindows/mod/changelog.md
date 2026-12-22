# 3.17.0
- Fixed SIGSEGV crash in Controller::dropProbe during PlayLayer init/reset (dangling probe layer/player). Probe layer is now retained and removed without cleanup(true) before release.
- Includes v3.16.0 macro playback timing fix (processCommands order + frame+1), v3.15.0 CBF window math fix, v3.14.0 next-input alignment survival, v3.13.0 xDBot UI/toggles/auto macro filter/skip useless clicks.

# 3.16.0
- Macro playback timing matches xDBot/Pathfinder.

# 3.15.0
- CBF continuous window width fixed.

# 3.14.0
- Alignment-aware survival to next macro input.

# 3.13.0
- xDBot layout, toggle fix, auto macro filter, skip useless.
