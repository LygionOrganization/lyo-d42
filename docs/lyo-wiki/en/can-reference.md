# Lyo-D42 CAN frame reference

Follow the [read-only CAN test](can.md) to verify the interface before sending control commands. The default chassis node is 1. Frame IDs are hexadecimal.


Use Classic CAN 2.0A at 500 kbit/s with 11-bit standard IDs. Chassis requests carry exactly 8 data bytes. The firmware rejects RTR and CAN FD.

- Request ID is `0x600 | node`.
- Byte 0 is an unsigned sequence number from 0 to 255.
- Byte 1 contains the operation in bits 0–6. Bit 7 selects the reliable FIFO.
- Multi-byte values are little-endian.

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
|13|400|bytes2..7 = 0; mode=0, runtime=true|
|14|740|all zero; query the optional IMU|

For op2–6, set bit 7 of the flags to use acceleration in units of 0.01 m/s². Byte 6 accepts 1–254. Bit 0 enables soft stopping. Leave bits 1–6 clear. A flags value of `0` uses the legacy acceleration register. Distance ranges from −32.768 to 32.767 m and angle from −327.68 to 327.67°. Legacy op9 supports timeouts up to 2,550 ms. Use op12 for 3,000 ms.

ACK ID=`0x580 | node`, DLC3: seq u8, op u8 (without reliable bit), code u8 (0 success,1 reject). op0 only acknowledges receipt. op12 replies as12.

op8 also returns three DLC8 fragments, each starting with seq u8 and op8 u8:

|ID|bytes2..7|
|---|---|
|0x180 + node|ready,enabled,ID42 valid,ID41 valid,ID42 voltage×10,light%|
|0x280 + node|i16 ID42 mm/s,i16 ID41 mm/s,ID42 status,ID41 status|
|0x380 + node|i16 ID42 current_raw,i16 ID41 current_raw,ID42 current_valid,ID41 current_valid|

Op14 returns an ACK and three DLC8 fragments. Each fragment begins with the sequence and op14. A successful ACK means the query completed. The flags describe sample availability.

| ID | Bytes 2–7 |
|---|---|
|`0x180 + node`|u8 flags (bit0 sensor present, bit1 sample valid), u16 age (ms, `0xFFFF` unknown), i16 temperature×256 (°C), u8 I²C address (0 unknown)|
|`0x280 + node`|i16 acceleration X/Y/Z (g×4096)|
|`0x380 + node`|i16 angular rate X/Y/Z (°/s×64)|

The measurement fields are zero when the sample is invalid. The op8 voltage comes from wheel driver ID42. Check its validity flag before using the value. Match replies by node, sequence, and op. Fragments can arrive in any order. Set the roll and pitch reference with [JSON T741](json-reference.md#t741).

Example node1/seq42/v0.1/w0/a0.2/soft/reliable: ID601, data `2A 84 64 00 00 00 14 81`. Set3000ms while disabled: ID601, data `2B 8C B8 0B 00 00 00 00`.
