# Run the Linux SPI CAN examples

Use a Linux host with SocketCAN, Python 3.10 or later, and a Lyo-D42 connected to the CAN bus. For a Raspberry Pi with a Waveshare HAT+, [identify the channel by SPI address](teleop-example.md#raspberry-pi-can). For other adapters, follow the [CAN guide](can.md) to verify the interface and a reply.

## Install the SDK and read status {#setup}

1. [Download and extract the examples and SDKs](assets/lyo-d42-examples.zip). Run all commands below from the directory containing `examples/` and `sdk/`.
2. Replace `can1` with the actual interface. Run the first command if the interface is down. Use the second to check for the `UP` flag and `bitrate 500000`. If the interface is already up at the wrong bitrate, follow the [CAN interface setup](can.md#socketcan-read-only-check).

    ```sh
    sudo ip link set can1 up type can bitrate 500000
    ip -details link show can1
    ```

3. Install the CAN dependencies and query node `1`. If you changed the node ID, use that value in `--node` throughout this page.

    ```sh
    python3 -m venv .venv
    .venv/bin/python -m pip install './sdk/python[can]'
    .venv/bin/python examples/python/linux_spi_can/01_status.py can1 --node 1
    ```

    The reply contains `ready`, `enabled`, and `wheels`. The left wheel is ID42 and the right is ID41. Check that `ready` and both `valid` flags are true and that both wheel speeds (`mps`) are near zero.

## Test motion and request a hard stop {#motion}

1. Support the chassis with its drive wheels raised. Close other driving apps. Run this command and watch the wheels turn briefly, then stop.

    ```sh
    .venv/bin/python examples/python/linux_spi_can/02_motion.py can1 --node 1 --drive
    ```

    The defaults are 0.03 m/s linear speed, 0 rad/s yaw rate, 0.2 m/s² acceleration, and a duration of one second. Use `--linear`, `--angular`, and `--seconds` to adjust the speeds and duration. The duration must be 0.1–5 seconds and neither wheel may exceed a target speed of 0.50 m/s. Without `--drive`, the script reads status. It requests a hard stop when leaving the motion routine.

2. You can also request a hard stop on its own and read a status reply. Watch both wheels stop and use `01_status.py` to confirm their `mps` readings.

    ```sh
    .venv/bin/python examples/python/linux_spi_can/05_hard_stop.py can1 --node 1
    ```

## Read CAN feedback repeatedly {#feedback}

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10
```

Each reading prints one JSON line. The default is one reading. `--samples 10` takes ten readings and waits half a second after each reading before the next one.

| Field | Meaning |
| --- | --- |
| `left_mps`, `right_mps` | Left and right wheel speeds in m/s |
| `linear_mps`, `yaw_rate_rad_s` | Chassis linear speed and yaw rate estimated from valid wheel speeds, in m/s and rad/s |
| `battery_voltage_v` | Supply voltage from left wheel driver ID42, with 0.1 V resolution |
| `left_current_raw`, `right_current_raw` | Raw wheel current readings. Calibration is required to convert them to amperes |
| `imu` | Optional IMU sample with acceleration in g, angular velocity in °/s, temperature in °C, and sample flags |

Unavailable wheel speeds, voltage, and current fields are `null`. The script queries the IMU with [CAN op14](can-reference.md). Check `imu.valid` before using a sample. `imu.present` indicates whether the sensor was detected. Add `--status-only` to read base feedback alone:

```sh
.venv/bin/python examples/python/linux_spi_can/03_feedback.py can1 --node 1 --samples 10 --status-only
```

## Read, set, or switch off the spotlight {#spotlight}

Run from the examples archive root. Omit `--brightness` to read the current setting:

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1
```

Use `--brightness` with a value between 0 and 1. This example sets the light to 20% and reads back the reported setting. Observe the spotlight to verify the change:

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0.2
```

Set the value to `0` to switch it off:

```sh
.venv/bin/python examples/python/linux_spi_can/06_spotlight.py can1 --node 1 --brightness 0
```

The script sets the spotlight with CAN op7 and reads `led` from the status response. Nonzero settings map to the range from the configured minimum PWM duty to full brightness. Spotlight commands do not renew the motion watchdog. See the [Python SDK interface](python-libraries.md#sdk-usage).

## Disable chassis wireless for this boot {#wireless-off}

Keep the CAN connection active. This command reads status before requesting shutdown of chassis Wi-Fi and ESP-NOW. The host's own Wi-Fi remains available.

```sh
.venv/bin/python examples/python/linux_spi_can/04_disable_wireless.py can1 --node 1
```

`Chassis accepted the wireless shutdown request for this boot.` confirms submission to the chassis wireless task. Check that the chassis access point disappears, then run `01_status.py` to confirm that CAN still responds.

The shutdown lasts until the chassis restarts. At boot it applies its saved wireless settings. Leave Wi-Fi enabled in those settings if you need wireless access when the host fails to start.

### Request wireless shutdown when Linux starts {#systemd}

1. On a Linux host using systemd, first verify the manual command. Replace both occurrences of `/opt/lyo-d42` below with the absolute path of your examples directory. That directory should contain the `.venv` created above.
2. Save the following unit as `/etc/systemd/system/lyo-d42-wireless-off.service`. Set the actual node. For `CAN_0` on a Waveshare HAT+, `spi1.1` resolves to the `canX` name assigned at boot. For other adapters, use the interface name.

    ```ini
    [Unit]
    Description=Disable Lyo-D42 wireless after CAN communication is ready

    [Service]
    Type=oneshot
    ExecStart=/opt/lyo-d42/.venv/bin/python /opt/lyo-d42/examples/python/linux_spi_can/04_disable_wireless.py spi1.1 --node 1 --configure-link --wait 20

    [Install]
    WantedBy=multi-user.target
    ```

3. Enable the unit and check the current boot's log for the same acceptance message as the manual command.

    ```sh
    sudo systemctl daemon-reload
    sudo systemctl enable --now lyo-d42-wireless-off.service
    sudo journalctl -u lyo-d42-wireless-off.service -b
    ```

`--configure-link` brings a down CAN interface up at 500 kbit/s. `--wait 20` allows time for the interface and chassis to start. The script sends one shutdown request after receiving status. To wait for a host control app's own startup checks, have that app invoke the script after its checks pass.

To stop the request from running on later host boots, run `sudo systemctl disable --now lyo-d42-wireless-off.service`. Restart the chassis to restore wireless according to its saved settings.

## Troubleshoot {#troubleshooting}

| Symptom | What to check |
| --- | --- |
| `can1` or `spi1.1` is missing | Run `ip -brief link` and [check the SPI device path](teleop-example.md#raspberry-pi-can) |
| Status times out | Look for a chassis reply in `candump`. Check the physical channel, chassis power, CAN selector, termination, node, and bitrate |
| Status works but the IMU query times out | Read base feedback with `--status-only`. Check the IMU and use the [CAN frame reference](can-reference.md) to verify the op14 reply |
| The spotlight setting is unexpected | Check the node ID and the brightness range of 0 to 1. Compare the op7 acknowledgement and `led` in the op8 status reply |
| The service does not submit a shutdown request | Check `journalctl` and verify the `ExecStart` paths, interface, and node. Confirm that the manual command receives an op13 reply |

For other links, see the [host examples](examples.md). For byte layouts, see the [CAN frame reference](can-reference.md).
