# 3.30.0
- Auto-play: case-insensitive Pathfinder path detection (Geometry Dash Pathfinder Files), exact level matches first then metadata-less latest.gdr2 fallback, excludes normalized_macro.json/Root Download JSON auto-load, validates JSON frames, autoStart skips active recording and retries detection up to 3x before warning.
- Playback robustness: prepareMacroPlayback forces Recording phase/state so playback works after Finished/Idle, platformer startup/clock before afterTick guard, resetAll clears loadedSession/replay state.
- Includes v3.29 Pathfinder latest fix, v3.28 strict detection, v3.26 recording-across-death, v3.25 reviewer fixes.
