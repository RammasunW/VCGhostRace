# Verified JP Addresses & Compatibility Notes

Target executable:
- **JP 2004:** `E:\GTAVCjpcopy\gta-vc.exe` — `TimeDateStamp = 0x40758BC6`, `SizeOfImage = 0x00810000`, `5,157,888` bytes, SHA-256 `D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8`.
- **INTL 1.0 reference:** `E:\GTAVCen\gta-vc.exe` — `TimeDateStamp = 0x504D6947`, `SizeOfImage = 0x00614000`, SHA-256 `04E4DB72629EAA786FDD182AC224F4FD6D68806F5F4FE5C1FB5F756DC4DA11D7`.

> **Important:** JP ↔ INTL deltas are **non-uniform** (varying across `.text` and `.data`/`.bss`). Never compute JP addresses with a single fixed offset from INTL. Every address below was cross-checked via masked signature search, `dumpbin /disasm`, `E:\plugin-sdk-master\plugin_vc`, and/or `E:\GTAStuff\VCTAS-INTLsupport`.

## Installed Plugins in `E:\GTAVCjpcopy`

| File | Version | Notes |
| --- | --- | --- |
| `SilentPatchDDraw.dll` (as `ddraw.dll`) | `1.1.6.13` | SilentPatch DDraw component |
| `SpeedrunSilentPatchVC.asi` | `1.1.11.13` | Approved speedrun patch (`WindowedMode=2` in INI) |
| `dinput8.dll` | custom proxy (`86,016` B) | Early-loads **only** `zz_VC-LocalUserFiles.asi`, forwards DirectInput to system DLL |
| `zz_VC-LocalUserFiles.asi` | v7 hardened (`125,952` B) | Redirects saves & `gta_vc.set` to `E:\GTAVCjpcopy\userfiles` |

### `zz_VC-LocalUserFiles.asi` Interference Audit

Hooks installed by `zz_VC-LocalUserFiles.asi` on JP (`0x40758BC6`):
- `0x00601FE0` — user-files directory getter
- `0x0061D640` — `C_PcSave::SetSaveDirectory`
- `0x0048E410` — `CFileMgr::SetDirMyDocuments`
- `0x0060182B` — pre-folder `CFileMgr::Initialise` call
- `0x00601830` — inline Documents-folder block
- `0x0048E380` — `CFileMgr::OpenFile`

**Overlap with VCGhostRace:** **None.** Zero shared hook sites or patched bytes.

**Important runtime interaction:** `zz_VC-LocalUserFiles.asi` calls `SetCurrentDirectoryA("<game>\\userfiles")` during startup and `SetDirMyDocuments`. Therefore `VCGhostRace` **never** uses relative paths — config/logs resolve from `GetModuleFileNameW(selfModule)` and `models\gta3.dir` / `models\gta3.img` / `data\default.ide` resolve from `GetModuleFileNameW(nullptr)`.

## Render Hook Sites (JP)

| Purpose | Call Site (JP) | Target (JP) | INTL 1.0 Ref | Bytes at Call Site |
| --- | --- | --- | --- | --- |
| 3D ghost + lights/sirens pass (after `RenderEffects`) | `0x004A596F` | `0x004A5E30` | `0x004A6510` | `E8 BC 04 00 00` |
| 2D nametag pass (before `CFont::DrawFonts` in `Render2dStuff`) | `0x004A5E18` | `0x00550880` | `0x00550250` | `E8 63 AA 0A 00` |
| `RenderScene` (reference) | `0x004A596A` | `0x004A5E90` | `0x004A6570` | `E8 21 05 00 00` |
| `Render2dStuff` entry (reference) | `0x004A59AE` | `0x004A5AB0` | `0x004A6190` | `53 83 EC 70 ...` |
| Tail call inside `RenderEffects` (reference) | `0x004A5E7B` | `0x004C97A0` | `0x004C9E80` | `E8 20 39 02 00` |

## Verified Globals (JP)

| Symbol | JP | INTL 1.0 | Notes |
| --- | --- | --- | --- |
| `gGameState` | `0x009B2F18` | `0x009B5F08` | Playing = `13` (JP), `9` (INTL) |
| `CGame::currArea` | `0x00975818` | `0x00978810` | `int` |
| `CCutsceneMgr::ms_running` | `0x00A0DAC2` | `0x00A10AB2` | `bool` |
| `CReplay::Mode` | `0x00A0DB06` | `0x00A10AF6` | `uint8_t` (`0` = record, `1` = playback) |
| `FrontEndMenuManager` | `0x00866638` | `0x00869630` | `m_bMenuActive` at `+0x38` (`0x00866670`) |
| `CTimer::m_snTimeInMilliseconds` | `0x00971B34` | `0x00974B2C` | `uint32_t` |
| `CTimer::m_UserPause` | `0x00A0DB46` | `0x00A10B36` | `bool` |
| `CTimer::m_CodePause` | `0x00A0DB87` | `0x00A10B76` | `bool` |
| `CPools::ms_pPedPool` | `0x0097C2B4` | `0x0097F2AC` | pointer |
| `CPools::ms_pVehiclePool` | `0x00A0CDF4` | `0x00A0FDE4` | pointer |
| `CWorld::Players` | `0x00947D30` | `0x0094AD28` | `CPlayerInfo[]` |
| `CWorld::PlayerInFocus` | `0x00A0DB0B` | `0x00A10AFB` | `uint8_t` |
| `CModelInfo::ms_modelInfoPtrs` | `0x0092A4D0` | `0x0092D4C8` | read-only inspection only |
| `CStreaming::ms_aInfoForModel` | `0x0094ADD8` | `0x0094DDD0` | read-only inspection only (PCJ non-interference check) |
| `RwEngineInstance` | `0x007840C8` | `0x007870C0` | `void*` |
| `RpSkin` atomic plugin offset | `0x007870BC` | `0x0078A0B4` | `int` |
| `CFont::Details` base | `0x0097C828` | `0x0097F820` | JP color starts at `0x97C829`; save/restore `0x97C828..0x97C887` (`0x60` B) |

## Verified Engine Functions (JP)

| Function | JP | INTL 1.0 | Delta | Head Bytes (JP, first 8) |
| --- | --- | --- | --- | --- |
| `FindPlayerPed` | `0x004BBA40` | `0x004BC120` | `-0x6E0` | (from VC-IL-Utils, verified) |
| `FindPlayerVehicle` | `0x004BBB00` | `0x004BC1E0` | `-0x6E0` | (from VC-IL-Utils, verified) |
| `FindPlayerCoors` | `0x004BBB60` | `0x004BC240` | `-0x6E0` | (from VC-IL-Utils, verified) |
| `CWorld::GetIsLineOfSightClear` | `0x004D9ED0` | `0x004DA560` | `-0x690` | `53 56 57 55 81 EC 60 02` |
| `CSprite::CalcScreenCoors` | `0x00577790` | `0x005778B0` | `-0x120` | `53 56 57 D9 05 3C 55 97` |
| `CClumpModelInfo::GetFrameFromId` | `0x005409D0` | `0x00541120` | `-0x750` | `83 EC 08 8B 44 24 10 8B` |
| `CClumpModelInfo::FindFrameFromNameCB` | `0x00540A90` | `0x005411E0` | `-0x750` | `53 56 57 55 83 EC 08 8B` |
| `CFont::SetDropShadowPosition` | `0x00550530` | `0x0054FF20` | `+0x610` | `8B 44 24 04 66 A3 6C C8` |
| `CFont::SetDropColor` | `0x00550540` | `0x0054FF30` | `+0x610` | `53 83 EC 10 8B 5C 24 18` |
| `CFont::SetAlphaFade` | `0x005505D0` | `0x0054FFC0` | `+0x610` | `D9 44 24 04 D9 1D 50 C8` |
| `CFont::SetRightJustifyWrap` | `0x005505E0` | `0x0054FFD0` | `+0x610` | `D9 44 24 04 D9 1D 60 C8` |
| `CFont::SetFontStyle` | `0x005505F0` | `0x0054FFE0` | `+0x610` | `0F BF 44 24 04 83 F8 04` *(JP has 5 cases)* |
| `CFont::SetPropOn` | `0x00550640` | `0x00550020` | `+0x620` | `C6 05 49 C8 97 00 01 C3` |
| `CFont::SetRightJustifyOff` | `0x00550660` | `0x00550040` | `+0x620` | `C6 05 46 C8 97 00 00 C6` |
| `CFont::SetBackgroundOff` | `0x005506F0` | `0x005500D0` | `+0x620` | `C6 05 47 C8 97 00 00 C3` |
| `CFont::SetCentreSize` | `0x00550710` | `0x005500F0` | `+0x620` | `D9 44 24 04 D9 1D 5C C8` |
| `CFont::SetWrapx` | `0x00550720` | `0x00550100` | `+0x620` | `D9 44 24 04 D9 1D 58 C8` |
| `CFont::SetCentreOff` | `0x00550730` | `0x00550110` | `+0x620` | `C6 05 45 C8 97 00 00 C3` |
| `CFont::SetCentreOn` | `0x00550740` | `0x00550120` | `+0x620` | `C6 05 45 C8 97 00 01 C6` |
| `CFont::SetJustifyOff` | `0x00550760` | `0x00550140` | `+0x620` | `C6 05 44 C8 97 00 00 C6` |
| `CFont::SetColor` | `0x005507A0` | `0x00550170` | `+0x630` | `53 83 EC 10 8B 5C 24 18` |
| `CFont::SetScale` | `0x00550860` | `0x00550230` | `+0x630` | `D9 44 24 04 D9 1D 30 C8` |
| `CFont::DrawFonts` | `0x00550880` | `0x00550250` | `+0x630` | `E8 8B 11 00 00 C3 00 00` |
| `CFont::PrintString(f,f,w*)` | `0x00551600` | `0x00551040` | `+0x5C0` | `53 83 EC 10 8B 5C 24 20` |

## Verified RenderWare Functions (JP)

| Function | JP | INTL 1.0 | Delta |
| --- | --- | --- | --- |
| `RwStreamOpen` | `0x006449F0` | `0x006459C0` | `-0xFD0` |
| `RwStreamClose` | `0x00644920` | `0x006458F0` | `-0xFD0` |
| `RwRenderStateSet` | `0x00648BD0` | `0x00649BA0` | `-0xFD0` |
| `RwRenderStateGet` | `0x00648C20` | `0x00649BF0` | `-0xFD0` |
| `RwIm2DRenderLine` | `0x00648C30` | `0x00649C00` | `-0xFD0` |
| `RwIm2DRenderPrimitive` | `0x00648C40` | `0x00649C10` | `-0xFD0` |
| `RwIm3DTransform` | `0x00659EC0` | `0x0065AE90` | `-0xFD0` |
| `RwIm3DEnd` | `0x00659F90` | `0x0065AF60` | `-0xFD0` |
| `RwIm3DRenderIndexedPrimitive` | `0x00659FC0` | `0x0065AF90` | `-0xFD0` |
| `RwFrameUpdateObjects` | `0x00643D30` | `0x00644D00` | `-0xFD0` |
| `RwFrameGetLTM` | `0x00643DB0` | `0x00644D80` | `-0xFD0` |
| `RwMatrixUpdate` | `0x006427E0` | `0x006437B0` | `-0xFD0` |
| `RwMatrixOptimize` | `0x00642720` | `0x006436F0` | `-0xFD0` |
| `RwTexDictionaryStreamRead` | `0x0061E420` | `0x0061E710` | `-0x2F0` |
| `RwTexDictionaryDestroy` | `0x0064CDC0` | `0x0064DD90` | `-0xFD0` |
| `RwTexDictionaryGetCurrent` | `0x0064D130` | `0x0064E100` | `-0xFD0` |
| `RwTexDictionarySetCurrent` | `0x0064D110` | `0x0064E0E0` | `-0xFD0` |
| `RpClumpRender` | `0x0063FD30` | `0x00640CB0` | `-0xF80` |
| `RpClumpForAllAtomics` | `0x0063FD80` | `0x00640D00` | `-0xF80` |
| `RpClumpDestroy` | `0x006404B0` | `0x00641430` | `-0xF80` |
| `RpClumpStreamRead` | `0x00640A90` | `0x00641A10` | `-0xF80` |
| `RpGeometryForAllMaterials` | `0x0064BCC0` | `0x0064CC90` | `-0xFD0` |
| `RpHAnimHierarchyGetMatrixArray` | `0x006453A0` | `0x00646370` | `-0xFD0` |
| `RpHAnimFrameGetHierarchy` | `0x006453B0` | `0x00646380` | `-0xFD0` |
| `RpHAnimIDGetIndex` | `0x006453C0` | `0x00646390` | `-0xFD0` |
| `RpHAnimHierarchyUpdateMatrices` | `0x006453F0` | `0x006463C0` | `-0xFD0` |
| `RpSkinAtomicSetHAnimHierarchy` | `0x00648960` | `0x00649930` | `-0xFD0` |
| `RpSkinAtomicGetHAnimHierarchy` | `0x00648980` | `0x00649950` | `-0xFD0` |

## Shared Entity Offsets (`CEntity` / `CPhysical` / `CPed` / `CVehicle`)

Verified against `E:\plugin-sdk-master\plugin_vc\game_vc` (shared layout across INTL & JP):
- `CPlaceable` / `CMatrix`: matrix at `+0x04` (`right` `+0x04`, `up` `+0x14`, `at` `+0x24`, `pos` `+0x34`)
- `CEntity`: `m_pRwObject` `+0x4C`, `m_nModelIndex` (`int16_t`) `+0x5C`, `m_nAreaCode` (`uint8_t`) `+0x5F`
- `CPhysical`: `m_vecMoveSpeed` `+0x70`, `m_vecTurnSpeed` `+0x7C`
- `CPed`: `m_pVehicle` `+0x3A8`, `m_bInVehicle` `+0x3AC`, `m_aWeapons[10]` `+0x408` (stride `0x18`, `m_eWeaponType` at `+0x00`), `m_nCurrentWeapon` `+0x504`
- `CVehicle`: `m_nPrimaryColor` `+0x1A0`, `m_nSecondaryColor` `+0x1A1`, `m_pDriver` `+0x1A8`, `m_fSteerAngle` `+0x1EC`, `m_nCreatedBy` `+0x1F8`, `bLightsOn` bit 6 (`0x40`) of `+0x1F9`, `m_fHealth` `+0x204`, `m_nSirenOrAlarm` `+0x245`, `m_nVehicleClass` `+0x29C`
- `CAutomobile`: `m_aDoors[6]` `+0x2BC`, `fWheelRot[4]` `+0x4E0`
- `CBike`: `tireStatus` `+0x32C` (lean/wheel fields to be double-checked in Phase 3 against `re3-miami` + live JP memory)

## Live Phase 0 Smoke Test (`E:\GTAVCjpcopy`, 2026-12-30)

- Built `build\VCGhostRaceProbe.asi` (Win32/x86, MSVC `/W4 /WX /MT`, 0 warnings, 0 errors).
- Launched `E:\GTAVCjpcopy\gta-vc.exe` with `SpeedrunSilentPatchVC.asi`, `SilentPatchDDraw.dll`, `dinput8.dll`, and `zz_VC-LocalUserFiles.asi` all active; stayed alive and responding (`CrashLog changed: False`).
- **`zz_VC-LocalUserFiles.asi` unaffected:** early startup gate, startup save-directory setter, `SetDirMyDocuments`, and both `gta_vc.set` reads succeeded against `E:\GTAVCjpcopy\userfiles\gta_vc.set`.
- **15/15 live byte signatures passed (`ALL OK`):** including both hook call sites (`0x004A596F` and `0x004A5E18`), confirming no conflict with SSP `1.1.11.13`.
- Hook installed cleanly at `0x004A596F -> 0x004A5E30` and removed cleanly on detach.
- **Live gameplay run (verified, `build\VCGhostRaceProbe-gameplay.log`):**
  - Loaded into gameplay, walked on foot, swapped weapons (`wepType=0, 11, 12, 23, 27`), drove Infernus (`model=141`) and Police (`model=156`, `col=46/1`, `siren` toggled `1`/`0`), and triggered a built-in replay (`Frame=1500..1920`).
  - `CalcScreenCoors` projected cleanly (`720.0, 484.4` centered on 1440×900), `GetIsLineOfSightClear` returned `1`, `pcjState=0`.
  - **Key catch #1 (vehicle velocity):** When `inVeh=1`, `ped->m_vecMoveSpeed` (`+0x70`) stores a negative Z value instead of the car's world velocity. Always sample `m_vecMoveSpeed` from `FindPlayerVehicle()` (`+0x70`) while driving.
  - **Key catch #2 (replay playback):** Playing an F1–F3 replay jumps the player `pos` and swaps `m_pRwObject` (`0x08F4D538 -> 0x08F4DD78 -> ...`). Check `CReplay::Mode == 1` (`0x00A0DB06` JP) and freeze outgoing state at the last pre-replay snapshot with `FLAG_REPLAY`.
  - `VC-LocalUserFiles.log` remained spotless (`gta_vc.set` read twice + saved once to `E:\GTAVCjpcopy\userfiles\gta_vc.set`), and `SpeedrunSilentPatchVC_crash.log` remained untouched (`2026/12/19`).
- Temporary `VCGhostRaceProbe.asi` and `VCGhostRaceProbe.log` were removed from `E:\GTAVCjpcopy`.

## Notes for Phase 2 & 3 Verification
- Verify exact `CAutomobile` / `CBike` / `CHeli` rotor & lean offsets and `CEntity::m_pRwObject` `RpHAnim` extraction (`GetAnimHierarchyFromSkinClump`) live in JP.
- Verify `CStreaming::ms_aInfoForModel` entry stride (`0x14`) and `m_nLoadState` byte (`+0x08`, `m_nFlags` at `+0x09`) for the PCJ600 non-interference regression test.
