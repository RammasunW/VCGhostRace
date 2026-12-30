# VCGhostRace

在单人 **GTA: 罪恶都市（Vice City）** 速通竞速中，将对手显示为半透明、纯展示的幽灵，并附带 ASCII 英文昵称标签。

> **当前状态：** Phase 0（日版 JP 地址核验与只读探针）。网络转发、幽灵模型与双语设置窗口将在 Phase 1+ 实现。

[English README](README.md)

## 设计概要

- **目标版本：** 优先支持 GTA Vice City 日版 JP（`0x40758BC6`）；国际版 INTL 1.0（`0x504D6947`）将在 Phase 5 支持（不支持跨版本联机，握手阶段拒绝版本不匹配的客户端）。
- **零速通干扰：** 绝不调用 `CStreaming::RequestModel`，不向 `CWorld`/`CPools` 插入实体，不调用 `CGeneral::GetRandomNumber()`，无碰撞、无音效、无粒子特效、无雷达图标。
- **资源加载（Phase 2/3）：** Phase 1 先用占位模型，随后升级为私有 `gta3.dir`/`gta3.img` LRU 加载器，完全不触碰 `CStreaming` 与 `CCarCtrl::CarFreqArrays`。
- **动作同步：** 采用紧凑量化骨骼旋转（每根骨骼 4 B），而非 `CAnimBlend` ID。
- **载具表现：** 同步配色、转向/轮转、摩托倾角、旋翼、车门/损坏标志，以及纯视觉车灯与闪烁警灯。
- **双语界面：** English / 简体中文（默认 `Auto` 自动检测 Windows 系统语言）。
- **服务端：** 使用 C++ 编写的 Windows 自托管控制台转发程序（`server.ini`，默认 UDP `27888`，单端口单房间，1-8/9-15/16+ 人自适应 30/20/15 Hz，默认上限 20 人）。
- **兼容性：** 兼容 `SpeedrunSilentPatchVC.asi`（SSP）、`zz_VC-LocalUserFiles.asi` 及 `d3d8to9` 封装。
- **默认热键（支持 `Ctrl+`/`Alt+`/`Shift+` 自定义）：** `F8`（设置/连接面板）、`Ctrl+Shift+G`（幽灵开关）、`Ctrl+Shift+N`（切换昵称穿墙模式）。`F1`–`F3` 保留给回放功能。

## 构建 Phase 0 探针

运行 `build.bat`（需要 Visual Studio C++ x86 构建工具）。输出：`build\VCGhostRaceProbe.asi`。

## 文档

- [架构设计](docs/ARCHITECTURE.md)
- [网络协议规范](docs/PROTOCOL.md)
- [JP 已验证地址与兼容性记录](docs/JP_ADDRESSES.md)
- [后续本地幽灵回放备注（VCTAS 联动）](docs/FUTURE_REPLAY_FORMAT.md)
