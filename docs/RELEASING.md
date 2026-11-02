# Lyo-D42 final release procedure

The version and software release status are recorded in release.json. Application settings use boot.mission exclusively; no NVS fallback or old-program migration is maintained.

1. Synchronize firmware version, SDK metadata, JSON documentation and wiki source pages. Run python tools/embed_web.py, host tests, browser tests, Python SDK tests and Rust cargo test --locked --offline --all-targets. Run pio run after the last firmware source change.
2. On Windows, create .pio/flasher-build with Python 3.14 (Tk required). Install tools/download_tool/requirements-build.txt in that isolated environment. Run its Python interpreter on tools/package_download_tool.py. This builds a portable executable with esptool and performs frozen runtime verification; it never opens a serial port.
3. Update docs/RELEASE_VALIDATION.md with actual results and remaining hardware limitations. Run python tools/package_release.py. Five ZIPs and manifest.json / SHA256SUMS.txt are produced under .pio/releases/1.0.0. Inspect all hashes and ZIP contents. Retain project and dependency notices.
4. Run tools/sync_lyo_wiki.py --wiki PATH to copy current pages and artifacts to an existing local wiki checkout. It does not deploy. Preserve unrelated local changes.
5. Flashing devices, uploading package registries, GitHub releases and remote wiki deployment remain separate explicit actions.

Firmware package offsets: bootloader 0x0, partition table 0x8000, boot_app0 0xE000, application 0x10000. All four images are required for this package. Normal download-tool updates do not erase all flash; the explicit factory-reset option does. The Windows GUI never selects a port or starts flashing automatically. Package self-tests are read-only and make no hardware claims. Software status final is distinct from hardware_validated, which remains false until physical acceptance.

Only package_release.py is the distribution entry point; package_download_tool.py prepares its portable-tool input. Inherited RoboCore packaging scripts do not produce Lyo-D42 distributions. Never package local caches, .git, credentials, build environments or absolute workspace paths.
