"""PC microphone for Android Auto's microphone channel (stand-in for the car's microphone).

The microphone is only recorded while the phone has the AA microphone open (assistant listening).
ffmpeg captures 16 kHz mono S16LE; chunks of 1024 bytes (32 ms) go into a queue that the protocol
thread drains and sends (the TLS session must only be used from one thread).
In the car the same chunks come from io-audio capture MicINRefBTNad (BMW CIC findings, section 7).
"""
import queue
import re
import subprocess
import threading

CHUNK = 1024          # 512 samples = 32 ms at 16 kHz mono 16 bit


def find_microphone(ffmpeg):
    """Return the dshow 'alternative name' of the first audio capture device, or None."""
    r = subprocess.run([ffmpeg, "-hide_banner", "-list_devices", "true", "-f", "dshow", "-i", "dummy"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    lines = r.stderr.splitlines()
    for i, line in enumerate(lines):
        if line.rstrip().endswith("(audio)"):
            for nxt in lines[i + 1:i + 3]:
                m = re.search(r'Alternative name "([^"]+)"', nxt)
                if m:
                    name = re.search(r'"([^"]+)" \(audio\)', line)
                    return m.group(1), (name.group(1) if name else "?")
    return None, None


class MicCapture:
    def __init__(self, ffmpeg, device):
        cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-f", "dshow", "-audio_buffer_size", "20",
               "-i", "audio=%s" % device, "-ac", "1", "-ar", "16000", "-f", "s16le", "-"]
        self.p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL,
                                  creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.q = queue.Queue()
        self.chunks = 0
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        buf = bytearray()
        while True:
            d = self.p.stdout.read(CHUNK)
            if not d:
                break
            buf += d
            while len(buf) >= CHUNK:
                self.q.put(bytes(buf[:CHUNK]))
                del buf[:CHUNK]
                self.chunks += 1

    def get_all(self):
        out = []
        while True:
            try:
                out.append(self.q.get_nowait())
            except queue.Empty:
                return out

    def close(self):
        try:
            self.p.terminate()
            self.p.wait(timeout=3)
        except Exception:  # noqa: BLE001
            pass
