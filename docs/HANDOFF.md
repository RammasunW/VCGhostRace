# VCGhostRace — Contributor & Maintainer Handoff Guide (v0.6.0)

[简体中文交接文档](HANDOFF.zh-CN.md)

This document captures everything a new developer or maintainer needs to build, test, modify, and safely evolve **VCGhostRace** without breaking speedrun fairness or regressing solved Vice City engine quirks.

---

## 1. Current State Snapshot

- **Version:** `v0.6.0` (`package_release.bat` outputs `release\VCGhostRace-v0.6.0.zip`)
- **Wire Protocol:** `kProtocolVersion = 5` (`#pragma pack(push, 1)`, UDP, max `512` B datagrams)
- **Supported Game Executables (auto-detected, no cross-play):**
  - **JP 2004:** `PE TimeDateStamp = 0x40758BC6`, `SizeOfImage = 0x00810000`, playing `gGameState = 13`
  - **INTL 1.0:** `PE TimeDateStamp = 0x504D6947`, `SizeOfImage = 0x00614000`, playing `gGameState = 9`
- **Core Capabilities Implemented:**
  - Private read-only `models\gta3.img` + `models\generic\wheels.{TXD,DFF}` + `data\carcols.dat` LRU loader (`32` peds / `24` weapons / `24` vehicles, max `1` load/frame).
  - Compact 22-bone `HAnim` pose sync for both on-foot and driving/bike-lean/drive-by animations, held weapons including `cellphone` (visual ID `37`, `MI_MOBILE = 258`).
  - Vehicle sync (`130–236`): colors, steering/wheel rotation, bike lean, heli rotors, boat props, Rhino turret (`windscreen_dummy`, `carGunLR`), Firetruck water cannon (`carGunLR`/`UD` + visual jet when `CWaterCannons::aCannons[3]` is firing), swinging doors, damaged/missing panels, visual-only headlights and flashing sirens.
  - Replay freeze (`FLAG_REPLAY` when `CReplay::Mode == 1`, and ghosts/nametags hidden locally during replay playback).
  - Separate `F7` Lobby & Scoreboard window: persistent scoreboard (keeps finished times, marks mid-race disconnects `DQ`, resumes reconnecting `DQ` as `IN PROGRESS`), Ready / 10 s synchronized countdown (allows `1` player for solo testing, cancels on unready/disconnect/late unready join), automatic clean New Game start from any menu page or in-game, `F9` finish/undo toggle, universal `MM:SS` / `H:MM:SS` timer that pauses automatically when all connected players finish, host immediate reset / unanimous non-host reset vote, bilingual lobby log with `[LocalTime] [RaceTime]` timestamps, and auto-export to `Race[YYYY-MM-DD-HH-MM].txt` on quit.
  - Read-only SCM mission launch tracking via `data\main.scm` 256-byte FNV-1a hashes (97/97 unique on both JP and INTL).
  - In-game progress overlay with two modes (`ProgressOverlayMode`): `0` = Hold `F5` (centered), `1` = Always shown (compact bottom-right corner with smaller font).
  - Bilingual (`EN` / `简体中文`) Win32 UI with auto-detection, customizable modifier hotkeys, `d3d8to9` compatibility, `SpeedrunSilentPatchVC.asi` (SSP) and `zz_VC-LocalUserFiles.asi` compatibility.
  - Self-hostable Windows UDP relay server with malformed-packet validation, nonce stripping, endpoint/slot/seq checks, adaptive tick rates (`30 / 20 / 15 Hz`), and `WelcomePacket` spillover `Meta` handling past `18` peers.

---

## 2. Repository Map

| Path | Role |
| --- | --- |
| `shared/protocol.h` | Wire protocol v5 structs, validators, smallest-three quaternion packing, `FormatRaceTimeMs`, `SanitizeNickname` / `SanitizeLobbyText` / `SanitizeMissionText` |
| `shared/config_util.h` | Win32 INI helpers, UTF-8/UTF-16 conversion, `GetModuleDirectoryW` / `JoinPathW` (absolute-path safety) |
| `shared/hotkey.h` | Modifier hotkey parser/formatter (`Ctrl+`, `Alt+`, `Shift+`), `F1`–`F3` replay reservation helper |
| `shared/skin_catalog.h` | Built-in selectable ped skins (excludes raw ID `0`, gaps `8`, `107`, `108`) |
| `shared/weapon_catalog.h` | Weapon ID → asset mapping including `cellphone` (`37`) |
| `shared/vehicle_catalog.h` | Vehicle ID (`130–236`) metadata, wheel model IDs, kind (car/bike/heli/boat), siren definitions |
| `shared/mission_catalog.h` | `kVcMissionNames[96]` + `LoadMainScmMissionHashes()` (`data\main.scm` 256 B FNV-1a prefix hashing) |
| `client/addr_table.h` | Complete `kAddrJP` and `kAddrINTL` tables, 5 hook sites, 15 per-version 8-byte function signatures, shared entity offsets, `DetectGameAddrs()` |
| `client/client_config.h` | `ClientConfig`, `NametagMode`, `ProgressOverlayMode`, INI load/save |
| `client/i18n.h` | Bilingual EN / `简体中文` string tables and system language auto-detect |
| `client/dllmain.cpp` | ASI entry point, hotkey thread, `ExportRaceLogOnce()` quit export, window & network lifecycle |
| `client/ghost_render.h/.cpp` | 5 call-site hooks, signature check, local player/vehicle/bone/cannon sampling, 2-phase New Game trigger, SCM mission watcher, countdown/timer/`F5`/corner overlay, nametags |
| `client/ghost_assets.h/.cpp` | Private LRU clump/TXD loader, `carcols.dat`, `wheels.{TXD,DFF}`, 22-bone `HAnim` posing, Rhino turret, Firetruck cannon visual jet, alpha/depth pre-pass renderer |
| `client/img_archive.h/.cpp` | Read-only `models\gta3.dir` + `models\gta3.img` archive reader |
| `client/interpolation.h/.cpp` | Snapshot ring buffer, linear pos/vel, quaternion slerp, wrapped wheel/rotor/turret interpolation, `FLAG_REPLAY` freeze, `>25 m` teleport snap |
| `client/net_client.h/.cpp` | WinSock2 UDP client thread, chunked `RaceState` reassembly, `LobbyEvent` ring (`512`) with local race timestamps, loopback self-ghost queue |
| `client/ui_window.h/.cpp` | `F8` Win32 settings & connection dialog |
| `client/lobby_window.h/.cpp` | `F7` Win32 lobby, scoreboard & log dialog + `ExportRaceLogTxt()` |
| `client/probe_main.cpp` | Phase 0 read-only diagnostic ASI (`VCGhostRaceProbe.asi`) |
| `server/main.cpp` | Authoritative Windows UDP relay server, `RaceManager` state machine, adaptive tick rate, reset voting |
| `tools/loopback_check.cpp` | Automated unit + localhost server + fuzz + 20-peer stress test suite (`82` assertions) |
| `tools/fake_peer.cpp` | Standalone multiplayer bot harness (`--count`, `--mode`, `--game`, `--race`, `--finish-after`, `--replay-cycle`, `--churn`) |
| `build.bat` | Builds all 5 targets into `build\` with MSVC x86 `/W4 /WX /O2 /MT` (clears stale `VSINSTALLDIR`/`VCINSTALLDIR`) |
| `package_release.bat` | Runs `build.bat` → `loopback_check.exe` → zips `release\VCGhostRace-v0.6.0.zip` |

---

## 3. Non-Negotiable Rules & Coding Conventions

1. **Zero speedrun interference:** Never call `CStreaming::RequestModel`, `LoadAllRequestedModels`, or `CGeneral::GetRandomNumber()`. Never insert entities into `CWorld`/`CPools`. Never play audio, create particle FX, write game corona/point-light pools, or add radar blips. Save and restore RenderWare states, `RwTexDictionarySetCurrent`, and `CFont::Details`.
2. **Absolute paths only:** `zz_VC-LocalUserFiles.asi` switches the process CWD to `<game>\userfiles`. Always resolve plugin files via `GetModuleFileNameW(selfModule)` and game files via `GetModuleFileNameW(nullptr)`.
3. **Never touch `F1`–`F3`:** Reserved for GTA Vice City replays. Every new hotkey must be user-configurable in INI and `F8` UI with `Ctrl+`/`Alt+`/`Shift+` support.
4. **No cross-play:** JP (`0x40758BC6`) and INTL 1.0 (`0x504D6947`) have different routes/strategies and stay strictly separated by `gameVersion` at handshake.
5. **Bilingual & text rules:** All UI controls and lobby message templates live in `client/i18n.h` (both EN and `简体中文`). Do **not** translate mission names. In-game 3D nametags are ASCII English only.
6. **Build standards:** Win32/x86 client (enforced by `static_assert(sizeof(void*) == 4)`), `/W4 /WX /O2 /MT`, zero third-party dependencies. Use global-namespace Annex K functions (`strncat_s`, `wcsncat_s`, `sscanf_s`) under MSVC.

---

## 4. Build, Test, and Release Workflow

Requirements: Windows + Visual Studio C++ Build Tools (x86 / `vcvars32.bat`, tested on VS 18 Community / MSVC 14.51).

```powershell
# Build all 5 targets into build\
cmd /c build.bat

# Build, run 82 automated unit/server/fuzz/20-peer checks, and create release\VCGhostRace-v0.6.0.zip
cmd /c package_release.bat
```

> Note: `loopback_check.exe` runs live read-only checks against `E:\GTAVCjpcopy` and `E:\GTAVCen` if present (gracefully skipped on machines without those paths).

### Local Multiplayer & Overlay Testing (`fake_peer.exe`)

Original Vice City prevents launching a second game instance on one PC; use `build\fake_peer.exe` instead (do **not** patch VC's single-instance check):

```powershell
# 1. Start build\VCGhostRaceServer.exe (set GameVersion=INTL in server.ini for INTL 1.0)
# 2. In-game: disable Loopback in F8 and connect to 127.0.0.1:27888
# 3. Spawn bots:
build\fake_peer.exe --count 5 --race                      # JP bots Ready up & cycle missions
build\fake_peer.exe --count 5 --race --finish-after 10    # staggered finishes to test timer pause
build\fake_peer.exe --count 19                            # full 20-player room stress test (15 Hz)
build\fake_peer.exe --game intl --count 5 --race          # INTL 1.0 bots
```

---

## 5. Key Engine Quirks & Solved Bugs (Do Not Regress!)

| Area | Pitfall / Bug | Fix in Code |
| --- | --- | --- |
| RenderWare streams | `RwStreamOpen(rwSTREAMMEMORY)` expects `{start, length}` 8-byte `RwMemory`, and TXD/DFF buffers must seek to outer chunk headers (`0x16` / `0x10`) first | `client/ghost_assets.cpp` |
| Matrix transforms | `QuatToMatrix` / `MulMatrix` must clear `rwMATRIXINTERNALIDENTITY` flag or RW skips transforming vertices | `client/ghost_assets.cpp` |
| Translucent ghost seams | Overlapping limbs blend twice unless depth pre-pass runs with `COLORWRITEENABLE = 0` | `DepthPrePass=1` in `client/ghost_assets.cpp` |
| 100% opacity heli rotor | Disabling `ALPHABLENDENABLE` at `alpha >= 250` turns transparent rotor quads into solid black planes | Keep `ALPHABLENDENABLE = 1` always; enable `ALPHATESTENABLE = 1, ALPHAREF = 16` when `alpha >= 250` |
| `wheels.DFF` offsets | Wheel frames inside `models\generic\wheels.DFF` carry nonzero parent offsets (`+6.75`..`-6.75`) | Zero ancestor frame translations during load |
| Vehicle velocity | `CPed::m_vecMoveSpeed` holds garbage negative Z while driving | Sample `CVehicle::m_vecMoveSpeed` (`+0x70`) when `inVehicle` |
| Driver pose in vehicles | Applying standing root rotation flips drivers upside down | Stream live 22-bone `HAnim` rotations inside `StateVehiclePacket` |
| Quit crash (`0x00663A88`) | Destroying private RW clumps in `DLL_PROCESS_DETACH` happens after RW teardown | Hook `CGame::ShutdownRenderWare`; also export `Race[...].txt` there before `ExitProcess` kills network threads |
| Stuck on loading screen after `GO!` | Setting `m_bWantToRestart = 1` inside `CFont::DrawFonts` exits `win.cpp`'s loop before `SwitchMenuOnAndOff()` closes the menu, leaving `m_bMenuActive = 1` & `UserPause = 1` | 2-phase trigger in `ProcessRaceAndLocalEvents`: set `m_bShutDownFrontEndRequested = 1` first, wait until `m_bMenuActive == 0`, then set `m_bWantToRestart = 1` |
| Off-center `GO!` / wrapping header | `CFont::PrintString` uses raw `RsGlobal.maximumWidth`/`maximumHeight` pixels, not `640×448` | Scale all font coords/sizes via `addr_->screenWidth` / `screenHeight` and use `setWrapx(sw * 2.0f)` for single-line overlay rows |
| Mission title false positives | `CMessages::BIGMessages[1]` catches district names or repeats `"The Party"` mid-mission | Read-only watch on `CTheScripts::bAlreadyRunningAMissionScript` + `pActiveScripts` (`+0x7A`) + 256 B FNV-1a hash matched against `data\main.scm` |
| Port input capped at 4 digits | Narrow `edtPort_` without `ES_AUTOHSCROLL` / `EM_LIMITTEXT(5)` | `58` px wide + `ES_AUTOHSCROLL` + `EM_LIMITTEXT(5)` |
| `WelcomePacket` >18 peers | `512` B datagram holds at most `18` `PeerSummary` entries | Server immediately sends spillover peers via direct `PeerEvent(Meta)` with true `activeCount` |
| JP vs INTL addresses | Deltas are non-uniform across `.text`, `CFont`, RW, and `.bss` | Keep separate verified `kAddrJP` and `kAddrINTL` tables with per-version 8-byte signatures in `client/addr_table.h` |

---

## 6. Suggested Next Steps for Future Contributors

- **Full live INTL 1.0 multiplayer soak test** (two real INTL clients across menus, Rhino turret, Firetruck water cannon, heli rotor at 100% alpha, replay freeze, `d3d8.dll` wrapper, quit log export).
- **Local ghost replay / VCTAS integration:** See [FUTURE_REPLAY_FORMAT.md](FUTURE_REPLAY_FORMAT.md).
- **Optional server enhancements:** Optional room password, multiple rooms/ports, Linux POSIX socket port of `VCGhostRaceServer`, and server-stamped `raceTimeMs` inside `LobbyEventPacket` (currently computed client-side from synced `RaceState` to preserve wire compactness).
- **Optional GitHub Actions CI:** Build with `windows-latest` + MSVC x86 and run `loopback_check.exe` (skipping missing local `gta-vc` dirs).
- **Visual polish:** Optional translucent background quad behind the `F5`/bottom-right progress overlay (using `RwIm2DRenderPrimitive`), or per-player skin/color dot indicator.
- **Version bumping discipline:** Always bump `kProtocolVersion` in `shared/protocol.h` whenever wire structs change, update `docs/PROTOCOL.md`, `package_release.bat`, `README.md`, and `README.zh-CN.md`, and run `package_release.bat` + `fake_peer.exe` before releasing.
