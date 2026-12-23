# 3.37.0
- Auto-play can now auto-make a macro: added setting "Auto Make Macro If Missing" (default true). When no matching macro exists on level entry, autoStartMacro runs AutoPath gd-sim generator automatically, saves imports/auto_macro.json with level metadata, loads it, and starts playback automatically. AutoPath uses random_device seed and corrected x/y finish check, improved auto-play continuation.
- Includes v3.36 recording stuck-state fix, v3.35 playback gating/diagnostics, v3.34 verification, v3.33 practice recording, etc.
