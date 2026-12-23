"""A plain SSH window to the MMI (root), with the laptop's Wi-Fi kept awake."""
import os, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); os.system("title MMI SSH")
print("SSH to the MMI. You are root there: only run commands you know. 'exit' closes.\nConnecting, up to 40 seconds ...")
awake = subprocess.Popen([sys.executable, "-I", os.path.join(H, "keep_awake.py"), "7200", "5"])
try: rc = subprocess.call([r"C:\Windows\System32\OpenSSH\ssh.exe", "-t", "-F", os.path.join(H, "keys", "ssh_config"), "-o", "ConnectTimeout=20", "mmi"])
finally: awake.terminate()
if rc: input("\nNo connection, or it ended. Laptop on Audi hotspot? SSH started from the SD card (LEFT slot) after the last MMI restart?\nPress Enter to close.")
