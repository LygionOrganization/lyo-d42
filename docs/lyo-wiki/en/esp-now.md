# ESP-NOW communication

Put both devices on the same Wi-Fi channel. Joining a router may change the STA channel. Factory settings enable message reception. A separate permission is required for JSON control.

1. Add the receiver's MAC on the sender and check that it appears in the peer list.
2. Send a text message and check the receiving device's log. The sender's `accepted` flag confirms local submission.
3. For JSON control, enable T416 on the receiver and authorize the intended sender. Start with a read-only `T808` command.

| T | Example | Behavior |
| --- | --- | --- |
| 411 | `{"T":411,"mode":1}` | 0 disables all reception, 1 enables messages. Legacy mode=2 is rejected. |
| 413 | `{"T":413,"mac":"AA:BB:CC:DD:EE:FF","data":"{\"T\":808}"}` | Send a raw JSON command to an added peer. data is a JSON string; ok reports local stack submission only. |
| 414 | `{"T":414,"mac":"AABBCCDDEEFF"}` | Add and persist a peer, deduplicated by T+MAC. Accepts compact or colon-separated MAC, normalizes uppercase. Broadcast: FF:FF:FF:FF:FF:FF. |
| 416 | `{"T":416,"enable":true,"allow_all":false,"macs":["AA:BB:CC:DD:EE:FF"]}` | Separate control permission. macs replaces the allowlist of previously added unicast peers. Omitted fields retain their values. |
| 416 | `{"T":416,"mac":"AA:BB:CC:DD:EE:FF","allowed":true}` | Patch one authorization; allowed=false removes it. Supports allowlists larger than one 255-byte command. |
| 417 | `{"T":417,"enable":true}` | Flash spotlight for about 80 ms and restore brightness. Does not enable motors or renew heartbeat. |
| 418 | `{"T":418,"enable":false}` | Persist buzzer preference. Lyo-D42 has no independent buzzer and stays silent; GPIO21 remains the spotlight pin.  |
| 419 | `{"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello"}` | Send text to one or more recipients. results reports accepted per MAC, meaning stack submission, not confirmed delivery. |
| 420 | `{"T":420,"after":0}` | Read mode, enable, allow_all, macs, peers, led, buzzer, buzzer_supported, ready, channel, dropped, oldest, latest and up to six events after a sequence number. |
| 421 | `{"T":421,"offset":0}` | Export up to six settings; continue at next if present. Includes Wi-Fi passwords: store securely. |
| 422 | `{"T":422,"mac":"AA:BB:CC:DD:EE:FF"}` | Remove the radio peer, all matching boot.mission T414 records and T416 allowlist references. Preserve other peers and global policy. Idempotent; never append a T422 startup record. |

## Send an ESP-NOW test message {#chat-example}

1. Verify both devices use the same Wi-Fi channel. In the receiver's web JSON console, send `{"T":411,"mode":1,"reliable":true}`. Check for `ok:true` before continuing.
2. Add a broadcast peer on the sender, then send a text message. Enter each command separately and wait for its reply.

    ```json
    {"T":414,"mac":"FF:FF:FF:FF:FF:FF","reliable":true}
    ```

    ```json
    {"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello nearby robots","reliable":true}
    ```

3. Look for the message in the receiver's chat log, or send `{"T":420,"after":0}` and check `events`. `accepted` on the sender confirms local submission. The receiver's event confirms delivery.

T411 and T414 save their settings. Chat works with JSON control disabled. To explicitly disable JSON control, send `{"T":416,"enable":false,"allow_all":false,"macs":[],"reliable":true}` on the receiver. This saves the setting and clears the existing allowlist.

## Deleting peers

Each MAC in the ESP-NOW peers list has a Delete peer button. Hosts can send `{"T":422,"mac":"AA:BB:CC:DD:EE:FF","reliable":true}`. Compact/lowercase MACs and broadcast are accepted. Success returns `ok:true,saved:true,mac,removed`; removed indicates whether a runtime/radio peer existed. An absent peer can still have stale saved entries removed. Repeated deletion neither grows the file nor rewrites unchanged flash contents.

All matching T414 records and all T416 allowlist references are removed in one boot.mission replacement. No deletion instruction is appended, and unrelated peers/settings are preserved. The UI updates authorization and command/chat recipient selections. Broadcast chat remains available by explicit selection; sending can recreate its runtime radio peer without saving a T414 entry.

Deletion is not an RX blocklist: text can still arrive, and a source can still execute JSON when allow_all is true. Use allow_all:false and a selected allowlist to restrict control.

A radio deletion failure returns peer_delete_failed_settings_unchanged without writing settings. A failed file commit preserves the original file and restores the complete radio peer configuration. If restoration also fails, boot_save_failed_peer_restore_failed and json_control_disabled:true report that JSON control is disabled in RAM. Ordinary save failures return boot_save_failed_settings_unchanged. Existing staging-write, readback and rename semantics apply; boot restores only committed settings and never replays a deletion instruction. Actual radio removal/rollback and power-loss timing remain unverified on hardware.

## Sending JSON commands from the web UI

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

T400, T411, T414, T416, T417, T418, T604 and T809 settings persist in boot.mission. Singleton T values update at their original position and remove old duplicates; T414 matches T+MAC. Identical saves do not rewrite flash. Chat, motion, current spotlight brightness and hill hold state do not persist. T809 saves all chassis configuration fields. First startup creates default mission settings. Boot restores peers before control permissions and settings do not start motion.

Export a portable boot.mission on the page and import it on another device. GET /api/boot-config?offset=0 matches T421. Only the listed settings are exported; system boot remains protected in the mission editor. Import invokes the JSON APIs one at a time: peers first, permissions next, Wi-Fi last. Wi-Fi may disconnect the page. Import merges by key and does not remove other peers on the target. Partial imports retain completed changes; query before continuing. Files start with an intro line followed by one JSON object per line. Hardware MAC, chat records and motion commands are excluded.

Validation uses simulated host and browser devices. Radio operation, USB congestion recovery, power-cycle restoration and physical notification behavior remain unverified on hardware. No flashing or wiki deployment was performed.

## Configuration commits and power-loss recovery

Settings use write temporary file, close and read back, then rename over the committed file. Short writes, mismatched readback and rename errors reject the update and preserve the committed file. Startup never promotes leftover .tmp files. boot.mission is limited to 16 KiB. Semantically identical settings, including different JSON key order, avoid flash writes; missing defaults merge in one commit.

T411, T416, T417, T418, T604 and T809 commit before changing runtime state; failure leaves the previous values. T414 first checks radio peer registration and rolls a newly added peer back if saving fails. A radio rollback failure returns boot_save_failed_peer_rollback_failed without granting control. Wi-Fi configuration returns saved:true and reboot_required:true. Restart to apply in the background; inspect /api/info for runtime status.

The Lyo-D42 application uses boot.mission as the sole store for current settings. Application settings exclusively use mission; Boot replay writes neither files nor NVS and never resumes motion. It restores Wi-Fi, peers, other settings and permissions in that order, ignores blank lines, continues past bad lines and uses the last singleton occurrence. Startup only handles a configuration allowlist, for current Wi-Fi, ESP-NOW and chassis settings. Motion, task loops and other runtime commands in boot.mission are not executed; invoke user tasks explicitly with T308. Corruption or an application error disables ESP-NOW JSON control and exposes boot_restore_ok:false in /api/info.

A filesystem mount failure preserves existing data instead of formatting. Automatic first-use initialization requires the entire filesystem partition to contain 0xFF. /api/info exposes filesystem_ready. If saved Wi-Fi cannot be applied, a temporary default Robot AP provides diagnostics without overwriting the saved configuration. An explicitly saved Wi-Fi-off setting is preserved. T601 is unsupported; filesystem erasure still requires explicit T602.

Typical Web allowlists now commit with one T416 instead of clearing and saving each peer. Lists exceeding the 255-byte command limit still use multiple steps, with JSON control disabled until complete. Batch imports also commit per command rather than as a single transaction; completed settings survive interruption. Fault-injection tests cover short/corrupt writes, readback/rename failures, leftover staging files and unchanged parameters after a rejected save. Physical flash power-cut timing remains unverified on hardware.


[Wi-Fi diagnostics, wired radio shutdown and session protocol](wifi.md).
