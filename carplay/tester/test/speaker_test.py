"""Check the installed player's PCM format, output route and cleanup on Linux."""
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

repo = Path(__file__).resolve().parents[3]
native = repo / "carplay/native"
shared = repo / "android-auto/native"
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    exe = root / "player"
    subprocess.run(["gcc", "-std=gnu99", "-O2", "-pthread", "-DCP_IOM", "-I", shared,
                    native/"cp_view.c", native/"test/speaker.c", native/"test/temporary_platform.c",
                    shared/"fbscreen.c", shared/"yuvdraw.c", *sorted((shared/"swdec").glob("*.c")),
                    "-Wl,--wrap=open", "-o", exe], check=True)

    def play(data, fail=False):
        result = subprocess.run([exe, "--speaker"], cwd=root, input=data, timeout=5, capture_output=True,
                                env=dict(MMI_CP_TRACE="trace", **({"FAIL_OUTPUT": "1"} if fail else {})))
        assert result.returncode == int(fail), result
        assert not (root/"carplay.wav").exists()
        trace = root/"trace"
        return trace.read_bytes() if trace.exists() else b""

    assert not play(bytes(32000))
    assert not list(root.glob("clip*"))
    samples = struct.pack("<4h", -32768, 32767, 2048, -8)
    assert b"failed" in play(samples, True)
    assert b"playback requested" in play(samples*4001)
    for index, count in [(1, 4000), (2, 1)]:
        with wave.open(str(root/f"clip{index}.wav")) as wav:
            assert wav.getparams()[:4] == (1, 2, 16000, count*4)
            assert wav.readframes(count*4) == struct.pack("<4h", -16384, 16383, 1024, -4)*count
    print("PASS mono PCM, gain, silence, clip boundary, output failure and player cleanup")

    live = root / "stream"
    subprocess.run(["gcc", "-std=gnu99", "-O2", "-pthread", "-I", shared,
                    native/"test/live_speaker.c", "-o",live],check=True)
    # Keep stdin open during playback, as the viewer does between prompts.
    import io
    import threading
    with subprocess.Popen([live], cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as proc:
        pcm = samples*16000
        def supply():
            proc.stdin.write(pcm)
            proc.stdin.flush()
        writer = threading.Thread(target=supply,daemon=True)
        writer.start()
        timer = threading.Timer(9,proc.kill)
        timer.start()
        try:
            recording = proc.stdout.read(44+len(pcm))
            writer.join(1)
            assert not writer.is_alive()
            proc.stdin.close()
            assert proc.wait(2)==0, proc.stderr.read()
        finally:
            timer.cancel()
            if proc.poll() is None:
                proc.kill()
        assert b"PCM stream past one second" in proc.stderr.read()
        with wave.open(io.BytesIO(recording)) as wav:
            assert wav.getparams()[:3]==(1,2,16000)
            assert wav.readframes(64000)==struct.pack("<4h",-16384,16383,1024,-4)*16000
    print("PASS four seconds of continuous PCM, one player, ring wrap, seek and reread")
