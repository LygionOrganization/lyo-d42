"""Package a locally built Lyo-D42 final software release; never flash or publish."""
from pathlib import Path
import hashlib
import json
import zipfile

ROOT = Path(__file__).resolve().parents[1]
RELEASE = json.loads((ROOT / "release.json").read_text(encoding="utf-8"))
VERSION = RELEASE["version"]
OUT = ROOT / ".pio/releases" / VERSION
SKIP = {".git", ".pio", ".vscode", "__pycache__", "node_modules", "target", "build", "dist", ".venv", "venv"}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sources(folder):
    return sorted(p for p in folder.rglob("*") if p.is_file()
                  and not any(part in SKIP or part.endswith(".egg-info") for part in p.relative_to(folder).parts)
                  and p.suffix not in {".pyc", ".pyo"})


def archive(kind, files, base, prefix, extra=None):
    path = OUT / f"Lyo-D42-{VERSION}-{kind}.zip"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(files):
            z.write(p, prefix + p.relative_to(base).as_posix())
        for name, data in (extra or {}).items():
            z.writestr(prefix + name, data)
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        assert not any(SKIP.intersection(Path(n).parts) for n in z.namelist())
    return {"bytes": path.stat().st_size, "sha256": digest(path)}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    build = ROOT / ".pio/build/esp32-s3-devkitc-1-n8r8"
    inputs = [ROOT / "release.json", ROOT / "platformio.ini", ROOT / "tools/pio_python_path.py"]
    for folder in ("src", "include", "lib"):
        inputs.extend(sources(ROOT / folder))
    app = build / "firmware.bin"
    if not app.exists():raise SystemExit("Build the firmware and download tool before packaging.")
    if not (ROOT / "sdk/rust/Cargo.lock").exists():
        raise SystemExit("Validate the Rust SDK and generate Cargo.lock before packaging.")
    offsets = {"bootloader.bin": "0x0", "partitions.bin": "0x8000", "boot_app0.bin": "0xE000", "firmware.bin": "0x10000"}
    tool_root = ROOT / ".pio/flasher-payload"
    tool_zip = OUT / f"Lyo-D42-{VERSION}-download-tool-windows.zip"
    tool_manifest = json.loads((tool_root / "manifest.json").read_text(encoding="utf-8"))
    if not tool_zip.is_file():raise SystemExit("Run tools/package_download_tool.py first")
    standalone = OUT / "Lyo-D42-Download-Tool.exe"
    with zipfile.ZipFile(tool_zip) as bundle:
        if json.loads(bundle.read("embedded-manifest.json")) != tool_manifest:
            raise SystemExit("Rebuild the Windows downloader with the current firmware")
        if hashlib.sha256(bundle.read(standalone.name)).hexdigest() != digest(standalone):
            raise SystemExit("Windows ZIP and standalone executable differ")
    for name, expected in tool_manifest["source_files"].items():
        if digest(ROOT/name)!=expected:raise SystemExit("Download tool is stale: "+name)
    for p in inputs:
        if tool_manifest["source_files"].get(p.relative_to(ROOT).as_posix())!=digest(p):
            raise SystemExit("Build inputs are newer than the download tool: "+p.name)
    image_paths={n:(tool_root/"bin"/n) for n in offsets}
    for n in ("bootloader.bin","partitions.bin","firmware.bin"):
        if digest(image_paths[n])!=digest(build/n):raise SystemExit("Download tool firmware is stale")
    manifest = {"product": "Lyo-D42", "version": VERSION, "release_status": "final",
                "hardware_validated": RELEASE["hardware_validated"], "hardware_checks": RELEASE.get("hardware_checks",{}), "max_speed_mps": RELEASE["max_speed_mps"], "board": "ESP32-S3 8MB flash / 8MB OPI PSRAM",
                "firmware": {name: {"offset": offset, "bytes": image_paths[name].stat().st_size,
                                    "sha256": digest(image_paths[name])} for name, offset in offsets.items()},
                "build_inputs": {p.relative_to(ROOT).as_posix(): digest(p) for p in sorted(inputs)}}
    artifacts = {}
    fw_readme = f"""Lyo-D42 {VERSION} firmware release
ESP32-S3, 8 MB flash. Use these offsets in the ESP32-S3 flash tool:
bootloader.bin 0x0
partitions.bin 0x8000
boot_app0.bin 0xE000
firmware.bin 0x10000
Never write firmware.bin at 0x0. Disconnect motor power during recovery.
Erasing flash removes saved network settings, chassis settings and missions.
After recovery query state first, then test low-speed operation with wheels raised.
See the matching source package docs/RELEASE_VALIDATION.md and docs/UPSTREAM.md.
Licenses and notices: LICENSE, LICENSE-AGPL and the licenses directory.
Retain individual library notices from the matching source distribution.
"""
    firmware_extra={"manifest.json": json.dumps(manifest, indent=2), "README.txt": fw_readme,
        "LICENSE": (ROOT/"LICENSE").read_text(encoding="utf-8"),
        "LICENSE-AGPL": (ROOT/"LICENSE-AGPL").read_text(encoding="utf-8")}
    for p in (tool_root/"licenses").rglob("*"):
        if p.is_file():firmware_extra[p.relative_to(tool_root).as_posix()]=p.read_bytes()
    artifacts["firmware"] = archive("firmware", list(image_paths.values()), tool_root/"bin", "", firmware_extra)
    artifacts["download-tool-windows"]={"bytes":tool_zip.stat().st_size,"sha256":digest(tool_zip)}
    for lang in ("python", "rust"):
        base = ROOT / "sdk" / lang
        artifacts[lang + "-sdk"] = archive(lang + "-sdk", sources(base), base, f"Lyo-D42-{lang}-sdk/")
    paths = [ROOT / p for p in ("README.md", "README.zh-CN.md", "AGENTS.md", "LICENSE", "LICENSE-AGPL", "release.json", "platformio.ini", ".gitignore")]
    for folder in ("src", "include", "lib", "web", "sdk", "test", "tools", "docs", "models", "examples", "arduino_example"):
        paths.extend(sources(ROOT / folder))
    # Ship the product sources, documentation and build tools.
    excluded_docs={"LYO_D42_BOOT_PANIC_FIX.md","LYO_D42_GEAR_UPDATE.md","LYO_D42_SPEED_TEST.md","LYO_D42_WEBSOCKET_FIX.md","LYO_D42_WIFI_VALIDATION.md"}
    excluded_tools={"prepare_robocore_wiki.py","package_robocore_firmware.py","install_robocore_wiki.py","package_source.py","build_api_reference.py","build_example_tutorials.py","create_examples.py","check_examples.py","example_setup.py"}
    paths=[p for p in paths if not (
        p.relative_to(ROOT).parts[0] in {"python_example","arduino_example"}
        or "internal" in p.relative_to(ROOT).parts or "robocore-wiki" in p.parts or p.name.startswith("ROBOCORE_")
        or p.name in excluded_docs or p.name in excluded_tools)]
    artifacts["source"] = archive("source", paths, ROOT, "Lyo-D42/")
    manifest["artifacts"] = {f"Lyo-D42-{VERSION}-{k}.zip": v for k, v in artifacts.items()}
    manifest["artifacts"][standalone.name] = {"bytes": standalone.stat().st_size, "sha256": digest(standalone)}
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    sums = [f"{v['sha256']}  {name}" for name, v in manifest["artifacts"].items()]
    sums.append(f"{digest(OUT / 'manifest.json')}  manifest.json")
    (OUT / "SHA256SUMS.txt").write_text("\n".join(sums) + "\n", encoding="ascii")
    print(f"Validated {len(paths)} source files and five archives: {OUT}")


if __name__ == "__main__":
    main()
