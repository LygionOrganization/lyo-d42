# 用主控的 JSON 指令操作外设

通过 Type-C USB 连接电脑和主控，将外设接到主控对应的总线接口。电脑通过 USB CDC 发送一行 JSON，主控解析后访问总线并返回结果。在网页 JSON 控制台也可以发送同一条指令。

下面三个例子供单独选择，适用于外接 STS/SMS 位置舵机。示例地址是 3 和 4。请改成实际外设 ID，避开底盘右轮 ID41、左轮 ID42 和广播地址。

| 用途 | 发送给主控的 JSON | 如何确认 |
| --- | --- | --- |
| 读取 ID3 的反馈 | `{"T":15,"id":3}` | 回复的 `ps` 为 1 时可读 `pos`，为 −1 时检查供电、接线和 ID |
| 修改外设 ID | `{"T":13,"old_id":3,"new_id":4,"reliable":true}` | 确认新 ID 空闲、旧 ID 唯一。收到 `ok:true` 和 `new_id:4` 后，用 ID4 查询 |
| 给 ID4 发送位置目标 | `{"T":11,"id":4,"pos":2047,"spd":100,"acc":10,"reliable":true}` | 按机构行程选取目标位置，此指令会使舵机动作。再次用 T15 查询实际位置 |

在 [USB 单条 JSON 例程](../python/json_command.py) 顶部修改 `PORT` 和 `COMMAND`，在 Python 字典中将 `true` 写为 `True`。例程自动添加 `rid` 并匹配回复。位置指令的 `dispatched:true` 表示主控已下发指令，到位情况用位置反馈确认。其他型号的外设使用各自的指令，见[完整 JSON 指令表](../../docs/lyo-wiki/zh/json-reference.md)。

[espnow_chat.jsonl](espnow_chat.jsonl) 是 ESP-NOW 无线配置和聊天示例。文件中每一行是一条完整的主控指令，可以单独复制到 JSON 控制台。配置行会更改设备设置。
