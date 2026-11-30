# 完整 JSON 功能指令

先选功能，再展开一条指令。复制 JSON 前核对目标设备、ID 和单位。每条指令下方列出参数及用途。

第一次调用先看 [JSON 接口使用指南](api.md)，其中说明发送方式、高频槽、可靠槽和结果读取。

外接设备示例使用 ID3 / ID4，按实际设备修改；ID42、ID41 是底盘车轮，0 / 254 广播写入受保护。Node、舵机及外接 UI 模块需另行连接。

运动示例会使设备动作；配置和改 ID 示例会更改设备。复制后核对目标和参数再发送。

## 底盘运动、驻坡与射灯 {#chassis}

底盘最高轮速 **0.50 m/s**。连续速度用高频槽；定距、定角和配置用可靠槽。T800 强制停止绕过排队，不等待执行 ACK。

??? example "T800 · 停车停用"

    ```json
    {"T":800}
    ```

    强制停车停用、清队列并取消驻坡；不等待柔性停止。JSON无执行ACK。

??? example "T801 · 使能"

    ```json
    {"T":801,"enable":true,"reliable":true}
    ```

    显式使能/停用；普通运动自动使能。

??? example "T802 · 左右轮转速"

    ```json
    {"T":802,"left":5,"right":5,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2：0.01–5 m/s²；速度指令同时携带加速度。零速度时 soft_stop=true 按加速度停车；false 直接停车。旧 acc 为寄存器单位，不可混用。运动及减速期间持续更新或发送T810。

??? example "T803 · 左右轮线速度"

    ```json
    {"T":803,"left":0.05,"right":0.05,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2：0.01–5 m/s²；速度指令同时携带加速度。零速度时 soft_stop=true 按加速度停车；false 直接停车。旧 acc 为寄存器单位，不可混用。运动及减速期间持续更新或发送T810。

??? example "T804 · ROS 速度"

    ```json
    {"T":804,"v":0.05,"w":0,"accel_mps2":0.2,"soft_stop":true}
    ```

    accel_mps2：0.01–5 m/s²；速度指令同时携带加速度。零速度时 soft_stop=true 按加速度停车；false 直接停车。旧 acc 为寄存器单位，不可混用。运动及减速期间持续更新或发送T810。

??? example "T805 · 定距"

    ```json
    {"T":805,"distance":0.1,"speed":0.03,"reliable":true,"accel_mps2":0.2}
    ```

    从静止开始相对运动，速度0.005..max_speed且不超过0.50m/s（需先提高配置上限）。accel_mps2为0.01–5m/s²，换算到驱动原生加速度；运动中持续T810心跳。

??? example "T806 · 原地旋转"

    ```json
    {"T":806,"degrees":90,"speed":0.03,"reliable":true,"accel_mps2":0.2}
    ```

    从静止开始相对运动，速度0.005..max_speed且不超过0.50m/s（需先提高配置上限）。accel_mps2为0.01–5m/s²，换算到驱动原生加速度；运动中持续T810心跳。

??? example "T807 · 射灯"

    ```json
    {"T":807,"brightness":0.1,"reliable":true}
    ```

    亮度0关闭；非零映射到最小PWM占空比（默认10%）至100%。不续期运动心跳。

??? example "T808 · 底盘状态"

    ```json
    {"T":808,"reliable":true}
    ```

    读取缓存状态、轮温和可选电流raw/valid；不是安培。状态查询不续期心跳。

??? example "T809 · 底盘配置"

    ```json
    {"T":809,"can_id":1,"max_speed":0.5,"min_duty":0.1,"timeout_ms":3000,"current":200,"reliable":true}
    ```

    停用时保存指定字段。max_speed上限及默认值0.50m/s；timeout_ms为100–60000，默认3000。

??? example "T810 · 心跳"

    ```json
    {"T":810}
    ```

    只续期已使能底盘的心跳，不自动使能。运动、渐停、定距和驻坡都需要更新。

??? example "T811 · 驻坡"

    ```json
    {"T":811,"hold":true,"reliable":true}
    ```

    自动驻坡：开关打开仍可驾驶，零速或定距完成后以电流60保持；保持期间需心跳。

## ESP-NOW 通信与对端 {#espnow}

配对、授权、聊天及删除流程见 [ESP-NOW 通信](esp-now.md)。

??? example "T410 · 初始化 ESP-NOW"

    ```json
    {"T":410,"longrange":0,"reliable":true}
    ```

    longrange：0 普通模式，1 长距离模式；双方需支持并使用兼容模式、同一信道。

??? example "T411 · 设置 ESP-NOW 接收模式"

    ```json
    {"T":411,"mode":1,"reliable":true}
    ```

    mode=0 关闭接收，1 开启消息接收。JSON 控制由 T416 独立授权。保存到 boot.mission，不接受旧版 mode=2。

??? example "T412 · 读取 MAC 地址"

    ```json
    {"T":412,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T413 · 发送 ESP-NOW JSON"

    ```json
    {"T":413,"mac":"FF:FF:FF:FF:FF:FF","data":"{\"T\":205}","reliable":true}
    ```

    向已添加对端发送原始 JSON；data 为转义后的 JSON 字符串。无线内容最多249 UTF-8字节，完整上位机指令最多255字节。ok仅表示本机协议栈提交，不确认远端执行；接收方须开启接收、JSON控制并授权本机MAC。

??? example "T414 · 添加 ESP-NOW 对端"

    ```json
    {"T":414,"mac":"FF:FF:FF:FF:FF:FF","reliable":true}
    ```

    接受 12 位十六进制或冒号分隔 MAC，自动大写；按 T+MAC 去重保存 boot.mission。添加对端不自动授予控制权限。

??? example "T416 · ESP-NOW 控制权限"

    ```json
    {"T":416,"enable":false,"allow_all":false,"macs":[],"reliable":true}
    ```

    完整 macs 列表替换白名单；也可用 mac + allowed 增量更新，省略 enable / allow_all 保留原值。白名单必须是已添加的单播对端。

??? example "T417 · ESP-NOW 接收灯光提示"

    ```json
    {"T":417,"enable":true,"reliable":true}
    ```

    保存接收闪灯开关，Lyo-D42 射灯短暂闪烁后恢复原亮度。

??? example "T418 · ESP-NOW 接收蜂鸣提示"

    ```json
    {"T":418,"enable":false,"reliable":true}
    ```

    保存蜂鸣开关；Lyo-D42 无独立蜂鸣器，不发声。

??? example "T419 · 发送 ESP-NOW 聊天消息"

    ```json
    {"T":419,"macs":["FF:FF:FF:FF:FF:FF"],"text":"Hello","reliable":true}
    ```

    macs 为一个或多个对端，支持广播。text 为文字，永不当作 JSON 执行。仅报告协议栈提交结果。

??? example "T420 · ESP-NOW 状态与消息队列"

    ```json
    {"T":420,"after":0,"reliable":true}
    ```

    查询模式、权限、对端、提示、信道、丢包计数及 after 序号之后最多 6 条短时消息；无心跳副作用。

??? example "T421 · 导出启动配置"

    ```json
    {"T":421,"offset":0,"reliable":true}
    ```

    从 boot.mission 分页读取最多 6 条配置；有 next 则继续。包含 Wi-Fi 密码；不包含运动指令或聊天记录。

??? example "T422 · 删除 ESP-NOW 对端"

    ```json
    {"T":422,"mac":"AA:BB:CC:DD:EE:FF","reliable":true}
    ```

    删除无线对端、boot.mission 中该 MAC 的全部 T414 记录及 T416 白名单引用；保留其它对端与全局权限。重复删除不增长文件，T422 本身不保存为任务行。

## 板载惯性传感器 {#imu}

??? example "T740 · 读取板载惯性传感器"

    ```json
    {"T":740,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

### T741 · 横滚与俯仰校准回零 {#t741}

```json
{"T":741,"save":true,"reliable":true}
```

底盘放在水平面上并保持静止。上方命令采集当前重力方向，将横滚和俯仰的参考写入 `boot.mission`。

| 操作 | JSON | 结果 |
| --- | --- | --- |
| 临时回零 | `{"T":741,"save":false,"reliable":true}` | 用当前姿态作为水平参考，重启后读回已保存的参考 |
| 恢复默认参考 | `{"T":741,"roll_deg":0,"pitch_deg":0,"save":true,"reliable":true}` | 将两轴参考设为 0 并保存 |
| 检查回零 | `{"T":740,"reliable":true}` | 保持底盘静止。`tilt.valid` 应为 `true`，`tilt.roll` 和 `tilt.pitch` 应接近 0° |

`save` 是布尔值，省略时默认为 `true`。指定角度时必须同时填 `roll_deg` 和 `pitch_deg`。单位为度，横滚范围为 −180 到 180，俯仰为 −90 到 90。

成功回复包含 `ok:true`、参考角 `roll_deg`、`pitch_deg` 和是否写入配置的 `saved`。参考角描述水平基准相对于出厂参考的角度。验证回零时看 `tilt` 内的读数。

使用 [JSON 接口](api.md)发送 T741。CAN op14 用来读 IMU 数据。回零只更新横滚与俯仰参考，原始加速度和角速度读数不变。

若返回 `imu_no_fresh_sample` 或 `imu_invalid_gravity`，让底盘保持静止，先用 T740 检查数据。`boot_save_failed_settings_unchanged` 表示写入失败，原参考仍有效。

## Wi-Fi 与消息输出 {#network}

??? example "T400 · 设置 Wi-Fi"

    ```json
    {"T":400,"mode":1,"ap_ssid":"LYgion","ap_password":"12345678","sta_ssid":"ssid","sta_password":"password","reliable":true}
    ```

    SSID/密码保存在 boot.mission，重启后自动选择信道。旧 channel 忽略。mode=0 关闭无线；附加 runtime:true 仅本次运行关闭。

??? example "T401 · 读取 Wi-Fi 配置"

    ```json
    {"T":401,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T402 · 读取热点 IP"

    ```json
    {"T":402,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T403 · 读取路由器分配的 IP"

    ```json
    {"T":403,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T603 · 读取消息输出设置"

    ```json
    {"T":603,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T604 · 设置消息输出"

    ```json
    {"T":604,"echo":1,"uart":0,"usb":1,"reliable":true}
    ```

    echo/uart/usb 为 0 或 1；关闭 usb 后 USB 不再输出结果。

??? example "T605 · UART0 转发模式"

    ```json
    {"T":605,"sf":1,"reliable":true}
    ```

    sf=1 转发 UART0 字节到舵机总线（默认）；sf=0 将 UART0 输入按 JSON 解析。

## 总线扫描、Node、步进与编码器 {#bus}

正常驾驶使用 T800–811。原始步进调试会交出底盘控制权，离开前需主动关闭调试输出。

??? example "T700 · 扫描总线 ID"

    ```json
    {"T":700,"first":0,"last":20,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T710 · TTL Node 修改 ID"

    ```json
    {"T":710,"id":3,"new_id":4,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T711 · TTL Node PWM"

    ```json
    {"T":711,"id":3,"ch":1,"pwm":0,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T712 · TTL Node RGB"

    ```json
    {"T":712,"id":3,"ch":0,"r":1,"g":0,"b":0,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T713 · TTL Node 读取 S.BUS"

    ```json
    {"T":713,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T720 · 步进驱动 / 编码器修改 ID"

    ```json
    {"T":720,"id":3,"new_id":4,"reliable":true}
    ```

    id/new_id 为不同的 0–253 整数；逐个接入设备，写入后验证新 ID。编码器与步进驱动共用此接口。

??? example "T721 · 步进驱动模式"

    ```json
    {"T":721,"id":3,"mode":0,"reliable":true}
    ```

    mode=0 位置、1 连续转动、2 从动。mode=2 必须提供 leader_id（从 ID，0–253，与本机主 ID 不同），其值与被跟随设备 ID 相同。模式写入关闭输出；0/1 切换无需重启。

??? example "T722 · 步进驱动位置基准"

    ```json
    {"T":722,"id":3,"pos":0,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T723 · 步进驱动反馈"

    ```json
    {"T":723,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T724 · 步进驱动位置目标"

    ```json
    {"T":724,"id":3,"pos":3200,"speed":100,"acc":10,"current":150,"reliable":true}
    ```

    pos=0–65534，speed=1–32767，acc=0–254，current=0–1000。原始寄存器单位，current 不是安培。需先设位置模式并使能。

??? example "T725 · 步进驱动连续速度"

    ```json
    {"T":725,"id":3,"speed":0,"acc":10,"current":150}
    ```

    speed=-32767–32767，0 停止；acc=0–254，current=0–1000。先设连续模式并使能。

??? example "T726 · 步进驱动输出开关"

    ```json
    {"T":726,"id":3,"enable":0,"reliable":true}
    ```

    enable=0 失能，1 使能。

??? example "T730 · 编码器位置基准"

    ```json
    {"T":730,"id":3,"pos":0,"reliable":true}
    ```

    pos=0–65534；当前位置基准写入设备，不产生运动。

??? example "T732 · 编码器位置与速度"

    ```json
    {"T":732,"id":3,"reliable":true}
    ```

    返回 pos/speed；每圈 4096 计数，多圈位置 0–65534，掉电不保留累计圈数。

## 外接舵机 {#servos}

??? example "T10 · 设置主控总线波特率"

    ```json
    {"T":10,"baud":1000000,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T11 · STS/SMS 位置控制"

    ```json
    {"T":11,"id":3,"pos":2047,"spd":100,"acc":0,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T12 · STS/SMS 设置中位"

    ```json
    {"T":12,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T13 · STS/SMS 修改 ID"

    ```json
    {"T":13,"old_id":3,"new_id":4,"reliable":true}
    ```

    old_id / new_id 为不同的 0–253 整数。逐个接入设备，拒绝已占用的新 ID，并在写入后验证新 ID。

??? example "T14 · STS/SMS 扭矩开关"

    ```json
    {"T":14,"id":3,"state":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T15 · STS/SMS 状态反馈"

    ```json
    {"T":15,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T16 · STS/SMS 同步控制"

    ```json
    {"T":16,"id":[3,4],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0],"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T17 · STS/SMS 简化同步控制"

    ```json
    {"T":17,"id":[3,4],"idn":2,"pos":[2047,2047],"reliable":true}
    ```

    速度与加速度固定为0，0的含义按舵机型号；需要限速时用T=16。

??? example "T21 · HLS 位置控制"

    ```json
    {"T":21,"id":3,"pos":2047,"spd":100,"acc":0,"cl":500,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T22 · HLS 设置中位"

    ```json
    {"T":22,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T23 · HLS 修改 ID"

    ```json
    {"T":23,"old_id":3,"new_id":4,"reliable":true}
    ```

    old_id / new_id 为不同的 0–253 整数。逐个接入设备，拒绝已占用的新 ID，并在写入后验证新 ID。

??? example "T24 · HLS 扭矩开关"

    ```json
    {"T":24,"id":3,"state":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T25 · HLS 状态反馈"

    ```json
    {"T":25,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T26 · HLS 同步控制"

    ```json
    {"T":26,"id":[3,4],"idn":2,"pos":[2047,2047],"spd":[100,100],"acc":[0,0],"tor":[500,500],"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T27 · HLS 简化同步控制"

    ```json
    {"T":27,"id":[3,4],"idn":2,"pos":[2047,2047],"tor":[500,500],"reliable":true}
    ```

    固定速度60、加速度50；tor 数组指定各轴电流限制。需要完整参数时用T=26。

??? example "T31 · SCS 位置控制"

    ```json
    {"T":31,"id":3,"pos":511,"time":0,"spd":100,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T33 · SCS 修改 ID"

    ```json
    {"T":33,"old_id":3,"new_id":4,"reliable":true}
    ```

    old_id / new_id 为不同的 0–253 整数。逐个接入设备，拒绝已占用的新 ID，并在写入后验证新 ID。

??? example "T34 · SCS 扭矩开关"

    ```json
    {"T":34,"id":3,"state":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T35 · SCS 状态反馈"

    ```json
    {"T":35,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T36 · SCS 同步控制"

    ```json
    {"T":36,"id":[3,4],"idn":2,"pos":[511,511],"spd":[100,100],"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T37 · SCS 简化同步控制"

    ```json
    {"T":37,"id":[3,4],"idn":2,"pos":[511,511],"reliable":true}
    ```

    速度固定为0，可能代表最高速度；需要限速时用T=36。

??? example "T100 · 设置主控总线波特率"

    ```json
    {"T":100,"baud":1000000,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T101 · 选择通用舵机类型"

    ```json
    {"T":101,"type":1,"reliable":true}
    ```

    type=0 SCS、1 STS/SMS、2 HLS；优先使用明确区分型号的指令。

??? example "T102 · 设置舵机坐标换算"

    ```json
    {"T":102,"steps":4096,"angle":360,"reliable":true}
    ```

    steps 为舵机每圈计数，angle 为行程角度；这是舵机坐标换算，与外接编码器无关。

??? example "T103 · 通用舵机反馈"

    ```json
    {"T":103,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T104 · 通用舵机 Ping"

    ```json
    {"T":104,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T105 · 通用舵机修改 ID"

    ```json
    {"T":105,"old_id":3,"new_id":4,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T106 · 通用舵机设置中位"

    ```json
    {"T":106,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T107 · 通用舵机移动至中位"

    ```json
    {"T":107,"id":3,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T108 · 通用舵机扭矩开关"

    ```json
    {"T":108,"id":3,"state":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T109 · SCS 步数控制"

    ```json
    {"T":109,"id":3,"pos":512,"time":0,"spd":100,"move":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T112 · SCS 角度控制"

    ```json
    {"T":112,"id":3,"mid":512,"ang":10,"spd":10,"move":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T115 · SCS 弧度控制"

    ```json
    {"T":115,"id":3,"mid":512,"rad":0.785,"spd":0.2,"move":1,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T118 · 执行预置舵机动作"

    ```json
    {"T":118,"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T119 · SCS 扭矩限制"

    ```json
    {"T":119,"id":3,"limit":500,"reliable":true}
    ```

    兼容高级接口；请使用对应型号驱动库配置扭矩限制。

## 外接灯光与 OLED {#modules}

??? example "T200 · 兼容 LED 单灯颜色"

    ```json
    {"T":200,"id":40,"set":[1,255,0,0],"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T201 · 兼容 LED 全部颜色"

    ```json
    {"T":201,"id":40,"set":[9,0,0],"reliable":true}
    ```

    按示例字段设置参数；执行前确认目标设备和供电。

??? example "T202 · OLED 单行文字"

    ```json
    {"T":202,"line":1,"text":"Hello, world!","update":1,"reliable":true}
    ```

    需要外接 UI Module (A) 的 SSD1306 OLED；line 为 1–4，update=1 立即刷新。默认字体使用 ASCII。

??? example "T203 · OLED 刷新"

    ```json
    {"T":203,"reliable":true}
    ```

    需要外接 UI Module (A) 的 SSD1306 OLED；line 为 1–4，update=1 立即刷新。默认字体使用 ASCII。

??? example "T204 · OLED 四行文字"

    ```json
    {"T":204,"l1":"Hello, world!","l2":"Hello, world!","l3":"Hello, world!","l4":"Hello, world!","reliable":true}
    ```

    需要外接 UI Module (A) 的 SSD1306 OLED；line 为 1–4，update=1 立即刷新。默认字体使用 ASCII。

??? example "T205 · OLED 清屏"

    ```json
    {"T":205,"reliable":true}
    ```

    需要外接 UI Module (A) 的 SSD1306 OLED；line 为 1–4，update=1 立即刷新。默认字体使用 ASCII。

??? example "T208 · 兼容 Node 修改 ID"

    ```json
    {"T":208,"old":3,"new":4,"reliable":true}
    ```

    保留的旧 Node 接口；新程序建议使用 T=710…713 的参数校验和结构化反馈。

??? example "T209 · 兼容 Node PWM"

    ```json
    {"T":209,"id":3,"ch":0,"pwm":1000,"reliable":true}
    ```

    保留的旧 Node 接口；新程序建议使用 T=710…713 的参数校验和结构化反馈。

??? example "T210 · 兼容 Node 单灯颜色"

    ```json
    {"T":210,"id":3,"ch":0,"r":7,"g":7,"b":7,"reliable":true}
    ```

    保留的旧 Node 接口；新程序建议使用 T=710…713 的参数校验和结构化反馈。

??? example "T211 · 兼容 Node 刷新"

    ```json
    {"T":211,"id":3,"num":2,"reliable":true}
    ```

    保留的旧 Node 接口；新程序建议使用 T=710…713 的参数校验和结构化反馈。

??? example "T212 · 兼容 Node 全灯颜色"

    ```json
    {"T":212,"id":3,"num":2,"r":7,"g":7,"b":7,"reliable":true}
    ```

    保留的旧 Node 接口；新程序建议使用 T=710…713 的参数校验和结构化反馈。

## 任务脚本 {#missions}

??? example "T0 · 停止任务循环"

    ```json
    {"T":0}
    ```

    请求退出任务循环、清空待执行指令；不会关闭电机输出。

??? example "T51 · 等待毫秒数"

    ```json
    {"T":51,"delay":1000,"reliable":true}
    ```

    delay：等待时间，毫秒；任务中使用可控制步骤节奏。

??? example "T300 · 列出任务"

    ```json
    {"T":300,"reliable":true}
    ```

    offset 默认为 0；每页 16 个名称，next=-1 表示结束；包含未完成草稿。

??? example "T301 · 创建任务"

    ```json
    {"T":301,"name":"demo","intro":"introduction for this mission file.","reliable":true}
    ```

    name：1–32 位英文字母、数字、下划线或连字符；intro 最多 96 UTF-8 字节；不能覆盖已有任务。

??? example "T302 · 读取任务"

    ```json
    {"T":302,"name":"demo","reliable":true}
    ```

    offset 为从 0 开始的步骤偏移；每页最多 8 步，返回 intro/steps/total/next。

??? example "T303 · 追加任务步骤"

    ```json
    {"T":303,"name":"demo","json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    json 为转义后的 JSON 字符串；最多 64 步、文件最多 16 KB；步骤不能含 rid 或 T=300…399。

??? example "T304 · 插入任务步骤"

    ```json
    {"T":304,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    step 从 1 开始，插入到指定步骤之前；json 为转义后的 JSON 字符串。

??? example "T305 · 替换任务步骤"

    ```json
    {"T":305,"name":"demo","step":1,"json":"{\"T\":51,\"delay\":500}","reliable":true}
    ```

    step 从 1 开始，替换现有步骤；json 为转义后的 JSON 字符串。

??? example "T306 · 删除任务步骤"

    ```json
    {"T":306,"name":"demo","step":1,"reliable":true}
    ```

    step 从 1 开始，删除指定步骤。

??? example "T307 · 执行一个任务步骤"

    ```json
    {"T":307,"name":"demo","step":1,"reliable":true}
    ```

    step 从 1 开始；执行已保存的单步，可能产生运动。

??? example "T308 · 运行任务"

    ```json
    {"T":308,"name":"demo","interval":1000,"loop":1,"reliable":true}
    ```

    interval 为每步后额外等待的毫秒数，0–60000；loop 为 1–10000 或 -1 无限循环。用 T=0 退出循环。

??? example "T309 · 删除任务"

    ```json
    {"T":309,"name":"demo","reliable":true}
    ```

    删除已保存任务，无法撤销。

??? example "T310 · 保存已验证的草稿"

    ```json
    {"T":310,"source":"draft_upload","name":"demo","overwrite":false,"reliable":true}
    ```

    source 必须以 draft_ 开头；name 为目标名称。覆盖已有目标必须显式传 overwrite:true。

## CAN 原始帧与系统维护 {#system}

??? example "T501 · 发送 CAN 帧"

    ```json
    {"T":501,"id":291,"ext":false,"data":[17,34,51],"reliable":true}
    ```

    CAN 2.0A 标准数据帧，500 kbit/s；id 为 0–2047，ext 省略或为 0/false，data 为 0–8 个 0–255 字节。发送成功仅表示本地驱动接受，不代表外设执行。

??? example "T399 · 清空文件系统"

    ```json
    {"T":399,"reliable":true}
    ```

    清空全部任务及文件系统内配置；不自动重启，无法撤销。

??? example "T600 · 重启主控"

    ```json
    {"T":600,"reliable":true}
    ```

    立即重启，连接中断；可能无法收到执行回复。

??? example "T602 · 清空文件系统"

    ```json
    {"T":602,"reliable":true}
    ```

    清空全部任务及文件系统内配置；不自动重启，无法撤销。

<!-- Generated by tools/build_json_reference.py from docs/command-catalog.json. -->
