"""Build bilingual, function-first Lyo-D42 command references from reviewed metadata."""
import copy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GROUPS = [
    ('chassis', '底盘运动、驻坡与射灯', 'Chassis motion, hold and spotlight', list(range(800, 812))),
    ('espnow', 'ESP-NOW 通信与对端', 'ESP-NOW communication and peers', [410, 411, 412, 413, 414, 416, 417, 418, 419, 420, 421, 422]),
    ('imu', '板载惯性传感器', 'Onboard IMU', [740, 741]),
    ('network', 'Wi-Fi 与消息输出', 'Wi-Fi and message outputs', [400, 401, 402, 403, 603, 604, 605]),
    ('bus', '总线扫描、Node、步进与编码器', 'Bus scan, Node, stepper and encoder', [700, 710, 711, 712, 713, 720, 721, 722, 723, 724, 725, 726, 730, 732]),
    ('servos', '外接舵机', 'External servos', [10, 11, 12, 13, 14, 15, 16, 17, 21, 22, 23, 24, 25, 26, 27, 31, 33, 34, 35, 36, 37, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 112, 115, 118, 119]),
    ('modules', '外接灯光与 OLED', 'External lights and OLED', [200, 201, 202, 203, 204, 205, 208, 209, 210, 211, 212]),
    ('missions', '任务脚本', 'Mission scripts', [0, 51, 300, 301, 302, 303, 304, 305, 306, 307, 308, 309, 310]),
    ('system', 'CAN 原始帧与系统维护', 'Raw CAN frames and system maintenance', [501, 399, 600, 602]),
]


def example(row, group):
    command = copy.deepcopy(row['sample'])
    # Keep extension examples away from chassis wheel IDs and broadcast writes.
    if group in ('bus', 'servos', 'modules'):
        ids = {0: 3, 1: 3, 2: 4, 254: 3}
        for key in ('id', 'old_id', 'new_id', 'old', 'new', 'leader_id'):
            if key in command:
                value = command[key]
                command[key] = [ids.get(v, v) for v in value] if isinstance(value, list) else ids.get(value, value)
        for old, new in [('old', 'new'), ('old_id', 'new_id')]:
            if old in command and command.get(new) == command[old]:
                command[new] = command[old] + 1
    if command['T'] not in (0, 800, 802, 803, 804, 810, 725):
        command['reliable'] = True
    return command


def imu_level_details(zh):
    return [
        '底盘放在水平面上并保持静止。上方命令采集当前重力方向，将横滚和俯仰的参考写入 `boot.mission`。'
        if zh else 'Place the chassis on a level surface and keep it still. The command above captures the current gravity direction and writes the roll and pitch reference to `boot.mission`.',
        '',
        '| 操作 | JSON | 结果 |' if zh else '| Task | JSON | Result |',
        '| --- | --- | --- |',
        ('| 临时回零 | `{"T":741,"save":false,"reliable":true}` | 用当前姿态作为水平参考，重启后读回已保存的参考 |'
         if zh else '| Zero for this boot | `{"T":741,"save":false,"reliable":true}` | Uses the current pose as the level reference. The next boot loads the saved reference |'),
        ('| 恢复默认参考 | `{"T":741,"roll_deg":0,"pitch_deg":0,"save":true,"reliable":true}` | 将两轴参考设为 0 并保存 |'
         if zh else '| Restore the default reference | `{"T":741,"roll_deg":0,"pitch_deg":0,"save":true,"reliable":true}` | Sets both reference angles to zero and saves them |'),
        ('| 检查回零 | `{"T":740,"reliable":true}` | 保持底盘静止。`tilt.valid` 应为 `true`，`tilt.roll` 和 `tilt.pitch` 应接近 0° |'
         if zh else '| Verify the zero | `{"T":740,"reliable":true}` | Keep the chassis still. Expect `tilt.valid: true` and `tilt.roll` and `tilt.pitch` near 0° |'),
        '',
        ('`save` 是布尔值，省略时默认为 `true`。指定角度时必须同时填 `roll_deg` 和 `pitch_deg`。单位为度，横滚范围为 −180 到 180，俯仰为 −90 到 90。'
         if zh else '`save` is a boolean and defaults to `true`. Supply `roll_deg` and `pitch_deg` together when setting explicit angles. The units are degrees. Roll ranges from −180 to 180 and pitch from −90 to 90.'),
        '',
        ('成功回复包含 `ok:true`、参考角 `roll_deg`、`pitch_deg` 和是否写入配置的 `saved`。参考角描述水平基准相对于出厂参考的角度。验证回零时看 `tilt` 内的读数。'
         if zh else 'A successful reply contains `ok:true`, the reference angles `roll_deg` and `pitch_deg`, and whether the setting was persisted in `saved`. Read the angles in `tilt` to verify the zero.'),
        '',
        ('使用 [JSON 接口](api.md)发送 T741。CAN op14 用来读 IMU 数据。回零只更新横滚与俯仰参考，原始加速度和角速度读数不变。'
         if zh else 'Send T741 over a [JSON interface](api.md). CAN op14 reads IMU data. Level calibration updates the roll and pitch reference while leaving raw acceleration and angular-velocity readings unchanged.'),
        '',
        ('若返回 `imu_no_fresh_sample` 或 `imu_invalid_gravity`，让底盘保持静止，先用 T740 检查数据。`boot_save_failed_settings_unchanged` 表示写入失败，原参考仍有效。'
         if zh else 'If the reply reports `imu_no_fresh_sample` or `imu_invalid_gravity`, hold the chassis still and check T740 first. `boot_save_failed_settings_unchanged` reports a failed save and retains the previous reference.'),
        '',
    ]


def main():
    catalog = {row['T']: row for row in json.loads((ROOT / 'docs/command-catalog.json').read_text(encoding='utf-8'))}
    listed = [t for _, _, _, commands in GROUPS for t in commands]
    if set(listed) != set(catalog) or len(listed) != len(catalog):
        raise ValueError('Reference categories must cover every reviewed command exactly once')
    for locale in ('zh', 'en'):
        zh = locale == 'zh'
        lines = ['# ' + ('完整 JSON 功能指令' if zh else 'Complete JSON Command Reference'), '',
                 ('先选功能，再展开一条指令。复制 JSON 前核对目标设备、ID 和单位。每条指令下方列出参数及用途。'
                  if zh else 'Choose a function and expand a command. Check the target device, ID, and units before copying its JSON. The notes below each example explain its parameters.'), '',
                 ('第一次调用先看 [JSON 接口使用指南](api.md)，其中说明发送方式、高频槽、可靠槽和结果读取。'
                  if zh else 'Start with the [JSON interface guide](api.md) for transports, high-frequency/reliable slots and result handling.'), '',
                 ('外接设备示例使用 ID3 / ID4，按实际设备修改；ID42、ID41 是底盘车轮，0 / 254 广播写入受保护。Node、舵机及外接 UI 模块需另行连接。'
                  if zh else 'Extension examples use ID3 / ID4: replace them with your actual IDs. ID42 / ID41 are chassis wheels; broadcast writes to0 /254 are protected. Node, servos and external UI modules require additional hardware.'), '',
                 ('运动示例会使设备动作；配置和改 ID 示例会更改设备。复制后核对目标和参数再发送。'
                  if zh else 'Motion examples move hardware; configuration and ID examples change devices. Check the target and parameters before sending.'), '']
        for group, title_zh, title_en, commands in GROUPS:
            lines += [f'## {title_zh if zh else title_en} {{#{group}}}', '']
            if group == 'chassis':
                lines += [('底盘最高轮速 **0.50 m/s**。连续速度用高频槽；定距、定角和配置用可靠槽。T800 强制停止绕过排队，不等待执行 ACK。'
                           if zh else 'The maximum wheel speed is **0.50 m/s**. Stream velocity through the high-frequency slot; use the reliable slot for position tasks and settings. T800 bypasses the queues and has no execution ACK.'), '']
            if group == 'espnow':
                lines += [('配对、授权、聊天及删除流程见 [ESP-NOW 通信](esp-now.md)。'
                           if zh else 'See [ESP-NOW communication](esp-now.md) for pairing, permissions, chat and deletion.'), '']
            if group == 'bus':
                lines += [('正常驾驶使用 T800–811。原始步进调试会交出底盘控制权，离开前需主动关闭调试输出。'
                           if zh else 'Use T800–811 for normal driving. Raw stepper debugging takes control away from the chassis state machine; explicitly disable debug outputs before leaving it.'), '']
            for t in commands:
                row = catalog[t]
                command = example(row, group)
                wire = json.dumps(command, ensure_ascii=False, separators=(',', ':'))
                if len(json.dumps({**command, 'rid': 4294967295}, ensure_ascii=False, separators=(',', ':')).encode()) > 255:
                    raise ValueError(f'T{t} example exceeds the host request limit')
                if t == 741:
                    lines += [f'### T741 · {row["title"][locale]} {{#t741}}', '', '```json', wire, '```', '']
                    lines += imu_level_details(zh)
                else:
                    lines += [f'??? example "T{t} · {row["title"][locale]}"', '', '    ```json', '    ' + wire,
                              '    ```', '', '    ' + row['note'][locale], '']
        lines += ['<!-- Generated by tools/build_json_reference.py from docs/command-catalog.json. -->', '']
        (ROOT / 'docs/lyo-wiki' / locale / 'json-reference.md').write_text('\n'.join(lines), encoding='utf-8')
    print(f'Built bilingual functional references for {len(catalog)} commands')


if __name__ == '__main__':
    main()
