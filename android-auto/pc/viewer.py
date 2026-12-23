"""Our own live video window for the PC head unit (replaces ffplay, which pauses/seeks on its own keys).

ffmpeg decodes the phone's H.264 to raw RGB frames; this window always shows the newest decoded frame
(skipping decoded frames is harmless, unlike dropping compressed data) and turns keys into knob commands.
A second ffmpeg records the stream with its real arrival timing for the MP4 clips.
"""
import os
import queue
import subprocess
import threading
import time

W, H = 800, 480
FRAME = W * H * 3

KEYS = {"Left": "left", "Right": "right", "Up": "up", "Down": "down", "Return": "ok",
        "KP_Enter": "ok", "BackSpace": "back", "Escape": "back", "h": "home", "p": "play",
        "n": "next", "b": "prev", "r": "refresh", "v": "search", "q": "quit"}

HELP = "Knob: arrows | Enter press | Backspace back | V voice | H home | P play | N/B track | R refresh | Q quit"


class LiveViewer:
    def __init__(self, ffmpeg, capdir, crop, cmd_queue, keep_window=True, title="Android Auto on PC"):
        self.capdir, self.cmdq, self.keep = capdir, cmd_queue, keep_window
        self.cap = open(os.path.join(capdir, "video.h264"), "wb")
        quiet = dict(stdin=subprocess.PIPE, stderr=subprocess.DEVNULL,
                     creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        vf = "crop=%d:%d:0:0,scale=%d:%d" % (crop[0], crop[1], W, H) if crop else "scale=%d:%d" % (W, H)
        dec = [ffmpeg, "-hide_banner", "-loglevel", "error", "-flags", "low_delay", "-probesize", "32",
               "-analyzeduration", "0", "-f", "h264", "-i", "-", "-vf", vf, "-fps_mode", "passthrough",
               "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
        rec = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-use_wallclock_as_timestamps", "1",
               "-probesize", "32", "-analyzeduration", "0", "-f", "h264", "-i", "-",
               "-c", "copy", "-fps_mode", "passthrough", os.path.join(capdir, "rec.mkv")]
        self.dec = subprocess.Popen(dec, stdout=subprocess.PIPE, **quiet)
        self.rec = subprocess.Popen(rec, stdout=subprocess.DEVNULL, **quiet)
        self.queues = [queue.Queue(), queue.Queue()]      # unbounded: never drop compressed data
        for p, q in ((self.dec, self.queues[0]), (self.rec, self.queues[1])):
            threading.Thread(target=self._feed, args=(p, q), daemon=True).start()
        self.latest, self.shown, self.decoded = None, 0, 0
        self.last_frame_time = 0.0
        self.lock = threading.Lock()
        threading.Thread(target=self._read_frames, daemon=True).start()
        self.title = title
        self.closed = threading.Event()
        threading.Thread(target=self._ui, daemon=True).start()

    # -- data in --
    def push(self, data):
        self.cap.write(data)
        for q in self.queues:
            q.put(data)

    def backlog(self):
        return [q.qsize() for q in self.queues] + [self.decoded, self.shown]

    @staticmethod
    def _feed(p, q):
        while True:
            d = q.get()
            if d is None:
                break
            try:
                p.stdin.write(d)
                p.stdin.flush()
            except (BrokenPipeError, OSError):
                break
        try:
            p.stdin.close()
        except OSError:
            pass

    def _read_frames(self):
        out = self.dec.stdout
        while True:
            buf = bytearray()
            while len(buf) < FRAME:
                chunk = out.read(FRAME - len(buf))
                if not chunk:
                    return
                buf += chunk
            with self.lock:
                self.latest = bytes(buf)
                self.decoded += 1
                self.last_frame_time = time.time()

    # -- window --
    def _ui(self):
        import tkinter as tk
        root = tk.Tk()
        root.title(self.title + "  -  " + HELP)
        root.configure(bg="black")
        root.attributes("-topmost", True)
        img = tk.PhotoImage(width=W, height=H)
        tk.Label(root, image=img, bg="black", bd=0).pack()
        status = tk.Label(root, text="waiting for video...", fg="#aaa", bg="black", anchor="w",
                          font=("Segoe UI", 9))
        status.pack(fill="x")
        hdr = b"P6 %d %d 255\n" % (W, H)

        def on_key(ev):
            cmd = KEYS.get(ev.keysym) or KEYS.get(ev.keysym.lower())
            if cmd:
                self.cmdq.put(cmd)

        def tick():
            with self.lock:
                frame, n = self.latest, self.decoded
                self.latest = None
                age = time.time() - self.last_frame_time if self.last_frame_time else None
            if frame is not None:
                img.configure(data=hdr + frame, format="PPM")
                self.shown += 1
            if age is not None:
                status.configure(text="decoded %d  shown %d  last frame %.1f s ago   (keys work in this window)"
                                 % (n, self.shown, age))
            root.after(15, tick)

        root.bind("<Key>", on_key)
        root.protocol("WM_DELETE_WINDOW", root.destroy)
        root.after(15, tick)
        root.focus_force()
        try:
            root.mainloop()
        finally:
            self.closed.set()

    def close(self):
        self.cap.close()
        for q in self.queues:
            q.put(None)
        try:
            self.rec.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.rec.terminate()
        try:
            self.dec.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.dec.terminate()
