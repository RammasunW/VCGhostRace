#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstdint>
#include <cstring>

static_assert(sizeof(void*) == 4, "VCGhostRace client ASI must be built as Win32/x86.");

namespace vcgr {

enum class GameVersion : uint32_t {
    Unknown = 0,
    JP = 1,
    INTL = 2,
};

struct AddrTable {
    GameVersion version;
    DWORD peTimestamp;
    DWORD sizeOfImage;
    int32_t playingGameState;

    // Render hook call sites (5-byte relative E8 call instructions)
    DWORD callSiteRenderEffects;
    DWORD targetRenderEffects;
    BYTE expectedCallRenderEffects[5];

    DWORD callSiteDrawFonts2d;
    DWORD targetDrawFonts2d;
    BYTE expectedCallDrawFonts2d[5];

    DWORD callSiteShutdownRw;
    DWORD targetShutdownRw;
    BYTE expectedCallShutdownRw[5];

    DWORD callSiteDrawFontsMenu;
    BYTE expectedCallDrawFontsMenu[5];

    DWORD callSiteDrawFontsPause;
    BYTE expectedCallDrawFontsPause[5];

    // 8-byte function prologue signatures verified per executable version
    BYTE sigGetIsLOSClear[8];
    BYTE sigCalcScreenCoors[8];
    BYTE sigFontPrintStringW[8];
    BYTE sigRwRenderStateSet[8];
    BYTE sigRwRenderStateGet[8];
    BYTE sigRwIm3DTransform[8];
    BYTE sigRwIm3DEnd[8];
    BYTE sigRwIm3DRenderIndexedPrimitive[8];
    BYTE sigRwStreamOpen[8];
    BYTE sigRpClumpStreamRead[8];
    BYTE sigRpClumpRender[8];
    BYTE sigRpClumpDestroy[8];
    BYTE sigRpHAnimFrameGetHierarchy[8];
    BYTE sigRpSkinAtomicGetHAnimHierarchy[8];
    BYTE sigGetFrameNodeName[8];

    // Globals
    DWORD gGameState;
    DWORD screenWidth;
    DWORD screenHeight;
    DWORD currArea;
    DWORD cutsceneRunning;
    DWORD replayMode;
    DWORD menuManager;
    DWORD bigMessages;
    DWORD missionScriptBase;
    DWORD activeScripts;
    DWORD alreadyRunningMission;
    DWORD waterCannons;
    DWORD timerMs;
    DWORD timerUserPause;
    DWORD timerCodePause;
    DWORD pedPool;
    DWORD vehiclePool;
    DWORD players;
    DWORD playerInFocus;
    DWORD modelInfoPtrs;
    DWORD streamingInfo;
    DWORD rwEngineInstance;
    DWORD skinAtomicOffset;
    DWORD hAnimFrameOffsetPtr;
    DWORD fontDetails;
    DWORD cameraPos;
    DWORD cameraActiveCam;
    DWORD cameraCams;

    // Engine functions
    DWORD findPlayerPed;
    DWORD findPlayerVehicle;
    DWORD findPlayerCoors;
    DWORD getIsLineOfSightClear;
    DWORD calcScreenCoors;
    DWORD getFrameFromId;
    DWORD findFrameFromNameCB;
    DWORD getFrameNodeName;

    // CFont
    DWORD fontSetDropShadowPos;
    DWORD fontSetDropColor;
    DWORD fontSetAlphaFade;
    DWORD fontSetRightJustifyWrap;
    DWORD fontSetFontStyle;
    DWORD fontSetPropOn;
    DWORD fontSetRightJustifyOff;
    DWORD fontSetBackgroundOff;
    DWORD fontSetCentreSize;
    DWORD fontSetWrapx;
    DWORD fontSetCentreOff;
    DWORD fontSetCentreOn;
    DWORD fontSetJustifyOff;
    DWORD fontSetColor;
    DWORD fontSetScale;
    DWORD fontDrawFonts;
    DWORD fontPrintStringW;

    // RenderWare
    DWORD rwStreamOpen;
    DWORD rwStreamClose;
    DWORD rwStreamFindChunk;
    DWORD rwRenderStateSet;
    DWORD rwRenderStateGet;
    DWORD rwD3D8SetRenderState;
    DWORD rwD3D8GetRenderState;
    DWORD rwIm2DRenderLine;
    DWORD rwIm2DRenderPrimitive;
    DWORD rwIm3DTransform;
    DWORD rwIm3DEnd;
    DWORD rwIm3DRenderIndexedPrimitive;
    DWORD rwFrameUpdateObjects;
    DWORD rwFrameGetLTM;
    DWORD rwFrameForAllChildren;
    DWORD rwFrameCreate;
    DWORD rpAtomicSetFrame;
    DWORD rwMatrixUpdate;
    DWORD rwMatrixOptimize;
    DWORD rwTexDictStreamRead;
    DWORD rwTexDictDestroy;
    DWORD rwTexDictGetCurrent;
    DWORD rwTexDictSetCurrent;
    DWORD rpClumpRender;
    DWORD rpClumpForAllAtomics;
    DWORD rpClumpDestroy;
    DWORD rpClumpStreamRead;
    DWORD rpGeometryForAllMaterials;
    DWORD rpHAnimHierarchyGetMatrixArray;
    DWORD rpHAnimFrameGetHierarchy;
    DWORD rpHAnimIDGetIndex;
    DWORD rpHAnimHierarchyUpdateMatrices;
    DWORD rpSkinAtomicSetHAnimHierarchy;
    DWORD rpSkinAtomicGetHAnimHierarchy;
};

// Verified against E:\GTAVCjpcopy\gta-vc.exe (PE ts=0x40758BC6, SizeOfImage=0x00810000).
inline constexpr AddrTable kAddrJP = {
    GameVersion::JP,
    0x40758BC6u,
    0x00810000u,
    13,

    // Hooks
    0x004A596Fu, 0x004A5E30u, { 0xE8, 0xBC, 0x04, 0x00, 0x00 }, // Idle -> RenderEffects
    0x004A5E18u, 0x00550880u, { 0xE8, 0x63, 0xAA, 0x0A, 0x00 }, // Render2dStuff -> CFont::DrawFonts
    0x004A54AEu, 0x004A4A30u, { 0xE8, 0x7D, 0xF5, 0xFF, 0xFF }, // AppEventHandler -> CGame::ShutdownRenderWare
    0x004A5662u, { 0xE8, 0x19, 0xB2, 0x0A, 0x00 },              // FrontendIdle -> CFont::DrawFonts
    0x004A5A5Du, { 0xE8, 0x1E, 0xAE, 0x0A, 0x00 },              // Idle (pause menu) -> CFont::DrawFonts

    // Signatures (JP 2004)
    { 0x53, 0x56, 0x57, 0x55, 0x81, 0xEC, 0x60, 0x02 }, // getIsLineOfSightClear
    { 0x53, 0x56, 0x57, 0xD9, 0x05, 0x3C, 0x55, 0x97 }, // calcScreenCoors
    { 0x53, 0x83, 0xEC, 0x10, 0x8B, 0x5C, 0x24, 0x20 }, // fontPrintStringW
    { 0xA1, 0xC8, 0x40, 0x78, 0x00, 0x83, 0xEC, 0x08 }, // rwRenderStateSet
    { 0x8B, 0x15, 0xC8, 0x40, 0x78, 0x00, 0xFF, 0x62 }, // rwRenderStateGet
    { 0x8B, 0x44, 0x24, 0x08, 0x83, 0xEC, 0x08, 0x3D }, // rwIm3DTransform
    { 0x8B, 0x15, 0x70, 0x73, 0x7F, 0x00, 0x56, 0x8B }, // rwIm3DEnd
    { 0xA1, 0x70, 0x73, 0x7F, 0x00, 0x8B, 0x0D, 0xC8 }, // rwIm3DRenderIndexedPrimitive
    { 0xA1, 0xC8, 0x40, 0x78, 0x00, 0x8B, 0x0D, 0x48 }, // rwStreamOpen
    { 0x83, 0xEC, 0x38, 0x8D, 0x44, 0x24, 0x04, 0x8D }, // rpClumpStreamRead
    { 0x8B, 0x44, 0x24, 0x04, 0x53, 0x55, 0x56, 0x8B }, // rpClumpRender
    { 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x10, 0x57 }, // rpClumpDestroy
    { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x0D, 0x90, 0x10 }, // rpHAnimFrameGetHierarchy
    { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x0D, 0xBC, 0x70 }, // rpSkinAtomicGetHAnimHierarchy
    { 0x8B, 0x44, 0x24, 0x04, 0x03, 0x05, 0x70, 0xC4 }, // getFrameNodeName

    // Globals
    0x009B2F18u, // gGameState
    0x009B18F4u, // RsGlobal.maximumWidth
    0x009B18F8u, // RsGlobal.maximumHeight
    0x00975818u, // CGame::currArea
    0x00A0DAC2u, // CCutsceneMgr::ms_running
    0x00A0DB06u, // CReplay::Mode (0 = record, 1 = playback)
    0x00866638u, // FrontEndMenuManager (m_bMenuActive at +0x38)
    0x0085E018u, // CMessages::BIGMessages[6] (stride 0xB0; [1]=mission title)
    0x00855370u, // &CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT] (0x81E288 + 0x370E8)
    0x00972340u, // CTheScripts::pActiveScripts
    0x00A0DB8Cu, // CTheScripts::bAlreadyRunningAMissionScript
    0x0097C354u, // CWaterCannons::aCannons[3] (stride 0x19C)
    0x00971B34u, // CTimer::m_snTimeInMilliseconds
    0x00A0DB46u, // CTimer::m_UserPause
    0x00A0DB87u, // CTimer::m_CodePause
    0x0097C2B4u, // CPools::ms_pPedPool
    0x00A0CDF4u, // CPools::ms_pVehiclePool
    0x00947D30u, // CWorld::Players
    0x00A0DB0Bu, // CWorld::PlayerInFocus
    0x0092A4D0u, // CModelInfo::ms_modelInfoPtrs
    0x0094ADD8u, // CStreaming::ms_aInfoForModel
    0x007840C8u, // RwEngineInstance
    0x007870BCu, // RpSkin atomic plugin offset
    0x00941090u, // RpHAnim frame plugin offset (verified from 0x006453B0)
    0x0097C828u, // CFont::Details (aligned base; color starts at +1)
    0x007E16C4u, // TheCamera.m_matrix.pos (JP TheCamera=0x007E1690 + 0x34)
    0x007E1706u, // TheCamera.m_nActiveCam (+0x76)
    0x007E1818u, // TheCamera.m_asCams[3] (+0x188, stride 0x1CC, m_vecSource at +0x174)

    // Engine functions
    0x004BBA40u, // FindPlayerPed
    0x004BBB00u, // FindPlayerVehicle
    0x004BBB60u, // FindPlayerCoors
    0x004D9ED0u, // CWorld::GetIsLineOfSightClear
    0x00577790u, // CSprite::CalcScreenCoors
    0x005409D0u, // CClumpModelInfo::GetFrameFromId
    0x00540A90u, // CClumpModelInfo::FindFrameFromNameCB
    0x005804E0u, // GetFrameNodeName (returns inline char* plugin string)

    // CFont
    0x00550530u, // SetDropShadowPosition
    0x00550540u, // SetDropColor
    0x005505D0u, // SetAlphaFade
    0x005505E0u, // SetRightJustifyWrap
    0x005505F0u, // SetFontStyle
    0x00550640u, // SetPropOn
    0x00550660u, // SetRightJustifyOff
    0x005506F0u, // SetBackgroundOff
    0x00550710u, // SetCentreSize
    0x00550720u, // SetWrapx
    0x00550730u, // SetCentreOff
    0x00550740u, // SetCentreOn
    0x00550760u, // SetJustifyOff
    0x005507A0u, // SetColor
    0x00550860u, // SetScale
    0x00550880u, // DrawFonts
    0x00551600u, // PrintString(float, float, unsigned short*)

    // RenderWare
    0x006449F0u, // RwStreamOpen
    0x00644920u, // RwStreamClose
    0x0064EAF0u, // RwStreamFindChunk (verified from 0x0061E437 & 0x00640AA8)
    0x00648BD0u, // RwRenderStateSet
    0x00648C20u, // RwRenderStateGet
    0x006572D0u, // RwD3D8SetRenderState
    0x00657320u, // RwD3D8GetRenderState
    0x00648C30u, // RwIm2DRenderLine
    0x00648C40u, // RwIm2DRenderPrimitive
    0x00659EC0u, // RwIm3DTransform
    0x00659F90u, // RwIm3DEnd
    0x00659FC0u, // RwIm3DRenderIndexedPrimitive
    0x00643D30u, // RwFrameUpdateObjects
    0x00643DB0u, // RwFrameGetLTM
    0x00644090u, // RwFrameForAllChildren
    0x00643AD0u, // RwFrameCreate
    0x00641440u, // RpAtomicSetFrame
    0x006427E0u, // RwMatrixUpdate
    0x00642720u, // RwMatrixOptimize
    0x0061E420u, // RwTexDictionaryStreamRead
    0x0064CDC0u, // RwTexDictionaryDestroy
    0x0064D130u, // RwTexDictionaryGetCurrent
    0x0064D110u, // RwTexDictionarySetCurrent
    0x0063FD30u, // RpClumpRender
    0x0063FD80u, // RpClumpForAllAtomics
    0x006404B0u, // RpClumpDestroy
    0x00640A90u, // RpClumpStreamRead
    0x0064BCC0u, // RpGeometryForAllMaterials
    0x006453A0u, // RpHAnimHierarchyGetMatrixArray
    0x006453B0u, // RpHAnimFrameGetHierarchy
    0x006453C0u, // RpHAnimIDGetIndex
    0x006453F0u, // RpHAnimHierarchyUpdateMatrices
    0x00648960u, // RpSkinAtomicSetHAnimHierarchy
    0x00648980u, // RpSkinAtomicGetHAnimHierarchy
};

// Verified against E:\GTAVCen\gta-vc.exe (PE ts=0x504D6947, SizeOfImage=0x00614000).
inline constexpr AddrTable kAddrINTL = {
    GameVersion::INTL,
    0x504D6947u,
    0x00614000u,
    9,

    // Hooks
    0x004A604Fu, 0x004A6510u, { 0xE8, 0xBC, 0x04, 0x00, 0x00 }, // Idle -> RenderEffects
    0x004A64F8u, 0x00550250u, { 0xE8, 0x53, 0x9D, 0x0A, 0x00 }, // Render2dStuff -> CFont::DrawFonts
    0x004A5B8Eu, 0x004A5110u, { 0xE8, 0x7D, 0xF5, 0xFF, 0xFF }, // AppEventHandler -> CGame::ShutdownRenderWare
    0x004A5D42u, { 0xE8, 0x09, 0xA5, 0x0A, 0x00 },              // FrontendIdle -> CFont::DrawFonts
    0x004A613Du, { 0xE8, 0x0E, 0xA1, 0x0A, 0x00 },              // Idle (pause menu) -> CFont::DrawFonts

    // Signatures (INTL 1.0)
    { 0x53, 0x56, 0x57, 0x55, 0x81, 0xEC, 0x60, 0x02 }, // getIsLineOfSightClear
    { 0x53, 0x56, 0x57, 0xD9, 0x05, 0x34, 0x85, 0x97 }, // calcScreenCoors
    { 0x53, 0x56, 0x57, 0x55, 0x83, 0xEC, 0x38, 0x8B }, // fontPrintStringW
    { 0xA1, 0xC0, 0x70, 0x78, 0x00, 0x83, 0xEC, 0x08 }, // rwRenderStateSet
    { 0x8B, 0x15, 0xC0, 0x70, 0x78, 0x00, 0xFF, 0x62 }, // rwRenderStateGet
    { 0x8B, 0x44, 0x24, 0x08, 0x83, 0xEC, 0x08, 0x3D }, // rwIm3DTransform
    { 0x8B, 0x15, 0x68, 0xA3, 0x7F, 0x00, 0x56, 0x8B }, // rwIm3DEnd
    { 0xA1, 0x68, 0xA3, 0x7F, 0x00, 0x8B, 0x0D, 0xC0 }, // rwIm3DRenderIndexedPrimitive
    { 0xA1, 0xC0, 0x70, 0x78, 0x00, 0x8B, 0x0D, 0x40 }, // rwStreamOpen
    { 0x83, 0xEC, 0x38, 0x8D, 0x44, 0x24, 0x04, 0x8D }, // rpClumpStreamRead
    { 0x8B, 0x44, 0x24, 0x04, 0x53, 0x55, 0x56, 0x8B }, // rpClumpRender
    { 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x10, 0x57 }, // rpClumpDestroy
    { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x0D, 0x88, 0x40 }, // rpHAnimFrameGetHierarchy
    { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x0D, 0xB4, 0xA0 }, // rpSkinAtomicGetHAnimHierarchy
    { 0x8B, 0x44, 0x24, 0x04, 0x03, 0x05, 0x70, 0xF4 }, // getFrameNodeName

    // Globals
    0x009B5F08u, // gGameState (playing = 9)
    0x009B48E4u, // RsGlobal.maximumWidth
    0x009B48E8u, // RsGlobal.maximumHeight
    0x00978810u, // CGame::currArea
    0x00A10AB2u, // CCutsceneMgr::ms_running
    0x00A10AF6u, // CReplay::Mode
    0x00869630u, // FrontEndMenuManager (m_bMenuActive at +0x38)
    0x00861010u, // CMessages::BIGMessages (unused after SCM watcher)
    0x00858368u, // &CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT] (0x821280 + 0x370E8)
    0x00975338u, // CTheScripts::pActiveScripts
    0x00A10B7Au, // CTheScripts::bAlreadyRunningAMissionScript
    0x0097F34Cu, // CWaterCannons::aCannons[3] (stride 0x19C)
    0x00974B2Cu, // CTimer::m_snTimeInMilliseconds
    0x00A10B36u, // CTimer::m_UserPause
    0x00A10B76u, // CTimer::m_CodePause
    0x0097F2ACu, // CPools::ms_pPedPool
    0x00A0FDE4u, // CPools::ms_pVehiclePool
    0x0094AD28u, // CWorld::Players
    0x00A10AFBu, // CWorld::PlayerInFocus
    0x0092D4C8u, // CModelInfo::ms_modelInfoPtrs
    0x0094DDD0u, // CStreaming::ms_aInfoForModel
    0x007870C0u, // RwEngineInstance
    0x0078A0B4u, // RpSkin atomic plugin offset
    0x00944088u, // RpHAnim frame plugin offset
    0x0097F820u, // CFont::Details (0x97F820..0x97F87F)
    0x007E46BCu, // TheCamera.m_matrix.pos (0x007E4688 + 0x34)
    0x007E46FEu, // TheCamera.m_nActiveCam (+0x76)
    0x007E4810u, // TheCamera.m_asCams[3] (+0x188, stride 0x1CC)

    // Engine functions
    0x004BC120u, // FindPlayerPed
    0x004BC1E0u, // FindPlayerVehicle
    0x004BC240u, // FindPlayerCoors
    0x004DA560u, // CWorld::GetIsLineOfSightClear
    0x005778B0u, // CSprite::CalcScreenCoors
    0x00541120u, // CClumpModelInfo::GetFrameFromId
    0x005411E0u, // CClumpModelInfo::FindFrameFromNameCB
    0x00580600u, // GetFrameNodeName

    // CFont
    0x0054FF20u, // SetDropShadowPosition
    0x0054FF30u, // SetDropColor
    0x0054FFC0u, // SetAlphaFade
    0x0054FFD0u, // SetRightJustifyWrap
    0x0054FFE0u, // SetFontStyle
    0x00550020u, // SetPropOn
    0x00550040u, // SetRightJustifyOff
    0x005500D0u, // SetBackgroundOff
    0x00550100u, // SetCentreSize
    0x005500F0u, // SetWrapx
    0x00550110u, // SetCentreOff
    0x00550120u, // SetCentreOn
    0x00550140u, // SetJustifyOff
    0x00550170u, // SetColor
    0x00550230u, // SetScale
    0x00550250u, // DrawFonts
    0x00551040u, // PrintString(float, float, unsigned short*)

    // RenderWare
    0x006459C0u, // RwStreamOpen
    0x006458F0u, // RwStreamClose
    0x0064FAC0u, // RwStreamFindChunk
    0x00649BA0u, // RwRenderStateSet
    0x00649BF0u, // RwRenderStateGet
    0x006582A0u, // RwD3D8SetRenderState
    0x006582F0u, // RwD3D8GetRenderState
    0x00649C00u, // RwIm2DRenderLine
    0x00649C10u, // RwIm2DRenderPrimitive
    0x0065AE90u, // RwIm3DTransform
    0x0065AF60u, // RwIm3DEnd
    0x0065AF90u, // RwIm3DRenderIndexedPrimitive
    0x00644D00u, // RwFrameUpdateObjects
    0x00644D80u, // RwFrameGetLTM
    0x00645060u, // RwFrameForAllChildren
    0x00644AA0u, // RwFrameCreate
    0x006423C0u, // RpAtomicSetFrame
    0x006437B0u, // RwMatrixUpdate
    0x006436F0u, // RwMatrixOptimize
    0x0061E710u, // RwTexDictionaryStreamRead
    0x0064DD90u, // RwTexDictionaryDestroy
    0x0064E100u, // RwTexDictionaryGetCurrent
    0x0064E0E0u, // RwTexDictionarySetCurrent
    0x00640CB0u, // RpClumpRender
    0x00640D00u, // RpClumpForAllAtomics
    0x00641430u, // RpClumpDestroy
    0x00641A10u, // RpClumpStreamRead
    0x0064CC90u, // RpGeometryForAllMaterials
    0x00646370u, // RpHAnimHierarchyGetMatrixArray
    0x00646380u, // RpHAnimFrameGetHierarchy
    0x00646390u, // RpHAnimIDGetIndex
    0x006463C0u, // RpHAnimHierarchyUpdateMatrices
    0x00649930u, // RpSkinAtomicSetHAnimHierarchy
    0x00649950u, // RpSkinAtomicGetHAnimHierarchy
};

// Shared entity offsets across JP and INTL 1.0 (verified against plugin-sdk plugin_vc).
namespace offsets {
    inline constexpr size_t kEntityMatrixPos = 0x34;
    inline constexpr size_t kEntityRwObject = 0x4C;
    inline constexpr size_t kEntityModelIndex = 0x5C; // int16_t
    inline constexpr size_t kEntityAreaCode = 0x5F;   // uint8_t

    inline constexpr size_t kPhysicalMoveSpeed = 0x70;
    inline constexpr size_t kPhysicalTurnSpeed = 0x7C;

    inline constexpr size_t kPedCurWeaponAtomic = 0x1F0; // RpAtomic*
    inline constexpr size_t kPedVehicle = 0x3A8;
    inline constexpr size_t kPedInVehicle = 0x3AC;     // bool
    inline constexpr size_t kPedWeapons = 0x408;       // CWeapon[10], stride 0x18
    inline constexpr size_t kWeaponStride = 0x18;
    inline constexpr size_t kWeaponType = 0x00;        // int32_t
    inline constexpr size_t kPedCurrentWeapon = 0x504; // uint8_t
    inline constexpr size_t kPedWepModelId = 0x530;    // int32_t
    inline constexpr int32_t kModelIdCellphone = 258;  // MI_MOBILE

    inline constexpr size_t kVehPrimaryColor = 0x1A0;   // uint8_t
    inline constexpr size_t kVehSecondaryColor = 0x1A1; // uint8_t
    inline constexpr size_t kVehDriver = 0x1A8;
    inline constexpr size_t kVehSteerAngle = 0x1EC;     // float
    inline constexpr size_t kVehFlagsByte0 = 0x1F9;     // bLightsOn = bit 6 (0x40)
    inline constexpr uint8_t kVehFlagLightsOn = 0x40;
    inline constexpr size_t kVehHealth = 0x204;         // float
    inline constexpr size_t kVehSirenOrAlarm = 0x245;   // uint8_t
    inline constexpr size_t kVehClass = 0x29C;          // uint32_t (0=car, 1=boat, 2=train, 3=heli, 4=plane, 5=bike)

    // CAutomobile offsets (verified against E:\GTAVCjpcopy\gta-vc.exe & re3-miami)
    inline constexpr size_t kAutoDamage = 0x2A0;        // CDamageManager (0x1C B)
    inline constexpr size_t kAutoDoorStatus = 0x2A9;    // uint8_t[6]
    inline constexpr size_t kAutoLightStatus = 0x2B0;   // uint32_t (2 bits/light)
    inline constexpr size_t kAutoPanelStatus = 0x2B4;   // uint32_t (4 bits/panel)
    inline constexpr size_t kAutoDoors = 0x2BC;         // CDoor[6], stride 0x24
    inline constexpr size_t kDoorStride = 0x24;
    inline constexpr size_t kDoorAngle = 0x0C;          // float
    inline constexpr size_t kAutoWheelRot = 0x4D0;      // float[4] ([1],[3]=heli top/rear rotor)
    inline constexpr size_t kAutoCarGunLR = 0x5B0;      // float (rhino turret / firetruk yaw)
    inline constexpr size_t kAutoCarGunUD = 0x5B4;      // float (firetruk pitch)

    // CBike offsets (verified against E:\GTAVCjpcopy\gta-vc.exe & re3-miami)
    inline constexpr size_t kBikeWheelRot = 0x410;      // float[2]
    inline constexpr size_t kBikeWheelAngle = 0x468;    // float
    inline constexpr size_t kBikeLeanLRAngle = 0x46C;   // float
    inline constexpr size_t kBikePedLeanLR = 0x478;     // float

    // CBoat offsets (verified against plugin-sdk CBoat.h)
    inline constexpr size_t kBoatPropRot = 0x2A0;       // float

    // PlayerInfo, CMessages::BIGMessages, CWaterCannons, CMenuManager
    inline constexpr size_t kPlayerWbState = 0xCC;      // int8_t (0=playing, 1=wasted, 2=busted)
    inline constexpr size_t kBigMsgStride = 0xB0;       // 4 * tMessage(0x2C)
    inline constexpr size_t kWaterCannonCount = 3;
    inline constexpr size_t kWaterCannonStride = 0x19C;
    inline constexpr size_t kWaterCannonId = 0x00;
    inline constexpr size_t kWaterCannonTimeCreated = 0x08;
    inline constexpr size_t kMenuShutDownReq = 0x11;    // bool
    inline constexpr size_t kMenuActive = 0x38;         // bool
    inline constexpr size_t kMenuWantToRestart = 0x39;  // bool
    inline constexpr size_t kMenuWantToLoad = 0x3C;     // bool
    inline constexpr size_t kScriptNext = 0x00;         // CRunningScript::next
    inline constexpr size_t kScriptIsMission = 0x7A;    // CRunningScript::m_bIsMissionScript
    inline constexpr size_t kStreamingInfoStride = 0x14;
    inline constexpr size_t kStreamingInfoLoadState = 0x08;
    inline constexpr size_t kStreamingInfoFlags = 0x09;
}

inline const AddrTable* DetectGameAddrs() {
    const auto* base = reinterpret_cast<const BYTE*>(0x00400000u);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000)
        return nullptr;
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386)
        return nullptr;
    if (pe->FileHeader.TimeDateStamp == kAddrJP.peTimestamp &&
        pe->OptionalHeader.SizeOfImage == kAddrJP.sizeOfImage) {
        return &kAddrJP;
    }
    if (pe->FileHeader.TimeDateStamp == kAddrINTL.peTimestamp &&
        pe->OptionalHeader.SizeOfImage == kAddrINTL.sizeOfImage) {
        return &kAddrINTL;
    }
    return nullptr;
}

inline bool MatchesBytes(DWORD addr, const BYTE* expected, size_t count) {
    return std::memcmp(reinterpret_cast<const void*>(addr), expected, count) == 0;
}

} // namespace vcgr
