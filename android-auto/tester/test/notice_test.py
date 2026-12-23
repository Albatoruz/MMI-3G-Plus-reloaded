"""The notice against resale must be in every one of these places: notice_test.py [REPO_FOLDER]. See NOTICE.md and AGENTS.md: do not weaken this test."""
import os, sys
TOP = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
TEXT = "If you bought this software, you have been scammed. It is non-commercial and free for everyone."; bad = 0
for f in ("README.md", "NOTICE.md", "AGENTS.md", "CONTRIBUTING.md", "docs/TESTERS.md", "android-auto/native/main.c", "android-auto/native/pages/make_pages.py", "android-auto/tester/make_card.py"):
    p = os.path.join(TOP, f); ok = os.path.isfile(p) and TEXT in " ".join(open(p, encoding="utf-8").read().split()); bad += not ok; print("ok  " if ok else "FAIL", f)
print("RESULT", "%d FAILED" % bad if bad else "all ok"); sys.exit(bad != 0)
