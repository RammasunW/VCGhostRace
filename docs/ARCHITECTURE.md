# VCGhostRace — Architecture

## Overview

VCGhostRace consists of two standalone Win32/x86 C++ binaries built with MSVC and static CRT (`/MT`), sharing `shared/protocol.h` (Protocol v5) with zero third-party dependencies:

1. **`VCGhostRace.asi` (Win32/x86 client plugin)** — Loaded into `gta-vc.exe` (auto-detects **JP 2004** `0x40758BC6` and **INTL 1.0** `0x504D6947`) alongside `SpeedrunSilentPatchVC.asi` (SSP) and optionally `zz_VC-LocalUserFiles.asi` and/or `d3d8to9`.
2. **`VCGhostRaceServer.exe` (Windows UDP relay server)** — Self-hostable single-room relay supporting up to a configurable `MaxPlayers` (default `20`) plus authoritative `RaceManager` state machine (Ready/10 s countdown, scoreboard persistence, `DQ`/reconnect, timer pause when all connected players finish, unanimous reset vote, and lobby event relay).

## Speedrun Non-Interference Contract

1. **Zero `CStreaming` mutation:** Never call `CStreaming::RequestModel`, `LoadAllRequestedModels`, or permanently alter `CTxdStore`. Private `.dff`/`.txd` loads save and restore `RwTexDictionarySetCurrent`.
2. **Zero `CWorld` / `CPools` mutation:** Never allocate or insert ghost peds, vehicles, or objects into engine pools.
3. **Zero RNG consumption:** Never call `CGeneral::GetRandomNumber()`.
4. **Zero gameplay side effects:** No collision, damage, bullets, audio, muzzle flash, fire/explosion FX, radar blips, or script flag changes. Headlights and sirens are visual-only ghost-pass glows.
5. **Read-only main-thread sampling:** Local player, vehicle, weapon, and bone state are read strictly on the main game thread.
6. **Clean state restoration:** Save and restore RenderWare states, geometry flags, material alpha/colors, and `CFont` state around every ghost and nametag pass.
7. **Working-directory independence:** Because `zz_VC-LocalUserFiles.asi` switches the process CWD to `<game>\userfiles`, always resolve config/logs via `GetModuleFileNameW(selfModule)` and game archives (`models\gta3.dir`, `models\gta3.img`, `data\default.ide`) via `GetModuleFileNameW(nullptr)`.

## Render Pipeline Integration

All hooks are clean 5-byte relative `E8` call-site detours (no D3D8 COM vtable hooks, keeping SSP and `d3d8to9` safe). Exact per-version addresses and 8-byte prologue signatures live in `client/addr_table.h`:

- **3D Ghost Pass:** Hook `RenderEffects()` call site (JP `0x004A596F`, INTL `0x004A604F`). After `RenderEffects()` returns, opaque world geometry, fading entities, water, particles, and weapon effects have rendered with a complete Z-buffer while the camera is active. Ghosts render via RenderWare APIs (`RwIm3D*` / `RpClumpRender` / `RwRenderStateSet`) with optional `COLORWRITEENABLE=0` depth pre-pass.
- **2D Nametag, Timer & Progress Overlay Pass:** Hook `CFont::DrawFonts()` inside `Render2dStuff()` (JP `0x004A5E18`, INTL `0x004A64F8`). Draws resolution-scaled HUD timer, progress overlay (`HoldProgress=F5` or compact always-on bottom-right corner), and 3D-projected ASCII nametags (with optional read-only `CWorld::GetIsLineOfSightClear`).
- **Menu & Pause Overlay Hooks:** Hook `CFont::DrawFonts()` inside `FrontendIdle()` (JP `0x004A5662`, INTL `0x004A5D42`) and pause-menu `Idle()` (JP `0x004A5A5D`, INTL `0x004A613D`) so the `10..1` countdown, `F5` overlay, and 2-phase clean New Game trigger work from any menu page.
- **Clean RW Teardown Hook:** Hook `CGame::ShutdownRenderWare()` (JP `0x004A54AE`, INTL `0x004A5B8E`) to export `Race[YYYY-MM-DD-HH-MM].txt` and destroy private RW clumps/TXDs before RenderWare shuts down.

## Threading Model

- **Main game thread:** Samples local state and updates an immutable snapshot slot (while `CReplay::Mode == 1`, freezes the outgoing snapshot at the last pre-replay pose with `vel = 0` and `FLAG_REPLAY` so opponents stay parked in place on everyone else's screen); reads interpolated peer states from the double-buffered store and renders ghosts/nametags. Never performs socket I/O or blocking waits.
- **Networking thread (WinSock2 UDP):** Sends outgoing snapshots at the server-recommended adaptive rate (30 / 20 / 15 Hz, or 2 Hz heartbeat when paused/in menu/cutscene), receives incoming datagrams, validates bounds/nonce/seq, and writes into the peer ring buffers.

- **UI Threads:** `client/ui_window.cpp` (`F8` settings/connect) and `client/lobby_window.cpp` (`F7` lobby/scoreboard/log) each run on a dedicated Win32 message-loop thread communicating strictly via thread-safe callbacks and SRW-locked snapshots.
- **Read-only SCM Mission Watcher:** Inspects `CTheScripts::bAlreadyRunningAMissionScript`, `pActiveScripts` (`m_bIsMissionScript` at `+0x7A`), and hashes the first 256 bytes of `&ScriptSpace[0x370E8]` against `data\main.scm` hashes loaded once at startup (`shared/mission_catalog.h`).

For contributor notes, solved engine quirks, and next steps, see [HANDOFF.md](HANDOFF.md) / [HANDOFF.zh-CN.md](HANDOFF.zh-CN.md).
