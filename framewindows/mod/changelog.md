# 3.59.0
- Better disconnected windows like NaN stream example: scans valid/invalid runs around the click, records segment1/segment2 intervals + gap + widths, shows notification "THERE ARE 2 DISCONNECTED WINDOWS [w1] AND [w2] SEPARATED BY gap [s1,e1] U [s2,e2] w/..." and persists splitGap/seg ranges in results JSON; marker still gets ~ symbol.
