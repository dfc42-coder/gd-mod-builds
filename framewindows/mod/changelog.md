# 3.28.0
- Fixed duplicate unrestricted fallback in loadLatest (v3.27 accidentally left old loops that still loaded any latest.gdr2/gdr/txt regardless of level). Now only level-matched gdr2, level-matched imports JSON (recorder stores level+levelId), or filename-matching other formats load automatically; final metadata-less JSON fallback only. Added "Detecting macro for this level..." notification.
- Includes v3.27 auto-play fixes, v3.26 recording-across-death, v3.25 critical reviewer fixes, etc.
