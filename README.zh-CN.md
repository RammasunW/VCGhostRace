# VCGhostRace

在单人 **GTA: 罪恶都市（Vice City）** 速通竞速中，将对手显示为半透明、纯展示的幽灵，并附带 ASCII 英文昵称标签。

> **当前状态：** v0.6.0（自动识别日版 JP 2004 与国际版 INTL 1.0，协议 v5）。已实现私有 `gta3.img` 人物/武器/载具/车轮渲染、步行与驾驶实时 22 骨骼动作、坦克炮塔与消防车水炮同步、载具配色、车门/损坏状态、纯视觉车灯与闪烁警灯、电话道具、回放冻结、`F7` 大厅与计分板（准备/10 秒倒计时自动开始新游戏/`F9` 完赛/全员完赛暂停计时/全员投票重置）、SCM 任务脚本精准检测、按住 `F5` 显示游戏内进度浮窗、退出自动导出 `Race[YYYY-MM-DD-HH-MM].txt`、中英双语界面及加固后的 UDP 转发服务端。

[English README](README.md)

## 主要特性

- **零速通干扰：** 绝不调用 `CStreaming::RequestModel`，不向 `CWorld`/`CPools` 插入实体，不调用 `CGeneral::GetRandomNumber()`，无碰撞、无音效、无粒子特效、无雷达图标、无游戏内光晕/点光源池写入（已在实机日志中验证 `CStreamingChk UNCHANGED`）。
- **私有只读资源缓存：** 通过独立 LRU 缓存从 `models\gta3.img`、`models\generic\wheels.{TXD,DFF}` 和 `data\carcols.dat` 加载人物、武器（含 `cellphone`）和载具（`130–236`），上限 `32` 人物 / `24` 武器 / `24` 载具，每帧最多加载 `1` 项。
- **实时动作与载具同步：** 紧凑量化 22 骨骼 `HAnim` 动作（覆盖步行、摩托俯仰压弯、车内动作及开车射击），并同步配色、转向/轮转、旋翼/螺旋桨、坦克炮塔与消防车水炮、车门/损坏、缺失保险杠/车门，以及纯视觉车灯和闪烁警灯。
- **比赛大厅、计分板与进度浮窗（`F7` / `F9` / `F5`）：** 持久计分板（`Name` / `Time`，进行中显示玩家当前 SCM 任务名而非笼统的 `IN PROGRESS`，断线保留已完赛成绩，进行中断线记为 `DQ`）、带 `[本地时间] [比赛时间]` 的双语大厅消息流、全员完赛时自动暂停的通用计时（`MM:SS` / `H:MM:SS`）、两种游戏内进度浮窗模式（`ProgressOverlayMode=0` 按住 `F5` 居中显示，`1` 始终显示于右下角小字）、全员准备 10 秒倒计时（支持 1 人测试，自动从菜单或游戏内开始新游戏）、房主直接重置或非房主全票投票重置，并在退出游戏时自动导出 UTF-8 格式的 `Race[YYYY-MM-DD-HH-MM].txt`（含计分板与大厅日志）。
- **回放冻结：** 播放回放（`F1`–`F3`）时，对手屏幕上的幽灵会固定在回放前的位置，不会跳到回放镜头。
- **双语界面：** 原生 Win32 设置/连接窗口（`EN` / `简体中文`，`Language=auto` 自动识别系统语言）。
- **兼容性：** 兼容 `SpeedrunSilentPatchVC.asi`（SSP）、`zz_VC-LocalUserFiles.asi`（全程使用绝对路径）及 `d3d8to9` 封装（通过 `RwD3D8SetRenderState` 使用标准 D3D8 状态）。

## 安装方法（客户端 — 日版 JP 2004 / 国际版 INTL 1.0）

1. 将 `VCGhostRace.asi` 与 `VCGhostRace.ini` 放入 GTA Vice City 目录（自动识别日版 `0x40758BC6` 与国际版 1.0 `0x504D6947`，两个版本禁止混联）。
2. 启动游戏，按 **`F8`** 打开设置/连接窗口。
3. 设置 ASCII 英文昵称（最多 23 字符），选择内置皮肤（`1–7`、`9–106`、`200–233`），填写服务器 IP 和 UDP 端口（默认 `27888`），点击 **连接**。

## 自托管转发服务端（Windows）

1. 将 `VCGhostRaceServer.exe` 和 `server.ini` 放在房主电脑的同一目录中。
2. 按需编辑 `server.ini`（`Port`、`MaxPlayers`、`GameVersion=JP`、`TickRateLow/Mid/High`、`TimeoutMs`、`LogLevel`）。
3. 运行 `VCGhostRaceServer.exe`。
4. **Windows 防火墙放行（在房主电脑以管理员权限运行一次）：**
   ```powershell
   New-NetFirewallRule -DisplayName "VCGhostRace UDP 27888" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 27888
   ```
5. **路由器端口映射（公网联机）：** 将外部 **UDP `27888`** 转发到房主电脑的内网 IP（仅需 `UDP`，无需 TCP）。若处于运营商大内网（CGNAT），可改用 Tailscale / ZeroTier / Radmin VPN 等虚拟局域网工具。

> 服务端与所有客户端的协议版本（`5`）与游戏版本（`JP` 或 `INTL`）必须一致，不匹配会在握手时被拒绝。

## 默认热键（`VCGhostRace.ini`）

`F1`、`F2`、`F3` 已保留给罪恶都市自带回放功能。所有热键均支持 `Ctrl+`、`Alt+`、`Shift+` 组合键：

| 功能 | 默认热键 | 配置项 |
| --- | --- | --- |
| 打开 / 关闭设置面板 | `F8` | `TogglePanel` |
| 打开 / 关闭大厅与计分板 | `F7` | `ToggleLobby` |
| 宣布完赛 / 撤销完赛 | `F9` | `ToggleFinish` |
| 按住显示进度浮窗 | `F5` | `HoldProgress` |
| 开关幽灵显示 | `Ctrl+Shift+G` | `ToggleGhosts` |
| 切换昵称穿墙模式 | `Ctrl+Shift+N` | `CycleNametags` |

昵称显示模式：`0` = 墙后隐藏，`1` = 100 单位内穿墙显示（默认），`2` = 始终显示。

进度浮窗模式（`VCGhostRace.ini` 的 `[Display] ProgressOverlayMode` 或 `F8` 下拉框）：`0` = 按住 `HoldProgress` 热键时居中显示（默认 `F5`），`1` = 始终显示于右下角（小字紧凑布局；按住 `F5` 时临时放大至居中视图）。

## 单机自测与多幽灵测试

- **回环自幽灵：** 在 `F8` 面板勾选 **Loopback**（或在 `VCGhostRace.ini` 的 `[Debug]` 中设置 `Loopback=1`），即可看到延迟后的自己。
- **模拟对手工具（开发构建）：** 启动 `VCGhostRaceServer.exe`，游戏内关闭 Loopback 并连接到 `127.0.0.1:27888`，然后运行：
  ```powershell
  build\fake_peer.exe --count 5                       # 在你周围生成警车、摩托、行人、直升机、跑车
  build\fake_peer.exe --count 5 --race                # 机器人自动准备并轮换真实任务名
  build\fake_peer.exe --count 5 --race --finish-after 10  # 错峰完赛（测试计时暂停）
  build\fake_peer.exe --game intl --count 5 --race    # 国际版 1.0 机器人
  build\fake_peer.exe --count 19                      # 压测 20 人满房（自适应 15 Hz）
  ```

## 构建与打包

需要 Visual Studio C++ 构建工具（x86）：

- 运行 `build.bat` 在 `build\` 中编译全部 5 个目标（`/W4 /WX /O2 /MT`）。
- 运行 `package_release.bat` 完成构建、`loopback_check.exe` 自测，并生成 `release\VCGhostRace-v0.6.0.zip`。

## 常见问题

- **插件未生效：** 查看 `VCGhostRace.asi` 同级目录下的 `VCGhostRace.log`。支持日版 JP 2004（`0x40758BC6`）与国际版 INTL 1.0（`0x504D6947`）。
- **朋友连接超时：** 确认 Windows 防火墙和路由器放行的是 **UDP** `27888`（不是 TCP），且未受 CGNAT 限制。
- **幽灵不透明：** 确认 `VCGhostRace.ini` 中 `DepthPrePass=1` 且 `OpacityPercent` 小于 `100`（默认 `45`）。
- **看不到昵称：** 按 `Ctrl+Shift+N` 切换昵称模式，并确认 `GhostsEnabled=1`。

## 文档

- [开发者与维护者交接文档 (简体中文)](docs/HANDOFF.zh-CN.md)
- [Contributor & Maintainer Handoff Guide (EN)](docs/HANDOFF.md)
- [架构设计](docs/ARCHITECTURE.md)
- [网络协议规范（v5）](docs/PROTOCOL.md)
- [JP 已验证地址与兼容性记录](docs/JP_ADDRESSES.md)
- [后续本地幽灵回放备注（VCTAS 联动）](docs/FUTURE_REPLAY_FORMAT.md)
