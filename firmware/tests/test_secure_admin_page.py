from pathlib import Path
import re
import subprocess
import tempfile
from html.parser import HTMLParser

source = Path("main/secure_admin_page.hpp").read_text()
html = source.split('R"HTML(', 1)[1].split(')HTML"', 1)[0]
js = source.split('R"JS(', 1)[1].split(')JS"', 1)[0]
class Page(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = set()
        self.scripts = []
    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if "id" in a:
            assert a["id"] not in self.ids
            self.ids.add(a["id"])
        if tag == "script":
            self.scripts.append(a.get("src"))
        assert not any(k.startswith("on") for k in a)
p = Page()
p.feed(html)
assert p.scripts == ["/admin.js"]
assert set(re.findall(r'\$\("([^"]+)"\)', js)) <= p.ids
assert "localStorage" not in js and "sessionStorage" not in js
assert "innerHTML" not in js
assert "X-CSRF-Token" in js and "same-origin" in js
assert "status.sta_ip===location.hostname" in js
for endpoint in re.findall(r'request\("([^"]+)"', js):
    assert f'"{endpoint}"' in Path("main/secure_https_probe.inc").read_text()
with tempfile.TemporaryDirectory() as d:
    script = Path(d) / "admin.js"
    script.write_text(js)
    subprocess.run(["node", "--check", str(script)], check=True)
ota = Path("main/probe_ota.inc").read_text()
assert "probe_ota_auth(req,true)" in ota
assert "probe_mutation(req,true)" in ota
assert "probe_ota_lease_alive()" in ota
assert "probe_ota_length(req)" in ota and "application/octet-stream" in ota
assert "smartusb::ota_chunk_bytes" in ota
assert 'probe_header(req,"X-OTA-Confirm","reboot")' in ota
assert 'probe_header(req,"X-OTA-Confirm","confirm")' in ota
assert "ota_select_update" in ota and "ota_reboot_allowed" in ota
assert "probe_ota_deadline_task" in ota and "120000" in ota
assert "esp_restart()" in ota and 'if(err==ESP_OK){probe_ota_clear_lease()' in ota
assert "start_usb(" not in ota and "mount_fat(" not in ota
routes = Path("main/secure_https_probe.inc").read_text()
assert '#ifdef CONFIG_SMART_USB_OTA_INTEGRATED\n        {"/api/admin/firmware/release",HTTP_POST,probe_ota_release},\n#endif' in routes
assert '#ifdef CONFIG_SMART_USB_OTA_INTEGRATED\nstatic esp_err_t probe_ota_release' in ota
assert "ExpectedImageNvs::read(expected)!=smartusb::ExpectedState::ABSENT" in ota
assert "InterlockNvs::release_from_hold()" in ota
assert 'probe_header(req,"X-OTA-PC-Ejected","yes")' in ota
assert "InterlockNvs::enter_hold_from_released()" in ota
assert "runtime_unmount_for_hold()" in ota
assert "X-OTA-Token" in js and "X-OTA-Confirm" in js
print("PASS secure admin page: DOM references, route contract, JS syntax, no browser secret storage")
print("PASS isolated OTA HTTP contract (static); no claim of target runtime validation")
