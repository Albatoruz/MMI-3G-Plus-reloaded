"""USB transport for the PC head unit: Android Open Accessory (AOA) switch + bulk pipes, like the car.

Same steps as the CIC project's aa_usb_qnx.c (and what the MMI will do):
  1. find the phone in normal mode, ask the AOA protocol version (vendor request 51),
  2. send the identity strings (52) and START (53): the phone re-enumerates as an accessory,
  3. open 18d1:2d00 (accessory) or 18d1:2d01 (accessory + adb), claim interface 0, use its bulk pipes.

Windows: needs pyusb + libusb-package. Step 1-2 go through the phone's ADB interface, which already
has Microsoft's WinUSB driver. Step 3 needs WinUSB on the accessory identity (18d1:2d00 / 2d01,
interface 0), assigned once in Device Manager; the phone's normal identity is not touched.
Nothing is written to the phone's storage: these are USB control requests only.
"""
import time

GOOGLE_VID = 0x18D1
AOA_PIDS = (0x2D00, 0x2D01)
IDS = ("Android", "Android Auto", "Android Auto", "2.0.1", "https://www.android.com/auto/", "HU-MMI3G-PC01")


def _usb():
    import usb.core
    import usb.util
    import libusb_package
    backend = libusb_package.get_libusb1_backend()
    return usb.core, usb.util, backend


def list_devices():
    core, _, be = _usb()
    out = []
    for d in core.find(find_all=True, backend=be):
        out.append((d.idVendor, d.idProduct))
    return out


def find_accessory(core, be):
    for pid in AOA_PIDS:
        d = core.find(idVendor=GOOGLE_VID, idProduct=pid, backend=be)
        if d is not None:
            return d
    return None


def _has_adb_interface(d):
    try:
        for cfg in d:
            for intf in cfg:
                if (intf.bInterfaceClass, intf.bInterfaceSubClass, intf.bInterfaceProtocol) == (0xFF, 0x42, 0x01):
                    return True
    except Exception:  # noqa: BLE001 - descriptor not readable: not ours
        return False
    return False


def switch_to_accessory(log, vid=None, pid=None):
    """Send the AOA requests to the phone. Returns True if a switch was requested."""
    core, util, be = _usb()
    acc = find_accessory(core, be)
    if acc is not None:
        # A phone left in accessory mode by an earlier session no longer reads our messages
        # (AA on the phone has closed). Reset the port so it re-enumerates and starts fresh,
        # as a head unit does after a failed or finished session.
        log("USB: phone already in accessory mode: resetting its USB port for a fresh start")
        try:
            acc.reset()
        except Exception as e:  # noqa: BLE001
            log("USB: reset: %s" % e)
        util.dispose_resources(acc)
        end = time.time() + 8
        time.sleep(1.0)
        while time.time() < end:
            if find_accessory(core, be) is not None:
                log("USB: back as accessory after reset")
                return False
            if any(_has_adb_interface(d) for d in core.find(find_all=True, backend=be)):
                log("USB: back in normal mode after reset")
                break
            time.sleep(0.3)
    cands = []
    for d in core.find(find_all=True, backend=be):
        if vid is not None and d.idVendor != vid:
            continue
        if pid is not None and d.idProduct != pid:
            continue
        if not _has_adb_interface(d):              # only Android phones (ADB interface ff/42/01)
            continue
        cands.append(d)
    for d in cands:
        try:
            ver = d.ctrl_transfer(0xC0, 51, 0, 0, 2, timeout=1000)
        except Exception as e:  # noqa: BLE001 - not an Android device, or no access
            log("USB: %04x:%04x no AOA answer (%s)" % (d.idVendor, d.idProduct, e))
            continue
        proto = ver[0] | (ver[1] << 8)
        log("USB: %04x:%04x speaks AOA protocol %d" % (d.idVendor, d.idProduct, proto))
        if proto < 1:
            continue
        for i, sval in enumerate(IDS):
            d.ctrl_transfer(0x40, 52, 0, i, sval.encode() + b"\0", timeout=1000)
        d.ctrl_transfer(0x40, 53, 0, 0, None, timeout=1000)
        util.dispose_resources(d)
        log("USB: AOA identity sent and START requested; phone re-enumerates as accessory")
        return True
    raise RuntimeError("no Android phone with USB debugging answered the AOA request (%d candidates). "
                       "Is the phone plugged in, and is no other program (adb server) holding it?" % len(cands))


def phone_state():
    """'accessory', 'normal' (Android phone with ADB interface) or 'none'."""
    core, _, be = _usb()
    if find_accessory(core, be) is not None:
        return "accessory"
    if any(_has_adb_interface(d) for d in core.find(find_all=True, backend=be)):
        return "normal"
    return "none"


class UsbTransport:
    def __init__(self, log, wait_s=5):          # retry the AOA switch soon if the phone ignored it
        core, util, be = _usb()
        self.util, self.log = util, log
        end = time.time() + wait_s
        dev = None
        while time.time() < end:
            dev = find_accessory(core, be)
            if dev is not None:
                break
            time.sleep(0.3)
        if dev is None:
            raise RuntimeError("accessory 18d1:2d00/2d01 did not appear in %d s" % wait_s)
        log("USB: accessory %04x:%04x found" % (dev.idVendor, dev.idProduct))
        try:
            dev.set_configuration()
        except Exception as e:  # noqa: BLE001 - already configured is fine on Windows
            log("USB: set_configuration: %s" % e)
        cfg = dev.get_active_configuration()
        intf = cfg[(0, 0)]
        try:
            util.claim_interface(dev, intf.bInterfaceNumber)
        except Exception as e:  # noqa: BLE001
            util.dispose_resources(dev)
            raise RuntimeError("cannot claim the accessory interface (%s). Assign the WinUSB driver to "
                               "'Android Accessory Interface' (VID_18D1&PID_2D00 or 2D01, MI_00) in Device "
                               "Manager, see docs\\PC-PROTOTYPE.md" % e)
        ep_in = ep_out = None
        for ep in intf:
            if util.endpoint_type(ep.bmAttributes) != util.ENDPOINT_TYPE_BULK:
                continue
            if util.endpoint_direction(ep.bEndpointAddress) == util.ENDPOINT_IN:
                ep_in = ep
            else:
                ep_out = ep
        if ep_in is None or ep_out is None:
            raise RuntimeError("accessory interface has no bulk pipes")
        self.dev, self.ep_in, self.ep_out = dev, ep_in, ep_out
        self.intf = intf.bInterfaceNumber
        log("USB: bulk in 0x%02x / out 0x%02x, max packet %d" % (ep_in.bEndpointAddress,
                                                                 ep_out.bEndpointAddress, ep_in.wMaxPacketSize))

    def send(self, data):
        self.ep_out.write(data, timeout=2000)

    def recv(self, timeout):
        import usb.core
        try:
            return bytes(self.ep_in.read(16384, timeout=max(1, int(timeout * 1000))))
        except usb.core.USBTimeoutError:
            return b""
        except usb.core.USBError as e:
            if getattr(e, "errno", None) in (19, 5):    # no device / I/O error: unplugged
                return None
            raise

    def close(self):
        try:
            self.util.release_interface(self.dev, self.intf)
            self.util.dispose_resources(self.dev)
        except Exception:  # noqa: BLE001
            pass
