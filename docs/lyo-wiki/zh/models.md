# 3D 模型与 URDF 素材

安装校核可下载完整 URDF 包，或选取下表中的单个网格。导入建模工具后，先核对网格单位、轮径和轮距。

![Lyo-D42 低多边形产品模型](assets/lyo-d42-model-preview.png)

作者与署名：**Lygion**。模型及其派生素材采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)：允许分享、修改和商业使用，需保留署名、许可链接，并说明修改。完整许可和署名说明随压缩包提供。

建议署名：`Lyo-D42 low-poly model by Lygion, CC BY 4.0.`

| 下载 | 内容与单位 |
| --- | --- |
| [完整模型与 URDF 素材包](assets/Lyo-D42-model-assets-1.0.0.zip) | 原始 STL、米单位 STL、彩色 DAE、ROS 2 描述包、预览、许可及 SHA256 |
| [原始 STL](assets/lowpoly_lyo-d42.stl) | **毫米 mm**，保留上传文件原始字节 |
| [转换后的 STL](assets/lyo_d42_visual_m.stl) | **米 m**，X 前、Y 左、Z 上 |
| [彩色 COLLADA / DAE](assets/lyo_d42_visual.dae) | **米 m**，银灰外壳、黑色凹槽、浅色灯面，颜色参考实物 |
| [下载校验信息](assets/model-manifest.json) | 各下载文件的 SHA256 与大小 |
| [完整许可文本](assets/lyo-d42-model-license.txt) | CC BY 4.0 |

## 尺寸与坐标

低多边形网格有 198 个顶点、392 个三角面，包围盒约为 **197.6 × 197.6 × 86.5 mm**。这是模型尺寸，未经独立实物测量。

根据 Front 参考图与前面板凹槽，原始模型的前方解释为 -Y，上方为 +Z。转换后的下载模型采用右手坐标系：X 前、Y 左、Z 上。坐标原点为包围盒 XY 中心在网格最低 Z 平面上的投影，**不是已标定的轮轴中心、质心或 IMU 位置**。转换公式和原文件哈希见包内 `model.json`。

米单位的 STL / DAE 在 URDF 中使用 `scale="1 1 1"`；原始毫米 STL 才需要 `scale="0.001 0.001 0.001"`，并按原始坐标另行设置安装位姿。

## URDF 起始文件

将素材包中的 `lyo_d42_description` 目录放入 ROS 2 工作空间的 `src`，运行 `colcon build --packages-select lyo_d42_description`，加载工作空间环境后，将 `urdf/lyo_d42.urdf` 用于现有 robot-state-publisher / RViz 流程。

该文件提供单个刚体外观和保守的包围盒碰撞形状。轮子没有拆分为关节，未提供质量、惯量、轮轴及 IMU 安装偏移；进行物理仿真前需补充实测参数。包内维护者邮箱为明确的占位符，发布 ROS 包前需替换。已检查网格与 XML/资源路径，**ROS 运行及实机方向尚未验证**。

固件的轮径 69 mm、轮距 159 mm 等运动参数保持原有设置。网页中的显示 X 翻转仅沿用当前视图约定，不写入下载模型。网页内模型可离线显示，仅随重力倾角变化，不包含航向积分。实物照片仅供配色参考，不随素材包发布。固件与第三方软件保留各自许可。
