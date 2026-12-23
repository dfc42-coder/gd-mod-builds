# 3.33.0
- Practice mode recording: practice death/checkpoint reset now keeps recorded inputs up to the checkpoint frame instead of clearing the whole macro; drops failed continuation, releases dangling held buttons, continues recording from checkpoint to build a full playable macro.
- Playback verification: tracks scheduled vs actual input frames and late inputs; reports verified finished input count, late-input lag warning, died progress (x/y inputs), or level-ended-before-all-inputs warning in notifications.
- Includes v3.32 start ordering fix, v3.31 overflow HUD/activeAttempt horizon, v3.30 auto-play detection ordering/retry, v3.29 Pathfinder latest fix, v3.26 recording-across-death, v3.25 reviewer fixes.
