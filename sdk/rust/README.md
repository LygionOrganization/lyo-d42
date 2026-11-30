# Lyo-D42 Rust SDK 1.0.0

Run the commands from the directory containing `Cargo.toml` and `examples/control.rs`. In the full source or examples archive, enter `sdk/rust` first. Build and test with `cargo test --locked`. To use the SDK as a path dependency, set the path from your application to the SDK directory. For example:

```toml
[dependencies]
lyo-d42 = { path = "../Lyo-D42/sdk/rust" }
```

```rust,no_run
use lyo_d42::{Client, SerialTransport, Result};
fn main() -> Result<()> {
    let mut robot = Client::new(SerialTransport::open("COM7", 115200, false)?);
    println!("{}", robot.status()?);
    Ok(())
}
```

Examples (status only by default):

```sh
cargo run --locked --example control -- usb COM7
cargo run --locked --example control -- uart COM8
cargo run --locked --example control -- http http://192.168.4.1
cargo run --locked --example control -- ws ws://192.168.4.1/ws
cargo run --locked --example control -- slcan COM9
cargo run --locked --example control -- can can0
```

`can` uses Linux SocketCAN; `slcan` uses a LAWICEL-compatible adapter on Windows/Linux/macOS and configures CAN at 500 kbit/s (serial link 115200 in the example). Vendor binary USB-CAN adapters are not SLCAN; implement `CanBus` for their vendor API, or use Python's python-can adapter support. `--drive` explicitly moves at 0.03 m/s for one second, then stops.

Public methods: `status`, `twist`, `wheels`, `move_distance`, `turn`, `heartbeat`, `hill_hold`, `light`, `set_timeout`, `stop`, `drive_for`, `request`. Speed/acceleration units and CAN limitations match the Python SDK README. Speed is capped at 0.50 m/s; acceleration is explicit in m/s². Firmware 1.0.0 is required. The generic transport and CanBus traits allow integration with existing application I/O.

No independent heartbeat or automatic motion retry. Continue motion/heartbeat during position moves and soft stops. `drive_for` requests a hard stop on normal completion and operation errors; process termination/panic cannot guarantee a sent stop, so the firmware watchdog remains required. JSON T800 has no execution acknowledgement. `drop` only releases I/O resources. HTTP results share one firmware result slot; use one owner. Current feedback has raw units, not calibrated amperes.

Windows builds need Visual Studio C++ Build Tools. Cargo.lock pins tested dependencies; Linux SocketCAN should also be checked on Linux before release. SDK source and comments are English. See AGENTS.md for contribution rules.

The default build supports the device HTTP endpoint without TLS dependencies. Enable the optional `tls` Cargo feature for an HTTPS gateway. WebSocket remains `ws://`. Cargo.lock is included for reproducible example/test dependencies; use `--locked`.


Network transports use an explicit session handshake, sequence and 200 ms freshness limit. Wireless ownership has an independent 500 ms watchdog. Never retry failed motion automatically. Use `disable_wifi()` over USB/CAN to disable Wi-Fi and ESP-NOW until reboot (CAN op 13). See the [network protocol in the Wiki](https://wiki.lygion.ai/en/reference/robots/lyo-d42/wifi/).

`imu()` can query the optional sensor on firmware that supports CAN op 14. On CAN, check `valid` before using `accel_g`, `gyro_dps` or `temperature_c`.

The session clock is anchored when the handshake reply arrives, and the returned sequence is retained. Opening a WebSocket alone does not reserve motion control. Another active controller produces a busy error; the transport never retries motion automatically.

CAN uses CAN 2.0A standard 11-bit data frames at500 kbit/s. Request ID is0x600+node, ACK is0x580+node, status IDs are0x180/0x280/0x380+node (node1..127). Byte0 is an8-bit sequence; byte1 is op (request bit7 selects reliable). Responses clear bit7. Match node, sequence and op; keep one outstanding transaction per node. Update the CAN host and firmware together; the previous extended-ID wire format is not accepted. SLCAN uses lowercase `t` with three hex ID digits.
