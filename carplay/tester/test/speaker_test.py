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

    import math
    import os
    sbc = native.parent/"third_party/libsbc"
    live = root / "stream"
    subprocess.run(["gcc", "-std=gnu99", "-O2", "-pthread", "-I", shared,
                    "-I", sbc, native/"test/live_speaker.c", sbc/"sbc.c", sbc/"bits.c", "-o",live],check=True)
    # Keep stdin open during playback, as the viewer does between prompts.
    import threading
    with subprocess.Popen([live], cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as proc:
        pcm = struct.pack("<64000h", *(int(12000*math.sin(math.pi*i/8)) for i in range(64000)))
        frames = 4*44100//128
        def supply():
            proc.stdin.write(pcm)
            proc.stdin.flush()
        writer = threading.Thread(target=supply,daemon=True)
        writer.start()
        timer = threading.Timer(9,proc.kill)
        timer.start()
        try:
            recording = proc.stdout.read(frames*120)
            writer.join(1)
            assert not writer.is_alive()
            proc.stdin.close()
            assert proc.wait(2)==0, proc.stderr.read()
        finally:
            timer.cancel()
            if proc.poll() is None:
                proc.kill()
        assert b"SBC stream past one second" in proc.stderr.read()
        assert len(recording) == frames*120
        assert all(recording[i:i+3] == bytes([0x9c,0xb9,54]) for i in range(0,len(recording),120))
        # Verify the full bitstream independently, including ring wrap.
        decoded = subprocess.check_output([os.environ.get("FFMPEG","ffmpeg"),"-v","error","-xerror",
            "-f","sbc","-i","pipe:0","-f","s16le","pipe:1"],input=recording,timeout=8)
        assert len(decoded)==frames*128*4
        mono = struct.unpack("<%dh" % (len(decoded)//2),decoded)[::2]
        for i in range(1000,len(mono)-4410,4410):
            chunk = mono[i:i+4410]
            assert 5200 < max(chunk) < 7200
            assert 98 <= sum(a<0<=b for a,b in zip(chunk,chunk[1:])) <= 102
    print("PASS one SBC player, 512-byte reads, ring wrap and four seconds of decoded 1 kHz audio")

    fallback = subprocess.run([live], cwd=root, input=samples*800, timeout=3, check=True,
                              env=dict(os.environ,REJECT_STREAM="1"), capture_output=True)
    assert b"SBC attach failed" in fallback.stderr and b"SBC stream fallback" in fallback.stderr
    assert b"PCM media playback requested" in fallback.stderr
    assert not (root/"carplay.wav").exists()
    print("PASS SBC refusal reports fallback and releases clip player")
