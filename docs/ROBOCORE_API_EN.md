> Lyo-D42 compatibility notice: this is the upstream RoboCore device reference. For reserved IDs, disabled commands, dual-slot scheduling and chassis controls, use [Lyo-D42 API](LYO_D42_API.md).

# RoboCore S3 JSON API

Send one JSON object per WebSocket frame (`/ws`) or HTTP POST (`/api/cmd`), or one UTF-8 line ending in newline over USB CDC. Maximum 255 bytes excluding newline. HTTP 202 acknowledges receipt only. Read `/api/result` or WebSocket replies and match the integer `rid`. Only the latest pending command is retained; wait for a result before sending another configuration command. Do not automatically retry timed-out writes.

ESP-NOW uses a zero-padded 250-byte frame and does not automatically return execution results. Configure matching channels and peer MAC addresses first.


See [Web automation scripts](automation.md) for editing, saving and running missions.

## Common fields and operating sequence

JSON field names are case-sensitive. Examples are complete objects: change IDs, positions and speeds for your hardware before sending. Supply all shown fields unless explicitly optional. Legacy servo/arm interfaces retain their original protocol and lack the new bus API’s comprehensive validation; check mechanical travel yourself. Sync commands validate array lengths, unique IDs, numeric types and positions (SCS0–1023, other sync families0–4095).

| Field | Meaning and units |
| --- | --- |
| `id / old_id / new_id` | Current, old and new device IDs. Use an individual ID. Some legacy protocols accept broadcast254; never broadcast reads or ID changes |
| `baud` | Controller UART bus bitrate; must match devices. Prefer T=10. Startup configuration applies again after reboot |
| `pos` | Servo position counts; commonly0–1023 for SCS,0–4095 for STS/SMS/HLS. Model-specific limits take precedence |
| `spd / acc` | Servo speed/acceleration register values. Zero is model-specific and does not necessarily mean stop; use nonzero HLS speed |
| `time` | SCS movement time in milliseconds; priority versus speed follows the device protocol. time=0,spd=0 is not a stop command |
| `state` | Servo torque:0 off,1 enabled. Support loads before disabling |
| `cl / tor` | HLS single-axis current limit / per-axis synchronized limit array; register values, not directly amperes |
| `idn` | Number of synchronized devices; every array must have exactly this many elements with count1–16; the full command must also fit255 bytes |
| `id[] / pos[] / spd[] / acc[] / tor[]` | Matching indices describe one axis. Simplified sync commands omit speed/acceleration and offer fewer controls |
| `mid / ang / rad` | SCS reference count / target degrees / target radians, using T=102 conversion settings; their spd fields are degrees/s and radians/s respectively |
| `move` | T=109/112/115:1 starts movement,0 defers until T=118 |
| `steps / angle` | T=102: at least512 counts,90–360 degrees of travel; used for servo coordinate conversion |
| `set` | T=200 takes `[LED index,r,g,b]`; T=201 takes `[r,g,b]`. For compatible legacy LED controllers, not the T=712 color convention |
| `line / text / update` | OLED line1–4, ASCII text, refresh0/1. T=203 refreshes; T=204 updates l1…l4 together |
| `num` | Legacy Node LED count/refresh scope, per device protocol. Prefer T=712 for new Node applications |
| `freq / duration` | Buzzer Hz and milliseconds; duration=0 does not mean a continuous tone |
| `ang[] / rad[] / pos[]` | Four arm joint angles, radians or zero counts; order: base, shoulder, elbow, gripper |
| `xyzg` | Arm `[x,y,z,g]`, position in mm and gripper angle in degrees; workspace depends on matching geometry |
| `rbzg` | Arm `[r,b,z,g]`, r/z in mm, base b and gripper g in degrees |
| `spd / br` (arm) | Smooth-motion parameter and base interpolation ratio; not raw servo speed units. Use matching arm configuration |
| `flag / hz` | T=145 periodic arm feedback0/1 and frequency; unrelated to T=740 onboard IMU readings |
| `flag / axis / delta` | T=146 continuous-motion enable0/1, preset coordinate axis and increment; only for the matching arm application |

Scan with T=700, read model-specific feedback, then try low-speed movement within limits. TTL and servo RS485 share IO4/IO5 baud and data; they are not separate UARTs. External CAN/RS485 uses IO13/IO14 and requires both the correct selector position and matching program.

### Synchronized servo example

Give two STS/SMS servos different IDs and verify travel limits. Read each with T=15 first, then send:

```json
{"T":16,"id":[1,2],"idn":2,"pos":[2047,2100],"spd":[100,100],"acc":[10,10]}
```

To measure motion of the board itself, send `{"T":740}`. It reads the onboard QMI8658A, not an external TTL IMU.

## Requests and replies

Replies below are illustrative. Read HTTP replies through GET /api/result or receive WebSocket messages.

| Operation | Send | Example reply |
| --- | --- | --- |
| Scan | `{"T":700,"first":0,"last":20,"rid":1}` | `{"T":700,"rid":1,"ok":true,"ids":[1,5],"first":0,"last":20}` |
| Encoder | `{"T":732,"id":1,"rid":2}` | `{"T":732,"rid":2,"id":1,"ok":true,"bus_error":0,"device_status":0,"pos":2048,"speed":0}` |
| IMU unavailable | `{"T":740,"rid":3}` | `{"T":740,"rid":3,"ok":false,"present":false,"error":"imu_not_present"}` |

`ok:false` indicates invalid parameters or device communication failure. `dispatched:true` means handler dispatch only, not verified motion. ID commands T=13/23/33/710/720 verify the new ID; encoders share T=720 with steppers.

## Read-only endpoints

| Endpoint | Content |
| --- | --- |
| GET /api/info | Firmware, baud rate, IMU, mission state, sta_state, sta_ip, ap_ip, sta_ssid; no passwords |
| GET /api/result | Latest result only; match rid |

## IMU feedback (T=740 / GET /api/imu)

`GET /api/imu` returns a read-only snapshot without enqueueing a command. For a single command, send `{"T":740,"rid":1}`. A successful response is shaped as follows (example values):

```json
{"T":740,"rid":1,"ok":true,"present":true,"address":106,"sample_age_ms":2,"sample_count":123,"temperature_c":25.0,"accel_g":[0,0,1],"gyro_dps":[0,0,0]}
```

| Field | Meaning |
| --- | --- |
| `present` / `address` | Sensor detected / I2C address (decimal) |
| `accel_g` / `gyro_dps` | X, Y, Z acceleration in g / angular velocity in degrees/s |
| `temperature_c` | Sensor temperature in degrees C |
| `sample_count` | Sensor's wrapping 24-bit counter; equal values are the same sample |
| `sample_age_ms` | Age of the cached reading; -1 if unavailable |
| `ok` / `error` | Use readings only when ok=true; stale readings (>100 ms) return imu_no_fresh_sample |

Live requests should be sequential, approximately 10 per second or slower. No request history is stored. The web view estimates roll, pitch and relative heading; this six-axis sensor does not provide absolute heading.

Firmware 1.3.8 removes investigation-only fields `sampling_mode`, `samples_acquired`, `sensor_restarts`, `read_state`, `count_before`, `count_after`. Clients must not depend on these fields. Sensor locking, freshness checks and bounded recovery remain enabled.

T=723/732 omit per-read position_status and speed_status; reply_status retains their combined flags. For T=723, device_status is the actual driver register; device_fault, current_limited, limit_active and target_out_of_range remain available. Current limiting alone is not a fault.


## ESP-NOW messaging and control (Lyo-D42 firmware extension)

This section applies to this repository's Lyo-D42 firmware. The standalone RoboCore S3 product still requires a port. Factory defaults enable reception and disable JSON control. Devices must share a Wi-Fi channel; joining a router may change the STA channel.

| T | Example | Behavior |
| --- | --- | --- |
| 411 | `{"T":411,"mode":1}` | 0 disables all reception, 1 enables messages. Legacy mode=2 is rejected. |
| 413 | `{"T":413,"mac":"AA:BB:CC:DD:EE:FF","data":"{\"T\":808}"}` | Send raw JSON to an added peer; data is an escaped JSON string. At most249 UTF-8 payload bytes and255 bytes per complete host request. ok means local stack submission, not remote execution. Recipients must enable reception/JSON control and authorize the sender MAC. |
| 414 | `{"T":414,"mac":"AABBCCDDEEFF"}` | Add and persist a peer, deduplicated by T+MAC. Accepts compact or colon-separated MAC, normalizes uppercase. Broadcast: FF:FF:FF:FF:FF:FF. |
| 416 | `{"T":416,"enable":true,"allow_all":false,"macs":["AA:BB:CC:DD:EE:FF"]}` | Separate control permission. macs replaces the allowlist of previously added unicast peers. Omitted fields retain their values. |
| 416 | `{"T":416,"mac":"AA:BB:CC:DD:EE:FF","allowed":true}` | Patch one authorization; allowed=false removes it. Supports allowlists larger than one 255-byte command. |
| 417 | `{"T":417,"enable":true}` | Flash spotlight for about 80 ms and restore brightness. Does not enable motors or renew heartbeat. |
| 418 | `{"T":418,"enable":false}` | Persist buzzer preference. Lyo-D42 has no independent buzzer and stays silent; GPIO21 remains the spotlight pin. Reserved for a future RoboCore S3 port. |
| 419 | `{"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello"}` | Send text to one or more recipients. results reports accepted per MAC, meaning stack submission, not confirmed delivery. |
| 420 | `{"T":420,"after":0}` | Read mode, enable, allow_all, macs, peers, led, buzzer, buzzer_supported, ready, channel, dropped, oldest, latest and up to six events after a sequence number. |
| 421 | `{"T":421,"offset":0}` | Export up to six settings; continue at next if present. Includes Wi-Fi passwords: store securely. |
| 422 | `{"T":422,"mac":"AA:BB:CC:DD:EE:FF"}` | Remove the radio peer, all matching boot.mission T414 records and T416 allowlist references. Preserve other peers and global policy. Idempotent; never append a T422 startup record. |

### Deleting peers

Each MAC in the ESP-NOW peers list has a Delete peer button. Hosts can send `{"T":422,"mac":"AA:BB:CC:DD:EE:FF","reliable":true}`. Compact/lowercase MACs and broadcast are accepted. Success returns `ok:true,saved:true,mac,removed`; removed indicates whether a runtime/radio peer existed. An absent peer can still have stale saved entries removed. Repeated deletion neither grows the file nor rewrites unchanged flash contents.

All matching T414 records and all T416 allowlist references are removed in one boot.mission replacement. No deletion instruction is appended, and unrelated peers/settings are preserved. The UI updates authorization and command/chat recipient selections. Broadcast chat remains available by explicit selection; sending can recreate its runtime radio peer without saving a T414 entry.

Deletion is not an RX blocklist: text can still arrive, and a source can still execute JSON when allow_all is true. Use allow_all:false and a selected allowlist to restrict control.

A radio deletion failure returns peer_delete_failed_settings_unchanged without writing settings. A failed file commit preserves the original file and restores the complete radio peer configuration. If restoration also fails, boot_save_failed_peer_restore_failed and json_control_disabled:true report that JSON control is disabled in RAM. Ordinary save failures return boot_save_failed_settings_unchanged. Existing staging-write, readback and rename semantics apply; boot restores only committed settings and never replays a deletion instruction. Actual radio removal/rollback and power-loss timing remain unverified on hardware.

### Sending JSON commands from the web UI

The ESP-NOW tab has a separate Send JSON commands component. Add peers, select one or more recipients, enter a JSON object with an integer `T`, then press Send over ESP-NOW. Add `FF:FF:FF:FF:FF:FF` first to use broadcast. Newly added peers start unchecked. Example buttons only fill the editor; language changes and peer refreshes preserve its content and existing selections.

The UI reuses T413 and sends one `reliable:true` request per recipient in sequence, reports individual submission results, and never retries automatically. `data` carries compact raw JSON without a chat envelope. Wireless content is limited to 249 UTF-8 bytes; the complete host request, including escaping and local request fields, must also fit 255 bytes. The UI checks all recipients before sending. Invalid syntax, missing integer `T`, chat envelopes and oversized content are rejected locally.

Recipients must enable T411 reception and T416 JSON control and allow the sender's MAC. The sender's own reception/control switches do not restrict sending. Results confirm local stack submission, not remote receipt or execution; T413 does not automatically return remote query results. The editor, recipient selections and results are not written to boot.mission.

allow_all=true is discouraged: any device on the channel may control this device. A MAC allowlist is not cryptographic authentication. JSON commands enter the existing command queue only when enable=true and the sender is allowed (or allow_all is explicitly enabled). Adding a peer never grants control. Reception off drops both text and JSON.

Chat uses `{"espnow_chat":1,"text":"Hello"}` in a zero-padded 250-byte frame, with at most 249 UTF-8 bytes after encoding. Plain text and legacy T413 frames are accepted too. Chat envelopes are never executed as JSON even if the text resembles a command. USB CDC and WebSocket events look like:

```json
{"T":419,"event":"espnow_rx","seq":10,"mac":"AA:BB:CC:DD:EE:FF","text":"Hello","kind":"text","authorized":false}
```

The radio callback only copies to a 16-entry RAM FIFO; overflow rejects newest and increments dropped. A separate task processes messages. The latest 32 processed records are a temporary RAM transport buffer. Hosts recover missed pushes with T420/after, advance after to the last processed seq and detect gaps using oldest. USB congestion never blocks chassis control; pushes can be lost, and neither unlimited offline retention nor end-to-end delivery is guaranteed. Every Web UI page starts at latest, shows at most 100 messages, and clears on reload. Chat never writes localStorage, NVS or the filesystem and does not survive power loss.

Use reliable:true and rid for settings and send commands to select the existing eight-entry reliable command FIFO and match results. Overflow rejects newest. Query state after timeout before retrying. Host commands remain limited to 255 UTF-8 bytes; the UI splits recipients and allowlist updates. Read-only HTTP polling is available at GET /api/espnow?after=10 without using a control command slot.

T400, T411, T414, T416, T417, T418, T604 and T809 settings persist in boot.mission. Singleton T values update at their original position and remove old duplicates; T414 matches T+MAC. Identical saves do not rewrite flash. Chat, motion, current spotlight brightness and hill hold state do not persist. T809 saves all chassis configuration fields. Application settings never read, write or migrate old NVS. First startup creates default mission settings. Boot restores peers before control permissions and settings do not start motion.

Export a portable boot.mission on the page and import it on another device. GET /api/boot-config?offset=0 matches T421. Only the listed settings are exported; system boot remains protected in the mission editor. Import invokes the JSON APIs one at a time: peers first, permissions next, Wi-Fi last. Wi-Fi may disconnect the page. Import merges by key and does not remove other peers on the target. Partial imports retain completed changes; query before continuing. Files start with an intro line followed by one JSON object per line. Hardware MAC, chat records and motion commands are excluded.

Validation uses simulated host and browser devices. Radio operation, USB congestion recovery, power-cycle restoration and physical notification behavior remain unverified on hardware. No flashing or wiki deployment was performed.


### Configuration commits and power-loss recovery

Settings use write temporary file, close and read back, then rename over the committed file. Short writes, mismatched readback and rename errors reject the update and preserve the committed file. Startup never promotes leftover .tmp files. boot.mission is limited to 16 KiB. Semantically identical settings, including different JSON key order, avoid flash writes; missing defaults merge in one commit.

T411, T416, T417, T418, T604 and T809 commit before changing runtime state; failure leaves the previous values. T414 first checks radio peer registration and rolls a newly added peer back if saving fails. A radio rollback failure returns boot_save_failed_peer_rollback_failed without granting control. If Wi-Fi saves successfully but AP application fails, the response includes saved:true and ok:false; the saved configuration remains available on restart.

The Lyo-D42 application uses boot.mission as the sole store for current settings; T809 no longer writes NVS as well. Application settings exclusively use mission; old NVS is neither read nor migrated. Boot replay writes neither files nor NVS and never resumes motion. It restores Wi-Fi, peers, other settings and permissions in that order, ignores blank lines, continues past bad lines and uses the last singleton occurrence. Startup only handles a configuration allowlist, for current Wi-Fi, ESP-NOW and chassis settings. Motion, task loops and other runtime commands in boot.mission are not executed; invoke user tasks explicitly with T308. Corruption or an application error disables ESP-NOW JSON control and exposes boot_restore_ok:false in /api/info.

A filesystem mount failure preserves existing data instead of formatting. Automatic first-use initialization requires the entire filesystem partition to contain 0xFF. /api/info exposes filesystem_ready. If saved Wi-Fi cannot be applied, a temporary default Robot AP provides diagnostics without overwriting the saved configuration. An explicitly saved Wi-Fi-off setting is preserved. T601 is unsupported; filesystem erasure still requires explicit T602.

Typical Web allowlists now commit with one T416 instead of clearing and saving each peer. Lists exceeding the 255-byte command limit still use multiple steps, with JSON control disabled until complete. Batch imports also commit per command rather than as a single transaction; completed settings survive interruption. Fault-injection tests cover short/corrupt writes, readback/rename failures, leftover staging files and unchanged parameters after a rejected save. Physical flash power-cut timing remains unverified on hardware.

<!-- COMMAND_TABLES -->

## Communication and system

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 0 | Stop mission loop | `{"T":0}` | Requests loop exit and clears pending commands; does not disable motors. |
| 51 | Wait milliseconds | `{"T":51,"delay":1000}` | delay: milliseconds to wait; useful between mission steps. |
| 399 | Erase filesystem | `{"T":399}` | Erases all missions and filesystem configuration; does not restart automatically. Irreversible. |
| 400 | Configure Wi-Fi | `{"T":400,"mode":1,"ap_ssid":"LYgion","ap_password":"12345678","channel":1,"sta_ssid":"ssid","sta_password":"password"}` | mode=0 disables Wi-Fi, 1 enables AP+STA. STA connects asynchronously; failed connections retain settings. GET /api/info reports state and IP. Use a 2.4 GHz router network. |
| 401 | Read Wi-Fi configuration | `{"T":401}` | Set fields as shown; verify target hardware and power before execution. |
| 402 | Read AP IP | `{"T":402}` | Set fields as shown; verify target hardware and power before execution. |
| 403 | Read station IP | `{"T":403}` | Set fields as shown; verify target hardware and power before execution. |
| 410 | Initialize ESP-NOW | `{"T":410,"longrange":0}` | longrange: 0 normal, 1 long range. Both peers need compatible mode and the same channel. |
| 411 | Set ESP-NOW receive mode | `{"T":411,"mode":1}` | mode=0 receive off, 1 receive messages. T416 separately authorizes JSON control. Saved in boot.mission; mode=2 is rejected. |
| 412 | Read MAC address | `{"T":412}` | Set fields as shown; verify target hardware and power before execution. |
| 413 | Send ESP-NOW JSON | `{"T":413,"mac":"FF:FF:FF:FF:FF:FF","data":"{\"T\":205}"}` | Send raw JSON to an added peer; data is an escaped JSON string. At most249 UTF-8 payload bytes and255 bytes per complete host request. ok means local stack submission, not remote execution. Recipients must enable reception/JSON control and authorize the sender MAC. |
| 414 | Add ESP-NOW peer | `{"T":414,"mac":"FF:FF:FF:FF:FF:FF"}` | Accepts 12 hex digits or colon-separated MAC, normalized to uppercase. Saved by T+MAC without duplicates. Adding a peer does not authorize control. |
| 501 | Send CAN frame | `{"T":501,"id":291,"ext":0,"data":[17,34,51]}` | CAN switch position; id is identifier, ext=0 standard/1 extended, data at most eight bytes 0–255; default 500 kbps. |
| 600 | Restart controller | `{"T":600}` | Restarts immediately and disconnects; an execution reply may not arrive. |
| 602 | Erase filesystem | `{"T":602}` | Erases all missions and filesystem configuration; does not restart automatically. Irreversible. |
| 603 | Read message output settings | `{"T":603}` | Set fields as shown; verify target hardware and power before execution. |
| 604 | Set message outputs | `{"T":604,"echo":1,"uart":0,"usb":1}` | echo/uart/usb are 0 or 1; disabling usb suppresses USB result output. |
| 605 | UART0 forwarding mode | `{"T":605,"sf":1}` | sf=1 forwards UART0 bytes to the servo bus (default); sf=0 parses UART0 input as JSON. |
| 416 | ESP-NOW control policy | `{"T":416,"enable":false,"allow_all":false,"macs":[]}` | macs replaces the allowlist; mac + allowed patches one peer. Omitted enable / allow_all remain unchanged. Allowlist entries must be added unicast peers. |
| 417 | ESP-NOW receive light notice | `{"T":417,"enable":true}` | Persist receive flash setting. Briefly flashes the Lyo-D42 spotlight and restores its brightness. |
| 418 | ESP-NOW receive buzzer notice | `{"T":418,"enable":false}` | Persist buzzer setting. Lyo-D42 has no independent buzzer and stays silent; reserved for a RoboCore S3 port. |
| 419 | Send ESP-NOW chat message | `{"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello"}` | macs selects one or more peers or broadcast. text is never executed as JSON. Reports stack submission, not confirmed delivery. |
| 420 | ESP-NOW status and message queue | `{"T":420,"after":0}` | Read mode, policy, peers, notices, channel, drops and up to six volatile events after a sequence number. Does not renew motion heartbeat. |
| 421 | Export startup settings | `{"T":421,"offset":0}` | Read up to six boot.mission settings; continue at next when present. Includes Wi-Fi passwords. Excludes motion commands and chat records. |

## Servos

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 10 | Set controller bus baud rate | `{"T":10,"baud":1000000}` | Set fields as shown; verify target hardware and power before execution. |
| 11 | STS/SMS position | `{"T":11,"id":1,"pos":2047,"spd":100,"acc":0}` | Set fields as shown; verify target hardware and power before execution. |
| 12 | STS/SMS calibrate midpoint | `{"T":12,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 13 | STS/SMS change ID | `{"T":13,"old_id":1,"new_id":2}` | Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing. |
| 14 | STS/SMS torque enable | `{"T":14,"id":1,"state":1}` | Set fields as shown; verify target hardware and power before execution. |
| 15 | STS/SMS feedback | `{"T":15,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 16 | STS/SMS synchronized targets | `{"T":16,"id":[1,2],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0]}` | Set fields as shown; verify target hardware and power before execution. |
| 17 | STS/SMS simple synchronized targets | `{"T":17,"id":[1,2],"idn":2,"pos":[2047,2047]}` | Speed and acceleration are fixed at0; zero semantics depend on the servo. Use T=16 for explicit speed limits. |
| 21 | HLS position | `{"T":21,"id":1,"pos":2047,"spd":100,"acc":0,"cl":500}` | Set fields as shown; verify target hardware and power before execution. |
| 22 | HLS calibrate midpoint | `{"T":22,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 23 | HLS change ID | `{"T":23,"old_id":1,"new_id":2}` | Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing. |
| 24 | HLS torque enable | `{"T":24,"id":1,"state":1}` | Set fields as shown; verify target hardware and power before execution. |
| 25 | HLS feedback | `{"T":25,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 26 | HLS synchronized targets | `{"T":26,"id":[1,2],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0],"tor":[500,500]}` | Set fields as shown; verify target hardware and power before execution. |
| 27 | HLS simple synchronized targets | `{"T":27,"id":[1,2],"idn":2,"pos":[2047,2047],"tor":[500,500]}` | Fixed speed60 and acceleration50; tor sets each axis current limit. Use T=26 for full parameters. |
| 31 | SCS position | `{"T":31,"id":1,"pos":511,"time":0,"spd":100}` | Set fields as shown; verify target hardware and power before execution. |
| 33 | SCS change ID | `{"T":33,"old_id":1,"new_id":2}` | Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing. |
| 34 | SCS torque enable | `{"T":34,"id":1,"state":1}` | Set fields as shown; verify target hardware and power before execution. |
| 35 | SCS feedback | `{"T":35,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 36 | SCS synchronized targets | `{"T":36,"id":[1,2],"idn":2,"pos":[511,511],"spd":[100,100]}` | Set fields as shown; verify target hardware and power before execution. |
| 37 | SCS simple synchronized targets | `{"T":37,"id":[1,2],"idn":2,"pos":[511,511]}` | Speed is fixed at0, which may mean maximum speed. Use T=36 for explicit speed limits. |
| 100 | Set controller bus baud rate | `{"T":100,"baud":1000000}` | Set fields as shown; verify target hardware and power before execution. |
| 101 | Select generic servo type | `{"T":101,"type":1}` | type=0 SCS, 1 STS/SMS, 2 HLS; prefer the model-specific commands. |
| 102 | Set servo coordinate conversion | `{"T":102,"steps":4096,"angle":360}` | steps is servo counts per turn; angle is travel in degrees. This changes servo conversion, not an external encoder. |
| 103 | Generic servo feedback | `{"T":103,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 104 | Generic servo ping | `{"T":104,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 105 | Generic servo change ID | `{"T":105,"old_id":1,"new_id":2}` | Set fields as shown; verify target hardware and power before execution. |
| 106 | Generic servo calibrate midpoint | `{"T":106,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 107 | Generic servo move to midpoint | `{"T":107,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 108 | Generic servo torque enable | `{"T":108,"id":1,"state":1}` | Set fields as shown; verify target hardware and power before execution. |
| 109 | SCS step position | `{"T":109,"id":1,"pos":512,"time":0,"spd":100,"move":1}` | Set fields as shown; verify target hardware and power before execution. |
| 112 | SCS degree target | `{"T":112,"id":1,"mid":512,"ang":10,"spd":10,"move":1}` | Set fields as shown; verify target hardware and power before execution. |
| 115 | SCS radian target | `{"T":115,"id":1,"mid":512,"rad":0.785,"spd":0.2,"move":1}` | Set fields as shown; verify target hardware and power before execution. |
| 118 | Trigger deferred servo moves | `{"T":118}` | Set fields as shown; verify target hardware and power before execution. |
| 119 | SCS torque limit | `{"T":119,"id":1,"limit":500}` | Legacy advanced interface; use the model-specific driver library for torque-limit configuration. |

## External modules

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 200 | Legacy LED single color | `{"T":200,"id":40,"set":[1,255,0,0]}` | Set fields as shown; verify target hardware and power before execution. |
| 201 | Legacy LED all colors | `{"T":201,"id":40,"set":[9,0,0]}` | Set fields as shown; verify target hardware and power before execution. |
| 202 | OLED single line | `{"T":202,"line":1,"text":"Hello, world!","update":1}` | Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII. |
| 203 | OLED refresh | `{"T":203}` | Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII. |
| 204 | OLED four lines | `{"T":204,"l1":"Hello, world!","l2":"Hello, world!","l3":"Hello, world!","l4":"Hello, world!"}` | Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII. |
| 205 | OLED clear | `{"T":205}` | Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII. |
| 208 | Legacy Node change ID | `{"T":208,"old":0,"new":1}` | Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback. |
| 209 | Legacy Node PWM | `{"T":209,"id":0,"ch":0,"pwm":1000}` | Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback. |
| 210 | Legacy Node single LED | `{"T":210,"id":0,"ch":0,"r":7,"g":7,"b":7}` | Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback. |
| 211 | Legacy Node flush | `{"T":211,"id":0,"num":2}` | Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback. |
| 212 | Legacy Node all LEDs | `{"T":212,"id":0,"num":2,"r":7,"g":7,"b":7}` | Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback. |

## Missions

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 300 | List missions | `{"T":300}` | offset defaults to 0; 16 names per page, next=-1 ends pagination. Includes unfinished drafts. |
| 301 | Create mission | `{"T":301,"name":"demo","intro":"introduction for this mission file."}` | name: 1–32 ASCII letters, digits, underscores or hyphens. intro: at most 96 UTF-8 bytes. Existing missions are not overwritten. |
| 302 | Read mission | `{"T":302,"name":"demo"}` | offset is a zero-based step offset; up to 8 steps per page, returns intro/steps/total/next. |
| 303 | Append mission step | `{"T":303,"name":"demo","json":"{\"T\":51,\"delay\":500}"}` | json is an escaped JSON string. Maximum 64 steps and 16 KB per file; no rid or T=300…399 inside a step. |
| 304 | Insert mission step | `{"T":304,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}"}` | step is 1-based; insert before that step. json is an escaped JSON string. |
| 305 | Replace mission step | `{"T":305,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}"}` | step is 1-based; replaces an existing step. json is an escaped JSON string. |
| 306 | Delete mission step | `{"T":306,"name":"demo","step":1}` | step is 1-based; deletes the specified step. |
| 307 | Run one mission step | `{"T":307,"name":"demo","step":1}` | step is 1-based; executes one saved step and may cause motion. |
| 308 | Run mission | `{"T":308,"name":"demo","interval":1000,"loop":1}` | interval: extra delay after each step, 0–60000 ms. loop: 1–10000 or -1 for infinite. T=0 exits the loop. |
| 309 | Delete mission | `{"T":309,"name":"demo"}` | Deletes a saved mission; cannot be undone. |
| 310 | Commit verified draft | `{"T":310,"source":"draft_upload","name":"demo","overwrite":false}` | source must start with draft_; name is the destination. Overwriting requires explicit overwrite:true. |

## Bus devices

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 700 | Scan bus IDs | `{"T":700,"first":0,"last":20}` | Set fields as shown; verify target hardware and power before execution. |
| 710 | TTL Node change ID | `{"T":710,"id":1,"new_id":2}` | Set fields as shown; verify target hardware and power before execution. |
| 711 | TTL Node PWM | `{"T":711,"id":1,"ch":1,"pwm":0}` | Set fields as shown; verify target hardware and power before execution. |
| 712 | TTL Node RGB | `{"T":712,"id":1,"ch":0,"r":1,"g":0,"b":0}` | Set fields as shown; verify target hardware and power before execution. |
| 713 | TTL Node read S.BUS | `{"T":713,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 720 | Stepper / encoder change ID | `{"T":720,"id":1,"new_id":2}` | Distinct id/new_id integers in 0–253; connect devices individually. Verifies the new ID. Shared by encoders and steppers. |
| 721 | Stepper mode | `{"T":721,"id":1,"mode":0}` | mode=0 position, 1 velocity, 2 follower. Mode 2 requires leader_id (secondary ID, 0–253, distinct from own primary ID) matching the leader. Mode writes disable output; switching 0/1 needs no restart. |
| 722 | Stepper position reference | `{"T":722,"id":1,"pos":0}` | Set fields as shown; verify target hardware and power before execution. |
| 723 | Stepper feedback | `{"T":723,"id":1}` | Set fields as shown; verify target hardware and power before execution. |
| 724 | Stepper position target | `{"T":724,"id":1,"pos":3200,"speed":100,"acc":10,"current":150}` | pos=0–65534, speed=1–32767, acc=0–254, current=0–1000. Register units; current is not amperes. Set position mode and enable first. |
| 725 | Stepper continuous speed | `{"T":725,"id":1,"speed":0,"acc":10,"current":150}` | speed=-32767–32767, 0 stops; acc=0–254, current=0–1000. Set velocity mode and enable first. |
| 726 | Stepper output enable | `{"T":726,"id":1,"enable":0}` | enable=0 disables output, 1 enables it. |
| 730 | Encoder position reference | `{"T":730,"id":1,"pos":0}` | pos=0–65534; saves current position reference without motion. |
| 732 | Encoder position and speed | `{"T":732,"id":1}` | Returns pos/speed; 4096 counts/turn, multi-turn position 0–65534. Accumulated turns do not survive power loss. |

## Onboard IMU

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 740 | Read onboard IMU | `{"T":740}` | Set fields as shown; verify target hardware and power before execution. |

## Lyo-D42 chassis

| T | Function | Send JSON | Parameters |
| --- | --- | --- | --- |
| 800 | Stop and disable | `{"T":800}` | Hard stop/disable, clear queues and cancel hold; bypass soft stop. No JSON execution ACK. |
| 801 | Enable | `{"T":801,"enable":true}` | Explicit enable/disable; normal motion auto-enables. |
| 802 | Wheel RPM | `{"T":802,"left":5,"right":5,"accel_mps2":0.2,"soft_stop":true}` | accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration. |
| 803 | Wheel speed | `{"T":803,"left":0.05,"right":0.05,"accel_mps2":0.2,"soft_stop":true}` | accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration. |
| 804 | ROS twist | `{"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}` | accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration. |
| 805 | Distance | `{"T":805,"distance":0.1,"speed":0.03,"reliable":true,"accel_mps2":0.2}` | Start relative motion at rest; speed0.005..max_speed and no more than0.32m/s. accel_mps2 is0.01–5m/s², converted to native driver acceleration. Continue T810 during the task. |
| 806 | Turn | `{"T":806,"degrees":90,"speed":0.03,"reliable":true,"accel_mps2":0.2}` | Start relative motion at rest; speed0.005..max_speed and no more than0.32m/s. accel_mps2 is0.01–5m/s², converted to native driver acceleration. Continue T810 during the task. |
| 807 | Spotlight | `{"T":807,"brightness":0.1,"reliable":true}` | Brightness0 is off; nonzero maps from minimum PWM duty (default10%) to100%. Does not renew motion heartbeat. |
| 808 | Chassis state | `{"T":808}` | Read cached state, wheel temperatures and optional raw/valid current, not amperes. Queries do not renew heartbeat. |
| 809 | Chassis configuration | `{"T":809,"can_id":1,"max_speed":0.32,"min_duty":0.1,"timeout_ms":3000,"current":200,"reliable":true}` | Save supplied fields while disabled. max_speed is capped at0.32m/s; timeout_ms is100–60000, default3000. |
| 810 | Heartbeat | `{"T":810}` | Renew only an enabled chassis; never auto-enable. Motion, deceleration, position tasks and hold need updates. |
| 811 | Hill hold | `{"T":811,"hold":true,"reliable":true}` | Auto hill hold: driving remains available; zero speed or completed moves hold at current 60. Heartbeat required. |
