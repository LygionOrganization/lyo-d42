# Linux SPI CAN examples

[简体中文](README.zh-CN.md) · [Wiki guide](https://wiki.lygion.ai/en/reference/robots/lyo-d42/linux-spi-can-examples/)

Use a Linux SocketCAN interface at **500 kbit/s**. The examples take the actual `canX` interface and use chassis node `1` by default. Run from the repository root.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install './sdk/python[can]'
sudo ip link set can1 up type can bitrate 500000
.venv/bin/python examples/python/linux_spi_can/01_status.py can1
```

| Example | Behavior |
| --- | --- |
| [01_status.py](01_status.py) | Read chassis and wheel status |
| [02_motion.py](02_motion.py) | Read status by default. Lift the wheels before opting in with `--drive`. Set linear speed, yaw rate and duration with `--linear`, `--angular` and `--seconds` |
| [03_feedback.py](03_feedback.py) | Read wheel speed, supply voltage, raw current, and optional IMU acceleration, angular rate and temperature. Use `--samples 10` for repeated queries or `--status-only` on older firmware |
| [04_disable_wireless.py](04_disable_wireless.py) | Confirm CAN communication and submit a runtime Wi-Fi and ESP-NOW shutdown request |
| [05_hard_stop.py](05_hard_stop.py) | Send a hard stop and read wheel feedback |
| [06_spotlight.py](06_spotlight.py) | Read the spotlight setting or use `--brightness` to set a value from 0 to 1 |

## Test motion, read feedback, or request a hard stop

Verify that `ready` and both `valid` flags are true and that both wheels are stationary. Close other driving apps and raise the wheels before running the command with `--drive`. Replace `--node 1` if you set a different chassis node.

```sh
.venv/bin/python examples/python/linux_spi_can/02_motion.py can1 --node 1 --drive
```

The motion defaults are 0.03 m/s straight ahead for one second at 0.2 m/s². The script requests a hard stop when leaving the motion routine. Observe the wheels, then read status again.

Read ten feedback samples:

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10
```

Feedback prints one JSON line per reading. The script estimates chassis linear and yaw rates from wheel speeds. `battery_voltage_v` reports voltage from left wheel driver ID42 with 0.1 V resolution. Unavailable readings are `null`. Add `--status-only` to `03_feedback.py` to read base feedback alone. Check `imu.valid` before using an IMU sample.

To request a hard stop and read status on its own:

```sh
.venv/bin/python examples/python/linux_spi_can/05_hard_stop.py can1 --node 1
```

## Set spotlight brightness

Run from the source root. Omit `--brightness` to read the current setting. Choose one of the following commands to set 20% or switch the light off.

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0.2
```

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0
```

The script sets the light with CAN op7, then reads `led` from the chassis status. Observe the spotlight to verify the change.

## Request wireless shutdown when Linux starts

If the chassis CAN interface is already up, first run `.venv/bin/python examples/python/linux_spi_can/04_disable_wireless.py can1`. The ACK confirms that the request entered the radio task's queue. The chassis reads its saved wireless settings at the next boot. Keep Wi-Fi enabled in those settings so the chassis offers wireless access if the host fails to start.

For automatic startup, save this unit as `/etc/systemd/system/lyo-d42-wireless-off.service`. Replace `/opt/lyo-d42` with the real directory and `spi1.1` with the SPI address of the connected CAN port. The script waits for chassis status and sends the shutdown request once. If a separate host control program must complete a self-check first, invoke the script from that program's startup instead.

```ini
[Unit]
Description=Disable Lyo-D42 wireless after CAN communication is ready

[Service]
Type=oneshot
ExecStart=/opt/lyo-d42/.venv/bin/python /opt/lyo-d42/examples/python/linux_spi_can/04_disable_wireless.py spi1.1 --configure-link --wait 20

[Install]
WantedBy=multi-user.target
```

```sh
sudo systemctl daemon-reload
sudo systemctl enable --now lyo-d42-wireless-off.service
sudo journalctl -u lyo-d42-wireless-off.service -b
```

The log line `Chassis accepted the wireless shutdown request for this boot.` confirms submission. Check that the chassis access point disappears and that CAN still returns status. To prevent the request at later host boots, run `sudo systemctl disable --now lyo-d42-wireless-off.service`. The chassis restores its saved wireless settings after a restart. See the [CAN frame reference](../../../docs/LYO_D42_API.md#can-指令集) for byte layouts.
