"""Controls Android Auto on the MMI from the laptop's keyboard, over SSH (aa-hu and aakeys must be on the MMI)."""
import msvcrt, os, socket, subprocess, sys, threading
HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {"\r": "ok", "\x08": "back", "h": "home", "p": "play", "n": "next", "b": "prev", "r": "refresh", "v": "search", "s": "show", "a": "hide"}
ARROWS = {"K": "left", "M": "right", "H": "up", "P": "down"}
os.system("title Android Auto control")
def reachable():
    try: socket.create_connection(("192.168.1.1", 2222), timeout=4).close(); return True
    except OSError: return False
while not reachable():
    print("\nThe MMI does not answer. Check:\n"
          "  1. The laptop is on the car's Wi-Fi (Audi hotspot).\n"
          "  2. SSH is started: MMI on for 3 minutes, then the SD card in the LEFT slot, until it says \"SSH is ready\".\n"
          "     (Needed again after every MMI restart.)\n"
          "Press Enter to try again, Esc to close.")
    if msvcrt.getwch() == "\x1b": sys.exit()
print("Connecting, this can take up to 40 seconds ...")
awake = subprocess.Popen([sys.executable, "-I", os.path.join(HERE, "keep_awake.py"), "7200", "5"])
ssh = subprocess.Popen([r"C:\Windows\System32\OpenSSH\ssh.exe", "-F", os.path.join(HERE, "keys", "ssh_config"),
                        "-o", "BatchMode=yes", "mmi", "echo connected; exec /mnt/mediadisk/mmi3gplus/aa/aakeys"],
                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
def show():
    for line in ssh.stdout:
        t = line.decode("ascii", "replace").strip()
        if t and "debug1" not in t: print("  " + t)
    print("connection to the MMI closed")
threading.Thread(target=show, daemon=True).start()
print("Android Auto control - click this window, then:\n"
      "  Left / Right  turn the knob      Enter      press the knob\n"
      "  Up / Down     move up / down     Backspace  back\n"
      "  H home   P play/pause   N next   B previous   R redraw the picture\n"
      "  S Android Auto on the screen again (after reversing)   A Audi's menu\n"
      "  Esc closes this window (Android Auto keeps running)\n")
try:
    while ssh.poll() is None:
        c = msvcrt.getwch()
        if c == "\x1b": break
        cmd = ARROWS.get(msvcrt.getwch()) if c in ("\x00", "\xe0") else KEYS.get(c.lower())
        if cmd: ssh.stdin.write(cmd.encode() + b"\n"); ssh.stdin.flush()
    else:
        print("\nThe connection ended. Press a key to close, then start the shortcut again."); msvcrt.getwch()
finally:
    awake.terminate(); ssh.terminate()
