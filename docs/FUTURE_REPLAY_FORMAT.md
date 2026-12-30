# Future Extension — Local Ghost Replay Format (`.vcghost`)

> **Status:** Documented for future consideration only. **Not part of v1.**

The outgoing `STATE_PED` / `STATE_VEHICLE` packets already capture everything needed to display a race ghost without touching game simulation. Recording that stream to disk yields a very compact PB ghost replay format that reuses the exact same interpolation buffer, private `gta3.img` loader, and renderer.

## Concept Sketch

- **Header:** magic (`"VCGRPLY"`), format version, `gameVersion` (`JP` / `INTL`), category/label, `skinId`, frame/sample count, duration ms.
- **Body:** sequence of `(deltaMs, packetType, payloadBytes)` frames mirroring `STATE_PED` / `STATE_VEHICLE` verbatim.
- **Estimated size:** ~150–250 KB per minute at 20–30 Hz (~10–15 MB for a 1-hour Any%/100% run; smaller with zstd/deflate if ever needed).

## Possible VCTAS Integration

- VCTAS runs deterministically frame-by-frame and already extracts player/vehicle state; it could export a `.vcghost` file directly from a completed `.vctas` movie so runners can race against a TAS ghost or compare routes side-by-side inside singleplayer VC.
- No changes to the online wire protocol are required to support this later.
