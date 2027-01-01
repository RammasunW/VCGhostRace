# VCGhostRace — 开发者与维护者交接文档（v0.6.0）

[English Handoff Guide](HANDOFF.md)

本文档汇总了后续开发者或维护者接手 **VCGhostRace** 所需的全部关键信息：架构、构建测试、速通零干扰红线、已踩过的 Vice City 引擎坑位及后续演进建议。

---

## 1. 当前版本快照

- **版本号：** `v0.6.0`（运行 `package_release.bat` 生成 `release\VCGhostRace-v0.6.0.zip`）
- **网络协议：** `kProtocolVersion = 5`（`#pragma pack(push, 1)`，UDP，最大报文 `512` 字节）
- **支持的游戏版本（自动识别，禁止跨版本混联）：**
  - **日版 JP 2004：** `PE TimeDateStamp = 0x40758BC6`，`SizeOfImage = 0x00810000`，游戏中 `gGameState = 13`
  - **国际版 INTL 1.0：** `PE TimeDateStamp = 0x504D6947`，`SizeOfImage = 0x00614000`，游戏中 `gGameState = 9`
- **已实现功能：**
  - 私有只读 `models\gta3.img` + `models\generic\wheels.{TXD,DFF}` + `data\carcols.dat` LRU 缓存（`32` 人物 / `24` 武器 / `24` 载具，每帧最多加载 `1` 项）。
  - 步行与车内驾驶/摩托压弯/开车射击的紧凑量化 22 骨骼 `HAnim` 同步，含手持武器与 `cellphone` 电话道具（视觉 ID `37`，`MI_MOBILE = 258`）。
  - 载具同步（`130–236`）：配色、转向/轮转、摩托压弯、直升机旋翼、船只螺旋桨、坦克炮塔（`windscreen_dummy`，`carGunLR`）、消防车水炮（`carGunLR`/`UD` + 检测 `CWaterCannons::aCannons[3]` 的纯视觉水柱）、开关车门、损坏/缺失部件、纯视觉车灯与闪烁警灯。
  - 回放冻结（`CReplay::Mode == 1` 时发送 `FLAG_REPLAY` 冻结位置，本地回放期间隐藏幽灵和昵称）。
  - 独立 `F7` 大厅与计分板窗口：持久计分板（保留已完赛时间，进行中断线记为 `DQ`，重连恢复为 `IN PROGRESS`）、全员准备/10 秒倒计时（支持 `1` 人测试，取消准备/断线/新未准备玩家加入会取消倒计时）、任意菜单页或游戏内自动启动新游戏、`F9` 完赛/撤销完赛、全员完赛自动暂停的通用计时（`MM:SS` / `H:MM:SS`）、房主直接重置或非房主全票投票重置、带 `[本地时间] [比赛时间]` 的双语日志，以及退出游戏时自动导出 `Race[YYYY-MM-DD-HH-MM].txt`。
  - 只读 SCM 任务脚本检测（基于 `data\main.scm` 前 256 字节 FNV-1a 哈希，JP 与 INTL 均为 `97/97` 唯一）。
  - 游戏内进度浮窗支持两种模式（`ProgressOverlayMode`）：`0` = 按住 `F5`（居中），`1` = 始终显示（右下角小字）。
  - 中英双语 Win32 界面（自动跟随系统语言）、支持组合键的自定义热键、兼容 `d3d8to9`、`SpeedrunSilentPatchVC.asi`（SSP）及 `zz_VC-LocalUserFiles.asi`。
  - 自托管 Windows UDP 转发服务端：畸形包校验、剥离 `sessionNonce`、IP/端口/槽位/序号校验、自适应频率（`30 / 20 / 15 Hz`），以及超过 `18` 人时的 `WelcomePacket` 溢出 `Meta` 补偿。

---

## 2. 目录与模块映射

| 路径 | 职责 |
| --- | --- |
| `shared/protocol.h` | 协议 v5 结构、校验函数、最小三四元数压缩、`FormatRaceTimeMs`、昵称/日志/任务名清洗 |
| `shared/config_util.h` | Win32 INI 读写、UTF-8/UTF-16 转换、`GetModuleDirectoryW` / `JoinPathW`（绝对路径安全） |
| `shared/hotkey.h` | 组合热键解析/格式化（`Ctrl+`、`Alt+`、`Shift+`）与 `F1`–`F3` 回放键检测 |
| `shared/skin_catalog.h` | 可选内置皮肤列表（排除 `0`、`8`、`107`、`108`） |
| `shared/weapon_catalog.h` | 武器 ID → 资源名映射（含 `cellphone = 37`） |
| `shared/vehicle_catalog.h` | 载具（`130–236`）类型、车轮模型 ID 与警灯定义 |
| `shared/mission_catalog.h` | `kVcMissionNames[96]` + `LoadMainScmMissionHashes()`（`data\main.scm` 256 字节 FNV-1a） |
| `client/addr_table.h` | 完整 `kAddrJP` / `kAddrINTL` 表、5 个 Hook 点、15 条分版本 8 字节函数签名、实体偏移、`DetectGameAddrs()` |
| `client/client_config.h` | `ClientConfig`、`NametagMode`、`ProgressOverlayMode` 及 INI 读写 |
| `client/i18n.h` | 中英双语字符串表与系统语言自动检测 |
| `client/dllmain.cpp` | ASI 入口、热键线程、`ExportRaceLogOnce()` 退出导出、窗口与网络生命周期 |
| `client/ghost_render.h/.cpp` | 5 个调用点 Hook、签名校验、本地状态采样、两阶段新游戏启动、SCM 任务监测、倒计时/计时器/`F5`/右下角浮窗、昵称渲染 |
| `client/ghost_assets.h/.cpp` | 私有 LRU 模型/贴图加载、`carcols.dat`、`wheels.{TXD,DFF}`、22 骨骼姿态、坦克炮塔、消防车水柱、透明与深度预通道渲染 |
| `client/img_archive.h/.cpp` | 只读 `models\gta3.dir` + `models\gta3.img` 读取器 |
| `client/interpolation.h/.cpp` | 快照环缓冲、线性插值、四元数 slerp、轮转/旋翼/炮塔环绕插值、`FLAG_REPLAY` 冻结、`>25 m` 瞬移吸附 |
| `client/net_client.h/.cpp` | WinSock2 UDP 客户端线程、分片 `RaceState` 重组、`LobbyEvent` 环（`512`）与比赛时间戳、本地回环自幽灵队列 |
| `client/ui_window.h/.cpp` | `F8` Win32 设置与连接面板 |
| `client/lobby_window.h/.cpp` | `F7` Win32 大厅、计分板与日志窗口 + `ExportRaceLogTxt()` |
| `client/probe_main.cpp` | Phase 0 只读诊断插件（`VCGhostRaceProbe.asi`） |
| `server/main.cpp` | 权威 Windows UDP 转发服务端、`RaceManager` 状态机、自适应频率、重置投票 |
| `tools/loopback_check.cpp` | 自动化单测 + 本地服务端 + 畸形包 Fuzz + 20 人压测（`82` 项断言） |
| `tools/fake_peer.cpp` | 独立模拟对手压测工具（`--count`、`--mode`、`--game`、`--race`、`--finish-after`、`--replay-cycle`、`--churn`） |
| `build.bat` | 使用 MSVC x86 `/W4 /WX /O2 /MT` 编译全部 5 个目标至 `build\`（自动清除残留 `VSINSTALLDIR`/`VCINSTALLDIR`） |
| `package_release.bat` | 执行 `build.bat` → `loopback_check.exe` → 打包 `release\VCGhostRace-v0.6.0.zip` |

---

## 3. 不可妥协的规范与约定

1. **零速通干扰：** 绝不调用 `CStreaming::RequestModel`、`LoadAllRequestedModels` 或 `CGeneral::GetRandomNumber()`；不向 `CWorld`/`CPools` 插入实体；不播放音效、不产生粒子特效、不写游戏光晕/点光源池、不加雷达图标。渲染前后完整保存并恢复 RW 状态、`RwTexDictionarySetCurrent` 和 `CFont::Details`。
2. **全程绝对路径：** `zz_VC-LocalUserFiles.asi` 会把进程 CWD 切到 `<game>\userfiles`。插件自身文件用 `GetModuleFileNameW(selfModule)`，游戏资源用 `GetModuleFileNameW(nullptr)`。
3. **保留 `F1`–`F3`：** 用于罪恶都市回放。以后新增的任何热键都必须在 INI 与 `F8` 界面中可自定义并支持 `Ctrl+`/`Alt+`/`Shift+`。
4. **禁止跨版本混联：** JP（`0x40758BC6`）与 INTL 1.0（`0x504D6947`）路线/策略不同，握手阶段强制校验 `gameVersion`。
5. **双语与命名：** 所有界面与大厅日志模板均维护在 `client/i18n.h`（EN / `简体中文`）；**任务名不翻译**；游戏内 3D 昵称仅限 ASCII 英文。
6. **编译标准：** 客户端固定 Win32/x86（`static_assert(sizeof(void*) == 4)`），`/W4 /WX /O2 /MT`，零第三方依赖；MSVC Annex K 函数（`strncat_s`、`wcsncat_s`、`sscanf_s`）使用全局命名空间。

---

## 4. 构建、测试与打包流程

环境要求：Windows + Visual Studio C++ 构建工具（x86 / `vcvars32.bat`，已在 VS 18 Community / MSVC 14.51 验证）。

```powershell
# 编译全部 5 个目标至 build\
cmd /c build.bat

# 编译、运行 82 项自动化测试并生成 release\VCGhostRace-v0.6.0.zip
cmd /c package_release.bat
```

> 说明：`loopback_check.exe` 会在本机存在 `E:\GTAVCjpcopy` / `E:\GTAVCen` 时执行只读 `gta3.img` 与 `main.scm` 检查；其他机器上无此目录时会自动跳过。

### 单机联机与浮窗测试（`fake_peer.exe`）

原版 VC 禁止同机双开，请使用 `build\fake_peer.exe`（**不要**修改 VC 单开限制）：

```powershell
# 1. 启动 build\VCGhostRaceServer.exe（测试国际版需在 server.ini 中设 GameVersion=INTL）
# 2. 游戏内 F8 关闭 Loopback，连接 127.0.0.1:27888
# 3. 启动模拟对手：
build\fake_peer.exe --count 5 --race                      # 日版机器人自动准备并轮换任务名
build\fake_peer.exe --count 5 --race --finish-after 10    # 错峰完赛，测试暂停计时与绿色完成行
build\fake_peer.exe --count 19                            # 20 人满房压测（15 Hz）
build\fake_peer.exe --game intl --count 5 --race          # 国际版 1.0 机器人
```

---

## 5. 关键引擎坑位与已修复问题（切勿回退）

| 模块 | 坑位 / 问题 | 解决方案 |
| --- | --- | --- |
| RenderWare 内存流 | `RwStreamOpen(rwSTREAMMEMORY)` 需要 8 字节 `RwMemory {start, length}`，TXD/DFF 必须先定位外层块头（`0x16` / `0x10`） | `client/ghost_assets.cpp` |
| 矩阵标志位 | `QuatToMatrix` / `MulMatrix` 必须清除 `rwMATRIXINTERNALIDENTITY`，否则顶点不随矩阵变换 | `client/ghost_assets.cpp` |
| 半透明肢体接缝 | 重叠部位双重混合 | 开启 `DepthPrePass=1`（`COLORWRITEENABLE = 0` 深度预通道） |
| 100% 不透明度旋翼变黑 | `alpha >= 250` 时关闭 `ALPHABLENDENABLE` 会把透明旋翼面画成纯黑板 | 始终保持 `ALPHABLENDENABLE = 1`；`alpha >= 250` 时启用 `ALPHATESTENABLE = 1, ALPHAREF = 16` |
| `wheels.DFF` 偏移 | 通用车轮模型祖先节点含非零偏移（`+6.75`..`-6.75`） | 加载时清零祖先节点平移 |
| 车内速度采样 | 驾车时 `CPed::m_vecMoveSpeed` 为异常负 Z | `inVehicle` 时改读 `CVehicle::m_vecMoveSpeed`（`+0x70`） |
| 车内司机倒立 | 套用站立根旋转会导致司机翻转 | 在 `StateVehiclePacket` 中同步实时 22 骨骼 `HAnim` 动作 |
| 退出崩溃（`0x00663A88`） | `DLL_PROCESS_DETACH` 销毁 RW 对象时 RW 已释放 | Hook `CGame::ShutdownRenderWare`；同时在 `ExitProcess` 杀线程前先导出 `Race[...].txt` |
| `GO!` 后卡死在加载页 | 在 `CFont::DrawFonts` 内直接设 `m_bWantToRestart = 1` 会让 `win.cpp` 跳过 `SwitchMenuOnAndOff()`，残留 `m_bMenuActive = 1` 与 `UserPause = 1` | 两阶段触发：先设 `m_bShutDownFrontEndRequested = 1`，等 `m_bMenuActive == 0` 后再设 `m_bWantToRestart = 1` |
| `GO!` 偏移 / 暂停标题换行 | `CFont::PrintString` 使用真实分辨率像素（`RsGlobal.maximumWidth`/`maximumHeight`），而非 `640×448` | 按 `screenWidth`/`screenHeight` 等比缩放，单行浮窗设 `setWrapx(sw * 2.0f)` |
| 黄色任务标题误报 | `CMessages::BIGMessages[1]` 会误抓地名或重复提示 `"The Party"` | 改为只读监测 `CTheScripts::bAlreadyRunningAMissionScript`、`pActiveScripts`（`+0x7A`）与 `main.scm` 256 字节 FNV-1a 哈希 |
| 端口输入框限制 4 位 | `edtPort_` 过窄且缺少 `ES_AUTOHSCROLL` / `EM_LIMITTEXT(5)` | 加宽至 `58` px，加 `ES_AUTOHSCROLL` 与 `EM_LIMITTEXT(5)` |
| `WelcomePacket` 超过 18 人 | `512` B 单包最多容纳 `18` 个 `PeerSummary` | 服务端立刻用 `PeerEvent(Meta)` 补发溢出玩家并携带真实 `activeCount` |
| JP 与 INTL 地址偏移 | `.text`、`CFont`、RW、`.bss` 差值不统一 | 在 `client/addr_table.h` 中维护两套独立验证的完整表及 8 字节签名 |

---

## 6. 后续可继续完善的方向

- **INTL 1.0 实机双人/多人联机长测：** 验证菜单切新游戏、坦克炮塔、消防车水柱、100% 旋翼透明度、回放冻结、`d3d8.dll` 封装及退出日志导出。
- **本地幽灵回放 / VCTAS 联动：** 参考 [FUTURE_REPLAY_FORMAT.md](FUTURE_REPLAY_FORMAT.md)。
- **服务端扩展：** 可选房间密码、多房间/多端口、Linux POSIX 移植，以及在 `LobbyEventPacket` 中由服务端直接附带权威 `raceTimeMs`（当前在客户端根据已同步 `RaceState` 计算以保持包结构精简）。
- **可选 CI：** 在 GitHub Actions `windows-latest` 上用 MSVC x86 编译并跑 `loopback_check.exe`。
- **显示增强：** 为 `F5` / 右下角进度浮窗添加可选半透明黑底（`RwIm2DRenderPrimitive`）或玩家色点标记。
- **协议升级规范：** 修改网络结构体时务必递增 `shared/protocol.h` 中的 `kProtocolVersion`，同步更新 `docs/PROTOCOL.md`、`package_release.bat`、`README.md` 和 `README.zh-CN.md`，并通过 `package_release.bat` 与 `fake_peer.exe` 验证后再发布。
