"""Keeps the laptop's Wi-Fi radio awake while talking to the MMI: sends a tiny UDP packet to the MMI
(port 9, dropped by its firewall) every few ms. usage: python keep_awake.py SECONDS [INTERVAL_MS]"""
import socket, sys, time
end = time.time() + float(sys.argv[1]); gap = float(sys.argv[2]) / 1000 if len(sys.argv) > 2 else 0.01
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setblocking(False)
while time.time() < end:
    try: s.sendto(b"\0", ("192.168.1.1", 9))
    except OSError: pass
    time.sleep(gap)
