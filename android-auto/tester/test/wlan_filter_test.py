"""Simulate pfctl in a private directory. No system firewall commands."""
from pathlib import Path
import tempfile
import subprocess

helper = Path(__file__).resolve().parents[1] / "mmi/wlan_filter.sh"
with tempfile.TemporaryDirectory() as tmp:
    wd = Path(tmp)
    script = wd / "filter"
    script.write_text(helper.read_text().replace("pfctl ", "./fake-filter "))
    fake = wd / "fake-filter"
    fake.write_text("""#!/bin/sh
case "$1" in
    -sr) cat active ;;
    -n) test ! -f invalid ;;
    -R) cp "$3" active ;;
    *) exit 2 ;;
esac
""")
    fake.chmod(0o700)
    def run(action, success=True):
        result = subprocess.run(["sh", script, action], cwd=wd)
        assert (result.returncode == 0) == success
    active = wd / "active"
    for block in ("block in on uap0", "block drop in on uap0 all"):
        original = "pass out all keep state\n" + block + "\n"
        active.write_text(original)
        run("open")
        assert "from 192.168.1.101 to 192.168.1.1 port = 7000" in active.read_text()
        other = "pass in on lo0 all\n"
        active.write_text(active.read_text() + other)
        run("close")
        run("close")
        assert active.read_text() == original + other
        active.write_text(original)
        (wd / "invalid").touch()
        run("open", False)
        run("close")
        assert active.read_text() == original
        (wd / "invalid").unlink()
        run("open")
        active.write_text(original)
        run("close")
        assert active.read_text() == original
    print("PASS scoped rule, validation failure, concurrent changes and cleanup")
