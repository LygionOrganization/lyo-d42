# SDK contributor instructions

- All source comments, docstrings and public API documentation in this SDK are English.
- Match docs/LYO_D42_API.md in the firmware repository. Keep protocol byte layouts synchronized with the protocol test fixtures and both language implementations.
- High-level speed methods require acceleration in m/s² and reject wheel speeds above 0.50 m/s. Reject non-finite values before transport I/O.
- Never retry movement automatically. Match sequence/rid; ignore unrelated replies. Use bounded I/O and bounded response buffers.
- Do not create an independent heartbeat thread that can keep stale application motion alive. Provide explicit heartbeat and bounded motion helpers.
- Constructors and default examples must never move the chassis. Do not flash or connect to live hardware during automated tests.
- Preserve partial-frame handling, CAN 2.0A standard IDs, little-endian fields, signed values, and the distinction between acceptance and execution.
- CAN does not support every generic JSON command or return full JSON telemetry; document this limitation rather than inventing fields.
- Run unit tests and examples compilation before packaging. No package-registry publishing without an explicit request.

## Starting from the downloaded Python SDK

- Open the folder with pyproject.toml. Run `python -m pip install ".[serial]"` for native USB CDC or `python -m pip install ".[can]"` for CAN. Read examples/control.py and lyo_d42/__init__.py. In the full source distribution this folder is sdk/python.
- From here run `python examples/control.py usb COM5` or `python examples/control.py can can0 --interface socketcan --node 1` with the actual port. Both read status. Verify ready and each wheel's valid flag. Firmware 1.0.0 uses 11-bit standard CAN, 500 kbit/s.
- Pass --drive only on explicit operator opt-in. Client.drive_for(v, w, accel_mps2, seconds) refreshes the target and attempts stop() in finally. Units are m/s, rad/s, m/s² and seconds. A valid motion target can enable the chassis. status() never refreshes motion. Closing the transport only releases it.
- For a local Web GUI, keep one service in charge of the transport. Require a new operator arm after reconnect, use bounded fresh input, and attempt stop on release, blur or expiry. On unplug report loss of feedback and let the configured firmware watchdog expire. Do not infer physical standstill from a successful write.
- Verify without hardware: `python -m unittest discover -s tests`, `python -m compileall lyo_d42 examples`, `python examples/control.py --help`. In an independent archive the API implementation and tests are available locally even when the full firmware protocol reference is absent.
