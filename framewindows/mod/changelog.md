# 3.97.0
- FPS/lag hardening: probe history ring enlarged from 4096 to 16384 frames (~68s at 240Hz) and click scanner now drains multiple pending clicks per update (up to 24 jobs / 4ms budget) so 1 FPS lag spikes do not lose queued inputs; probing remains fixed 240Hz and independent of render FPS/refresh. Includes deep alignment radius/page.
