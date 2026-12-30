# VCGhostRace

Display opponents in singleplayer **Grand Theft Auto: Vice City** speedrun races as half-transparent, display-only ghosts with ASCII English nametags.

> **Status:** Phase 0 (address verification & read-only JP smoke probe). Networking, ghost models, and UI start in Phase 1+.

[简体中文说明](README.zh-CN.md)

## Design Summary

- **Primary target:** GTA Vice City JP (`0x40758BC6`); INTL 1.0 (`0x504D6947`) planned in Phase 5 (no cross-play; mismatched versions rejected at handshake).
- **Zero speedrun interference:** No `CStreaming::RequestModel`, no `CWorld`/`CPools` entity allocation, no `CGeneral::GetRandomNumber()` calls, no collision/audio/FX/blips.
- **Asset loading (Phase 2/3):** Placeholder-first in Phase 1, then a private `gta3.dir`/`gta3.img` LRU loader leaving `CStreaming` and `CCarCtrl::CarFreqArrays` untouched.
- **Pose sync:** Compact quantized bone rotations (4 B/bone) rather than `CAnimBlend` IDs.
- **Vehicle visuals:** Colors, wheel steer/spin, bike lean, rotors, doors/damage, plus visual-only headlights and flashing sirens.
- **Bilingual UI:** English and Simplified Chinese (`Auto` detects Windows UI language).
- **Server:** Self-hostable Windows console relay in C++ (`server.ini`, default UDP `27888`, 1 room/port, adaptive 30/20/15 Hz tick rate, default max 20 players).
- **Compatibility:** `SpeedrunSilentPatchVC.asi` (SSP), `zz_VC-LocalUserFiles.asi`, and `d3d8to9` wrappers (pure RenderWare / `CFont` draws).
- **Default hotkeys (user-configurable with modifiers):** `F8` (panel), `Ctrl+Shift+G` (toggle ghosts), `Ctrl+Shift+N` (cycle nametag visibility). `F1`–`F3` stay reserved for replays.

## Building Phase 0 Probe

Run `build.bat` (requires Visual Studio C++ Build Tools x86). Output: `build\VCGhostRaceProbe.asi`.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Protocol Specification](docs/PROTOCOL.md)
- [Verified JP Addresses & Compatibility](docs/JP_ADDRESSES.md)
- [Future Replay Format (VCTAS note)](docs/FUTURE_REPLAY_FORMAT.md)
