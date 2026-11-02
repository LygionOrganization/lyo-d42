# Lyo-D42 模型与 URDF 素材

修改几何后运行 `python tools/build_product_model.py` 和 `python tools/embed_web.py`，
再运行浏览器 IMU 检查以生成 `preview.png`。
使用 `python tools/package_product_model.py --wiki <本地检出目录>` 可单独生成模型下载包并同步中英文 Wiki 页面，
不会重建固件或下载工具发布包，也不会部署 Wiki。

署名 **Lygion**，许可 **CC BY 4.0**；请保留 ATTRIBUTION.md 和许可原文，修改后注明变更。

- 原始 `meshes/lowpoly_lyo-d42.stl` 为毫米单位，逐字节保留。
- `meshes/lyo_d42_visual_m.stl` 已转换为米；坐标为 X 向前、Y 向左、Z 向上。
- `meshes/lyo_d42_visual.dae` 使用相同米制几何，附银灰外壳、深色凹槽和灯面近似材质。
- `urdf/lyo_d42.urdf` 是单刚体可视化起始模型，碰撞体为保守包围盒。
- `model.json` 记录来源校验值、边界、坐标换算和限制。

网格为 198 顶点、392 三角面，外包尺寸约 197.6 × 197.6 × 86.5 mm。
尺寸来自文件边界，不代表额外的实物测量。根据 Front 参考图和前面板凹槽，将原 STL 的 −Y 认作前方，+Z 认作上方。
毫米坐标换算为 `X=-原Y+44.603244781，Y=原X，Z=原Z+34.902667999`，之后除以 1000 得到米。

原点为模型 XY 包围盒中心在最低 Z 平面的投影，**不是**已测量的轮轴中心、质心或 IMU 安装点。
米制网格在 URDF 中保持默认比例 1；只有原始毫米 STL 才使用 0.001 比例。不得重复缩小。

ROS 2 工作区中，将素材解压为 `src/lyo_d42_description`，运行
`colcon build --packages-select lyo_d42_description`，再按已有 robot_state_publisher / RViz 流程加载 URDF。
软件包安装后 `package://lyo_d42_description/meshes/...` 可定位网格。

本包用于可视化，不包含独立轮关节、实测质量、惯量或轮轴/IMU 偏移，不能直接视为完整动力学模型。
XML、网格和文件校验已在本地检查，ROS 运行与实物方向仍待验证。固件中 69 mm 轮径与 159 mm 轮距保持不变。

网页嵌入同一几何，不依赖外网下载；原有 X 显示反向仅属于查看器约定，下载的模型保持右手坐标。
不会增加航向算法。修改原始素材后依次运行 `python tools/build_product_model.py` 和 `python tools/embed_web.py`。
参考实物照片仅用于配色，不随模型包公开分发。

package.xml 中维护者邮箱为明确的 example.invalid 占位值；正式发布 ROS 软件包前请替换为实际地址。
