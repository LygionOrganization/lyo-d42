# Controlling bus devices through the chassis

Connect the host to the chassis Type-C USB port and the peripheral to its matching bus connector. Send one JSON object per line over USB CDC. The chassis handles the bus transaction and returns the result. The Web JSON console accepts the same commands.

Choose each example individually. These commands target an external STS/SMS position servo. Replace addresses 3 and 4 with the actual peripheral IDs. Keep wheel IDs 41 (right) and 42 (left) and broadcast addresses out of peripheral writes.

| Task | JSON sent to the chassis | Check the result |
| --- | --- | --- |
| Read feedback from ID 3 | `{"T":15,"id":3}` | Read `pos` when `ps` is 1. If it is −1, check power, wiring and the ID |
| Assign a new ID | `{"T":13,"old_id":3,"new_id":4,"reliable":true}` | Use a unique old ID and an unused new ID. After `ok:true` and `new_id:4`, query ID 4 |
| Send a position target to ID 4 | `{"T":11,"id":4,"pos":2047,"spd":100,"acc":10,"reliable":true}` | Select a target within the mechanism’s travel. This moves the servo. Read its actual position with T15 |

Edit `PORT` and `COMMAND` in the [single-command USB example](../python/json_command.py). Use `True` in a Python dictionary. The example adds a `rid` and matches the reply. A position response with `dispatched:true` confirms dispatch. Read position feedback to check arrival. For other devices, see the [JSON command reference](https://wiki.lygion.ai/en/reference/robots/lyo-d42/json-reference/).

[espnow_chat.jsonl](espnow_chat.jsonl) contains ESP-NOW wireless settings and chat commands. Each line is one complete chassis command that you can paste into the JSON console individually. Configuration commands change device settings.
