# 3.75.0
- AutoPath candidate validation now requires both surviving the candidate and surviving to the next input/tick boundary (8-frame 240Hz tail roll-forward); dead-end/next-input-blocked branches are not accepted as alive plans. Includes Show Trajectory, 240Hz frame-gate DFS, path press-state restoration, Toggle Trigger/fake orb support, and v3.70 Gemini audit fixes.
