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

## Starting from the downloaded Rust SDK

- Work in the directory containing Cargo.toml (sdk/rust in the full source). Inspect README.md, examples/control.rs and src/lib.rs. Run `cargo test --locked --all-targets`.
- Run `cargo run --locked --example control -- usb COM5` or on Linux `cargo run --locked --example control -- can can0` with the real interface. Verify the status reply and both wheel validity flags first. Standard host links are native USB CDC or Classic CAN 2.0A at 500 kbit/s.
- The --drive switch allows a one-second motion; valid targets can auto-enable. The drive_for helper takes m/s, rad/s, m/s² and seconds, refreshes the target and requests a hard stop. A lost transport leaves the configured firmware watchdog responsible. A web front end should arm explicitly, discard stale inputs, stop on release or input expiry, and never resume an old target after reconnect.
