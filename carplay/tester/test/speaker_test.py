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
