# VCGhostRace — Wire Protocol (v1 Draft)

- **Transport:** UDP, single port per server instance (default `27888`), one room per server, no password in v1.
- **Endianness:** Little-endian, `#pragma pack(push, 1)`.
- **Max datagram size:** `512` bytes. Oversized packets are dropped immediately.
- **Magic:** `0x52474356` (`"VCGR"`).
- **Version lock:** `protocolVersion` (`uint16_t = 1`) + `gameVersion` (`1 = JP 2004`, `2 = INTL 1.0`). Mismatched clients receive `REJECT` and cannot join.
- **Nickname:** Up to `23` ASCII characters in `[A-Za-z0-9 _.-]`, stored in `char nickname[24]` (null-terminated).

## Adaptive Send Rate

The server broadcasts `recommendedTickHz` based on active room size `N`:

| Active Players (`N`) | Default Rate |
| --- | --- |
| `1–8` | `30 Hz` |
| `9–15` | `20 Hz` |
| `16–20+` | `15 Hz` |
| Menu / Paused / Cutscene | `2 Hz` heartbeat (`FLAG_HIDDEN`) |

## Packet Types

1. **`HELLO` (C→S):** `header`, `gameVersion`, `sessionNonce`, `skinId`, `nickname[24]`.
2. **`WELCOME` (S→C):** `header`, `slotId`, `maxPlayers`, `recommendedTickHz`, `peerCount`, `PeerSummary peers[]`.
3. **`REJECT` (S→C):** `header`, `reason` (`1 = VERSION_MISMATCH`, `2 = GAME_VERSION_MISMATCH`, `3 = ROOM_FULL`, `4 = BAD_PACKET`).
4. **`GOODBYE` (C→S):** `header`, `slotId`, `sessionNonce`.
5. **`PEER_EVENT` (S→C):** `header`, `eventKind` (`JOIN` / `LEAVE` / `META`), `slotId`, `skinId`, `recommendedTickHz`, `nickname[24]`.
6. **`STATE_PED` (C→S→Peers, ~120–145 B payload):**
   - `slotId`, `seq`, `clientTimeMs`, `flags` (`IN_MENU`, `PAUSED`, `CUTSCENE`, `REPLAY`, `DEAD`, `CROUCHING`, `AIRBORNE`), `currArea`, `skinId`, `weaponType`.
   - `pos[3]`, `vel[3]`, `rootQuat` (`uint32_t`, smallest-three quantized).
   - `pelvisOffset[3]` (`int16_t` quantized), `boneCount` (`≤24`), `boneQuat[boneCount]` (`uint32_t` each).
7. **`STATE_VEHICLE` (C→S→Peers, ~72–98 B payload):**
   - `slotId`, `seq`, `clientTimeMs`, `flags` (incl. `HAS_DRIVER_POSE`), `currArea`, `skinId`, `weaponType`.
   - `modelId` (`130–239`), `pos[3]`, `quat` (`uint32_t`), `vel[3]`, `color1`, `color2`, `steerAngle`, `wheelRot[4]`, `bikeLean`, `rotorAngle`, `doorAngles[6]`, `panelDamageFlags`, `lightSirenFlags` (headlights on/off, damaged light bits, siren active).
   - Optional compact driver torso/head/aim orientation.
8. **`HEARTBEAT` (C↔S):** Keeps slot alive (default timeout `8000` ms) and carries `recommendedTickHz` + RTT echo timestamp.

- **Replay playback behavior (`FLAG_REPLAY`):** When `CReplay::Mode == 1`, the sender keeps retransmitting its last pre-replay `STATE_PED` or `STATE_VEHICLE` snapshot with `vel = {0, 0, 0}` and `FLAG_REPLAY` set. Receivers hold that ghost frozen in place (no teleport to replay camera, no hiding, no extrapolation) until playback ends — including for peers who join mid-replay.
- **Vehicle velocity:** When driving, senders populate `vel` from `CVehicle::m_vecMoveSpeed`, not `CPed::m_vecMoveSpeed`.

## Validation Rules

- Server checks `slotId < maxPlayers`, sender `IP:port`, and `sessionNonce` before relaying state packets.
- Client drops out-of-order/duplicate packets via monotonic `seq`.
- Client rejects non-finite floats (`NaN`/`Inf`), clamps world bounds (`|x|,|y| < 10000`, `|z| < 2000`), validates `modelId`/`skinId`/`weaponType`/`boneCount`, and renormalizes every quaternion before building matrices.
