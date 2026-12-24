"""Prints only length and CRC-32 of the password Windows saved for the car's Wi-Fi (never the password), to compare with nwspeek on the MMI."""
import subprocess, re, zlib, sys
f = lambda *a: subprocess.run(["netsh", "wlan", "show", *a], capture_output=True).stdout.decode("oem", "replace")
ssid = re.search(r"^\s+SSID\s+: (.+?)\s*$", f("interfaces"), re.M)
if not ssid: sys.exit("not on a Wi-Fi")
k = re.search(r"Key Content\s+: (.+?)\s*$", f("profile", "name=" + ssid.group(1), "key=clear"), re.M)
if not k: sys.exit("no saved password")
b = k.group(1).encode(); print("Wi-Fi %s: password length %d, crc %08x" % (ssid.group(1), len(b), zlib.crc32(b)))
