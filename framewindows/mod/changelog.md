# 3.55.0
- Added GDH-style frame fixes: recorder captures per-frame player positions and y-velocity (MacroFrameFix) every tick while recording; saved in macro JSON frameFixes; playback restores P1/P2 positions each frame and optionally Y velocity (frame-fix-velocity setting). Practice checkpoint reset trims fixes; applyInputs preserves frameFixes. Keeps gdr2 sidecar for compatibility.
