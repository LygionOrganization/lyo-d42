# JSON 接口

本文适用于 **Lyo-D42 1.0.0**。初次连接先发送 `T808`，确认回复里的 `rid` 与请求一致。收到状态后，再从[完整指令表](json-reference.md)选择功能。

## 按功能找指令

| 要做什么 | 阅读入口 |
| --- | --- |
| 驾驶、停车、定距、转向、驻坡、射灯 | [底盘完整指令 T800–811](json-reference.md#chassis) |
| ESP-NOW 聊天、发送 JSON、添加/删除 MAC、设置控制权限 | [ESP-NOW 完整指令](json-reference.md#espnow) · [使用流程](esp-now.md) |
| 读取板载惯性传感器、校准回零 | [IMU 查询 T740](json-reference.md#imu) · [横滚与俯仰回零 T741](json-reference.md#t741) |
| 修改 Wi-Fi、设置 USB/UART 消息输出 | [网络与输出指令](json-reference.md#network) |
| 扫描设备、控制 Node、步进电机或编码器 | [总线设备指令](json-reference.md#bus) |
| 控制外接舵机、OLED 或灯光模块 | [舵机指令](json-reference.md#servos) · [外接模块指令](json-reference.md#modules) |
| 创建、读取、保存、运行任务脚本 | [任务脚本指令](json-reference.md#missions) |
| 重启、清文件系统、发送原始 CAN 帧 | [系统维护指令](json-reference.md#system) |

[完整 JSON 功能指令表](json-reference.md) 按功能收录全部已审核指令，每条均提供完整 JSON 和对应说明。CAN 接线、帧格式及字节表请看 [CAN 总线通信](can.md)。

## 先发送一条状态查询

在 WEB UI 的 **JSON 控制台** 中粘贴下面的对象并点击发送。也可以从 USB CDC、HTTP 或 WebSocket 发送同一条指令。

```json
{"T":808,"rid":1,"reliable":true}
```

这条指令读取状态，不使底盘运动，也不延长运动心跳。返回结果中应有相同的 `rid:1` 和 `ok:true`；`enabled`、`state`、`wheels` 分别用于查看使能状态、运行状态和车轮反馈。

| 从哪里发送 | 操作方法 |
| --- | --- |
| WEB UI | JSON 控制台会显示发送结果 |
| USB CDC | 将完整 JSON 编码为 UTF-8，末尾加换行；接线和串口设置见 [USB CDC 与 UART](usb-cdc.md) |
| HTTP | `POST http://192.168.4.1/api/cmd`，请求类型 `application/json`；之后读取 `GET /api/result`，按相同 `rid` 找结果 |
| WebSocket | 连接 `ws://192.168.4.1/ws`，每帧发送一个完整 JSON；持续接收并匹配 `rid` |
| ESP-NOW | 用 T413 发送给另一台设备，先完成 [对端与权限设置](esp-now.md)；该通道不自动回传远端执行结果 |

HTTP 示例（设备地址按当前网络修改）：

```powershell
Invoke-RestMethod -Method Post -Uri http://192.168.4.1/api/cmd -ContentType application/json -Body '{"T":808,"rid":1,"reliable":true}'
Invoke-RestMethod -Uri http://192.168.4.1/api/result
```

HTTP 返回 `202` 只表示指令已接收；最终结果需要匹配 `rid` 后查看 `ok`，失败时查看 `error`。`/api/result` 只保留最新一条带 `rid` 的结果，同时最多等待一条请求，避免其它客户端覆盖结果。`rid` 可使用 0–4294967295 的整数，每次请求换一个值。

每条指令最多 **255 UTF-8 字节**，不含串口末尾换行。中文通常占多个字节。通过串口发送时一行一条，通过 HTTP/WS 发送时一个请求/帧一个对象。

## 高频槽和可靠槽怎么选

连续驾驶时，旧速度目标很快就会失去意义；保存配置、添加对端时，每一条操作都需要得到处理。根据这个区别选择发送方式：

| 使用场景 | 发送方式 | 排队行为 |
| --- | --- | --- |
| 遥控驾驶、持续更新左右轮速度、心跳 | **高频槽**：省略 `reliable`，或写 `reliable:false` | 只保留最新一条尚未执行的指令，新目标覆盖旧目标 |
| 定距/定角、保存配置、添加/删除对端、发送单条消息或读取需匹配的结果 | **可靠槽**：添加 `reliable:true` | 最多缓存 8 条，按进入可靠槽的顺序取出；满时拒绝新指令，HTTP 返回 429 |

高频驾驶示例：约每 100 ms 发送新的速度目标，松开控制时发送零速度。

```json
{"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

可靠槽示例：停用底盘后保存心跳超时，等待本次结果再发送下一项配置。

```json
{"T":809,"timeout_ms":3000,"rid":2,"reliable":true}
```

两个槽共用执行器；都有待执行指令时交替取出，已开始执行的指令不会被新指令抢占。可靠槽避免待执行指令被新目标覆盖，**不保证动作成功、网络送达或无线对端已执行**。出现超时先查询状态，不要盲目重发定距、转向或写设置。

`{"T":800}` 强制停车停用、清空两槽并退出任务循环，绕过普通排队；它没有 JSON 执行 ACK，应再查询状态确认。`{"T":0}` 只退出任务循环，不等于底盘停车。

## 常用操作

### 驾驶和停车

让底盘以 0.05 m/s 前进，加速度 0.2 m/s²：

```json
{"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

`v` 为 m/s，正数前进；`w` 为 rad/s，正数逆时针。普通运动会自动使能，无需反复发送 T801。左轮 ID42、右轮 ID41，公开轮速以前进为正；单轮最高速度 **0.50 m/s**，连续速度超限时同比缩放。

按给定加速度减速至零：

```json
{"T":804,"v":0,"w":0,"accel_mps2":0.2,"soft_stop":true}
```

需要立即停用时发送：

```json
{"T":800}
```

`accel_mps2` 范围 0.01–5 m/s²，随目标速度一起发送；不要与旧寄存器字段 `acc` 混用。`soft_stop:false` 在目标为零时直接停车；故障、T800 和心跳超时始终直接停用。独立控制左右轮 m/s 用 T803，轮 rpm 用 T802，完整示例见 [底盘指令表](json-reference.md#chassis)。

### 定距和转向

静止时前进 0.1 m：

```json
{"T":805,"distance":0.1,"speed":0.03,"accel_mps2":0.2,"rid":10,"reliable":true}
```

静止时原地逆时针转 90°：

```json
{"T":806,"degrees":90,"speed":0.03,"accel_mps2":0.2,"rid":11,"reliable":true}
```

两条示例分别执行，不要同时发送。`distance` 可为 −100–100 m，负值后退；`degrees` 可为 −36000–36000°。`speed` 是轮速，范围 0.005–当前 `max_speed` m/s，最多 0.50（需先提高配置上限）。长动作会分段执行，地面距离和角度仍需实机标定。

等待启动结果后，在动作、减速或驻坡期间持续发送 T810 心跳，直到确认停用或结束保持。收到启动成功不表示已经走完。

### 心跳和驻坡

底盘已使能时发送心跳：

```json
{"T":810}
```

默认 **3 秒**没有有效控制更新就停用，推荐约 100 ms 控制周期。持续驾驶直接更新速度即可，无需在速度更新之间再插入 T810；状态查询、射灯和配置不会续期。T810 不会自动使能底盘，也不改变运动目标。

打开自动驻坡：

```json
{"T":811,"hold":true,"rid":12,"reliable":true}
```

开启后仍可驾驶，停车时以电流寄存器值 60 保持轮位；关闭使用 `hold:false`，停车后释放扭矩。`hill_hold` 是开关，`holding` 是当前是否正在保持，两者不同。保持期间也需要心跳。

### 射灯

```json
{"T":807,"brightness":0.1,"rid":13,"reliable":true}
```

`brightness` 为 0–1，0 完全关闭；非零值映射到配置的最低 PWM 至 100%，默认最低 PWM 为 **10%**。这不是把 brightness 直接当作 PWM 百分比。修改最低 PWM 使用下面的 T809。

### 保存底盘配置

先停用，并等待本次指令成功：

```json
{"T":801,"enable":false,"rid":20,"reliable":true}
```

然后保存需要修改的项目，例如最低 PWM 为 10%、心跳超时为 3 秒：

```json
{"T":809,"min_duty":0.1,"timeout_ms":3000,"rid":21,"reliable":true}
```

只填写需要修改的项目，省略的项目保持当前值。完整配置示例与各项范围见 [T809](json-reference.md#chassis)：`can_id` 1–127，`max_speed` 0.01–0.50 m/s，`min_duty` 0.01–1，`timeout_ms` 100–60000 整数 ms，`current` 1–1000（寄存器值，不是安培）。

成功时返回 `ok:true,saved:true`。配置保存在 `boot.mission`，同类设置原位更新，不反复追加；启动恢复设置，不恢复运动。保存失败时原设置保留。

### 读取车轮状态和板载 IMU

查询底盘状态：

```json
{"T":808,"rid":30,"reliable":true}
```

读取板载六轴传感器：

```json
{"T":740,"rid":31,"reliable":true}
```

查看 T808 的 `wheels` 时，先确认每轮 `valid`。`left_mps/right_mps` 是目标速度，`wheels` 里的 `mps` 是实际轮速。确认扭矩关闭后，`current_raw` 立即返回 0。输出开启时，`current_raw` 来自驱动器的可选电流反馈。`current_valid:true` 表示该值有效，单位为原始值。

T740 返回原始 XYZ 加速度（g）、角速度（°/s）和温度（°C）。T740 与 T808 的 `tilt` 使用相同的水平基准，返回重力横滚和俯仰（度）。未安装传感器时，读取 T740 返回 `imu_not_present`。

将底盘放在水平面上保持静止，在「板载惯性传感器」页按「校准回零」，或发送 `{"T":741,"save":true,"reliable":true}`。固件从新鲜样本获取参考，成功时返回 `roll_deg`、`pitch_deg` 和 `saved`。`save` 默认为 `true`。保存会替换 `boot.mission` 中的旧 T741，首次则添加。下次开机自动恢复。没有 T741 时使用出厂基准。

同时提供 `roll_deg`（−180 至 180）和 `pitch_deg`（−90 至 90）可应用指定参考。传 `save:false` 只更改当前运行。将两个参考角设为 0 可恢复出厂基准。完整命令与验证见 [T741](json-reference.md#t741)。

连续监看可直接读取 `GET /api/chassis` 或 `GET /api/imu`，无需占用指令槽，也不会续期运动心跳。

## ESP-NOW 和其它功能

[ESP-NOW 通信](esp-now.md) 按添加对端、授权、聊天、发送 JSON、删除 MAC 和保存设置说明用法；[完整指令表](json-reference.md#espnow) 提供 T410–422 的可复制示例。

总线外设、舵机、网络及任务脚本也在 [完整 JSON 功能指令](json-reference.md) 中按用途分类。外设示例使用 ID3 / ID4，须按实际设备修改；ID42 / ID41 保留给底盘车轮。正常驾驶使用底盘指令；原始步进调试会交出底盘控制权，离开前需关闭调试输出。

## 收到错误时怎么处理

| 现象 | 处理方法 |
| --- | --- |
| `disable chassis before configuration` | 发送 T801 停用并等待成功，再保存 T809 |
| `position move requires stationary wheels` | 先停止并确认静止，再发定距/定角 |
| `expired command` 或 `watchdog` | 检查控制周期、排队延迟和连接；确认目标仍有效后再重新控制 |
| HTTP 429 | 可靠槽已满，本条未受理；降低发送频率，等待已有请求结果 |
| 收到的 `rid` 与请求不同 | 这是其它请求的结果，不能当成本条指令成功；检查是否有多个控制客户端 |
| ESP-NOW 提交成功但对方没动作 | 检查信道、MAC、接收开关、JSON 控制权限及白名单；本机提交不等于远端执行 |

故障、停车能力、距离精度和射频效果需实机验证；软件回复不替代机械状态检查。


[Wi-Fi 辅助调试、关闭无线及会话协议](wifi.md)。

连续更新射灯时可发送 `{"T":807,"brightness":0.4,"reliable":false,"reply":false}`。省略 rid 时跳过成功回包，错误和带 rid 的请求仍有回复。PWM 为 20 kHz、10 位占空比。亮度为 0 时关灯，非零时从已配置的 min_duty 起调。
