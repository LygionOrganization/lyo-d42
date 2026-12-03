# 进阶二次开发与固件构建

如果目标是在电脑上控制底盘，可先[让 AI 帮你写上位机程序](ai.md)，或直接从 [USB](usb-cdc.md)、[CAN](can.md) 开始。下面的构建流程用于修改底盘固件本身。

## 环境与构建

使用配套 Lyo-D42 源码，在 VS Code / PlatformIO 打开含 platformio.ini 的目录。开发环境安装步骤见[PlatformIO 开发教程](../../../tutorials/platformio-development/index.md)。

```powershell
python tools/embed_web.py
pio run
pio run --target upload --upload-port COM7
```

上传端口必须换成实际 Type-C UART 端口。构建环境为 esp32-s3-devkitc-1-n8r8，8 MB Flash / OPI PSRAM，平台和依赖版本由 platformio.ini 固定。产物为 `.pio/build/esp32-s3-devkitc-1-n8r8/firmware.bin`。不要将仅应用程序镜像当作从地址 0 烧录的完整镜像，使用 PlatformIO 自动选择偏移。

上传前记录网络与底盘设置。升级后检查 `/api/info` 产品名与版本，先做只读反馈，再架空测试低速、T800、超时和驻坡。

## 恢复产品固件 {#restore-firmware}

1. 在能访问原固件时先导出启动配置并备份任务。下载并完整解压 [Windows 下载工具](assets/Lyo-D42-1.0.0-download-tool-windows.zip)。解压后应出现 `Start_Download_Tool.bat` 和 `bin/`。
2. 断开动力供电，通过 Type-C UART 接控制板。关闭占用串口的软件，运行 `Start_Download_Tool.bat`。工具应显示校验结果，随后选择系统识别的 COM 端口。
3. 使用默认更新模式，等待工具报告烧录成功。相同分区布局下可保留 `boot.mission` 和用户任务。工具的恢复出厂设置会擦除整个 Flash，只在确实要清空数据时选择。
4. 重启底盘，确认 `/api/info` 显示正确的产品名和版本。先查询状态，再架空测试启停。若工具无法连接，按住 BOOT，按一下 RESET，再松开 BOOT，并重新选择系统枚举的端口。

### 校验 Windows 下载工具与固件包 {#verify-firmware}

Windows 下载工具解压即用。保持 `.exe`、`_internal/` 和 `bin/` 的目录结构。默认串口速率为 115200，连接稳定时可在工具内选择 460800 或 921600。以下命令在下载工具目录执行，只校验本地文件并生成 `verify.json`：

```powershell
.\Lyo-D42-Download-Tool.exe --verify --report verify.json
```

也可运行包内 `Verify_Package.ps1`。SHA256 用于校验文件完整性。手工烧录时核对固件包的偏移清单。发布版使用下列地址：

| 镜像 | 地址 |
| --- | --- |
| `bootloader.bin` | `0x0` |
| `partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xE000` |
| `firmware.bin` | `0x10000` |

## 源码地图

| 文件 | 修改内容 |
| --- | --- |
| src/LyoD42.cpp / .h | 双轮状态机、自动使能、反馈、驻坡、失联保护 |
| include/ChassisMath.h | 轮径、轮距、减速比和单位换算 |
| src/main.cpp | HTTP/USB/WebSocket 入口、OLED 行、调试放行 |
| src/ScreenCtrl.cpp | OLED 初始化与不换行显示 |
| src/Can.h | CAN 编码与接收 |
| web/lyo_d42.js | 驾驶、驻坡开关和反馈显示 |
| web/index.html | 页面结构；执行 embed_web.py 生成 Web_page.h |
| src/BusDevices.cpp | T720–726 原始步进设备调试 |

电机总线使用 BusGuard 串行访问，状态使用独立互斥锁；保持先总线后状态的锁顺序。运动看门狗独立运行，不要用长时间脚本占用总线。驻坡使用位置模式保持当前反馈位置，target current=60；原始调试进入 debug 状态，避免后台控制与手动指令互相覆盖。

## 验证与标定 {#validation-scope}

1.0.0 已记录 0.50 m/s 实车运行。负载能力、坡面驻坡、温升、停车距离和地面里程精度需按使用场景分别验收。固件构建、主机回归和下载包校验覆盖软件与文件检查。现场部署仍要验收实际硬件。

Windows 主机回归需要 Visual Studio C++ Build Tools 和已安装的 PlatformIO 依赖：

```powershell
python test/run_chassis_tests.py
python test/run_chassis_tests.py --screen
python test/run_chassis_tests.py --can
```

先验证只有 ID42/ID41，OLED/IMU 缺失仍可移动；再验证相位 bit4=0/1 都可驾驶且零速轮关闭输出、零速释放、驻坡电流 60、故障退出保持和原始调试。主机模拟不能代替实机电流、温升、停车距离和坡面保持测试。

轮速寄存器单位为 50 步/s。按 3.71∶1 减速比，理论每米约 54,767.75 步；轮胎打滑和齿隙需要地面测量标定。定距/定角每段最多 30000 步且段间停顿。扩展导航应加入外部定位，而非把驱动步数当作真实地面位置。

## SDK 与发布检查

项目根目录和两个 SDK 目录均有 AGENTS.md。先阅读其不变量。运行 Python SDK 单元测试、`cargo test --all-targets --manifest-path sdk/rust/Cargo.toml` 和 UI 回归，再执行 `python tools/package_release.py`。最终版包含源码、固件、两个 SDK、SHA256 清单及验证记录。工具不会自动烧录、上传包仓库或部署网站。

`tools/sync_lyo_wiki.py --wiki <wiki目录>` 同步经过校验的本地资料和下载包。`docs/RELEASE_VALIDATION.md` 区分主机测试与实机验收；没有实机结论时不能宣称温升、力矩或停止距离已经达标。

最终版发布前，先运行 tools/package_download_tool.py 制作带运行库的 Windows 下载工具，再运行 tools/package_release.py 生成五个包；构建环境见 docs/RELEASING.md。应用参数保存在 boot.mission。
