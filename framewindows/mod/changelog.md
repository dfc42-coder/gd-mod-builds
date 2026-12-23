# 3.53.0
- Auto-play level matching tightened: imports JSON now requires matching level name or levelId (metadata-less generic macro.json no longer auto-runs on different levels); metadata-less Pathfinder latest.gdr2 only accepted if fresh (<=10 min); removed last-resort metadata-less JSON fallback.
- HUD/Precision HUD reattached to running scene at high z-order during pause so frame window counter stays visible above PauseLayer, restored to PlayLayer on resume.
