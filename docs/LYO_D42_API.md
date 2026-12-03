# Lyo-D42 JSON / CAN API · 1.0.0

面向使用者的新版文档从 [JSON 接口使用指南](lyo-wiki/zh/api.md) 开始；[完整功能指令](lyo-wiki/zh/json-reference.md) 按功能提供全部可复制 JSON，[CAN 帧格式](lyo-wiki/zh/can.md#can-frame-reference) 和 [ESP-NOW](lyo-wiki/zh/esp-now.md) 单独说明。下文保留工程参数参考。

## 单位、限制与共同规则

- 左轮ID42、右轮ID41；所有公开轮速均以前进为正。v单位m/s，w单位rad/s（逆时针为正），左右轮速度为 `v ± w × 0.159 / 2`。
- **默认及最高轮速0.50m/s**。超过配置max_speed的连续速度同比缩放，定距速度不能超配置。寄存器按当前配置上限向下取整：0.45 时 492，0.50 时 547（约 0.49938 m/s）；产品最高轮速为0.50m/s。
- `accel_mps2`：0.01..5m/s²；随每条目标速度发送。两轮按最大速度差同比插值，控制任务执行斜坡。实际地面加速度受负载、总线时序和失步影响。
- 旧`acc`（1..254，默认15）仍为驱动寄存器加速度，与`accel_mps2`互斥。新应用应明确使用物理单位字段。定距/定角会将物理加速度换算为各轮原生寄存器，量化并限制到1..254。
- JSON一行一条，UTF-8，最多255字节，不含换行；T必须为整数。可选rid为uint32。
- 默认最新指令槽只保留最新一条；`reliable:true`使用8项FIFO。满载拒绝新可靠指令。HTTP 202仅表示入队；429表示未受理。
- 所有通道共享底盘控制权，使用单一驾驶源。无自动重发或幂等去重；定距指令超时后先查询状态，不能盲目重发。

## JSON 指令全集（底盘）

| T | 参数/示例 | 行为 |
|---|---|---|
|800|`{"T":800}`|强制停车停用，清队列、退出任务、关闭驻坡。JSON无执行ACK；CAN只确认接收|
|801|`enable:true/false`|显式初始化/使能，或停用；普通运动会自动使能|
|802|`left,right`（轮rpm），`accel_mps2`|轮转速，输出轮rpm，不是电机轴rpm|
|803|`left,right`（m/s），`accel_mps2`|独立左右轮线速度|
|804|`v,w,accel_mps2`|车体速度，例如`{"T":804,"v":0.1,"w":0,"accel_mps2":0.2}`|
|805|`distance`（−100..100m）、`speed`（0.005..max_speed）、`accel_mps2`|相对定距，开始时必须静止|
|806|`degrees`（−36000..36000°）、`speed`、`accel_mps2`|相对原地旋转，正数逆时针|
|807|`brightness`（0..1）|射灯；0关闭，非零映射到min_duty..100%|
|808|无|读取缓存反馈，不刷新运动心跳|
|809|见配置表|停用状态保存配置，可只提供要修改的字段|
|810|无|已使能底盘心跳，不自动使能、不改变目标|
|811|`hold:true/false`|自动驻坡策略开关，行驶时切换不打断运动|

T802–804可带`soft_stop`布尔值：物理加速度指令默认true；目标双轮零速度时按加速度减速，false则直接停止。非零速度变化始终遵循物理加速度。网页柔性停止开关默认关闭。

```json
{"T":804,"v":0.1,"w":0,"accel_mps2":0.2,"rid":100}
{"T":804,"v":0,"w":0,"accel_mps2":0.1,"soft_stop":true,"rid":101}
{"T":811,"hold":true,"rid":102,"reliable":true}
{"T":809,"timeout_ms":3000,"rid":103,"reliable":true}
```

## 驻坡、释放与心跳

自动驻坡开启时，非零指令正常驾驶；零速/定距完成后位置保持，电流寄存器60。关闭驻坡，停车后关闭驱动扭矩。停用最后写寄存器40=0并读回确认，失败时每100ms重试，`release_pending`为true期间禁止重新运动。读回不能替代实机电流和机械检查。

默认心跳3000ms，可配置100..60000ms。有效使能、运动、驻坡和T810续期；状态、射灯、配置、无效命令不续期。减速、定距和驻坡也需要更新。推荐100ms控制周期；如将超时设为100ms，需要更短周期并考虑传输抖动。T800、故障和心跳超时直接停用，不等待柔性停止。总线断线可能导致停止指令无法抵达驱动器，不能把软件ACK当作机械停止。

原始步进调试T720–726交出底盘控制权，不属于正常底盘运动接口；原始调试输出需主动关闭。底盘API的保护不代表这些原始命令也有同样的看门狗。

## 持久配置 T809

| 字段 | 范围 | 默认 |
|---|---|---|
|can_id|1..127|1|
|max_speed|0.01..0.50m/s|0.50|
|min_duty|0.01..1|0.1|
|timeout_ms|100..60000整数ms|3000|
|current|1..1000，驱动电流参数，不是A|200|

先停止并关闭驻坡再配置。写入 boot.mission；上电不会恢复运动。已有有效配置保持不变；未配置时为0.50，超过0.50的配置不会生效。Web设置页支持单独保存心跳。

## 状态 T808 / GET /api/chassis

顶部字段：`ok,ready,enabled,state,release_pending,hill_hold,holding,debug,motor_error,motor_id,left_mps,right_mps,remaining_m,led,max_speed,min_duty,can_id,timeout_ms,current,sta_rssi,ap_clients,wheels,tilt`。

- `hill_hold`为自动驻坡开关，`holding`为正在保持；`left_mps/right_mps`为目标，不是实际测量。
- `ready`只表示上次初始化结果。`state`可能为disabled、idle、velocity、decelerating、position、completed、hill_hold、stopped、watchdog或错误状态。
- 每轮包含`id,valid`，有效时含`mps,voltage,temperature_c,status,current_valid`；电流有效时提供`current_raw`。
- 普通反馈运动时约100ms、停用时500ms采样，超过1000ms无效；故障位或必需反馈失败停用。
- 扭矩开关寄存器 40 确认关闭后，该轮立即返回 `current_raw:0` 和 `current_valid:true`。回读失败时该轮电流无效。输出开启时，固件约每 500 ms 读取驱动库的可选寄存器 69–70。不支持或读取失败时 `current_valid:false`，该可选读取不影响运动。原始值未校准为安培。
- T740、T808 和网页共用 `tilt.valid/roll/pitch`，角度单位为度。固件先应用安装修正，再应用 T741 保存的水平参考。T740 保留原始 XYZ 加速度及 XYZ 角速度。参见 [IMU 指令](lyo-wiki/zh/json-reference.md#imu)。
- OLED电池电压使用缓存值，失效显示`-- V`。底盘停用且控制通信安静至少1秒时后台刷新，首次空闲可刷新，随后最多每60秒一次；忙碌持续顺延，不额外查询驱动总线。

JSON结果用rid匹配。HTTP用`GET /api/result`（只保存最新带rid结果）或WS；USB默认输出结果。UART0需先开启回复：`{"T":604,"echo":0,"uart":1,"usb":1}`，再发带rid查询。

## 横滚与俯仰回零 T741

底盘水平静止时，通过 JSON 接口发送 `{"T":741,"save":true,"reliable":true}`。省略 `save` 时默认写入 `boot.mission`。设为 `false` 时只应用到本次运行。若手动指定参考角，必须同时提供 `roll_deg`（−180 至 180）和 `pitch_deg`（−90 至 90），单位为度。

成功回复返回 `ok:true`、参考角 `roll_deg`、`pitch_deg` 和 `saved`。再发 T740，确认 `tilt.valid` 为真，`tilt.roll`、`tilt.pitch` 接近 0°。把参考角同时设为 0 并保存可恢复出厂参考。[T741 示例和返回字段](lyo-wiki/zh/json-reference.md#t741)

## CAN 指令集

Classic CAN 2.0A，500kbit/s，11 位标准数据帧，DLC严格为8，不能使用RTR或CAN FD。

```text
request ID = 0x600 | node
op bit7 = reliable queue (1) / latest slot (0)
byte0 = uint8 sequence (0..255, wraps)
byte1 = op | (reliable ? 0x80 : 0)
```

| op低7位 | JSON T | bytes2..7 |
|---|---|---|
|0|800|全0；停车停用|
|1|801|byte2 bool enable，其余0|
|2|802|i16 left×100 rpm，i16 right×100 rpm，u8 acceleration，u8 flags|
|3|803|i16 left mm/s，i16 right mm/s，u8 acceleration，u8 flags|
|4|804|i16 v mm/s，i16 w mrad/s，u8 acceleration，u8 flags|
|5|805|i16 distance mm，i16 speed mm/s，u8 acceleration，u8 flags|
|6|806|i16 angle×100°，i16 speed mm/s，u8 acceleration，u8 flags|
|7|807|u16 brightness 0..1000，其余0|
|8|808|全0；状态查询|
|9|809|u8 node，u8 max_speed（单位0.002m/s），u8 min_duty（%），u8 timeout（10ms），u16 current|
|10|810|全0；心跳|
|11|811|byte2 bool hold，其余0|
|12|809|u16 timeout_ms，其余0；新超时配置，支持100..60000ms|
|13|400|bytes2..7 = 0; mode=0, runtime=true|
|14|740|全0；读取可选 IMU|

op2..6：flags bit7=1时acceleration单位0.01m/s²（1..254，即0.01..2.54），bit0为soft_stop，bit1..6必须0。flags=0兼容旧寄存器acc。所有多字节字段均小端。CAN定距范围−32.768..32.767m，转角−327.68..327.67°；超过编码范围用分次任务或JSON接口。op9的timeout最高2550ms，3秒超时请用op12；固件1.0.0不改变旧op9字节布局。

### CAN 反馈

ACK ID=`0x580 | node`，DLC3：seq u8、op u8（无可靠位）、code u8（0成功，1拒绝）。op0仅确认收到停车请求。op12结果使用12，不是9。

op8还返回三条DLC8状态帧，byte0 为 seq，byte1 为 op8：

| ID低字节 | bytes2..7 |
|---|---|
|`0x180 + node`|ready, enabled, ID42 valid, ID41 valid, ID42 voltage×10, light%|
|`0x280 + node`|i16 ID42 mm/s, i16 ID41 mm/s, ID42 status, ID41 status|
|`0x380 + node`|i16 ID42 current_raw, i16 ID41 current_raw, ID42 current_valid, ID41 current_valid|

op14 返回 ACK 和三个 DLC8 分片。byte0 为 seq，byte1 为 op14。ACK 成功表示查询完成，是否有新鲜 IMU 数据看 flags。

| ID | bytes2..7 |
|---|---|
|`0x180 + node`|u8 flags（bit0 检测到传感器，bit1 样本有效），u16 样本年龄（ms，`0xFFFF` 表示未知），i16 温度×256（°C），u8 I²C 地址（0 表示未知）|
|`0x280 + node`|i16 三轴加速度 X/Y/Z（g×4096）|
|`0x380 + node`|i16 三轴角速度 X/Y/Z（°/s×64）|

样本无效时忽略温度、加速度和角速度，固件将这些字段置零。不带 op14 的旧固件不会应答此查询。op8 的电压来自 ID42 驱动供电，读数有效性看 ID42 valid。CAN 响应按 node、seq、op 匹配，分片可乱序。完整配置和校准后的倾角继续通过 JSON 查询。

例：node1、seq42、v=0.1m/s、w=0、a=0.2m/s²、柔性停止与可靠槽开启：ID `601`，数据 `2A 84 64 00 00 00 14 81`。设置3000ms超时：ID `601`，数据 `2B 8C B8 0B 00 00 00 00`（先停用）。

当前配置统一保存到 boot.mission；不保留 NVS 设置或旧版本迁移。产品显示名为Lyo-D42，PlatformIO项目标识为lyo-d42。

## ESP-NOW 消息与控制（Lyo-D42 固件扩展）

本节适用于本仓库的 Lyo-D42 固件；出厂默认开启接收，关闭 JSON 控制。双方需在相同 Wi-Fi 信道；STA 接入路由器后可能跟随路由器信道。

| T | 示例 | 行为 |
| --- | --- | --- |
| 411 | `{"T":411,"mode":1}` | 0 关闭全部接收，1 开启消息接收；不接受旧版 mode=2。 |
| 413 | `{"T":413,"mac":"AA:BB:CC:DD:EE:FF","data":"{\"T\":808}"}` | 向已添加的对端发送原始 JSON 指令；data 为 JSON 字符串，ok 仅表示本机协议栈提交结果。 |
| 414 | `{"T":414,"mac":"AABBCCDDEEFF"}` | 添加并持久保存对端，按 T+MAC 去重；接受冒号和小写，统一为大写冒号格式。广播为 FF:FF:FF:FF:FF:FF。 |
| 416 | `{"T":416,"enable":true,"allow_all":false,"macs":["AA:BB:CC:DD:EE:FF"]}` | 独立控制权限。macs 替换白名单，必须先添加单播对端；省略字段保留原值。 |
| 416 | `{"T":416,"mac":"AA:BB:CC:DD:EE:FF","allowed":true}` | 增量授权，allowed=false 撤销；适用于超过单条 255 字节指令容量的白名单。 |
| 417 | `{"T":417,"enable":true}` | 接收时闪射灯约 80 ms，再恢复原亮度；不改变运动状态或心跳。 |
| 418 | `{"T":418,"enable":false}` | 保存蜂鸣设置。Lyo-D42 无独立蜂鸣器，不发声；GPIO21 专用于射灯。 |
| 419 | `{"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello"}` | 发送文字消息，可选一个或多个收件人。results 按 MAC 返回 accepted；只表示协议栈接受，不保证无线送达。 |
| 420 | `{"T":420,"after":0}` | 查询状态与 after 序号之后最多 6 条待取消息。返回 mode、enable、allow_all、macs、peers、led、buzzer、buzzer_supported、ready、channel、dropped、oldest、latest、events。 |
| 421 | `{"T":421,"offset":0}` | 导出配置，每页最多 6 条 settings；返回 next 时继续分页。包含 Wi-Fi 密码，请妥善保存。 |
| 422 | `{"T":422,"mac":"AA:BB:CC:DD:EE:FF"}` | 删除无线对端、boot.mission 中该 MAC 的全部 T414 记录及 T416 白名单引用；保留其它对端与全局权限。重复删除不增长文件，T422 本身不保存为任务行。 |

### 删除对端

“ESP-NOW 对端”列表中每个 MAC 都有“删除对端”按钮，也可以发送 `{"T":422,"mac":"AA:BB:CC:DD:EE:FF","reliable":true}`。支持无冒号和小写 MAC，也支持删除广播地址。成功返回 `ok:true,saved:true,mac,removed`；`removed` 表示该地址此前是否存在于运行时对端/无线表。目标已不存在时仍可成功清除残留保存记录，重复请求不会增长文件或重复写闪存。

删除将该 MAC 的所有 T414 记录与所有 T416 白名单引用在同一次 boot.mission 替换中清除，不追加删除命令，也不改变其它设置。成功后刷新授权、JSON 发送及聊天的目标选择。广播聊天仍允许主动选择广播发送；发送时可重新建立运行时广播对端，不会因此保存 T414。

删除不是接收黑名单：文字仍可能收到，`allow_all:true` 时该来源也仍可能执行 JSON。若要仅允许指定设备控制，请使用 `allow_all:false` 的白名单。

无线删除失败返回 `peer_delete_failed_settings_unchanged`，不写配置。文件提交失败时保留原文件并恢复完整无线对端参数；若恢复也失败，返回 `boot_save_failed_peer_restore_failed` 和 `json_control_disabled:true`，在 RAM 中关闭 JSON 控制。普通保存失败返回 `boot_save_failed_settings_unchanged`。文件采用既有临时写入、回读核对和重命名提交，掉电后只恢复已提交版本，不会把删除操作作为开机任务重放。真实无线删除、恢复与掉电时序尚待实机验证。

### 网页发送 JSON 指令

ESP-NOW 选项卡中的“发送 JSON 指令”组件与聊天分别操作：先添加对端，勾选一个或多个接收设备，在编辑器内输入含整数 `T` 的 JSON 对象，点击“通过 ESP-NOW 发送”。广播需先添加 `FF:FF:FF:FF:FF:FF`，新加入的对端默认不勾选。示例按钮仅填入编辑器，不自动发送；切换语言和刷新对端状态会保留编辑内容及已有选择。

网页复用 T413，为每个接收设备顺序发送一条 `reliable:true` 指令，逐个显示提交结果，不自动重试。`data` 直接承载压缩后的 JSON，未套入聊天封装。无线内容最多 249 UTF-8 字节，包含转义及本机请求字段的完整指令仍受 255 字节上位机限制，网页在发送前统一检查。格式错误、缺少整数 `T`、聊天封装或过长内容均不会发送。

接收设备需开启 T411 接收和 T416 JSON 控制，并允许发送设备的 MAC。发送设备自己的接收/控制开关不限制发送。返回结果只证明本机提交，不保证对方收到或执行；T413 不自动把远端查询结果传回来。发送内容、目标勾选和结果不写入 boot.mission。

不建议 allow_all=true：同信道内任何设备可能控制本机。MAC 白名单不是加密身份认证。即使接收开启，只有 enable=true 且来源在白名单内（或显式 allow_all=true）的 JSON 指令才进入原有控制队列。添加对端不自动授权。接收关闭时文字和 JSON 都被丢弃。

聊天无线帧为 `{"espnow_chat":1,"text":"Hello"}`，使用 250 字节补零帧，编码后最多 249 UTF-8 字节。纯文本和旧版 T413 帧也可接收；聊天封装永不作为 JSON 执行，即使文字看起来像指令。USB CDC 和 WebSocket 推送示例：

```json
{"T":419,"event":"espnow_rx","seq":10,"mac":"AA:BB:CC:DD:EE:FF","text":"Hello","kind":"text","authorized":false}
```

接收回调只写入 16 项 RAM FIFO，溢出丢弃新项并增加 dropped；独立任务处理消息。处理后的最近 32 条记录只作为短时 RAM 传输队列，供上位机用 T420/after 顺序补读；每页处理后将 after 更新为最后一个 seq，oldest 可检测缺口。USB 拥塞时不会阻塞底盘，推送可能丢失，请用序号补读；不承诺断线期间无限保留或端到端可靠交付。Web UI 每次打开从 latest 开始，当前页面最多显示 100 条，刷新清空，不写 localStorage、NVS 或文件系统。聊天记录不掉电保存。

上位机对设置和发送命令使用 `reliable:true` 进入现有 8 项可靠 FIFO，并携带 rid 匹配结果；队列满会拒绝新指令，超时先查询确认，不盲目重试。单条上位机 JSON 仍限 255 UTF-8 字节；Web UI 自动拆分多收件人发送及白名单更新。状态也可通过 `GET /api/espnow?after=10` 读取，不占控制指令槽。

T400、T411、T414、T416、T417、T418、T604 和 T809 的设置保存在 boot.mission。同一 T 原位更新并删除旧重复项，T414 按 T+MAC 匹配；重复保存相同内容不重写闪存。聊天、运动、射灯当前亮度和驻坡状态不保存。T809 保存全部当前底盘参数；首次启动直接建立默认 mission 配置。boot 中先恢复对端，最后恢复控制权限；恢复设置不触发运动。

页面支持导出配置为 boot.mission 并导入另一台设备；`GET /api/boot-config?offset=0` 与 T421 相同。专用导出仅包含上述设置指令，原有系统 boot 保护保持生效；导入逐条调用已有 JSON 接口，先加对端、再授权，最后应用 Wi-Fi，连接可能中断。导入按键合并配置，不删除目标已有的其它对端；导入中断时已完成的设置仍生效，可查询后继续。文件第一行为说明，之后每行一个 JSON。导出不包含硬件 MAC、消息或运动指令。

验证：主机与浏览器测试使用模拟设备；实际射频通信、USB 拥塞恢复、掉电恢复和灯光效果尚未在硬件验证。未烧录硬件或部署 wiki。

### 配置提交与掉电恢复

配置保存使用“写临时文件 → 关闭并回读核对 → 重命名替换正式文件”。短写、回读不一致或重命名失败时返回错误，保留原正式文件；启动不会将遗留 `.tmp` 文件当作已提交配置。单个 boot.mission 限 16 KiB。语义相同的设置（即使 JSON 键顺序不同）不会重写文件；缺失的默认项一次性合并提交。

T411、T416、T417、T418、T604、T809 先提交文件再改变运行状态；失败保持原状态。T414 先验证无线对端能否添加，文件保存失败时撤销此次新增对端；若无线驱动撤销也失败，返回 `boot_save_failed_peer_rollback_failed`，不会授予控制权限。Wi-Fi 保存成功返回 `saved:true` 与 `reboot_required:true`，重启后由后台任务应用；运行结果查询 `/api/info`。

Lyo-D42 应用层以 boot.mission 为当前配置的唯一保存来源。应用设置保存在 boot.mission。启动恢复不写回文件或 NVS，也不自动恢复运动。恢复按 Wi-Fi、对端、其它设置、控制权限的顺序执行；忽略空行，坏行不会隐藏后续设置，单例取最后一条。启动只处理当前配置白名单，不会执行 boot.mission 中的运动、任务循环或其它运行指令；需要执行的用户任务请手动调用 T308。发现损坏或配置应用失败时关闭 ESP-NOW JSON 控制，并在 `/api/info` 返回 `boot_restore_ok:false`。

文件系统挂载失败时保留已有数据，不自动格式化；只有确认整个文件系统分区全为 0xFF 的首次使用情况才自动初始化。`/api/info` 的 `filesystem_ready` 表示挂载状态。若启动 Wi-Fi 配置不能应用，会临时启动默认 Robot 热点供诊断，不写回覆盖原配置；明确保存的 Wi-Fi 关闭状态会保留。T601 不再支持；清文件系统仍须显式调用 T602。

常见规模的 Web 白名单保存改为一条 T416 提交，避免先清空再逐项保存。超出 255 字节的名单仍分步处理，控制权限关闭到全部完成；批量导入也按条提交，整体不构成单次事务，中断后保留已提交设置。故障注入测试覆盖短写、写坏、回读失败、重命名失败、遗留临时文件及保存失败后参数不变。真实闪存的断电时序仍需上板验证。


网络遥控、自动信道和有线关闭无线接口见 [Wi-Fi 控制说明](LYO_D42_WIFI.md)。

连续更新射灯时可发送 `{"T":807,"brightness":0.4,"reliable":false,"reply":false}`。省略 rid 时跳过成功回包，错误和带 rid 的请求仍有回复。PWM 为 20 kHz、10 位占空比。亮度为 0 时关灯，非零时从已配置的 min_duty 起调。
