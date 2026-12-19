from pathlib import Path
import base64, json, html, re

docs = Path(__file__).resolve().parent
root = docs.parent
manifest = json.loads((root / "plugin.json").read_text(encoding="utf-8"))
def uri(path, mime):
    return "data:" + mime + ";base64," + base64.b64encode(path.read_bytes()).decode("ascii")

source = (docs / "guide.in.html").read_text(encoding="utf-8")
assets = {name: uri(docs / (name + ".png"), "image/png") for name in ("dark","light","offline","offline-dark")}
assets.update(version=manifest["internalVersion"], abi=manifest["version"],
              font=uri(docs / "Oxanium-SemiBold.ttf", "font/ttf"),
              logo=uri(root / "res/brand/signal-cult-dark.svg", "image/svg+xml"),
              ofl=html.escape((docs / "Oxanium-OFL.txt").read_text(encoding="utf-8")))
panels = {m["slug"].lower(): {theme: uri(docs / (m["slug"].lower() + "-" + theme + ".png"), "image/png")
          for theme in (("light","dark") if m["slug"]=="Plate" else ("light","dark","offline","offline-dark"))} for m in manifest["modules"]}
assets["modules_css"] = (docs / "modules.css").read_text(encoding="utf-8")
assets["modules_js"] = (docs / "modules.js").read_text(encoding="utf-8").replace("@@CAPTURES@@", json.dumps(panels))
for name, value in assets.items():
    source = source.replace("@@" + name + "@@", value)
assert not re.search(r"@@[\w-]+@@", source)
(root / "Signal Cult Link.html").write_text(source, encoding="utf-8")
