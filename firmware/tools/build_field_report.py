"""Bundle the existing V9 modules and approved CSS without requiring Node on the flashing PC."""
from pathlib import Path
import gzip
import re
import sys

ROOT = Path(__file__).resolve().parents[2]

def read(name):
    return (ROOT / name).read_text(encoding="utf-8")

def render(preview=False):
    mockup = read("docs/mockups/smart-usb-manager.html")
    style = re.search(r"<style>[\s\S]*?</style>", mockup)
    compact = re.search(r'<style id="final-header-layout">[\s\S]*?</style>', mockup)
    assert style and compact, "missing approved CSS or compact header layout"
    paths = [
        "report-manager/src/tl2310.mjs", "report-manager/src/report.mjs",
        "report-manager/src/cumulative.mjs", "report-manager/src/archive.mjs",
        "report-manager/src/raw-corrections.mjs",
        "report-manager/collab/app.js", "report-manager/collab/archive-ui.js",
        "report-manager/field/device.js",
    ]
    parts = []
    for path in paths:
        code = read(path)
        code = re.sub(r'^import \{[^\n]+\} from "\./(?:tl2310|report|cumulative)\.mjs";\n', "", code, flags=re.M)
        code = re.sub(r"^export (?=(?:const|function|async function) )", "", code, flags=re.M)
        if re.search(r"</script", code, re.I):
            raise ValueError(f"Unexpected closing script: {path}")
        parts.append(code)
    if preview:
        parts.insert(0, read("report-manager/field-preview/transport.js"))
        parts.append(read("report-manager/field-preview/controls.js"))
    template = read("report-manager/collab/template.html")
    for marker in ("<!-- MOCKUP_STYLE -->", "<!-- CORE_SCRIPT -->"):
        assert template.count(marker) == 1
    return template.replace("<!-- MOCKUP_STYLE -->", style.group() + "\n" + compact.group()).replace(
        "<!-- CORE_SCRIPT -->", '<script type="module">\n' + "\n".join(parts) + "\n</script>")

def main():
    out = Path(sys.argv[1])
    preview = len(sys.argv) == 3 and sys.argv[2] == "--preview"
    if len(sys.argv) > 2 and not preview:
        raise SystemExit("usage: build_field_report.py OUTPUT [--preview]")
    if preview and out.suffix != ".html":
        raise SystemExit("Preview requires HTML output; never embed in firmware")
    html = render(preview=preview).encode("utf-8")
    if out.suffix == ".html":
        content = html
    else:
        compressed = gzip.compress(html, mtime=0)
        content = ("#pragma once\nstatic const unsigned char field_report_gzip[] = {\n"
                   + ",\n".join(",".join(str(b) for b in compressed[i:i+24])
                               for i in range(0, len(compressed), 24))
                   + "\n};\n").encode("ascii")
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_bytes() != content:
        out.write_bytes(content)
if __name__ == "__main__":
    main()
