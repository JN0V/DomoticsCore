"""Print the page the firmware serves: embed_webui.py run as PlatformIO runs
it, on a copy of webui_src, and its WEBUI_COMBINED_GZ read back from the
generated header and gunzipped. Used by app.test.js; nothing is written
in the checkout."""
import gzip
import re
import shutil
import sys
import tempfile
from pathlib import Path

WEBUI = Path(__file__).resolve().parent.parent


class Done(Exception):
    pass


class Env(dict):
    def Append(self, **_kw):
        pass


def _return(*_a):
    raise Done()


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="webui_page_") as tmp_s:
        tmp = Path(tmp_s)
        pkg = tmp / "pkg" / "DomoticsCore-WebUI"
        shutil.copytree(WEBUI / "webui_src", pkg / "webui_src")
        script = pkg / "embed_webui.py"
        shutil.copy2(WEBUI / "embed_webui.py", script)
        proj = tmp / "proj"
        (proj / "src").mkdir(parents=True)
        (proj / "src" / "main.cpp").write_text("#include <DomoticsCore/WebUI.h>\n")
        ns = {
            "__file__": str(script),
            "__name__": "embed_webui",
            "Import": lambda *_a: None,
            "Return": _return,
            "env": Env(PROJECT_DIR=str(proj)),
        }
        real_stdout = sys.stdout
        sys.stdout = sys.stderr  # the script's own log lines
        try:
            exec(compile(script.read_text(encoding="utf-8"), str(script), "exec"), ns)
        except Done:
            raise SystemExit("embed_webui.py skipped the embedding")
        finally:
            sys.stdout = real_stdout
        header = (pkg / "include" / "DomoticsCore" / "Generated" / "WebUIAssets.h").read_text()
        m = re.search(r"WEBUI_COMBINED_GZ\[\] PROGMEM = \{(.*?)\};", header, re.S)
        if not m:
            raise SystemExit("no WEBUI_COMBINED_GZ in the generated header")
        data = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-f]{2})", m.group(1)))
        sys.stdout.write(gzip.decompress(data).decode("utf-8"))


if __name__ == "__main__":
    main()
