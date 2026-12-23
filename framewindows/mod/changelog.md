# 3.38.0
- Extended AutoPath/gd-sim compatibility for complex levels: supports No-Touch/passable objects (properties 121/134 no longer collide), object groups (keys 33/57), and basic Move triggers (id 901) — parses duration/x/y/easing/group and dynamically updates moved blocks, hazards, portals, orbs and pads per simulation frame (rollback-safe deterministic offsets).
- Auto-path remains auto-triggered when no matching macro exists ("Auto Make Macro If Missing" default on); generated macro includes level metadata and auto-plays.
- Includes v3.37 auto-generate macro, v3.36 recording stuck-state fix, v3.35 playback diagnostics, v3.33 practice recording, etc.
