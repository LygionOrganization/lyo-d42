"""Build bilingual, function-first Lyo-D42 command references from reviewed metadata."""
import copy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GROUPS = [
    ('chassis', '底盘运动、驻坡与射灯', 'Chassis motion, hold and spotlight', list(range(800, 812))),
    ('espnow', 'ESP-NOW 通信与对端', 'ESP-NOW communication and peers', [410, 411, 412, 413, 414, 416, 417, 418, 419, 420, 421, 422]),
    ('imu', '板载惯性传感器', 'Onboard IMU', [740]),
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


def main():
    catalog = {row['T']: row for row in json.loads((ROOT / 'docs/command-catalog.json').read_text(encoding='utf-8'))}
    listed = [t for _, _, _, commands in GROUPS for t in commands]
    if set(listed) != set(catalog) or len(listed) != len(catalog):
        raise ValueError('Reference categories must cover every reviewed command exactly once')
    for locale in ('zh', 'en'):
        zh = locale == 'zh'
        lines = ['# ' + ('完整 JSON 功能指令' if zh else 'Complete JSON Command Reference'), '',
                 ('按功能选择指令，展开即可复制完整 JSON。参数说明紧跟对应功能，不需要先查字段总表。'
                  if zh else 'Choose a function and expand it to copy a complete JSON command. Parameter notes stay with each function.'), '',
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
                lines += [f'??? example "T{t} · {row["title"][locale]}"', '', '    ```json', '    ' + wire,
                          '    ```', '', '    ' + row['note'][locale], '']
        lines += ['<!-- Generated by tools/build_json_reference.py from docs/command-catalog.json. -->', '']
        (ROOT / 'docs/lyo-wiki' / locale / 'json-reference.md').write_text('\n'.join(lines), encoding='utf-8')
    print(f'Built bilingual functional references for {len(catalog)} commands')


if __name__ == '__main__':
    main()
