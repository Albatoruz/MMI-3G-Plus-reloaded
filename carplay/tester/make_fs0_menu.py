"""Build the interactive backup card with Pillow and DejaVu Sans."""
from itertools import groupby
from pathlib import Path
import struct
import sys

from PIL import Image, ImageDraw, ImageFont
from card_common import autorun, cksum, script


def page(n, combined=False, wired=False):
    im = Image.new("RGB", (800, 480), "#10161e")
    d = ImageDraw.Draw(im)

    def label(x, y, text, size, color="#f4f7fa"):
        font = ImageFont.truetype("DejaVuSans.ttf", size)
        assert x + d.textlength(text, font) < 800
        d.text((x, y), text, color, font)

    accent = "#ff574b"
    muted = "#b5c5d5"
    label(44, 30, "MMI  3G PLUS     /     SD MENU" if combined else "MMI  3G PLUS     /     SD BACKUP", 19, muted)
    d.rectangle((44, 74, 755, 76), accent)
    menu = combined and n in (0, 1, 13, 14)
    if wired and (menu or n in (25,26)):
        selected = {0:0,1:1,13:2,25:2,26:2,14:3}[n]
        names = ("Close","Extract FS0",
                 "Install CarPlay","Install Android Auto")
        for i,name in enumerate(names):
            y = 90 + i*62
            d.rectangle((44,y,755,y+47), "#b52d29" if i==selected else "#243140")
            label(68,y+6,name,25)
        label(44,360,("Return to Audi","Save a private flash image on the card",
              "Install or replace wired CarPlay",
              "Separate permanent installer")[selected],20,muted)
    elif wired and n in (22,23,24):
        label(44, 92, "CarPlay is installed", 33)
        for i, name in enumerate(("Cancel", "Start installed CarPlay", "Reinstall CarPlay...")):
            y = 154 + i*62
            d.rectangle((44,y,755,y+52), "#b52d29" if i==n-22 else "#243140")
            label(68,y+8,name,25)
        label(44,364,("Return to the SD menu", "Start from the media disk without changing startup.",
                      "Review the installation before confirming.")[n-22],20,muted)
    elif wired and n in (19,20,21):
        label(44,103,("CarPlay installed","CarPlay removed","CarPlay action failed")[n-19],34)
        label(44,180,("Restart the MMI, then hold BACK for 2 seconds.",
              "Audi startup restored. Restart the MMI.",
              "Read status.txt on the card before retrying.")[n-19],22)
        label(44,260,"Wait for the Audi menu before removing the card.",20,muted)
    elif menu:
        for i, name in enumerate(("Close", "Extract FS0", "Launch CarPlay", "Install Android Auto")):
            y = 95 + i * 64
            d.rectangle((44, y, 755, y + 56), "#b52d29" if (0, 1, 13, 14)[i] == n else "#243140")
            label(68, y + 9, name, 27)
        label(44, 361, ("Return to Audi", "Audi returns during copy. Leave SD inserted.", "Wired via AMI to USB" if wired else "CarPlay options",
                        "Permanent installation on the MMI")[(0, 1, 13, 14).index(n)], 21, muted)
    elif n in (15, 16):
        label(44, 95, "Install Android Auto?", 34)
        label(44, 158, "This changes the MMI startup files. Keep a rescue card ready.", 21)
        for i, name in enumerate(("Cancel", "Confirm installation")):
            y = 225 + i * 68
            d.rectangle((44, y, 755, y + 58), "#b52d29" if i + 15 == n else "#243140")
            label(68, y + 10, name, 25)
    elif not wired and n in (25, 26, 31, 32, 33, 34):
        installed = n in (26, 33, 34)
        selected = 2 if n < 31 else (n - 31) % 2
        label(44, 88, "CarPlay", 32)
        action = "Remove CarPlay" if installed else "Install CarPlay"
        for i, name in enumerate(("Wireless connection test", "Launch wired CarPlay", action)):
            y = 145 + i * 64
            d.rectangle((44, y, 755, y + 56), "#b52d29" if i == selected else "#243140")
            label(68, y + 10, name, 25)
        label(44, 355, ("Test the hotspot with Safari", "Connect via AMI USB",
              "Remove receiver from the media disk" if installed else "Save receiver to the media disk")[selected], 21, muted)
    elif n in (27, 28, 29, 30):
        remove = not wired and n >= 29
        label(44, 95, "Remove CarPlay?" if remove else "Install CarPlay?", 34)
        label(44, 152, "Keep power on and leave the SD card inserted.", 22)
        if wired:
            label(44, 187, "Restore Audi startup and delete the installed app." if remove else
                  "Replaces existing CarPlay and changes Audi startup.", 21, muted)
        else:
            label(44, 187, "Only the CarPlay folder is removed." if remove else
                  "Launch from SD. Wireless is still a connection test.", 21, muted)
        for i, name in enumerate(("Cancel", "Confirm removal" if remove else "Confirm installation")):
            y = 230 + i * 68
            d.rectangle((44, y, 755, y + 58), "#b52d29" if i == (n-27)%2 else "#243140")
            label(68, y + 10, name, 25)
    elif n in (19, 20):
        label(44, 99, "CarPlay", 37)
        for i, name in enumerate(("Wireless connection test", "Launch wired CarPlay")):
            y = 172 + i * 72
            d.rectangle((44, y, 755, y + 60), "#b52d29" if i + 19 == n else "#243140")
            label(68, y + 10, name, 25)
        label(44, 336, "Test the Audi hotspot with Safari" if n == 19 else "Connect via AMI USB", 22, muted)
    elif n == 24:
        label(44, 104, "Waiting for Audi WLAN", 36)
        label(44, 190, "Waiting for the hotspot at 192.168.1.1", 25)
        label(44, 338, "BACK returns to Audi", 22, muted)
    elif n == 21:
        label(44, 98, "Wireless connection test", 34)
        label(44, 166, "Join the Audi WLAN on your iPhone. Open Safari at", 24)
        label(44, 222, "http://192.168.1.1:7000/", 36)
        label(44, 333, "Phone IP 192.168.1.101    /    BACK exits", 21, muted)
    elif n in (22, 23):
        label(44, 112, "WLAN test passed" if n == 22 else "WLAN test incomplete", 35)
        label(44, 190, "Browser connected to the MMI." if n == 22 else "Check WLAN and wireless.log on the SD card.", 23)
        label(44, 337, "BACK returns to Audi", 22, muted)
    elif wired and 31 <= n <= 39:
        title, action, detail = {
            31: ("Preparing pairing", "The MMI is preparing a new pairing record.", "Keep the phone unlocked. This may take a few minutes."),
            32: ("Unlock your iPhone", "Unlock the phone and keep it connected.", "Watch for a Trust prompt."),
            33: ("Waiting for Trust", "Accept Trust on the unlocked iPhone if prompted.", "Enter your passcode on the phone if asked."),
            34: ("Opening CarPlay service", "Keep your iPhone connected and unlocked.", "Allow CarPlay on the phone if asked."),
            35: ("iPhone detected", "Switching the AMI USB connection to CarPlay.", "Leave your iPhone connected and unlocked."),
            36: ("Connecting to iPhone", "The MMI is opening the USB connection.", "Keep the phone connected and unlocked."),
            37: ("Waiting for USB access", "Disconnect and reconnect the iPhone data cable.", "Make sure Android Auto is no longer running."),
            38: ("Starting CarPlay", "Allow CarPlay on your iPhone if prompted.", "The connection uses the USB cable."),
            39: ("CarPlay could not start", "Check the cable and the prompts on your iPhone.", "Press BACK and try connecting again.")
        }[n]
        label(44, 104, title, 36)
        label(44, 191, action, 24)
        label(44, 242, detail, 23, muted)
        label(44, 340, "BACK or MENU returns to Audi", 22, muted)
    elif n == 18:
        label(44, 104, "Waiting for CarPlay", 38)
        label(44, 191, "Connect your unlocked iPhone to the AMI USB port.", 24)
        label(44, 242, "Check your phone for a connection prompt.", 23, muted)
        label(44, 340, "BACK or MENU returns to Audi", 22, muted)
    elif n == 17:
        label(44, 100, "CarPlay credentials missing", 34)
        label(44, 184, "Place certificate.p7b and identity.pk8 in MFI on the card.", 22)
        label(44, 330, "Press the knob to return", 22, muted)
    else:
        label(44, 94, "Extract FS0", 40)
    if menu or n >= 13:
        pass
    elif n < 2:
        label(44, 165, "Audi returns during copy. Leave SD inserted.", 23)
        for i, name in enumerate(("Close", "Extract FS0")):
            y = 218 + i * 70
            d.rectangle((44, y, 755, y + 61), "#b52d29" if i == n else "#243140")
            label(68, y + 11, name, 27)
        label(44, 365, "Turn to choose    /    Press to select    /    BACK to exit", 20, muted)
    elif n <= 10:
        label(44, 187, "Verifying copy" if n == 10 else f"Copied {(n-2)*16} of 128 MiB", 30)
        d.rectangle((44, 262, 755, 278), "#344557")
        if n > 2:
            d.rectangle((44, 262, 43 + (n-2)*89, 278), accent)
        label(44, 321, "Keep power on and leave the SD card inserted.", 24)
    else:
        ok = n == 11
        label(44, 192, "Backup complete" if ok else "Backup stopped", 34, "#68ddb0" if ok else accent)
        label(44, 256, "128 MiB saved. Both checksums match." if ok else "Check status.txt on the card before retrying.", 24)
        label(44, 355, "Press BACK to close", 20, muted)
    label(44, 416, "If you bought this software, you have been scammed.", 16, muted)
    label(44, 438, "It is non-commercial and free for everyone.", 16, muted)
    return im


def pages(combined=False, wired=False):
    if wired:
        # Reserve the original page numbers used by the wired viewer.
        return encode_pages(40, lambda n: page(n, True, True))
    return encode_pages(35 if combined else 13, lambda n: page(n, combined))


def encode_pages(count_pages, render):
    data = bytearray()
    offsets = []
    for n in range(count_pages):
        im = render(n).quantize(64, dither=Image.Dither.NONE)
        offsets.append(8 + 4 * count_pages + len(data))
        pal = im.getpalette()
        for i in range(0, 768, 3):
            data.extend(bytes(pal[i:i+3]).ljust(3, b"\0")[::-1] + b"\xff")
        for color, pixels in groupby(im.tobytes()):
            length = sum(1 for _ in pixels)
            while length:
                count = min(length, 255)
                data.extend((count, color))
                length -= count
    return struct.pack(f"<4s{count_pages + 1}I", b"AAPG", count_pages, *offsets) + data


def build(view, card):
    files = {"VIEW": ("bin/cp-view", view.read_bytes()),
             "PAGES": ("fs0-pages.bin", pages()),
             "COPY": ("extract.sh", script("fs0_backup.sh", {}))}
    card.mkdir(parents=True, exist_ok=False)
    (card / "bin").mkdir()
    for name, data in files.values():
        (card / name).write_bytes(data)
    sums = {key: cksum(data) for key, (_, data) in files.items()}
    sums.update(MANAGE="", FILTER="", PROBE="", PROBE_LAUNCH="", AAENTRY="", COMMON="", MANIFEST="")
    (card / "run.sh").write_bytes(script("fs0_menu.sh", sums))
    (card / "fs0-backup.tag").write_text("Interactive FS0 backup\n")
    (card / "copie_scr.sh").write_bytes(autorun(script("launcher.sh", {})))


if __name__ == "__main__":
    build(Path(sys.argv[1]), Path(sys.argv[2]))
