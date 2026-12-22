# 3.15.0
- Fixed CBF fractional window math: window = continuous valid interval width (earlier distance + later distance), no extra baseline frame. A 240fps frame-perfect now reads ~1.0 frame / ~240Hz instead of ~2.0 / ~119Hz; 0.5-frame windows read ~480Hz.
- Alignment-aware survival to next macro input (from v3.14.0), xDBot layout/toggles, auto-play macro source filter, skip useless clicks.

# 3.14.0
- Probe windows require surviving to the next macro input frame (future loaded macro inputs), accounting for alignment with subsequent clicks.

# 3.13.0
- xDBot-exact popup layout, fixed toggles, fixed auto macro load, skip useless clicks.
