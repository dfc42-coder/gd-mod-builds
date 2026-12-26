# 3.82.0
- Fixed CBF detection/wiring: Input Timing is a predictive buffer mod and is no longer treated as Click Between Frames. Only syzzi.click_between_frames soft-toggle/before-frame is modified or auto-detected; fresh saved keys avoid old input.timing state.
