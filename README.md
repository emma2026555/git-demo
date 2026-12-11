# RM Vision Console（RVC）

面向 RoboMaster 视觉组的 **自定义客户端 + 视觉调试工作台 + 赛后复盘平台** 一体化软件。

![status](https://img.shields.io/badge/status-W1%20%E7%AB%8B%E9%A1%B9-informational)
![license](https://img.shields.io/badge/license-MIT-blue)
![c%2B%2B](https://img.shields.io/badge/C%2B%2B-17-00599C)
![qt](https://img.shields.io/badge/Qt-6.5%2B%20QML-41CD52)
![onnxruntime](https://img.shields.io/badge/ONNXRuntime-C%2B%2B%20API-005CED)

- **负责人**：emma2026555
- **周期**：2026-12-14 ~ 2027-03-07（12 周）
- **形态**：一个客户端进程，三个可独立开关的功能方向
- **当前阶段**：W1 立项（文档 + 代码骨架已就位，协议解析器可编译可测）

---

## 1. 它解决什么问题

视觉组平时真正难受的不是"写算法"，而是这三件事：

| 痛点 | 现状 | RVC 的做法 |
| --- | --- | --- |
| 比赛中看不到数据和画面 | 官方客户端功能固定，无法叠加自瞄状态 | 自研客户端：协议接入 + 双路图传 + 自定义叠加层 |
| 调参靠 `cout` 和录屏 | 检测框、EKF 轨迹、弹道解算都在终端里 | 调试工作台：可视化 + 离线回放 + 指标曲线 |
| 赛后复盘靠记忆 | 打完就忘，问题复现不了 | 遥测入库 + 时间轴回放 + AI 复盘报告 |

一句话：**让视觉组的每一次调试、每一场比赛都变成可看、可回放、可量化的数据。**

---

## 2. 三个方向

### 方向一：赛事客户端 Core（主线，必做）

接入 RMUC 自定义客户端（S57）赛事引擎数据与图传，做一块"自己队伍的作战面板"。

- 协议接入：串口/赛事引擎 TCP 帧解析（SOF + CRC8 + CRC16）、断流重连、丢包统计
- 实时仪表盘：血量、弹量、功率/热量、比赛阶段、剩余时间、增益状态
- 战术小地图：双方位置、朝向、视野扇区、雷达标记
- 双路图传：H.264 硬解、低延迟渲染、画面叠加（可选）
- 语音播报：关键事件 TTS（被击打、掉血、比赛开始/结束）
- 比赛模拟器 + 录制回放：无场地也能开发调试

### 方向二：视觉调试工作台（视觉组本位，必做）

- 视频源管理：相机 / 视频文件 / RTSP / 客户端图传
- 标定：相机内参、手眼标定、畸变校正
- 检测可视化：装甲板/能量机关检测框、置信度、类别、耗时
- 跟踪与解算：EKF 轨迹、预测点、弹道曲线、命中判定回放
- 离线数据集：图片/视频批量推理、指标统计（召回率、误检率、延迟）

### 方向三：复盘分析平台（差异化加分，第 10 周起）

- 遥测入库（SQLite3 C API），按场次/机器人维度查询
- 指标看板：命中率、功率曲线、掉血时间线、视觉掉帧统计
- AI 复盘：LLM 把一场比赛的遥测 + 告警 + 视频时间轴写成一份复盘报告
- 一键导出：Markdown/PDF 周报，直接贴到队伍文档

---

## 3. 12 周里程碑

| 周次 | 日期 | 主题 | 交付物 / 里程碑 |
| --- | --- | --- | --- |
| W01 | 12/14–12/20 | 立项、协议调研、仓库脚手架 | 方案文档、可编译骨架 |
| W02 | 12/21–12/27 | 协议层（帧解析 + CRC + 单测 + Mock 服务） | 解析器 100% 单测通过 |
| W03 | 12/28–01/03 | 遥测模型与事件总线 | `TelemetryModel` + 解码器 |
| W04 | 01/04–01/10 | QML 主界面骨架 + 实时面板 | 界面可跑假数据 |
| W05 | 01/11–01/17 | 双路图传 + 小地图 + 延迟测量 | **v0.1 可演示** |
| W06 | 01/18–01/24 | 比赛模拟器 + 录制回放 | **v0.2** |
| W07 | 01/25–01/31 | 视觉工作台：视频源 + 检测接入 | **v0.3** |
| W08 | 02/01–02/07 | 跟踪 + 弹道解算可视化（春节低耦合） | **v0.35** |
| W09 | 02/08–02/14 | 视觉叠加与客户端联动 | **v0.5** |
| W10 | 02/15–02/21 | 遥测入库 + Web 指标看板 | **v0.7** |
| W11 | 02/22–02/28 | AI 复盘报告 + 语音播报 + 性能优化 | **v0.9** |
| W12 | 03/01–03/07 | 打包发布、文档、演示视频 | **v1.0** |

详细到"每周做什么、技术点是什么、AI 怎么用、怎么验收"见 [方案文档](docs/方案文档.md)。

---

## 4. 技术栈

| 层 | 选型 | 说明 |
| --- | --- | --- |
| 客户端 | C++17 + Qt 6.5（QML） + CMake | 与官方客户端/多数高校客户端同生态，跨平台 |
| 协议 | 手写帧解析（CRC8/CRC16） + 单元测试 | 不依赖第三方协议库，帧格式见 [架构与协议](docs/架构与协议.md) |
| 视频 | FFmpeg（解码） + NVDEC/DXVA 硬解 | 双路 1080p@30 解码，端到端目标 < 120 ms |
| 视觉 | C++ + OpenCV + ONNXRuntime C++ API / TensorRT C++ | 客户端内推理，模型由离线训练导出 ONNX |
| 数据 | SQLite3（C API） | 遥测与录像索引，无需额外服务 |
| 分析看板 | Qt Charts / Qt Quick Canvas | 方向三看板内嵌客户端，不引入 JS 前端 |
| 工程 | GitHub Actions、clang-format、CTest、语义化版本 | 每次 push 自动编译 + 跑单测 |

> **全栈 C++17**：客户端、协议、视觉推理、数据存储、模拟器、分析看板全部用 C++ 编写，不引入 Python/JS 运行时。模型由离线训练环境导出为 ONNX，客户端用 ONNXRuntime C++ API 加载。

---

## 5. 仓库结构

```
rm26-vision-console/
├── README.md
├── docs/                    # 方案、架构、技术点、AI 使用、开源参考
├── client/                  # C++ 客户端（Qt6/QML）
│   ├── CMakeLists.txt
│   ├── src/referee/         # 裁判系统协议解析（已实现 + 单测）
│   └── tests/
├── tools/
│   └── mock_referee_server.cpp  # 假数据源（C++），无硬件也能开发
├── weekly/                  # 每周进度（W01..W12）
├── .github/workflows/       # CI
└── LICENSE
```

---

## 6. 快速开始

```bash
# 1. 跑协议解析器单测（只依赖 C++17 编译器，无需 Qt）
cd client
g++ -std=c++17 -O2 -Isrc tests/test_protocol.cpp src/referee/protocol.cpp -o test_protocol
./test_protocol

# 2. 起一个假数据源（同一次构建产出），模拟赛事引擎推送
./client/build/rvc_mock_server --port 8888 --rate 10

# 3. 用 CMake 构建全部目标并跑测试
cmake -S client -B client/build && cmake --build client/build && ctest --test-dir client/build
```

---

## 7. 周进度制度（组长要求）

- 每周日 22:00 前提交 `weekly/W##.md`，格式见 [周报模板](docs/周报模板.md)
- 同一条消息里附 30 秒 demo 视频 + 本周 commit 范围 + 下周风险
- GitHub Projects 看板五列：`Backlog / 本周 / 进行中 / 待验收 / 已完成`
- 每个里程碑打 tag：`v0.1`…`v1.0`，tag 说明里写"演示了什么、缺什么"

---

## 8. 文档索引

| 文档 | 内容 |
| --- | --- |
| [方案文档](docs/方案文档.md) | 提交给组长的完整方案：目标、三方向、12 周逐周计划、技术点、AI、验收 |
| [架构与协议](docs/架构与协议.md) | 帧格式、CRC 参数、cmd_id 表、线程模型、延迟预算 |
| [技术点清单](docs/技术点清单.md) | 可勾选的技术点，按模块/难度/周次组织 |
| [AI 使用说明](docs/AI使用说明.md) | AI 工具矩阵、提示词模板、产出验收流程、禁用边界 |
| [开源参考](docs/开源参考.md) | 各高校开源仓库的借鉴点与合规注意 |
| [周报模板](docs/周报模板.md) | 固定格式 + 给组长的第一句话 |

---

## 9. 开源参考与致谢

本项目的协议实现以官方文档为准，架构与交互参考了以下公开开源项目（详见 [开源参考](docs/开源参考.md)）：

- 东莞理工学院 ACE 战队 — [ACE_RM26_CustomClient](https://github.com/ACE-Algorithm/ACE_RM26_CustomClient)
- 复旦大学 星云 EGA 战队 — [RM26_Client](https://github.com/ClearWei/RM26_Client)
- 南京理工大学 Alliance 战队 — [rmcs_auto_aim_v2](https://github.com/Alliance-Algorithm/rmcs_auto_aim_v2)
- 华南师范大学 PIONEER 战队 — [rm_vision](https://github.com/chenjunnn/rm_vision) / [rm_auto_aim](https://github.com/chenjunnn/rm_auto_aim)
- 深圳大学 RobotPilots 战队 — [RuneDetectionModel](https://github.com/SZURPVision/RuneDetectionModel)

本项目**不直接 fork 上述仓库**，仅借鉴架构思路，代码自研，引用处注明出处。

---

## 10. 许可

MIT License，见 [LICENSE](LICENSE)。
