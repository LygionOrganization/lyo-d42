# ESP-NOW with the generic request API

The Python and Rust clients expose `request` for T411, T413 and T414–422. Use USB CDC, HTTP or WebSocket; the chassis CAN transport does not carry these commands. No SDK version change is required.

```python
import json

client.request({"T": 414, "mac": "AABBCCDDEEFF", "reliable": True})
client.request({"T": 419, "macs": ["AA:BB:CC:DD:EE:FF"], "text": "Hello", "reliable": True})
client.request({"T": 413, "mac": "AA:BB:CC:DD:EE:FF",
                "data": json.dumps({"T": 808}, separators=(",", ":")), "reliable": True})
state = client.request({"T": 420, "after": 0})
```

T413 sends raw JSON without the chat envelope. Add the peer first. Recipients must enable
reception and JSON control and authorize the sender MAC. The result confirms local stack
submission only; remote query results are not automatically returned. Check both the
249-byte wireless payload limit and the 255-byte complete host request limit, including
JSON escaping and request metadata. The web ESP-NOW tab uses this same interface and
sends to each selected peer separately, without automatic retries.

To remove a peer and its saved control authorization:

```python
client.request({"T": 422, "mac": "AA:BB:CC:DD:EE:FF", "reliable": True})
```

T422 removes matching T414 records and allowlist references in one boot.mission commit;
it never appends a deletion record. Repeated deletion succeeds without growing the file.
Other peers and the global allow-all setting are preserved. Failed file commits restore
the radio peer; if that restoration also fails, the error explicitly reports it and JSON
control is disabled in RAM. The saved configuration remains unchanged on failure.

Receive events are unsolicited `T:419,event:espnow_rx` records. The generic request API matches rid and may discard unsolicited records; recover them by polling T420 with the last processed seq. First read latest and start there for a fresh viewing session. Advance after through each page of events, and check oldest for gaps. The 32-entry RAM transport buffer is bounded and never persists chat. Do not treat accepted as confirmed radio delivery. Use incremental T416 mac/allowed updates for large allowlists. Host commands remain limited to 255 UTF-8 bytes.

See [the complete API](../docs/ESP_NOW_EN.md) for defaults, permissions, packet format, startup configuration export and hardware verification limits.

Configuration persistence now commits boot.mission before changing runtime settings. T809 exclusively uses this store; old NVS is not read or migrated. Failed saves preserve previous values. Consult /api/info filesystem_ready and boot_restore_ok for startup diagnostics. A multi-command import is not one transaction.
