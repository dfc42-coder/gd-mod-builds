# 3.78.0
- Added Fast Layout preprocessing based on xdBot layout-mode rewrite: PlayLayer::init temporarily strips decorations/non-gameplay objects and recolor channels from the decompressed level string, keeps important gameplay trigger groups, and bypasses LevelTools integrity while layout mode is active. Restores level string after init. Includes trajectory safety and HUD/ring updates.
