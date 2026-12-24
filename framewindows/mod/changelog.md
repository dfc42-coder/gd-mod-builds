# 3.72.0
- Added 240Hz frame-gate support to AutoPath: when normal search stalls, a bounded exact per-tick branch search (hazards/solids checked every 1/240s step, up to 36 ticks/30000 nodes/500ms) advances through tight frame gates before normal search resumes.
