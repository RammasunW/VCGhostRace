# VCGhostRace — Architecture

## Overview

VCGhostRace consists of two standalone Win32/x64 C++ executables built with MSVC and static CRT (`/MT`), sharing `shared/protocol.h` with zero third-party dependencies:

1. **`VCGhostRace.asi` (Win32/x86 client plugin)** — Loaded into `gta-vc.exe` alongside `SpeedrunSilentPatchVC.asi` (SSP) and optionally `zz_VC-LocalUserFiles.asi` and/or `d3d8to9`.
2. **`VCGhostRaceServer.exe` (Windows UDP relay server)** — Self-hostable single-room relay supporting up to a configurable `MaxPlayers` (default `20`).

## Speedrun Non-Interference Contract

1. **Zero `CStreaming` mutation:** Never call `CStreaming::RequestModel`, `LoadAllRequestedModels`, or permanently alter `CTxdStore`. Private `.dff`/`.txd` loads save and restore `RwTexDictionarySetCurrent`.
2. **Zero `CWorld` / `CPools` mutation:** Never allocate or insert ghost peds, vehicles, or objects into engine pools.
3. **Zero RNG consumption:** Never call `CGeneral::GetRandomNumber()`.
4. **Zero gameplay side effects:** No collision, damage, bullets, audio, muzzle flash, fire/explosion FX, radar blips, or script flag changes. Headlights and sirens are visual-only ghost-pass glows.
5. **Read-only main-thread sampling:** Local player, vehicle, weapon, and bone state are read strictly on the main game thread.
6. **Clean state restoration:** Save and restore RenderWare states, geometry flags, material alpha/colors, and `CFont` state around every ghost and nametag pass.
7. **Working-directory independence:** Because `zz_VC-LocalUserFiles.asi` switches the process CWD to `<game>\userfiles`, always resolve config/logs via `GetModuleFileNameW(selfModule)` and game archives (`models\gta3.dir`, `models\gta3.img`, `data\default.ide`) via `GetModuleFileNameW(nullptr)`.

## Render Pipeline Integration

Both hooks are clean 5-byte relative `E8` call-site detours inside JP `Idle()` and `Render2dStuff()` (no D3D8 COM vtable hooks, keeping SSP and `d3d8to9` safe):

- **3D Ghost Pass:** Hook `0x004A596F` (`call 0x004A5E30`, `RenderEffects()`). After `RenderEffects()` returns, opaque world geometry, fading entities, water, particles, and weapon effects have been rendered with a complete Z-buffer while the camera is still active. Ghosts render here using RenderWare APIs (`RwIm3D*` / `RpClumpRender` / `RwRenderStateSet`) at ~45% alpha default with normal Z-test (blocked by walls, visible through open doors/windows).
- **2D Nametag Pass:** Hook `0x004A5E18` (`call 0x00550880`, `CFont::DrawFonts()` inside `Render2dStuff()`). Project nametags via `CSprite::CalcScreenCoors`, apply the selected wall-visibility mode (using read-only building-only `CWorld::GetIsLineOfSightClear`), print ASCII English names via `CFont::PrintString`, restore `CFont::Details`, and call original `CFont::DrawFonts()`.

## Threading Model

- **Main game thread:** Samples local state and updates an immutable snapshot slot (while `CReplay::Mode == 1`, freezes the outgoing snapshot at the last pre-replay pose with `vel = 0` and `FLAG_REPLAY` so opponents stay parked in place on everyone else's screen); reads interpolated peer states from the double-buffered store and renders ghosts/nametags. Never performs socket I/O or blocking waits.
- **Networking thread (WinSock2 UDP):** Sends outgoing snapshots at the server-recommended adaptive rate (30 / 20 / 15 Hz, or 2 Hz heartbeat when paused/in menu/cutscene), receives incoming datagrams, validates bounds/nonce/seq, and writes into the peer ring buffers.

## Two-Stage Asset Strategy

- **Phase 1:** Translucent 3D placeholder silhouette + ASCII nametag.
- **Phase 2 & 3:** Private `models\gta3.dir` + `models\gta3.img` loader with a bounded LRU cache (e.g., max 32 clumps + 32 TXDs) respecting non-LAA 2 GB virtual address limits. Missing/failed models fall back cleanly to the placeholder.

## Ped Skins & Bone Pose

- Each player selects a built-in skin from `shared/skin_catalog.h` (excluding raw ID `0`, missing gaps `8`, `107`, `108`, and broken/cutscene-head-only assets).
- Opponents always display their chosen race skin on other players' screens.
- Compact quantized local bone rotations (`4 B` smallest-three quaternion per bone, ≤24 bones) plus root/pelvis offset apply cleanly across different skin proportions without limb stretching or `CAnimManager` dependencies.
