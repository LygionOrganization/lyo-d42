# Lyo-D42 JSON / CAN API ·1.0.0

## Shared rules

Left wheel is ID1; right is ID2. Both public wheel speeds are positive forward. v is m/s; w is rad/s, positive counterclockwise. Wheel speeds are `v ± w ×0.159/2`. The hard cap is **0.32m/s**, enforced after conversion; register quantization is capped at489 (about0.31963m/s). Continuous overspeed targets are proportionally scaled to configured max_speed. T809 rejects max_speed above0.32; position speed must be within the configured limit.

`accel_mps2` is0.01–5m/s². Continuous motion uses a shared two-wheel software ramp. Position commands convert acceleration to native driver units. Actual ground acceleration depends on mechanics and missed steps. Legacy `acc` is a register value1–254 (default15) and cannot be combined with accel_mps2. New applications should provide physical acceleration explicitly.

JSON is one UTF-8 object per line, at most255bytes excluding newline. T is an integer; optional rid is uint32. By default only the latest queued command survives; `reliable:true` selects an8-entry FIFO. A full queue rejects new reliable commands. HTTP202 means queued,429 means not accepted. Match execution results using rid; HTTP exposes only the latest result at `/api/result`. Use one active controller. There is no automatic replay protection or motion retry.

## Chassis JSON commands

|T|Fields|Operation|
|---|---|---|
|800|none|Hard stop/disable, clear queues and mission, cancel hold. No JSON execution ACK; CAN confirms receipt only|
|801|enable bool|Enable/initialize or disable; motion auto-enables|
|802|left,right output-wheel rpm; accel_mps2|Wheel RPM targets|
|803|left,right m/s; accel_mps2|Wheel linear targets|
|804|v,w,accel_mps2|Body velocity|
|805|distance −100..100m; speed0.005..max_speed; accel_mps2|Relative distance, start at rest|
|806|degrees −36000..36000; speed; accel_mps2|Relative rotation, start at rest|
|807|brightness0..1|Light; nonzero maps from min_duty to100%|
|808|none|Cached status, does not renew watchdog|
|809|partial configuration below|Save while disabled|
|810|none|Renew enabled chassis watchdog; never auto-enable|
|811|hold bool|Auto hill-hold policy; does not interrupt driving|

T802–804 accept soft_stop bool, default true with physical acceleration. A zero target ramps down when true and stops directly when false. Nonzero changes always use the physical ramp. Web Soft stop defaults off.

```json
{"T":804,"v":0.1,"w":0,"accel_mps2":0.2,"rid":100}
{"T":804,"v":0,"w":0,"accel_mps2":0.1,"soft_stop":true,"rid":101}
{"T":811,"hold":true,"rid":102,"reliable":true}
{"T":809,"timeout_ms":3000,"rid":103,"reliable":true}
```

## Hold, release and watchdog

Auto hold allows driving, then holds position at current register60 after a zero target or completed position task. With hold off, stopping disables torque. Firmware writes register40=0 last, reads it back and retries failures every100ms. release_pending blocks new motion. A register ACK is not proof of mechanical stopping.

Default timeout is3000ms, configurable100–60000ms. Valid enable/motion/hold/T810 renew it; queries, light, config and invalid commands do not. Position tasks, deceleration and holding need heartbeat too. A100ms host period is suitable for the default; shorter configured timeouts require a shorter period and jitter margin. T800, fault and expiry disable immediately. Bus failure may prevent a disable reaching the motor driver.

T720–726 raw stepper debugging transfers control out of the chassis state machine. Explicitly disable raw outputs; those operations do not inherit the chassis watchdog guarantee.

## T809 persistent settings

|Field|Range|Default|
|---|---|---|
|can_id|1..127|1|
|max_speed|0.01..0.32m/s|0.32|
|min_duty|0.01..1|0.1|
|timeout_ms|integer100..60000ms|3000|
|current|register1..1000, not amperes|200|

Only supplied fields change. Stop and disable hold first. Values persist in boot.mission and motion never resumes at startup. Old speed settings above0.32 fall back to0.32.

## T808 / GET /api/chassis

Top-level fields: ok,ready,enabled,state,release_pending,hill_hold,holding,debug,motor_error,motor_id,left_mps,right_mps,remaining_m,led,max_speed,min_duty,can_id,timeout_ms,current,sta_rssi,ap_clients,wheels,tilt.

hill_hold is the policy; holding is actual holding. left_mps/right_mps are targets. ready reports the last initialization result. State names include disabled,idle,velocity,decelerating,position,completed,hill_hold,stopped,watchdog and error states.

Each wheel has id,valid and, when valid, mps,voltage,temperature_c,status,current_valid; current_raw appears only when available. Normal feedback is sampled about100ms moving/500ms disabled, stale after1000ms. Required feedback failure or driver fault disables motion. Optional current registers69–70 are read about500ms; unsupported/current-read failures set current_valid=false without faulting motion. The ampere conversion is unverified: raw current is not calibrated A.

Tilt has valid/roll/pitch in degrees, sharing the model’s intrinsic Z +90°, then rotated-X +180° mounting correction. The IMU view uses gravity-only inclination with no heading or quaternion/gyro integration. T740 retains raw XYZ acceleration and angular velocity, without heading fields. OLED uses cached voltage, displays --V when invalid, and only refreshes in quiet disabled periods, at most once per60s after first idle refresh.

USB replies are enabled by default. UART0 needs `{"T":604,"echo":0,"uart":1,"usb":1}` before rid-based requests.

## Complete chassis CAN command set

Classic CAN2.0B,500kbit/s,29-bit extended data frames, DLC exactly8; no RTR or CAN FD. Request ID=`0x18EF0000 | node<<8 | op`. op bit7 selects reliable FIFO. bytes0–1 are uint16 sequence, little endian. All multi-byte fields below are little endian.

|op low7bits|T|bytes2..7|
|---|---|---|
|0|800|zero|
|1|801|byte2 enable bool, rest0|
|2|802|i16 left×100rpm, i16 right×100rpm, u8 acceleration, u8 flags|
|3|803|i16 left mm/s, i16 right mm/s, acceleration, flags|
|4|804|i16 v mm/s, i16 w mrad/s, acceleration, flags|
|5|805|i16 distance mm, i16 speed mm/s, acceleration, flags|
|6|806|i16 angle×100degrees, i16 speed mm/s, acceleration, flags|
|7|807|u16 brightness0..1000, rest0|
|8|808|zero; status|
|9|809|u8 node, u8 max_speed in0.002m/s, u8 min_duty%, u8 timeout in10ms, u16 current|
|10|810|zero; heartbeat|
|11|811|byte2 hold bool, rest0|
|12|809|u16 timeout_ms, rest0; supports100..60000ms|

For op2–6, flags bit7=1 selects physical acceleration in0.01m/s² (byte6=1..254), bit0 selects soft stopping; bits1–6 must be0. flags0 preserves legacy register acceleration. Distance range is−32.768..32.767m; angle−327.68..327.67degrees. Legacy op9 timeout cannot exceed2550ms; use op12 for3seconds. Its byte layout is unchanged.

ACK ID=`0x18EE0000 | node<<8 | op low7bits`, DLC3: seq u16, code u8 (0 success,1 reject). op0 only acknowledges receipt. op12 replies as12.

op8 also returns three DLC8 fragments, each starting with seq u16:

|ID|bytes2..7|
|---|---|
|0x18EDnn00|ready,enabled,ID1 valid,ID2 valid,ID1 voltage×10,light%|
|0x18EDnn01|i16 ID1 mm/s,i16 ID2 mm/s,ID1 status,ID2 status|
|0x18EDnn02|i16 ID1 current_raw,i16 ID2 current_raw,ID1 current_valid,ID2 current_valid|

Collect matching node/seq ACK and all fragments in any order. CAN does not include JSON temperature, tilt, configuration or state name. SDK1.0.0 requires the third fragment and times out against older firmware. Ignore unrelated frames.

Example node1/seq42/v0.1/w0/a0.2/soft/reliable: ID18EF0184, data `2A 00 64 00 00 00 14 81`. Set3000ms while disabled: ID18EF018C, data `2B 00 B8 0B 00 00 00 00`.

The PlatformIO project identifier is `lyo-d42`; the display name is Lyo-D42. Current settings are saved to boot.mission; NVS settings and migration are not supported.

## ESP-NOW messaging and control (Lyo-D42 firmware extension)

This section applies to this repository's Lyo-D42 firmware. The standalone RoboCore S3 product still requires a port. Factory defaults enable reception and disable JSON control. Devices must share a Wi-Fi channel; joining a router may change the STA channel.

| T | Example | Behavior |
| --- | --- | --- |
| 411 | `{"T":411,"mode":1}` | 0 disables all reception, 1 enables messages. Legacy mode=2 is rejected. |
| 413 | `{"T":413,"mac":"AA:BB:CC:DD:EE:FF","data":"{\"T\":808}"}` | Send a raw JSON command to an added peer. data is a JSON string; ok reports local stack submission only. |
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

The latest mounting correction applies intrinsic Z +90°, then the rotated X +180° to the previous frame. New axes are (old Y, old X, -old Z), preserving handedness. Inclination uses robot gravity components (sensor az, ax, ay); raw T740 measurement axes remain unchanged. An old 179° roll / 3° pitch sample becomes approximately -3° roll / -1° pitch, without automatic bias removal. The view direction is fixed, without heading estimation. Download packages have not been updated.
