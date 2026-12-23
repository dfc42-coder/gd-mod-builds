# 3.27.0
- Fixed auto-play loading wrong/empty macro: skip 0-byte macro files; loadLatest now matches current GJGameLevel name/id for gdr2 files (Pathfinder latest.gdr2 first if matching, then matching gdr2 anywhere), then imports JSON/txt, then fallback; legacy .gdr last. autoStartMacro always reloads latest for current level (never reuses stale macro from another level) and reports failure notification.
- Includes v3.26 recording-across-death, v3.25 critical reviewer fixes, v3.24 recorder/preview fixes, etc.
