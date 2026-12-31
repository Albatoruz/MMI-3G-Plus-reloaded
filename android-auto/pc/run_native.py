"""Run the native aa-hu.exe on the PC with the same helpers as hu.py: live video window (view_pipe.py,
keys = knob), prompts/system sounds on the PC speakers (ffplay), PC microphone for the assistant (ffmpeg,
only while the phone has the microphone open). Captures go to pc/capture/native-<time>/.

    .venv\\Scripts\\python.exe run_native.py [--loop] [--seconds N] [--no-mic] [--mute]
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from hu import FFMPEG, FFPLAY, ADB      # noqa: E402
import mic_in                           # noqa: E402

NATIVE = os.path.join(HERE, "..", "native", "out", "pc")
EXE = os.path.join(NATIVE, "aa-hu.exe")


def q(s):
    return '"%s"' % s


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--loop", action="store_true")
    ap.add_argument("--seconds", type=int, default=0)
    ap.add_argument("--no-mic", action="store_true")
    ap.add_argument("--mute", action="store_true")
    ap.add_argument("--view", default="car", choices=("car", "full"))
    ap.add_argument("--cluster", action="store_true", help="also ask the phone for the cluster map video (saved as cluster.h264)")
    ap.add_argument("--cluster-rate", type=float, default=0, help="at most N cluster pictures a second (0 = as the phone sends)")
    a = ap.parse_args()
    cap = os.path.join(HERE, "capture", "native-" + time.strftime("%Y%m%d-%H%M%S"))
    os.makedirs(cap, exist_ok=True)
    subprocess.run([ADB, "kill-server"], capture_output=True)       # adb holds the phone's WinUSB interface
    play = q(FFPLAY) + (" -hide_banner -loglevel quiet -nodisp -probesize 32 -analyzeduration 0 -flags low_delay"
                        " -f s16le -ar 16000 -ch_layout mono -i -")
    args = [EXE, "--capture", cap, "--cert", "certs/jvc",
            "--video-cmd", "%s %s %s --view %s" % (q(sys.executable), q(os.path.join(HERE, "view_pipe.py")),
                                                   q(os.path.join(cap, "viewer")), a.view)]
    if not a.mute:
        args += ["--speech-cmd", play, "--system-cmd", play]
    if not a.no_mic:
        dev, name = mic_in.find_microphone(FFMPEG)
        if dev:
            args += ["--mic-cmd", "%s -hide_banner -loglevel error -f dshow -audio_buffer_size 20 -i %s "
                                  "-ac 1 -ar 16000 -f s16le -" % (q(FFMPEG), q("audio=" + dev))]
            print("microphone:", name)
    if a.cluster:
        args += ["--cluster-video", cap]
        if a.cluster_rate:
            args += ["--cluster-rate", str(a.cluster_rate)]
    if a.loop:
        args.append("--loop")
    if a.seconds:
        args += ["--seconds", str(a.seconds)]
    print("capture:", cap)
    sys.exit(subprocess.call(args, cwd=NATIVE))


if __name__ == "__main__":
    main()
