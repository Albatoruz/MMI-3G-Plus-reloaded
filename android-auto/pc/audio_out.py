"""Play Android Auto's USB audio channels (speech = navigation prompts / assistant voice, system sounds)
on the PC speakers, so prompts can be heard in tests. In the car this becomes the MMI's navi channel.

One hidden ffplay per channel, fed raw 16 kHz mono S16LE PCM through a never-dropping queue.
"""
import queue
import subprocess
import threading


class PcmPlayer:
    def __init__(self, ffplay, rate=16000, channels=1, name="speech"):
        layout = "mono" if channels == 1 else "stereo"
        cmd = [ffplay, "-hide_banner", "-loglevel", "quiet", "-nodisp", "-window_title", "AA " + name,
               "-probesize", "32", "-analyzeduration", "0", "-flags", "low_delay",
               "-f", "s16le", "-ar", str(rate), "-ch_layout", layout, "-i", "-"]
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL,
                                  creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.q = queue.Queue()
        self.bytes = 0
        threading.Thread(target=self._run, daemon=True).start()

    def push(self, pcm):
        self.bytes += len(pcm)
        self.q.put(pcm)

    def _run(self):
        while True:
            d = self.q.get()
            if d is None:
                break
            try:
                self.p.stdin.write(d)
                self.p.stdin.flush()
            except (BrokenPipeError, OSError):
                break

    def close(self):
        self.q.put(None)
        try:
            self.p.stdin.close()
        except OSError:
            pass
        try:
            self.p.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.p.terminate()
