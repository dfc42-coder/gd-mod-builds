# 3.24.0
- Reviewer fixes: Recorder clears inputs on non-internal reset/death (no attempt concatenation); JSON press parsing fixed; button 3/Right preserved in normalize/recorder txt; same-frame order preserved (release before press); macro stop/death releases held buttons; Normalize centering sign/frame/player fixed.
- Preview/Record/Play mutually exclusive: Record/Play stop preview; startPreview no longer marks loadedSession; stopPreview clears rings/HUD. Reset clears m_macroPlayingInput.
- Recording frame uses macro-frame-offset compensation; probe next-input includes offset and uses press/releaseFrameOf; checkRange stop clamps to next input; skipped clicks mark both press/release done; showPress/showRelease require >0; alignment source override fixed for +1; dropProbe removes children cleanly.
- Includes v3.23.0 recording auto-save, v3.22.0 split flags/live scan/no double flip, v3.21.0 patched review.
