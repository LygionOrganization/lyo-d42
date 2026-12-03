# Join a local Wi-Fi network

Keep a phone on the chassis access point for setup. You need a 2.4 GHz network and its credentials. [Verify the access point first](quickstart.md).

1. Open `http://192.168.4.1/`, then open Wi-Fi settings. Leave the chassis access-point credentials in place and enter the router SSID and password.
2. Apply the settings. When the page reports that the configuration is saved, stop the chassis and restart it. The saved network takes effect at boot.
3. Join the chassis access point again. Look for the STA address on the settings page or in the `sta_ip` field at `/api/info`. A detected STA address confirms that the router assigned an IP.
4. From a computer on the same accessible network, open `http://<STA IP>/`. Check that live wheel feedback appears. If STA does not connect, verify the 2.4 GHz SSID and password from the access point. If an IP is shown but the page is unreachable, look for guest network or client isolation.

![Wi-Fi settings with the STA address assigned by the router](figures/wifi.png)

The network name and addresses in the screenshot are examples. Use the AP address while connected to the chassis hotspot and the assigned STA address when connected through the router.

If the router connection fails, reconnect your phone to the chassis hotspot and open Wi-Fi settings. Check the 2.4 GHz network name, capitalization, and password. Save any corrections and restart the stationary chassis. It only tries to join the router at startup.

## Radio startup and temporary shutdown

Radio initialization runs independently of USB CDC and CAN. The under-30-second startup target still needs a hardware timing check.

Startup tries configured STA for up to 8 seconds, then scans asynchronously if disconnected. Scan completion is bounded by 15 seconds from radio startup. AP candidates 1/6/11 are scored using RSSI, contention cost and adjacent-channel overlap; failure falls back to channel 1. busy_env is an approximate warning, not a spectrum measurement or automatic shutdown. A connected STA determines the shared AP channel. No periodic rescan/reconnect is performed after startup; disconnected AP retains its channel. ESP-NOW uses that current channel.

T400 no longer accepts a manual channel selection; old channel fields are ignored. SSID/password settings remain in boot.mission. Saving Wi-Fi configuration returns reboot_required:true; restart manually to apply. mode=0 disables radio. Add runtime:true to disable until reboot without overwriting settings:

```json
{"T":400,"mode":0,"runtime":true}
```

Use CAN op13 (`0x0D`) to request the same runtime shutdown. For node 1 and sequence 42:

```sh
cansend can0 601#2A8D000000000000
```

Reply `581` contains sequence, op13, and status. Status `0` confirms submission and `1` reports failure. Shutdown also stops ESP-NOW. Verify that the access point disappears and CAN still responds. See [manual shutdown and the startup service](linux-spi-can-examples.md#wireless-off).

OLED shows CAN ID/CH, cached voltage/short AP SSID, AP IP and STA IP/status. Network changes update during idle windows; ordinary voltage checks are at most once per minute and identical frames are skipped. No OLED is required. /api/info exposes actual channel, wifi_phase, busy_env, sta_rssi and ap_client_rssi (1 means unavailable).

The browser uses /ws: the focused control page prepares its session in advance, so ready keyboard/joystick input sends immediately without a per-gesture handshake, changing targets up to 20 Hz, unchanged targets/heartbeats at 10 Hz, telemetry at 1 Hz. DualSlot retains only the latest pending speed; bounded reliable commands remain available. Successful high-rate results are not broadcast. Release sends zero with the configured ramp; blur/navigation/page close releases ownership. During manual driving, Space sends T804 with zero linear and angular speed and 1.5 m/s² braking. It clears held input and keeps the control session. During a position move or if the velocity command cannot be sent, Space falls back to T800. Backpressure discards input rather than accumulating commands.

WS clients explicitly send {"control":"arm","nonce":1}; the reply contains control=armed, session, seq, now and nonce. Motion/enable/hold/heartbeat frames include session, increasing seq and stamp (server now plus monotonic elapsed time since receiving the handshake reply). Duplicate/reversed sequences, expired sessions and commands at least 200 ms old are rejected, including at execution. A server-side 500 ms watchdog stops only the wireless owner. Disconnect, T800 and faults revoke sessions; reconnect never resumes prior motion. Successful wired motion/heartbeat takes ownership and survives later wireless timeout/release. Global T800 always stops all sources.

Send HTTP JSON to `/api/cmd`. Queries and non-motion debugging need no session. To drive, POST an empty body to `/api/control/claim` to obtain `session` and `now`, then attach `seq` and `stamp` to motion commands. One HTTP or WebSocket controller can hold ownership at a time. A conflict returns `409`. Motion stops at 500 ms without valid input, and ownership can be reclaimed after one second. The Python and Rust transports handle the handshake. Queries leave the motion heartbeat unchanged.

/api/chassis includes web_dropped, web_timeouts and web_queue_max_ms (maximum command age including estimated transport time). Host tests cover scoring/startup decisions, sequence/session/expiry, wired takeover, watchdog, CAN encoding and UI. Actual radio behavior, channel retention, ESP-NOW, I2C faults, startup timing and physical response require hardware acceptance. No hardware was flashed.

Velocity T802–T804 always uses the latest-target slot, including reliable requests. T801 disable clears pending commands and requests an immediate hard stop.

[Espressif AP/STA shared-channel reference](https://docs.espressif.com/projects/esp-idf/en/release-v5.3/esp32s3/api-guides/wifi.html).


At startup, peer records load from `boot.mission`. ESP-NOW registers them after initialization. HTTP starts when the network task signals it is ready.


## WebSocket control recovery

Up to four pages can remain connected. An open observer does not own motion control. The focused control page prepares its session before input; ready keyboard/joystick gestures send immediately without another handshake. An active controller is never displaced: competitors receive a busy message instead of a reconnect loop. Blur, navigation and page close release a prepared session too. Idle ownership can be reclaimed after one second. If the connection is not ready, gestures are discarded with a visible prompt, never queued for later execution.

The browser uses WebSocket for connection status and sends a ping when it connects, then once per second. A matching pong with a short round trip refreshes the browser's estimate of controller time without renewing motion heartbeat or ownership. After 3.5 seconds without a reply the browser retires the socket and reconnects without waiting for its TCP close handshake. Reconnection clears earlier inputs. Give a fresh input to drive again.

Normal ownership release reports stopped without increasing the heartbeat timeout counter. Telemetry HTTP failure only marks data stale. An aged target is dropped without invalidating the session or clearing live input; the next fresh sequenced target may execute. No motion is retried. The 200 ms target freshness limit and independent 500 ms motion watchdog remain. T800 and real faults still stop and invalidate old motion. Browser acceleration: 0.01–1 m/s²; spotlight steps: 0%, 20%, 40%, 60%, 80%, 100%, with zero sent immediately. Hardware latency and radio stability remain unverified.
