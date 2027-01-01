# VCGhostRace

Display opponents in singleplayer **Grand Theft Auto: Vice City** speedrun races as half-transparent, display-only ghosts with ASCII English nametags.

> **Status:** v0.6.0 (JP 2004 & INTL 1.0 auto-detect, Protocol v5). Private `gta3.img` ped/weapon/vehicle/wheel rendering, live 22-bone on-foot & driving animations, Rhino turret & Firetruck water cannon sync, car colors, doors/damage, headlights, flashing sirens, cellphone prop, replay freeze, `F7` lobby/scoreboard with Ready/10s countdown/auto-New-Game/`F9` finish/timer pause when everyone finishes/unanimous reset vote, SCM mission-start tracking, hold-`F5` in-game progress overlay, automatic `Race[YYYY-MM-DD-HH-MM].txt` export on quit, bilingual UI, and hardened UDP relay server.

[简体中文说明](README.zh-CN.md)

## Features

- **Zero speedrun interference:** Never calls `CStreaming::RequestModel`, never allocates entities in `CWorld`/`CPools`, never calls `CGeneral::GetRandomNumber()`, zero collision, zero audio, zero particle FX, zero radar blips, and zero game corona/point-light writes. Verified live (`CStreamingChk UNCHANGED`).
- **Private read-only assets:** Streams peds, weapons (incl. `cellphone`), vehicles (`130–236`), `models\generic\wheels.{TXD,DFF}`, and `data\carcols.dat` through a bounded LRU cache (`32` peds / `24` weapons / `24` vehicles, max `1` load per frame).
- **Live pose & vehicle sync:** Quantized 22-bone `HAnim` local rotations (both on-foot and driving/bike-leaning/drive-by), vehicle colors, steering/wheel spin, bike lean, heli rotors, boat props, Rhino turret & Firetruck water cannon, swinging doors, damaged/missing panels, plus visual-only headlights and flashing sirens.
- **Race lobby, scoreboard & progress overlay (`F7` / `F9` / `F5`):** Persistent scoreboard (`Name` / `Time`, showing each racer's current SCM mission instead of generic `IN PROGRESS`, keeping `FINISHED` times, and marking mid-race disconnects as `DQ`), bilingual lobby event feed with `[LocalTime] [RaceTime]` timestamps during a race, universal `MM:SS` / `H:MM:SS` timer that pauses automatically once all connected racers finish, two in-game progress overlay modes (`ProgressOverlayMode=0` hold `F5` centered, `1` always shown compact bottom-right corner), 10 s synchronized Ready countdown (auto-starts New Game from menu or in-game, allows 1 player for solo testing), host reset / unanimous non-host reset vote, and automatic UTF-8 `Race[YYYY-MM-DD-HH-MM].txt` export on quit.
- **Replay freeze:** Playing a replay (`F1`–`F3`) keeps your ghost parked at its last pre-replay spot instead of teleporting to the replay camera.
- **Bilingual UI:** Native Win32 settings/connect panel (`EN` / `简体中文`, `Language=auto` detects Windows UI language).
- **Compatibility:** Compatible with `SpeedrunSilentPatchVC.asi` (SSP), `zz_VC-LocalUserFiles.asi` (uses absolute paths only), and `d3d8to9` wrappers (standard D3D8 states through `RwD3D8SetRenderState`).

## Installation (Client — JP 2004 or INTL 1.0)

1. Copy `VCGhostRace.asi` and `VCGhostRace.ini` into your GTA Vice City folder (auto-detects JP 2004 `0x40758BC6` and INTL 1.0 `0x504D6947`; no cross-play between versions).
2. Launch the game and press **`F8`** to open the settings/connect panel.
3. Set your ASCII nickname (max 23 chars), choose a built-in skin (`1–7`, `9–106`, `200–233`), enter the host IP and UDP port (default `27888`), and click **Connect**.

## Self-Hosting the Relay Server (Windows)

1. Put `VCGhostRaceServer.exe` and `server.ini` in a folder on the host PC.
2. Edit `server.ini` if needed (`Port`, `MaxPlayers`, `GameVersion=JP`, `TickRateLow/Mid/High`, `TimeoutMs`, `LogLevel`).
3. Run `VCGhostRaceServer.exe`.
4. **Windows Firewall (run once as Administrator on the host):**
   ```powershell
   New-NetFirewallRule -DisplayName "VCGhostRace UDP 27888" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 27888
   ```
5. **Router port forwarding (for internet races):** Forward external **UDP `27888`** to the host PC's LAN IP (`UDP` only; TCP is not used). Share your public IP (or use Tailscale/ZeroTier/Radmin VPN if behind CGNAT).

> Every player and the server must run the same `protocolVersion` (`5`) and `gameVersion` (`JP` or `INTL`). Mismatched clients are rejected at handshake.

## Default Hotkeys (`VCGhostRace.ini`)

`F1`, `F2`, and `F3` are reserved for GTA Vice City replays. All hotkeys support `Ctrl+`, `Alt+`, and `Shift+` modifiers:

| Action | Default | INI Key |
| --- | --- | --- |
| Open / close settings panel | `F8` | `TogglePanel` |
| Open / close lobby & scoreboard | `F7` | `ToggleLobby` |
| Finish / undo finish run | `F9` | `ToggleFinish` |
| Show progress overlay (hold) | `F5` | `HoldProgress` |
| Toggle ghosts on/off | `Ctrl+Shift+G` | `ToggleGhosts` |
| Cycle nametag mode | `Ctrl+Shift+N` | `CycleNametags` |

Nametag modes: `0` = Hidden behind walls, `1` = Shown behind walls within 100 units (default), `2` = Always visible.

Progress overlay modes (`[Display] ProgressOverlayMode` in `VCGhostRace.ini`, or dropdown in `F8`): `0` = Hold `HoldProgress` hotkey (default `F5`, centered), `1` = Always shown compact bottom-right corner (smaller font; holding `F5` temporarily expands the centered view).

## Local Solo & Multi-Ghost Testing

- **Loopback self-ghost:** Enable **Loopback** in the `F8` panel (or `Loopback=1` under `[Debug]` in `VCGhostRace.ini`) to see your own delayed ghost.
- **Fake-peer bot harness (dev build):** Run `VCGhostRaceServer.exe`, connect your game to `127.0.0.1:27888` (with Loopback off), then run:
  ```powershell
  build\fake_peer.exe --count 5                       # orbits police/bike/ped/heli/car bots around you
  build\fake_peer.exe --count 5 --race                # bots Ready up & cycle real VC missions
  build\fake_peer.exe --count 5 --race --finish-after 10  # staggered finishes (tests timer pause)
  build\fake_peer.exe --game intl --count 5 --race    # INTL 1.0 bots
  build\fake_peer.exe --count 19                      # stress-test a full 20-player room (15 Hz)
  ```

## Building & Packaging

Requires Visual Studio C++ Build Tools (x86):

- `build.bat` builds all 5 targets into `build\` (`VCGhostRaceProbe.asi`, `VCGhostRaceServer.exe`, `VCGhostRace.asi`, `loopback_check.exe`, `fake_peer.exe`) with `/W4 /WX /O2 /MT`.
- `package_release.bat` builds, runs `loopback_check.exe`, and creates `release\VCGhostRace-v0.6.0.zip`.

## Troubleshooting

- **Plugin doesn't load:** Check `VCGhostRace.log` next to `VCGhostRace.asi`. Supports JP 2004 (`0x40758BC6`) and INTL 1.0 (`0x504D6947`).
- **Friends time out / can't connect:** Confirm **UDP** (not TCP) `27888` is allowed in Windows Firewall and forwarded on the router, and that host/clients aren't blocked by CGNAT.
- **Ghosts look solid instead of translucent:** Ensure `DepthPrePass=1` in `VCGhostRace.ini` and `OpacityPercent` is below `100` (default `45`).
- **Nametags missing:** Check `NametagMode` (`Ctrl+Shift+N`) and make sure `GhostsEnabled=1`.

## Documentation

- [Contributor & Maintainer Handoff Guide (EN)](docs/HANDOFF.md)
- [开发者与维护者交接文档 (简体中文)](docs/HANDOFF.zh-CN.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Protocol Specification (v5)](docs/PROTOCOL.md)
- [Verified JP Addresses & Compatibility](docs/JP_ADDRESSES.md)
- [Future Replay Format (VCTAS note)](docs/FUTURE_REPLAY_FORMAT.md)
