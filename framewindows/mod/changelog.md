# 3.87.0
- AutoPath no longer copies full L2 Level snapshots (removed lvlBest = lvl deep copy); tracks best route events/frame/end flag incrementally instead. Fixes memcpy crash in AutoPath thread on long levels. Includes v3.86 useless-click survival fix, floor window bands, robot CBF, current macro + backups + levelHash.
