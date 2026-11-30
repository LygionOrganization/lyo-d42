# Lyo-D42 1.0.0 CAN 帧与字节表

先从[一条状态查询](can.md)验证接口。底盘节点取值 1–127，默认 1。以下 ID 均按十六进制表示。

Classic CAN 2.0A，500kbit/s，11 位标准数据帧，控制请求 DLC 为 8，不能使用RTR或CAN FD。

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

op2..6：flags bit7=1时acceleration单位0.01m/s²（1..254，即0.01..2.54），bit0为soft_stop，bit1..6必须0。flags=0兼容旧寄存器acc。所有多字节字段均小端。CAN定距范围−32.768..32.767m，转角−327.68..327.67°；超过编码范围用分次任务或JSON接口。op9的timeout最高2550ms，3秒超时请用op12；固件1.0.0不改变旧op9字节布局。

### CAN 反馈

ACK ID=`0x580 | node`，DLC3：seq u8、op u8（无可靠位）、code u8（0成功，1拒绝）。op0仅确认收到停车请求。op12结果使用12，不是9。

op8还返回三条DLC8状态帧，byte0 为 seq，byte1 为 op8：

| ID低字节 | bytes2..7 |
|---|---|
|`0x180 + node`|ready, enabled, ID42 valid, ID41 valid, ID42 voltage×10, light%|
|`0x280 + node`|i16 ID42 mm/s, i16 ID41 mm/s, ID42 status, ID41 status|
|`0x380 + node`|i16 ID42 current_raw, i16 ID41 current_raw, ID42 current_valid, ID41 current_valid|

只接受正确node和seq的帧，帧顺序不固定。当前CAN反馈没有完整JSON的温度、姿态、配置、state字符串。SDK需要1.0.0的第三条状态帧，旧固件会报不完整超时。收到不匹配/错误帧应忽略，不得将其当作本次结果。

编码示例：node1、seq42、v=0.1m/s、w=0、a=0.2m/s²、柔性停止与可靠槽开启：ID `601`，数据 `2A 84 64 00 00 00 14 81`。设置3000ms超时：ID `601`，数据 `2B 8C B8 0B 00 00 00 00`（先停用）。
