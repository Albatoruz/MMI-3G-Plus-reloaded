"""Video window for the native aa-hu: reads the H.264 stream on stdin (aa-hu --video-cmd), shows it in the
same Tk window as hu.py (viewer.LiveViewer) and sends the window's keys to aa-hu's knob port.

    python view_pipe.py CAPTURE_DIR [--port 5300] [--view car|full]
At end of stream (aa-hu exits) it writes full.mp4 / carview.mp4 and keeps the last picture until closed.
"""
import argparse
import os
import queue
import socket
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from viewer import LiveViewer          # noqa: E402
from hu import FFMPEG, MARGIN_W, MARGIN_H, make_clips   # noqa: E402


def forward(cmdq, port):
    sock = None
    while True:
        c = cmdq.get()
        if not c:
            continue
        for _ in range(2):
            try:
                if sock is None:
                    sock = socket.create_connection(("127.0.0.1", port), timeout=2)
                sock.sendall((c + "\n").encode())
                break
            except OSError:
                sock = None
                time.sleep(0.2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("capdir")
    ap.add_argument("--port", type=int, default=5300)
    ap.add_argument("--view", default="car", choices=("car", "full"))
    a = ap.parse_args()
    os.makedirs(a.capdir, exist_ok=True)
    cmdq = queue.Queue()
    crop = (800 - MARGIN_W, 480 - MARGIN_H) if a.view == "car" else None
    v = LiveViewer(FFMPEG, a.capdir, crop, cmdq, title="Android Auto - native aa-hu (%s view)" % a.view)
    threading.Thread(target=forward, args=(cmdq, a.port), daemon=True).start()
    src = sys.stdin.buffer
    while True:
        d = src.read1(65536) if hasattr(src, "read1") else src.read(4096)
        if not d:
            break
        v.push(d)
    v.close()
    make_clips(a.capdir)
    if not v.closed.is_set():
        v.closed.wait()


if __name__ == "__main__":
    main()
