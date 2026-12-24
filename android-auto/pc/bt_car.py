"""Trial: the CAR's own Bluetooth announces Android Auto. bt_car.py [--seconds N] | --undo | --check
Copies aa-bt to the MMI's memory, runs it over SSH and hands it the hotspot's details through the connection (never printed, never stored)."""
import subprocess, sys, re, os, argparse
C = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/"); B = r"C:\Windows\System32\OpenSSH" + "\\"; CFG = C + "/car/keys/ssh_config"
def own_wifi():
    f = lambda *a: subprocess.run(["netsh", "wlan", "show", *a], capture_output=True).stdout.decode("oem", "replace")
    i = f("interfaces"); ssid = re.search(r"^\s+SSID\s+: (.+?)\s*$", i, re.M); bssid = re.search(r"BSSID\s+: (\S+)", i)
    if not ssid or not ssid.group(1).startswith("Audi"): sys.exit("The laptop is not on the car's Wi-Fi (its name starts with Audi)")
    k = re.search(r"Key Content\s+: (.+?)\s*$", f("profile", "name=" + ssid.group(1), "key=clear"), re.M)
    if not k: sys.exit("Windows has no saved password for the car's Wi-Fi")
    return ssid.group(1), k.group(1), bssid.group(1).upper()
a = argparse.ArgumentParser(); a.add_argument("--seconds", type=int, default=240); a.add_argument("--undo", action="store_true"); a.add_argument("--check", action="store_true"); a = a.parse_args()
w = own_wifi()
if a.check: print("details found: name yes, password %s, address %s" % ("yes" if len(w[1]) >= 8 else "NO", "yes" if len(w[2]) == 17 else "NO")); sys.exit()
ka = subprocess.Popen([sys.executable, "-I", C + "/car/keep_awake.py", str(a.seconds + 30), "5"], stdout=subprocess.DEVNULL)
try:
    r = subprocess.run([B + "scp.exe", "-F", CFG, "-o", "BatchMode=yes", C + "/native/out/qnx/aa-bt", "mmi:/fs/tmpfs/aa-bt"], capture_output=True)
    if r.returncode: sys.exit("copy failed")
    cmd = "grep K0942_4 /dev/shmem/sw_trainname.txt > /dev/null || { echo 'not the K0942_4 MMI: nothing done'; exit 1; }; chmod 755 /fs/tmpfs/aa-bt; P=$(pidin -F '%a %n' | grep PSSBSSProcess | sed -n '1s/^ *\\([0-9]*\\).*/\\1/p'); exec /fs/tmpfs/aa-bt $P " + ("undo" if a.undo else str(a.seconds))
    p = subprocess.Popen([B + "ssh.exe", "-F", CFG, "-o", "BatchMode=yes", "-o", "ConnectTimeout=20", "-o", "ServerAliveInterval=5", "mmi", cmd], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    p.stdin.write(("\n".join(w) + "\n").encode()); p.stdin.flush()
    for l in p.stdout:
        l = l.decode("latin1").rstrip()
        if "debug1" not in l and "read arg" not in l: print(l, flush=True)
    print("ended with", p.wait())
finally: ka.kill()
