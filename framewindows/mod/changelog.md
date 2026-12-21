# 3.7.0
- Compared against Jade Counter, Antic's Counter, Krono, OpenFrameCounter and lasokar/hyper-5 Frame Window Counter: filled the main gaps.
- NaNDL L* precision calculator (Base, Nerve, Fatigue, CPS, and 4 composites) with configurable TPS/respawn/target/kT/kU/kC + live bottom-left Precision HUD and auto-calc on level finish.
- Custom counter row presets (NaN/Jade defaults) with editable label/min/max/color/audio path, optional custom rows mode, custom sound trigger.
- Macro recorder (start/stop/save .json + .txt to imports), Normalize Macro toward measured window centers (uses earlier/later split), built-in gd-sim Auto Pathfinder button.
- Saved Counts sessions (save/load/delete/compare/merge), explicit .fwc binary export/import, NaNDL export with I/F sub-frame splitting and release windows.
- Optional in-game input timeline bar (around current frame) + show-ms toggle; results summary avg/min ms.
- Best-effort sniffing/import for additional antic-style text/JSON macro extensions (.ttr/.ttr2/.ttr3/.ttrl/.echo/.tcm/.re4/.xd/.scbf1/.flp/.ast).
- Preserved all v3.6.0 behavior and default Jade overlay / xDBot 3-panel layout (now 10 pages).

# 3.6.0
- Broader macro imports: .gdr2, legacy .gdr (converter), .slc, .cml (CML v1-v7), .txt, and JSON / NaNDL frameWindows.
- Counting rigor: Normal/Accurate boundary re-checks, retry/validation, sawtooth/gap detection, recovery/clearance probes; Fast trades checks for speed.
- CBF substep split probe mirrors Input Timing's PlayerObject update split (fractional update, CBF collision dt rules, rotation + collision log reset).
- Manual window editor + placeholders, per-window comments and session notes, save/load/import/export actions, reload counted windows without recounting.
- Kept xDBot 3-panel UI (now 6 pages incl. Accuracy, Results/Export, Window Editor) and Jade overlay.
