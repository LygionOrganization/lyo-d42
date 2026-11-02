# 产品模型与 Wiki 入口验证

日期：2026-11-02。未烧录硬件、更新下载工具发布包或部署远程 Wiki。

- Web UI 使用离线嵌入的 Lyo-D42 低多边形产品模型；表面配色参考实物，X/Y/Z 标注位于箭头端点外并有白色底板。原有重力倾角计算和显示 X 约定保持一致，没有新增航向算法或协议字段。
- 页头和页脚提供产品 Wiki。中文主站为 `https://wiki.lygion.ai/reference/robots/lyo-d42/`，英文主站为 `https://lygionorganization.github.io/lygion-wiki/en/reference/robots/lyo-d42/`；页脚同时提供另一主机的对应语言镜像。地址由本地 MkDocs 配置核对，未声称远程页面已经发布。
- 模型作者和署名为 Lygion，采用 CC BY 4.0。原始毫米 STL 保留字节；米单位 STL 和彩色 DAE 采用 X 前、Y 左、Z 上的右手坐标。原始尺寸约 197.6 × 197.6 × 86.5 mm，198 顶点、392 三角面。
- 单独的模型 ZIP 包位于 `.pio/models/`，含许可、署名、模型转换记录与 SHA256。现有 `.pio/releases/1.0.0` 固件和下载工具发布归档未重建。

已通过：

- `python test/product_model_test.py`：毫米/米转换、三角面绕序、闭合网格、DAE/URDF 资源引用、可重复生成、ZIP 哈希和署名。
- `node test/imu_attitude_test.cjs`、`node test/chassis_ui_test.cjs`。
- Playwright `test/web_imu.cjs`、`test/chassis_language_test.cjs`：产品模型、标签间距、横滚/俯仰、实时暂停与切页、双语 Wiki 精确 URL、表单保留、无指令副作用、手机无横向溢出、无 JS 错误。
- Windows 底盘、CAN、屏幕和 RoboCore 主机模拟测试。
- `pio run`：RAM 70,988 / 327,680 字节；Flash 1,515,188 / 3,342,336 字节。
- 本地中英文 MkDocs 严格构建。

尚未验证：实际设备模型方向和倾角显示、ROS 运行环境。URDF 仅提供刚体外观和包围盒碰撞近似，轮轴/IMU 原点、质量、惯量需实测；包中的维护者邮箱为发布前需替换的占位符。
