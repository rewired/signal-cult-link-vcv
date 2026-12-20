"""Embed the current LAN pair in the manual without embedding the manual in itself."""
import base64
import io
import zipfile


def prepare(config, *, site, project_root):
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED) as archive:
        for name in ("LAN16 - PC A.vcv", "LAN16 - PC B.vcv", "README.md", "Anleitung.md", "signal cult.vcvm"):
            archive.write(project_root / "patches/LAN16" / name, name)
        for name in ("LICENSE", "NOTICES.md"):
            archive.write(project_root / name, name)
    return {"LANZIP": "data:application/zip;base64," + base64.b64encode(stream.getvalue()).decode("ascii")}
