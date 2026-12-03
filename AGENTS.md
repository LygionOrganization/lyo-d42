# Working with Lyo-D42

## Start here when answering an owner

Respond in the owner's language. Open the extracted folder containing this file and `platformio.ini`. Identify the goal first: explaining the chassis, diagnosing a connection, extending a host application, or changing the controller firmware. Most host applications can use the existing firmware. Read the matching source and give commands relative to a named working directory. Substitute the owner's actual port or interface.

| Question or change | Read first |
| --- | --- |
| Wiring, power, or mounting | `docs/lyo-wiki/en/hardware.md`, `mechanical.md`, and `pi-can.md` in the same directory. Chinese pages are in `docs/lyo-wiki/zh/`. |
| USB or CAN connection | Start with `usb-cdc.md` or `can.md` in the owner's wiki language. Check `faq.md` for symptoms. |
| New host program | Read `sdk/python/AGENTS.md` or `sdk/rust/AGENTS.md` and the corresponding SDK example. The Python entry point is `sdk/python/examples/control.py`. |
| JSON or CAN protocol | Read `docs/LYO_D42_API.md`. Verify command fields and units against the SDK implementation. Check CAN frame IDs, node, sequence, and payload layout against `src/Can.h`. |
| Camera and browser controls | Read `docs/lyo-wiki/en/teleop-example.md` (or its Chinese counterpart). Trace the host service in `examples/teleop_example/server.py`, the camera in `camera.py`, and chassis input handling in `chassis.py` in that directory. |
| Chassis behavior or built-in web UI | Start with `src/LyoD42.cpp`, `include/ChassisMath.h`, and `web/lyo_d42.js`. Check `platformio.ini` and `release.json` for the build target. |

### Diagnose a connection

1. Ask for the OS, connection type, actual port or interface, exact command, and original error if missing. Redact network passwords. For USB, identify the port that appears when the cable is plugged into **USB**. **UART** is the flashing port. For CAN, check the configured chassis node (default 1), 500 kbit/s, and CAN_H/CAN_L wiring. The wheel IDs 42 and 41 are internal motor addresses.
2. Use the corresponding Python SDK environment. From `sdk/python/`, install `python -m pip install ".[serial]"` for USB or `python -m pip install ".[can]"` for CAN. Use the same Python interpreter for the query.
3. For USB, run `python examples/control.py usb COM5` with the observed port. For an already configured Linux CAN interface, run `python examples/control.py can can0 --interface socketcan --node 1` with the actual interface and node. Both commands query status. Report the returned readiness, enable state, and validity of each wheel. On timeout check one cause at a time and describe what a confirming observation looks like.
4. A missing reply leaves the outcome of a motion command unknown. Query state before doing anything else. A successful stop write confirms transmission only. Physical stopping requires fresh feedback or observation.

### Extend an example

Start from the closest working example. Keep a single owner of the transport. A browser application should pass user input to a host service that owns USB CDC or CAN. Keep the service local unless the user needs LAN access. Require explicit drive input, raise both wheels for the first motion test, and keep the speed, acceleration, and duration bounded. On expired input, release, disconnect, or exception, retire queued motion and attempt a stop. After cable loss the saved firmware watchdog determines the timeout. A reconnect starts disarmed.

Report the files changed, exact launch command, expected first read-only response, and checks actually run. For a hardware issue, identify the next observation the owner can make on the device.

## Scope and invariants
- This is Lyo-D42 ESP32-S3 chassis firmware. Keep left ID42, right ID41, 69 mm wheels, 159 mm track and the 3.71:1 reduction ratio unless hardware requirements change.
- The default and maximum wheel speed is 0.50 m/s. Keep firmware, UI, SDKs and documentation consistent. Preserve saved settings. Register quantization must never exceed the configured cap.
- No autonomous motion at startup or after a fault. T800 and the firmware watchdog bypass soft stopping. Queries must not renew motion heartbeat.
- Preserve automatic hill hold versus actual holding as separate states. Disabling hold releases outputs after stopping; confirm torque disable and retry failures.
- OLED is optional. Use cached voltage and a nonblocking low-priority idle refresh, at most once per minute. Do not put OLED writes in the command loop.
- Never change motor phase or write motor EEPROM during normal runtime.

## Workflow
- Read relevant sources before editing. Preserve existing local changes; do not reset or clean the working tree.
- Edit web/index.html and web/lyo_d42.js, then run python tools/embed_web.py. src/Web_page.h is generated.
- New user-facing strings must support the existing English/Chinese switch. Preserve form values when switching languages.
- Run the relevant host tests in test/ and pio run. Hardware-dependent claims must be labelled as unverified unless tested on hardware.
- Keep protocol docs, sdk/, examples and wiki copies consistent. SDK code and comments are English.
- Do not flash hardware, publish packages, deploy the wiki or create a release remotely unless requested.

## Validation
Windows host tests: python test/run_chassis_tests.py (also --can, --screen), python test/run_robocore_tests.py. UI logic: node test/chassis_ui_test.cjs. Browser tests require Playwright and tools/preview_web.py. Build: pio run.
Release packaging: python tools/package_release.py; inspect the SHA256 manifest and release validation report. Do not invent licensing for inherited libraries; retain their notices.

Product display name: Lyo-D42. Project identifier: lyo-d42. Application settings use boot.mission exclusively. Do not add NVS settings, migration, or legacy firmware compatibility paths.

## SDK and wiki checks

From `sdk/python/` with the SDK installed, run `python -m unittest discover -s tests` and `python examples/control.py --help`. From `sdk/rust/`, run `cargo test --locked`. Keep bench observations separate from mock results. A standalone SDK has its own instructions at the root of the extracted package.

Maintain paired pages under `docs/lyo-wiki/zh/` and `docs/lyo-wiki/en/`. Check for edits in the target wiki before running `tools/sync_lyo_wiki.py`, which copies from the project into the wiki. Navigation for both languages lives in the wiki's `mkdocs.yml`.
