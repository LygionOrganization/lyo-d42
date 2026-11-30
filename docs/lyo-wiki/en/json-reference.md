# Complete JSON Command Reference

Choose a function and expand a command. Check the target device, ID, and units before copying its JSON. The notes below each example explain its parameters.

Start with the [JSON interface guide](api.md) for transports, high-frequency/reliable slots and result handling.

Extension examples use ID3 / ID4: replace them with your actual IDs. ID42 / ID41 are chassis wheels; broadcast writes to0 /254 are protected. Node, servos and external UI modules require additional hardware.

Motion examples move hardware; configuration and ID examples change devices. Check the target and parameters before sending.

## Chassis motion, hold and spotlight {#chassis}

The maximum wheel speed is **0.50 m/s**. Stream velocity through the high-frequency slot; use the reliable slot for position tasks and settings. T800 bypasses the queues and has no execution ACK.

??? example "T800 · Stop and disable"

    ```json
    {"T":800}
    ```

    Hard stop/disable, clear queues and cancel hold; bypass soft stop. No JSON execution ACK.

??? example "T801 · Enable"

    ```json
    {"T":801,"enable":true,"reliable":true}
    ```

    Explicit enable/disable; normal motion auto-enables.

??? example "T802 · Wheel RPM"

    ```json
    {"T":802,"left":5,"right":5,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration.

??? example "T803 · Wheel speed"

    ```json
    {"T":803,"left":0.05,"right":0.05,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration.

??? example "T804 · ROS twist"

    ```json
    {"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2: 0.01–5 m/s², sent with the speed target. At zero speed, soft_stop=true ramps down; false stops directly. Legacy acc uses register units; do not combine. Keep sending motion updates or T810 during motion/deceleration.

??? example "T805 · Distance"

    ```json
    {"T":805,"distance":0.1,"speed":0.03,"reliable":true,"accel_mps2":0.2}
    ```

    Start relative motion at rest; speed0.005..max_speed and no more than0.50m/s (raise the configured limit first). accel_mps2 is0.01–5m/s², converted to native driver acceleration. Continue T810 during the task.

??? example "T806 · Turn"

    ```json
    {"T":806,"degrees":90,"speed":0.03,"reliable":true,"accel_mps2":0.2}
    ```

    Start relative motion at rest; speed0.005..max_speed and no more than0.50m/s (raise the configured limit first). accel_mps2 is0.01–5m/s², converted to native driver acceleration. Continue T810 during the task.

??? example "T807 · Spotlight"

    ```json
    {"T":807,"brightness":0.1,"reliable":true}
    ```

    Brightness0 is off; nonzero maps from minimum PWM duty (default10%) to100%. Does not renew motion heartbeat.

??? example "T808 · Chassis state"

    ```json
    {"T":808,"reliable":true}
    ```

    Read cached state, wheel temperatures and optional raw/valid current, not amperes. Queries do not renew heartbeat.

??? example "T809 · Chassis configuration"

    ```json
    {"T":809,"can_id":1,"max_speed":0.5,"min_duty":0.1,"timeout_ms":3000,"current":200,"reliable":true}
    ```

    Save supplied fields while disabled. max_speed maximum and default are0.50m/s; timeout_ms is100–60000, default3000.

??? example "T810 · Heartbeat"

    ```json
    {"T":810}
    ```

    Renew only an enabled chassis; never auto-enable. Motion, deceleration, position tasks and hold need updates.

??? example "T811 · Hill hold"

    ```json
    {"T":811,"hold":true,"reliable":true}
    ```

    Auto hill hold: driving remains available; zero speed or completed moves hold at current 60. Heartbeat required.

## ESP-NOW communication and peers {#espnow}

See [ESP-NOW communication](esp-now.md) for pairing, permissions, chat and deletion.

??? example "T410 · Initialize ESP-NOW"

    ```json
    {"T":410,"longrange":0,"reliable":true}
    ```

    longrange: 0 normal, 1 long range. Both peers need compatible mode and the same channel.

??? example "T411 · Set ESP-NOW receive mode"

    ```json
    {"T":411,"mode":1,"reliable":true}
    ```

    mode=0 receive off, 1 receive messages. T416 separately authorizes JSON control. Saved in boot.mission; mode=2 is rejected.

??? example "T412 · Read MAC address"

    ```json
    {"T":412,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T413 · Send ESP-NOW JSON"

    ```json
    {"T":413,"mac":"FF:FF:FF:FF:FF:FF","data":"{\"T\":205}","reliable":true}
    ```

    Send raw JSON to an added peer; data is an escaped JSON string. At most249 UTF-8 payload bytes and255 bytes per complete host request. ok means local stack submission, not remote execution. Recipients must enable reception/JSON control and authorize the sender MAC.

??? example "T414 · Add ESP-NOW peer"

    ```json
    {"T":414,"mac":"FF:FF:FF:FF:FF:FF","reliable":true}
    ```

    Accepts 12 hex digits or colon-separated MAC, normalized to uppercase. Saved by T+MAC without duplicates. Adding a peer does not authorize control.

??? example "T416 · ESP-NOW control policy"

    ```json
    {"T":416,"enable":false,"allow_all":false,"macs":[],"reliable":true}
    ```

    macs replaces the allowlist; mac + allowed patches one peer. Omitted enable / allow_all remain unchanged. Allowlist entries must be added unicast peers.

??? example "T417 · ESP-NOW receive light notice"

    ```json
    {"T":417,"enable":true,"reliable":true}
    ```

    Persist receive flash setting. Briefly flashes the Lyo-D42 spotlight and restores its brightness.

??? example "T418 · ESP-NOW receive buzzer notice"

    ```json
    {"T":418,"enable":false,"reliable":true}
    ```

    Persist buzzer setting. Lyo-D42 has no independent buzzer and stays silent.

??? example "T419 · Send ESP-NOW chat message"

    ```json
    {"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello","reliable":true}
    ```

    macs selects one or more peers or broadcast. text is never executed as JSON. Reports stack submission, not confirmed delivery.

??? example "T420 · ESP-NOW status and message queue"

    ```json
    {"T":420,"after":0,"reliable":true}
    ```

    Read mode, policy, peers, notices, channel, drops and up to six volatile events after a sequence number. Does not renew motion heartbeat.

??? example "T421 · Export startup settings"

    ```json
    {"T":421,"offset":0,"reliable":true}
    ```

    Read up to six boot.mission settings; continue at next when present. Includes Wi-Fi passwords. Excludes motion commands and chat records.

??? example "T422 · Delete ESP-NOW peer"

    ```json
    {"T":422,"mac":"AA:BB:CC:DD:EE:FF","reliable":true}
    ```

    Remove the radio peer, all matching boot.mission T414 records and T416 allowlist references. Preserve other peers and global policy. Idempotent; never append a T422 startup record.

## Onboard IMU {#imu}

??? example "T740 · Read onboard IMU"

    ```json
    {"T":740,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

### T741 · Calibrate roll and pitch to level {#t741}

```json
{"T":741,"save":true,"reliable":true}
```

Place the chassis on a level surface and keep it still. The command above captures the current gravity direction and writes the roll and pitch reference to `boot.mission`.

| Task | JSON | Result |
| --- | --- | --- |
| Zero for this boot | `{"T":741,"save":false,"reliable":true}` | Uses the current pose as the level reference. The next boot loads the saved reference |
| Restore the default reference | `{"T":741,"roll_deg":0,"pitch_deg":0,"save":true,"reliable":true}` | Sets both reference angles to zero and saves them |
| Verify the zero | `{"T":740,"reliable":true}` | Keep the chassis still. Expect `tilt.valid: true` and `tilt.roll` and `tilt.pitch` near 0° |

`save` is a boolean and defaults to `true`. Supply `roll_deg` and `pitch_deg` together when setting explicit angles. The units are degrees. Roll ranges from −180 to 180 and pitch from −90 to 90.

A successful reply contains `ok:true`, the reference angles `roll_deg` and `pitch_deg`, and whether the setting was persisted in `saved`. Read the angles in `tilt` to verify the zero.

Send T741 over a [JSON interface](api.md). CAN op14 reads IMU data. Level calibration updates the roll and pitch reference while leaving raw acceleration and angular-velocity readings unchanged.

If the reply reports `imu_no_fresh_sample` or `imu_invalid_gravity`, hold the chassis still and check T740 first. `boot_save_failed_settings_unchanged` reports a failed save and retains the previous reference.

## Wi-Fi and message outputs {#network}

??? example "T400 · Configure Wi-Fi"

    ```json
    {"T":400,"mode":1,"ap_ssid":"LYgion","ap_password":"12345678","sta_ssid":"ssid","sta_password":"password","reliable":true}
    ```

    SSID/passwords are stored in boot.mission; restart for automatic channel selection. Legacy channel is ignored. mode=0 disables radio; runtime:true makes this temporary.

??? example "T401 · Read Wi-Fi configuration"

    ```json
    {"T":401,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T402 · Read AP IP"

    ```json
    {"T":402,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T403 · Read station IP"

    ```json
    {"T":403,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T603 · Read message output settings"

    ```json
    {"T":603,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T604 · Set message outputs"

    ```json
    {"T":604,"echo":1,"uart":0,"usb":1,"reliable":true}
    ```

    echo/uart/usb are 0 or 1; disabling usb suppresses USB result output.

??? example "T605 · UART0 forwarding mode"

    ```json
    {"T":605,"sf":1,"reliable":true}
    ```

    sf=1 forwards UART0 bytes to the servo bus (default); sf=0 parses UART0 input as JSON.

## Bus scan, Node, stepper and encoder {#bus}

Use T800–811 for normal driving. Raw stepper debugging takes control away from the chassis state machine; explicitly disable debug outputs before leaving it.

??? example "T700 · Scan bus IDs"

    ```json
    {"T":700,"first":0,"last":20,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T710 · TTL Node change ID"

    ```json
    {"T":710,"id":3,"new_id":4,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T711 · TTL Node PWM"

    ```json
    {"T":711,"id":3,"ch":1,"pwm":0,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T712 · TTL Node RGB"

    ```json
    {"T":712,"id":3,"ch":0,"r":1,"g":0,"b":0,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T713 · TTL Node read S.BUS"

    ```json
    {"T":713,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T720 · Stepper / encoder change ID"

    ```json
    {"T":720,"id":3,"new_id":4,"reliable":true}
    ```

    Distinct id/new_id integers in 0–253; connect devices individually. Verifies the new ID. Shared by encoders and steppers.

??? example "T721 · Stepper mode"

    ```json
    {"T":721,"id":3,"mode":0,"reliable":true}
    ```

    mode=0 position, 1 velocity, 2 follower. Mode 2 requires leader_id (secondary ID, 0–253, distinct from own primary ID) matching the leader. Mode writes disable output; switching 0/1 needs no restart.

??? example "T722 · Stepper position reference"

    ```json
    {"T":722,"id":3,"pos":0,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T723 · Stepper feedback"

    ```json
    {"T":723,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T724 · Stepper position target"

    ```json
    {"T":724,"id":3,"pos":3200,"speed":100,"acc":10,"current":150,"reliable":true}
    ```

    pos=0–65534, speed=1–32767, acc=0–254, current=0–1000. Register units; current is not amperes. Set position mode and enable first.

??? example "T725 · Stepper continuous speed"

    ```json
    {"T":725,"id":3,"speed":0,"acc":10,"current":150}
    ```

    speed=-32767–32767, 0 stops; acc=0–254, current=0–1000. Set velocity mode and enable first.

??? example "T726 · Stepper output enable"

    ```json
    {"T":726,"id":3,"enable":0,"reliable":true}
    ```

    enable=0 disables output, 1 enables it.

??? example "T730 · Encoder position reference"

    ```json
    {"T":730,"id":3,"pos":0,"reliable":true}
    ```

    pos=0–65534; saves current position reference without motion.

??? example "T732 · Encoder position and speed"

    ```json
    {"T":732,"id":3,"reliable":true}
    ```

    Returns pos/speed; 4096 counts/turn, multi-turn position 0–65534. Accumulated turns do not survive power loss.

## External servos {#servos}

??? example "T10 · Set controller bus baud rate"

    ```json
    {"T":10,"baud":1000000,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T11 · STS/SMS position"

    ```json
    {"T":11,"id":3,"pos":2047,"spd":100,"acc":0,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T12 · STS/SMS calibrate midpoint"

    ```json
    {"T":12,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T13 · STS/SMS change ID"

    ```json
    {"T":13,"old_id":3,"new_id":4,"reliable":true}
    ```

    Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing.

??? example "T14 · STS/SMS torque enable"

    ```json
    {"T":14,"id":3,"state":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T15 · STS/SMS feedback"

    ```json
    {"T":15,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T16 · STS/SMS synchronized targets"

    ```json
    {"T":16,"id":[3,4],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0],"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T17 · STS/SMS simple synchronized targets"

    ```json
    {"T":17,"id":[3,4],"idn":2,"pos":[2047,2047],"reliable":true}
    ```

    Speed and acceleration are fixed at0; zero semantics depend on the servo. Use T=16 for explicit speed limits.

??? example "T21 · HLS position"

    ```json
    {"T":21,"id":3,"pos":2047,"spd":100,"acc":0,"cl":500,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T22 · HLS calibrate midpoint"

    ```json
    {"T":22,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T23 · HLS change ID"

    ```json
    {"T":23,"old_id":3,"new_id":4,"reliable":true}
    ```

    Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing.

??? example "T24 · HLS torque enable"

    ```json
    {"T":24,"id":3,"state":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T25 · HLS feedback"

    ```json
    {"T":25,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T26 · HLS synchronized targets"

    ```json
    {"T":26,"id":[3,4],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0],"tor":[500,500],"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T27 · HLS simple synchronized targets"

    ```json
    {"T":27,"id":[3,4],"idn":2,"pos":[2047,2047],"tor":[500,500],"reliable":true}
    ```

    Fixed speed60 and acceleration50; tor sets each axis current limit. Use T=26 for full parameters.

??? example "T31 · SCS position"

    ```json
    {"T":31,"id":3,"pos":511,"time":0,"spd":100,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T33 · SCS change ID"

    ```json
    {"T":33,"old_id":3,"new_id":4,"reliable":true}
    ```

    Distinct integer old_id / new_id in 0–253. Connect one device at a time. Rejects occupied IDs and verifies the new ID after writing.

??? example "T34 · SCS torque enable"

    ```json
    {"T":34,"id":3,"state":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T35 · SCS feedback"

    ```json
    {"T":35,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T36 · SCS synchronized targets"

    ```json
    {"T":36,"id":[3,4],"idn":2,"pos":[511,511],"spd":[100,100],"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T37 · SCS simple synchronized targets"

    ```json
    {"T":37,"id":[3,4],"idn":2,"pos":[511,511],"reliable":true}
    ```

    Speed is fixed at0, which may mean maximum speed. Use T=36 for explicit speed limits.

??? example "T100 · Set controller bus baud rate"

    ```json
    {"T":100,"baud":1000000,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T101 · Select generic servo type"

    ```json
    {"T":101,"type":1,"reliable":true}
    ```

    type=0 SCS, 1 STS/SMS, 2 HLS; prefer the model-specific commands.

??? example "T102 · Set servo coordinate conversion"

    ```json
    {"T":102,"steps":4096,"angle":360,"reliable":true}
    ```

    steps is servo counts per turn; angle is travel in degrees. This changes servo conversion, not an external encoder.

??? example "T103 · Generic servo feedback"

    ```json
    {"T":103,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T104 · Generic servo ping"

    ```json
    {"T":104,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T105 · Generic servo change ID"

    ```json
    {"T":105,"old_id":3,"new_id":4,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T106 · Generic servo calibrate midpoint"

    ```json
    {"T":106,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T107 · Generic servo move to midpoint"

    ```json
    {"T":107,"id":3,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T108 · Generic servo torque enable"

    ```json
    {"T":108,"id":3,"state":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T109 · SCS step position"

    ```json
    {"T":109,"id":3,"pos":512,"time":0,"spd":100,"move":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T112 · SCS degree target"

    ```json
    {"T":112,"id":3,"mid":512,"ang":10,"spd":10,"move":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T115 · SCS radian target"

    ```json
    {"T":115,"id":3,"mid":512,"rad":0.785,"spd":0.2,"move":1,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T118 · Trigger deferred servo moves"

    ```json
    {"T":118,"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T119 · SCS torque limit"

    ```json
    {"T":119,"id":3,"limit":500,"reliable":true}
    ```

    Legacy advanced interface; use the model-specific driver library for torque-limit configuration.

## External lights and OLED {#modules}

??? example "T200 · Legacy LED single color"

    ```json
    {"T":200,"id":40,"set":[1,255,0,0],"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T201 · Legacy LED all colors"

    ```json
    {"T":201,"id":40,"set":[9,0,0],"reliable":true}
    ```

    Set fields as shown; verify target hardware and power before execution.

??? example "T202 · OLED single line"

    ```json
    {"T":202,"line":1,"text":"Hello, world!","update":1,"reliable":true}
    ```

    Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII.

??? example "T203 · OLED refresh"

    ```json
    {"T":203,"reliable":true}
    ```

    Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII.

??? example "T204 · OLED four lines"

    ```json
    {"T":204,"l1":"Hello, world!","l2":"Hello, world!","l3":"Hello, world!","l4":"Hello, world!","reliable":true}
    ```

    Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII.

??? example "T205 · OLED clear"

    ```json
    {"T":205,"reliable":true}
    ```

    Requires the external UI Module (A) SSD1306 OLED; line is 1–4, update=1 refreshes immediately. Default font uses ASCII.

??? example "T208 · Legacy Node change ID"

    ```json
    {"T":208,"old":3,"new":4,"reliable":true}
    ```

    Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback.

??? example "T209 · Legacy Node PWM"

    ```json
    {"T":209,"id":3,"ch":0,"pwm":1000,"reliable":true}
    ```

    Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback.

??? example "T210 · Legacy Node single LED"

    ```json
    {"T":210,"id":3,"ch":0,"r":7,"g":7,"b":7,"reliable":true}
    ```

    Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback.

??? example "T211 · Legacy Node flush"

    ```json
    {"T":211,"id":3,"num":2,"reliable":true}
    ```

    Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback.

??? example "T212 · Legacy Node all LEDs"

    ```json
    {"T":212,"id":3,"num":2,"r":7,"g":7,"b":7,"reliable":true}
    ```

    Retained legacy Node interface; prefer T=710…713 for validated fields and structured feedback.

## Mission scripts {#missions}

??? example "T0 · Stop mission loop"

    ```json
    {"T":0}
    ```

    Requests loop exit and clears pending commands; does not disable motors.

??? example "T51 · Wait milliseconds"

    ```json
    {"T":51,"delay":1000,"reliable":true}
    ```

    delay: milliseconds to wait; useful between mission steps.

??? example "T300 · List missions"

    ```json
    {"T":300,"reliable":true}
    ```

    offset defaults to 0; 16 names per page, next=-1 ends pagination. Includes unfinished drafts.

??? example "T301 · Create mission"

    ```json
    {"T":301,"name":"demo","intro":"introduction for this mission file.","reliable":true}
    ```

    name: 1–32 ASCII letters, digits, underscores or hyphens. intro: at most 96 UTF-8 bytes. Existing missions are not overwritten.

??? example "T302 · Read mission"

    ```json
    {"T":302,"name":"demo","reliable":true}
    ```

    offset is a zero-based step offset; up to 8 steps per page, returns intro/steps/total/next.

??? example "T303 · Append mission step"

    ```json
    {"T":303,"name":"demo","json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    json is an escaped JSON string. Maximum 64 steps and 16 KB per file; no rid or T=300…399 inside a step.

??? example "T304 · Insert mission step"

    ```json
    {"T":304,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    step is 1-based; insert before that step. json is an escaped JSON string.

??? example "T305 · Replace mission step"

    ```json
    {"T":305,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    step is 1-based; replaces an existing step. json is an escaped JSON string.

??? example "T306 · Delete mission step"

    ```json
    {"T":306,"name":"demo","step":1,"reliable":true}
    ```

    step is 1-based; deletes the specified step.

??? example "T307 · Run one mission step"

    ```json
    {"T":307,"name":"demo","step":1,"reliable":true}
    ```

    step is 1-based; executes one saved step and may cause motion.

??? example "T308 · Run mission"

    ```json
    {"T":308,"name":"demo","interval":1000,"loop":1,"reliable":true}
    ```

    interval: extra delay after each step, 0–60000 ms. loop: 1–10000 or -1 for infinite. T=0 exits the loop.

??? example "T309 · Delete mission"

    ```json
    {"T":309,"name":"demo","reliable":true}
    ```

    Deletes a saved mission; cannot be undone.

??? example "T310 · Commit verified draft"

    ```json
    {"T":310,"source":"draft_upload","name":"demo","overwrite":false,"reliable":true}
    ```

    source must start with draft_; name is the destination. Overwriting requires explicit overwrite:true.

## Raw CAN frames and system maintenance {#system}

??? example "T501 · Send CAN frame"

    ```json
    {"T":501,"id":291,"ext":false,"data":[17,34,51],"reliable":true}
    ```

    CAN 2.0A standard data frames at 500 kbit/s; id 0–2047, ext omitted or 0/false, data 0–8 bytes in 0–255. Success means local driver acceptance, not peripheral execution.

??? example "T399 · Erase filesystem"

    ```json
    {"T":399,"reliable":true}
    ```

    Erases all missions and filesystem configuration; does not restart automatically. Irreversible.

??? example "T600 · Restart controller"

    ```json
    {"T":600,"reliable":true}
    ```

    Restarts immediately and disconnects; an execution reply may not arrive.

??? example "T602 · Erase filesystem"

    ```json
    {"T":602,"reliable":true}
    ```

    Erases all missions and filesystem configuration; does not restart automatically. Irreversible.

<!-- Generated by tools/build_json_reference.py from docs/command-catalog.json. -->
