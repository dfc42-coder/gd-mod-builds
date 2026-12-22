# 3.16.0
- Fixed macro playback timing to match xDBot/Pathfinder: run original processCommands first, then MacroPlayback tick with frame = floor(levelTime*240)+1. This fixes macro dying/desync on frame-perfect inputs.
- Count windows require surviving next macro input frame (alignment-aware), skip useless/ghost clicks, CBF continuous window width fixed (240fps frame perfect = 1.0f/240Hz).
- xDBot-exact layout/toggles + auto-play macro filter.

# 3.15.0
- CBF fractional window math fixed (no extra baseline frame).

# 3.14.0
- Alignment-aware survival to next macro input.

# 3.13.0
- xDBot layout, toggle fix, auto macro filter, skip useless clicks.
