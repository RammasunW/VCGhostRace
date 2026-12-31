# VCGhostRace — Wire Protocol (v5)

- **Transport:** UDP, single port per server instance (default `27888`), one room per server, no password.
- **Endianness:** Little-endian, `#pragma pack(push, 1)`.
- **Max datagram size:** `512` bytes. Oversized packets are dropped immediately.
- **Magic:** `0x52474356` (`"VCGR"`).
- **Version lock:** `protocolVersion` (`uint16_t = 5`) + `gameVersion` (`1 = JP 2004`, `2 = INTL 1.0`). Mismatched clients receive `REJECT` and cannot join.
- **Nickname:** Up to `23` ASCII characters in `[A-Za-z0-9 _.-]`, stored in `char nickname[24]` (null-terminated).

## Adaptive Send Rate

The server broadcasts `recommendedTickHz` based on active room size `N`:

| Active Players (`N`) | Default Rate |
| --- | --- |
| `1–8` | `30 Hz` |
| `9–15` | `20 Hz` |
| `16+` | `15 Hz` |
| Menu / Paused / Cutscene | `2 Hz` heartbeat (`FLAG_HIDDEN`) |

## Packet Types

1. **`HELLO` (C→S):** `header`, `gameVersion`, `skinId`, `sessionNonce`, `nickname[24]`.
2. **`WELCOME` (S→C):** `header`, `slotId`, `maxPlayers`, `recommendedTickHz`, `peerCount`, `sessionNonce`, `PeerSummary peers[peerCount]` (up to `18` summaries inside 512 B). Any additional peers beyond 18 are sent immediately via direct `PEER_EVENT (META)` packets carrying the true `activeCount`.
3. **`REJECT` (S→C):** `header`, `reason` (`1 = VERSION_MISMATCH`, `2 = GAME_VERSION_MISMATCH`, `3 = ROOM_FULL`, `4 = BAD_PACKET`), `expectedGameVersion`, `expectedProtocolVersion`.
4. **`GOODBYE` (C→S):** `header`, `slotId`, `sessionNonce`.
5. **`PEER_EVENT` (S→C):** `header`, `kind` (`1 = JOIN`, `2 = LEAVE`, `3 = META`), `slotId`, `recommendedTickHz`, `activeCount`, `skinId`, `nickname[24]`.
6. **`STATE_PED` (C→S→Peers, variable-length ~149 B with 22 bones):**
   - `slotId`, `currArea`, `weaponType` (`0–36` plus `37 = cellphone` for `MI_MOBILE`), `boneCount` (`0–24`, canonical 22-bone `HAnim` list), `stateFlags` (`IN_MENU`, `PAUSED`, `CUTSCENE`, `REPLAY`, `DEAD`, `CROUCHING`, `AIRBORNE`), `skinId`, `sessionNonce` (zeroed before relay), `seq`, `clientTimeMs`.
   - `pos[3]`, `vel[3]`, `rootQuat` (`uint32_t`, smallest-three quantized).
   - `pelvisOffset[3]` (`int16_t`, millimeters), `boneQuat[boneCount]` (`uint32_t` each).
7. **`STATE_VEHICLE` (C→S→Peers, variable-length ~167 B with 22 driver bones):**
   - `slotId`, `currArea`, `weaponType` (drive-by / phone), `color1`, `color2`, `stateFlags` (incl. `HAS_DRIVER_POSE`), `skinId`, `sessionNonce` (zeroed before relay), `seq`, `clientTimeMs`.
   - `modelId` (`130–236`), `lightSirenFlags` (headlights on, broken FL/FR/RL/RR bits, siren active).
   - `pos[3]`, `vel[3]` (from `CVehicle::m_vecMoveSpeed`, **not** `CPed`), `quat` (`uint32_t`).
   - `steerAngle`, `bikeLean`, `rotorAngle`, `wheelRot[4]`, `doorAngles[6]`, `reserved` (`missingMask`: bits `0–5` missing doors, `6–7` missing front/rear bumper), `panelDamageFlags` (bits `0–6` damaged panels, `8–13` damaged doors), `driverTorsoQuat`.
   - `carGunLR` / `carGunUD` (`int16_t`, `rad * 1000`, Rhino turret & Firetruck water cannon), `extraFlags` (`bit 0 = kVehExtraCannonFiring`).
   - `boneCount` (`0–24`), `pelvisOffset[3]` (`int16_t`, mm), `boneQuat[boneCount]` (`uint32_t` each — live driving/leaning/drive-by animation).
8. **`HEARTBEAT` (C↔S):** Keeps slot alive (default timeout `8000` ms) and carries `recommendedTickHz`, `activeCount`, and RTT echo timestamp.
9. **`RACE_COMMAND` (C→S):** `SetReady` (`0/1`), `RequestReset` (`0/1`; host resets immediately, non-host unanimous vote), `ToggleFinish` (`F9`, toggles `IN PROGRESS` ↔ `FINISHED` with universal server time).
10. **`RACE_STATE` (S→C, chunked up to `7` rows/datagram):** Authoritative phase (`Idle` / `Countdown` / `Running`), `hostSlotId`, `flags` (`bit 0 = resetVoteActive`, `bit 1 = timerPaused` when all connected players have finished), `raceId`, `countdownRemainMs`, `elapsedMs` (frozen at final finisher's time while paused), `startSeq` (clients trigger New Game once when incremented), and persistent scoreboard rows (`NotReady`, `Ready`, `InProgress`, `Finished`, `DQ`) including `currentMission[32]`.
11. **`LOBBY_EVENT` (C→S→All):** Server-generated (`PlayerJoin`, `PlayerLeave`, `RaceFinish`, `RaceUndoFinish`, `RaceDQ`, `CountdownStart`, `CountdownCancel`, `RaceStart`, `RaceReset`, `ResetVote`) and client-originated (`MissionStart` with untranslated title, `Wasted`, `Busted`).

## Replay Freeze & Validation

- **Replay playback (`FLAG_REPLAY`):** When `CReplay::Mode == 1`, the sender keeps retransmitting its last pre-replay `STATE_PED` or `STATE_VEHICLE` snapshot with `vel = {0, 0, 0}` and `FLAG_REPLAY` set. Receivers keep that ghost frozen in place with zero extrapolation (even for peers who join mid-replay). Pre-replay cache resets on menu return to non-playing game state (New Game / Load Game).
- **Server validation:** Drops oversized/malformed/out-of-order datagrams, checks `slotId < maxPlayers`, endpoint `IP:port`, and `sessionNonce`, validates finite bounded positions/velocities, `modelId`, `weaponType`, and exact variable-length `boneCount` packet size, and zeros `sessionNonce` before relaying.
- **Client validation:** Drops out-of-order/duplicate `seq`, sanitizes nicknames and skins, rejects non-finite values, renormalizes quaternions, and snaps on teleports `> 25 m`.
