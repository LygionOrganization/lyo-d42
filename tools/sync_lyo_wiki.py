"""Copy reviewed documentation and verified downloads to a local wiki checkout."""
from pathlib import Path
import argparse
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WIKI_PATHS = {"zh": Path("docs"), "en": Path("docs/en")}
EXAMPLE_ARCHIVE = "lyo-d42-examples.zip"


def copy_examples(wiki):
    folders = ("examples", "arduino_example", "sdk/python", "sdk/rust",
               "lib/lygion_devs", "lib/RoboCoreSupport")
    allowed = {".py", ".rs", ".ino", ".h", ".cpp", ".properties",
               ".md", ".txt", ".toml", ".lock", ".jsonl"}
    ignored = {"__pycache__", ".venv", "venv", "target", "build", "dist"}
    paths = [ROOT / name for name in ("LICENSE", "LICENSE-AGPL", "docs/LYO_D42_API.md",
                                     "docs/LYO_D42_WIFI_EN.md")]
    for folder in folders:
        for directory, subdirs, filenames in os.walk(ROOT / folder):
            subdirs[:] = [name for name in subdirs if name not in ignored and not name.endswith(".egg-info")]
            directory = Path(directory)
            teleop = directory.is_relative_to(ROOT / "examples/teleop_example")
            for filename in filenames:
                path = directory / filename
                if (path.suffix in allowed or path.name == "LICENSE"
                        or teleop and path.suffix in {".sh", ".html", ".css", ".js"}):
                    paths.append(path)

    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(paths):
            name = path.relative_to(ROOT).as_posix()
            item = zipfile.ZipInfo(f"Lyo-D42-examples/{name}", (2026, 1, 1, 0, 0, 0))
            item.compress_type = zipfile.ZIP_DEFLATED
            item.external_attr = 0o100644 << 16
            data = path.read_bytes()
            if path.suffix == ".sh":
                data = data.replace(b"\r\n", b"\n")
            archive.writestr(item, data)
    contents = buffer.getvalue()
    for prefix in WIKI_PATHS.values():
        target = wiki / prefix / "reference/robots/lyo-d42/assets"
        target.mkdir(parents=True, exist_ok=True)
        (target / EXAMPLE_ARCHIVE).write_bytes(contents)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wiki", type=Path, required=True)
    parser.add_argument("--examples-only", action="store_true", help="Update the example ZIP in both locales")
    args = parser.parse_args()
    wiki = args.wiki.resolve()
    if not (wiki / "mkdocs.yml").is_file():
        raise SystemExit("Expected an existing MkDocs wiki checkout")
    if args.examples_only:
        copy_examples(wiki)
        print(f"Updated {EXAMPLE_ARCHIVE} in both wiki locales.")
        return
    release = ROOT / ".pio/releases/1.0.0"
    manifest = json.loads((release / "manifest.json").read_text(encoding="utf-8"))
    for name, entry in manifest["artifacts"].items():
        if Path(name).name != name or hashlib.sha256((release / name).read_bytes()).hexdigest() != entry["sha256"]:
            raise SystemExit(f"Invalid release file: {name}")
    for locale, prefix in WIKI_PATHS.items():
        target = wiki / prefix / "reference/robots/lyo-d42"
        target.mkdir(parents=True, exist_ok=True)
        for p in (ROOT / "docs/lyo-wiki" / locale).glob("*.md"):
            shutil.copy2(p, target / p.name)
        figures = ROOT / "docs/lyo-wiki" / locale / "figures"
        if figures.is_dir():
            shutil.copytree(figures, target / "figures", dirs_exist_ok=True)
        assets = target / "assets"
        assets.mkdir(exist_ok=True)
        for name in (*manifest["artifacts"], "manifest.json", "SHA256SUMS.txt"):
            shutil.copy2(release / name, assets / name)
    subprocess.run([sys.executable, str(ROOT / 'tools/package_product_model.py'), '--wiki', str(wiki)], check=True)
    copy_examples(wiki)
    print("Updated local Lyo-D42 pages and verified downloads, including model assets; no deployment performed.")


if __name__ == "__main__":
    main()
