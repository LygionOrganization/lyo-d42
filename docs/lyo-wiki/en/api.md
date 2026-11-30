# JSON Interface

This guide covers **Lyo-D42 1.0.0**. Send `T808` first and match the response by `rid`. When status works, choose a function from the [command reference](json-reference.md) and replace its example values with your own.

## Find a command by function

| Goal | Reference |
| --- | --- |
| Drive, stop, move a distance, turn, hold or control the spotlight | [Chassis commands T800–811](json-reference.md#chassis) |
| ESP-NOW chat, JSON sending, MAC addition/deletion and permissions | [ESP-NOW commands](json-reference.md#espnow) · [Workflow](esp-now.md) |
| Read or level the onboard IMU | [Read IMU with T740](json-reference.md#imu) · [Zero roll and pitch with T741](json-reference.md#t741) |
| Configure Wi-Fi or USB/UART message outputs | [Network and outputs](json-reference.md#network) |
| Scan the bus, use Node, stepper or encoder devices | [Bus device commands](json-reference.md#bus) |
| Use external servos, OLED or lights | [Servos](json-reference.md#servos) · [External modules](json-reference.md#modules) |
| Create, read, save or run scripts | [Mission commands](json-reference.md#missions) |
| Restart, erase the filesystem or send raw CAN frames | [System commands](json-reference.md#system) |

The [complete functional reference](json-reference.md) covers all reviewed commands, each with a full JSON example and its own notes. See [CAN communication](can.md) for wiring, frame layouts and byte tables.

## Send a state query first

Paste this object into the WEB UI **JSON console** and press Send. USB CDC, HTTP and WebSocket accept the same command.

```json
{"T":808,"rid":1,"reliable":true}
```

It reads state without moving the chassis or renewing motion heartbeat. Match `rid:1` and check `ok:true`. Inspect `enabled`, `state` and `wheels` for enable state, operating state and wheel feedback.

| Transport | How to send |
| --- | --- |
| WEB UI | The JSON console displays the result |
| USB CDC | Send one UTF-8 JSON line followed by newline; see [USB CDC and UART](usb-cdc.md) |
| HTTP | POST to `http://192.168.4.1/api/cmd` with `Content-Type: application/json`; read `GET /api/result` and match the same rid |
| WebSocket | Connect to `ws://192.168.4.1/ws`, send one object per frame, and match incoming results by rid |
| ESP-NOW | Use T413 after [peer and permission setup](esp-now.md); remote execution results are not automatically returned |

HTTP example; replace the address if your network differs:

```powershell
Invoke-RestMethod -Method Post -Uri http://192.168.4.1/api/cmd -ContentType application/json -Body '{"T":808,"rid":1,"reliable":true}'
Invoke-RestMethod -Uri http://192.168.4.1/api/result
```

HTTP `202` confirms admission only. Match `rid`, then check `ok` and, on failure, `error`. `/api/result` retains only the latest result carrying a rid. Wait for one request at a time and avoid competing clients overwriting results. Use a different integer rid (0–4294967295) for each request.

Each command must fit **255 UTF-8 bytes**, excluding a serial newline. Multibyte text uses more than one byte per character. Send one line per serial command or one complete object per HTTP request/WS frame.

## Choose the high-frequency or reliable slot

Old velocity targets quickly become obsolete during driving; individual settings and peer changes need their own processing. Choose the slot to suit the operation:

| Operation | How to send | Pending behavior |
| --- | --- | --- |
| Stream driving targets, wheel speed or heartbeat | **High-frequency slot**: omit reliable or use `reliable:false` | Keeps only the latest pending command; newer targets replace older pending targets |
| Distance/turn tasks, settings, peer addition/deletion, individual messages or queries requiring a matched result | **Reliable slot**: add `reliable:true` | Holds up to8 pending commands in FIFO order; rejects the newest when full, with HTTP429 |

For driving, send updated targets about every100ms and send zero velocity when releasing control:

```json
{"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

For settings, disable first, then wait for each result before sending the next update:

```json
{"T":809,"timeout_ms":3000,"rid":2,"reliable":true}
```

Both slots share one executor. When both have pending items they alternate; a new request does not preempt an operation already executing. The reliable slot prevents pending commands from being overwritten; **it does not guarantee successful action, network delivery or remote radio execution**. Query state after a timeout before retrying distance, turn or settings writes.

`{"T":800}` requests a hard stop/disable, clears both slots and exits mission loops without normal queuing. It has no JSON execution ACK: query state afterward. `{"T":0}` only exits mission loops and is not a chassis stop.

## Common operations

### Drive and stop

Drive forward at0.05m/s with0.2m/s² acceleration:

```json
{"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

v is m/s, positive forward; w is rad/s, positive counterclockwise. Normal motion enables automatically, so do not keep resending T801. ID42 is the left wheel, ID41 the right; public wheel speed is positive forward. The default and maximum per-wheel speed is **0.50m/s**; continuous targets are scaled together when needed.

Ramp to zero using the selected acceleration:

```json
{"T":804,"v":0,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

For immediate disable:

```json
{"T":800}
```

accel_mps2 accepts0.01–5m/s² and accompanies each target; do not combine it with legacy register acc. soft_stop:false stops directly when the target is zero. Faults, T800 and watchdog expiry always disable directly. Use T803 for separate wheel m/s or T802 for wheel rpm; see the [chassis reference](json-reference.md#chassis).

### Distance and turn

From rest, move forward0.1m:

```json
{"T":805,"distance":0.1,"speed":0.03,"accel_mps2":0.2,"rid":10,"reliable":true}
```

From rest, turn90° counterclockwise:

```json
{"T":806,"degrees":90,"speed":0.03,"accel_mps2":0.2,"rid":11,"reliable":true}
```

Run these examples separately. distance accepts−100–100m, negative backward; degrees accepts−36000–36000°. speed is wheel speed,0.005 to the configured max_speed, at most0.50m/s after explicitly raising the configured limit. Long tasks are segmented; ground distance and angle require physical calibration.

After the start result, keep sending T810 during motion, deceleration and hold until disabled or holding is ended. A successful start is not a completion result.

### Heartbeat and hill hold

While the chassis is enabled:

```json
{"T":810}
```

The default timeout is **3 seconds** without a valid control update. Use a control period around100ms. Streaming velocity updates already renew it; do not interleave extra heartbeat messages with each velocity target. Queries, light changes and settings do not renew it. T810 neither enables the chassis nor changes the target.

Enable automatic hill hold:

```json
{"T":811,"hold":true,"rid":12,"reliable":true}
```

Driving remains available. At rest, hold uses current register60. Use hold:false to release torque after stopping. hill_hold is the policy switch; holding means position is actually held. Heartbeat remains required during holding.

### Spotlight

```json
{"T":807,"brightness":0.1,"rid":13,"reliable":true}
```

brightness is0–1. Zero is fully off; positive values map from the configured minimum PWM to100%, with a default minimum of **10%**. brightness is not a direct PWM percentage. Change the minimum using T809 below.

### Save chassis settings

Disable and wait for success:

```json
{"T":801,"enable":false,"rid":20,"reliable":true}
```

Then save only the fields to change, for example a10% minimum PWM and a3-second timeout:

```json
{"T":809,"min_duty":0.1,"timeout_ms":3000,"rid":21,"reliable":true}
```

Omitted fields keep their current values. [T809](json-reference.md#chassis) has a complete example. Ranges: can_id1–127, max_speed0.01–0.50m/s, min_duty0.01–1, integer timeout_ms100–60000ms and current1–1000 (register units, not amperes).

Success reports ok:true,saved:true. Settings update in boot.mission instead of appending duplicates. Startup restores settings without motion; rejected saves preserve the original settings.

### Read wheels and onboard IMU

Read chassis state:

```json
{"T":808,"rid":30,"reliable":true}
```

Read the six-axis sensor:

```json
{"T":740,"rid":31,"reliable":true}
```

Check each wheel's `valid` flag before using `mps`, `voltage`, or `temperature_c`. Top-level `left_mps` and `right_mps` are targets. Measured wheel speeds are in `wheels`. `current_raw` returns zero once torque-off is confirmed. With torque enabled, the value comes from the optional driver register. Check `current_valid:true` before using the raw value.

T740 returns raw XYZ acceleration (g), XYZ angular velocity (°/s), and temperature (°C). The `tilt` object in T740 and T808 returns gravity-based roll and pitch in degrees using the same level reference. T740 returns `imu_not_present` when the sensor is absent.

Place the chassis on a level surface and keep it still. Select **Calibrate level** on the **Onboard IMU** page or send `{"T":741,"save":true,"reliable":true}`. The firmware captures a fresh sample and returns `roll_deg`, `pitch_deg`, and `saved` on success. `save` defaults to `true`. Saving adds or replaces T741 in `boot.mission` for the next startup. A device without a saved T741 uses its factory reference.

Supply both `roll_deg` (−180 to 180) and `pitch_deg` (−90 to 90) to apply an explicit reference. With `save:false`, the reference lasts until reboot. Set both angles to 0 to restore the factory reference. See [T741](json-reference.md#t741) for commands and verification.

For continuous monitoring, use GET /api/chassis or GET /api/imu directly. These endpoints avoid command slots and do not renew motion heartbeat.

## ESP-NOW and other functions

[ESP-NOW communication](esp-now.md) explains peers, authorization, chat, JSON sending, MAC deletion and persistence. The [full ESP-NOW reference](json-reference.md#espnow) contains copyable T410–422 examples.

The [complete functional reference](json-reference.md) also groups bus devices, servos, networking and mission scripts. Extension examples use ID3/ID4; change them for your hardware. ID42/ID41 remain chassis wheels. Use chassis commands for normal driving; raw stepper debugging takes control away from the chassis state machine and requires explicit output disable before leaving.

## Handle errors

| Result | Next step |
| --- | --- |
| disable chassis before configuration | Send T801 disable, wait for success, then save T809 |
| position move requires stationary wheels | Stop and confirm stationary wheels before a position task |
| expired command or watchdog | Check update period, queue delay and connection; resume only with a fresh intended target |
| HTTP429 | Reliable queue is full and this request was rejected; reduce rate and wait for pending results |
| A different rid | It belongs to another request; check for competing clients instead of treating it as success |
| ESP-NOW submission succeeds but nothing happens remotely | Check channel, MAC, reception, JSON permission and allowlist; local submission is not remote execution |

Fault handling, braking, ground accuracy and radio behavior need hardware validation. Software replies do not replace checking physical state.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).

For streaming brightness, `{"T":807,"brightness":0.4,"reliable":false,"reply":false}` suppresses success replies when rid is omitted. Errors and requests with a rid still produce replies. PWM uses 20 kHz and 10-bit duty. Zero turns the light off and positive brightness starts at the configured min_duty.
