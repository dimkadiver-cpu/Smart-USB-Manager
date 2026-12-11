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
print("PASS secure admin page: DOM references, route contract, JS syntax, no browser secret storage")
