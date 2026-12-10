"""Tests for rootfs/usr/local/sbin/aiglass-firstboot (run: python3 -m pytest os/tests)."""
import configparser
import importlib.machinery
import importlib.util
import os
from pathlib import Path

import pytest

SCRIPT = Path(__file__).resolve().parents[1] / "rootfs/usr/local/sbin/aiglass-firstboot"


def load(root: Path):
    os.environ["AIGLASS_ROOT"] = str(root)
    os.environ["AIGLASS_NO_SYSTEM"] = "1"
    loader = importlib.machinery.SourceFileLoader("fb", str(SCRIPT))
    spec = importlib.util.spec_from_loader("fb", loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


@pytest.fixture
def root(tmp_path):
    (tmp_path / "boot/firmware").mkdir(parents=True)
    (tmp_path / "boot/firmware/cmdline.txt").write_text(
        "console=serial0,115200 console=tty1 root=PARTUUID=abcd-02 rootwait quiet cfg80211.ieee80211_regdom=GB\n")
    (tmp_path / "var/lib/NetworkManager").mkdir(parents=True)
    (tmp_path / "var/lib/NetworkManager/NetworkManager.state").write_text("[main]\nWirelessEnabled=false\n")
    return tmp_path


def write_cfg(root, text, bom=False, crlf=False):
    if crlf:
        text = text.replace("\n", "\r\n")
    data = text.encode()
    if bom:
        data = b"\xef\xbb\xbf" + data
    (root / "boot/firmware/aiglass.toml").write_bytes(data)


def conns(root):
    d = root / "etc/NetworkManager/system-connections"
    return sorted(d.glob("aiglass-*.nmconnection")) if d.exists() else []


def parse(p):
    cp = configparser.ConfigParser(interpolation=None)
    cp.read_string(p.read_text())
    return cp


def test_template_is_placeholder_only(root):
    tmpl = (SCRIPT.parents[3] / "boot/firmware/aiglass.toml").read_text()
    write_cfg(root, tmpl)
    fb = load(root)
    assert fb.main() == 0
    assert conns(root) == []
    assert "regdom=KR" in (root / "boot/firmware/cmdline.txt").read_text()
    assert "regdom=GB" not in (root / "boot/firmware/cmdline.txt").read_text()
    assert "WirelessEnabled=true" in (root / "var/lib/NetworkManager/NetworkManager.state").read_text()


def test_single_and_multi_networks_with_bom_crlf(root):
    write_cfg(root, '''
[wifi]
country = "kr"
ssid = "원재폰"
password = "pa ss;word\\\\x"

[[wifi.networks]]
ssid = "HomeWiFi"
password = "home-password"

[[wifi.networks]]
ssid = "Cafe Open"
password = ""
hidden = true
''', bom=True, crlf=True)
    fb = load(root)
    assert fb.main() == 0
    files = conns(root)
    assert [f.name for f in files] == ["aiglass-1.nmconnection", "aiglass-2.nmconnection", "aiglass-3.nmconnection"]
    for f in files:
        assert oct(f.stat().st_mode & 0o777) == "0o600"
    c1 = parse(files[0])
    assert c1["wifi"]["ssid"] == "".join(f"{b};" for b in "원재폰".encode())
    assert c1["wifi-security"]["psk"] == "pa ss;word\\\\x"  # backslash escaped for GKeyFile
    assert c1["connection"]["autoconnect-priority"] == "100"
    c2 = parse(files[1])
    assert c2["wifi"]["ssid"] == "HomeWiFi" and c2["connection"]["autoconnect-priority"] == "99"
    c3 = parse(files[2])
    assert c3["wifi"]["hidden"] == "true" and "wifi-security" not in c3
    assert c3["wifi"]["ssid"] == "Cafe Open"
    # uuid stable across runs
    u = c1["connection"]["uuid"]
    (root / "var/lib/aiglass-os/wifi.sha256").unlink()
    assert fb.main() == 0
    assert parse(conns(root)[0])["connection"]["uuid"] == u


def test_unchanged_is_noop_and_change_rewrites(root):
    write_cfg(root, '[wifi]\ncountry="KR"\nssid="A"\npassword="12345678"\n')
    fb = load(root)
    fb.main()
    f = conns(root)[0]
    mtime = f.stat().st_mtime_ns
    assert fb.main() == 0
    assert f.stat().st_mtime_ns == mtime
    write_cfg(root, '[wifi]\ncountry="KR"\nssid="B"\npassword="12345678"\n')
    fb.main()
    assert parse(conns(root)[0])["wifi"]["ssid"] == "B"
    assert len(conns(root)) == 1


def test_bad_inputs_dont_crash(root):
    fb = load(root)
    write_cfg(root, '[wifi\nssid=')
    assert fb.main() == 1
    write_cfg(root, '[wifi]\nssid="A"\npassword="short"\n')
    assert fb.main() == 1
    write_cfg(root, '[wifi]\ncountry="Korea"\nssid="A"\npassword="12345678"\n')
    assert fb.main() == 1
    (root / "boot/firmware/aiglass.toml").unlink()
    assert fb.main() == 0


def test_placeholder_password_skipped(root):
    write_cfg(root, '[wifi]\nssid="RealNet"\npassword="********"\n')
    fb = load(root)
    assert fb.main() == 0
    assert conns(root) == []
