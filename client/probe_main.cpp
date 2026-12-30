// Phase 0 read-only smoke probe for GTA Vice City JP (0x40758BC6).
// Performs zero mutations to CWorld, CPools, CStreaming, RNG, audio, or rendering state.

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

#include "addr_table.h"

namespace {

struct CVector {
    float x, y, z;
};

using RenderEffectsFn = void(__cdecl*)();
using FindPlayerPedFn = void*(__cdecl*)();
using FindPlayerVehicleFn = void*(__cdecl*)();
using GetIsLOSClearFn = bool(__cdecl*)(
    const CVector&, const CVector&,
    bool buildings, bool vehicles, bool peds, bool objects, bool dummies,
    bool doSeeThroughCheck, bool doCameraIgnoreCheck);
using CalcScreenCoorsFn = bool(__cdecl*)(const CVector&, CVector*, float*, float*, bool checkMaxVisible);

HMODULE g_selfModule = nullptr;
const vcgr::AddrTable* g_addr = nullptr;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;

bool g_hookInstalled = false;
BYTE g_origCallBytes[5] = {};
BYTE g_hookCallBytes[5] = {};
RenderEffectsFn g_origRenderEffects = nullptr;
uint32_t g_frameCounter = 0;
bool g_firstSampleLogged = false;

void LogLine(const char* text) {
    if (g_logFile == INVALID_HANDLE_VALUE)
        return;
    AcquireSRWLockExclusive(&g_logLock);
    DWORD written = 0;
    WriteFile(g_logFile, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
    WriteFile(g_logFile, "\r\n", 2, &written, nullptr);
    ReleaseSRWLockExclusive(&g_logLock);
}

void Logf(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    const int n = std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n > 0)
        LogLine(buf);
}

void OpenProbeLog() {
    wchar_t path[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameW(g_selfModule, path, _countof(path));
    if (len == 0 || len >= _countof(path))
        return;
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (!slash)
        return;
    if (wcscpy_s(slash + 1, _countof(path) - static_cast<size_t>(slash + 1 - path), L"VCGhostRaceProbe.log") != 0)
        return;
    g_logFile = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void LogLoadedModulesAndCwd() {
    wchar_t cwd[MAX_PATH] = {};
    const DWORD cwdLen = GetCurrentDirectoryW(_countof(cwd), cwd);
    if (cwdLen > 0 && cwdLen < _countof(cwd)) {
        char utf8[MAX_PATH * 3] = {};
        WideCharToMultiByte(CP_UTF8, 0, cwd, -1, utf8, static_cast<int>(sizeof(utf8)), nullptr, nullptr);
        Logf("CWD=%s", utf8);
    }

    const wchar_t* interesting[] = {
        L"ddraw.dll",
        L"dinput8.dll",
        L"d3d8.dll",
        L"SpeedrunSilentPatchVC.asi",
        L"zz_VC-LocalUserFiles.asi",
    };
    for (const wchar_t* name : interesting) {
        HMODULE mod = GetModuleHandleW(name);
        Logf("Module %-28ls loaded=%d handle=0x%p", name, mod ? 1 : 0, mod);
    }
}

struct SigCheck {
    const char* name;
    DWORD addr;
    size_t len;
    BYTE bytes[8];
};

bool VerifySignatures(const vcgr::AddrTable& a) {
    const SigCheck checks[] = {
        { "CallSite RenderEffects",      a.callSiteRenderEffects, 5, { 0xE8, 0xBC, 0x04, 0x00, 0x00 } },
        { "CallSite DrawFonts2d",        a.callSiteDrawFonts2d,   5, { 0xE8, 0x63, 0xAA, 0x0A, 0x00 } },
        { "GetIsLineOfSightClear",       a.getIsLineOfSightClear, 8, { 0x53, 0x56, 0x57, 0x55, 0x81, 0xEC, 0x60, 0x02 } },
        { "CSprite::CalcScreenCoors",    a.calcScreenCoors,       8, { 0x53, 0x56, 0x57, 0xD9, 0x05, 0x3C, 0x55, 0x97 } },
        { "CFont::SetDropShadowPos",     a.fontSetDropShadowPos,  8, { 0x8B, 0x44, 0x24, 0x04, 0x66, 0xA3, 0x6C, 0xC8 } },
        { "CFont::SetDropColor",         a.fontSetDropColor,      8, { 0x53, 0x83, 0xEC, 0x10, 0x8B, 0x5C, 0x24, 0x18 } },
        { "CFont::SetFontStyle",         a.fontSetFontStyle,      8, { 0x0F, 0xBF, 0x44, 0x24, 0x04, 0x83, 0xF8, 0x04 } },
        { "CFont::SetColor",             a.fontSetColor,          8, { 0x53, 0x83, 0xEC, 0x10, 0x8B, 0x5C, 0x24, 0x18 } },
        { "CFont::SetScale",             a.fontSetScale,          8, { 0xD9, 0x44, 0x24, 0x04, 0xD9, 0x1D, 0x30, 0xC8 } },
        { "CFont::DrawFonts",            a.fontDrawFonts,         6, { 0xE8, 0x8B, 0x11, 0x00, 0x00, 0xC3 } },
        { "CFont::PrintString_w",        a.fontPrintStringW,      8, { 0x53, 0x83, 0xEC, 0x10, 0x8B, 0x5C, 0x24, 0x20 } },
        { "RpClumpRender",               a.rpClumpRender,         8, { 0x8B, 0x44, 0x24, 0x04, 0x53, 0x55, 0x56, 0x8B } },
        { "RpClumpDestroy",              a.rpClumpDestroy,        8, { 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x10, 0x57 } },
        { "RwRenderStateSet",            a.rwRenderStateSet,      8, { 0xA1, 0xC8, 0x40, 0x78, 0x00, 0x83, 0xEC, 0x08 } },
        { "RwFrameGetLTM",               a.rwFrameGetLTM,         8, { 0x56, 0x8B, 0x74, 0x24, 0x08, 0x8B, 0x86, 0xA0 } },
    };

    bool allOk = true;
    for (const SigCheck& c : checks) {
        const bool ok = vcgr::MatchesBytes(c.addr, c.bytes, c.len);
        Logf("Sig %-26s @ 0x%08lX : %s", c.name, c.addr, ok ? "OK" : "MISMATCH");
        if (!ok) {
            const auto* actual = reinterpret_cast<const BYTE*>(c.addr);
            Logf("   actual: %02X %02X %02X %02X %02X %02X %02X %02X",
                actual[0], actual[1], actual[2], actual[3],
                actual[4], actual[5], actual[6], actual[7]);
            allOk = false;
        }
    }
    return allOk;
}

bool WriteProtectedBytes(BYTE* dst, const BYTE* src, size_t len) {
    DWORD oldProt = 0;
    if (!VirtualProtect(dst, len, PAGE_EXECUTE_READWRITE, &oldProt))
        return false;
    std::memcpy(dst, src, len);
    FlushInstructionCache(GetCurrentProcess(), dst, len);
    DWORD ignored = 0;
    VirtualProtect(dst, len, oldProt, &ignored);
    return true;
}

void SampleReadOnlyTelemetry() {
    if (!g_addr)
        return;

    const int32_t gameState = *reinterpret_cast<const int32_t*>(g_addr->gGameState);
    const int32_t currArea = *reinterpret_cast<const int32_t*>(g_addr->currArea);
    const uint8_t cutscene = *reinterpret_cast<const uint8_t*>(g_addr->cutsceneRunning);
    const uint8_t userPause = *reinterpret_cast<const uint8_t*>(g_addr->timerUserPause);
    const uint8_t codePause = *reinterpret_cast<const uint8_t*>(g_addr->timerCodePause);
    const uint8_t menuActive = *reinterpret_cast<const uint8_t*>(g_addr->menuManager + vcgr::offsets::kMenuActive);
    const uint32_t timerMs = *reinterpret_cast<const uint32_t*>(g_addr->timerMs);

    const auto* pcjInfo = reinterpret_cast<const BYTE*>(
        g_addr->streamingInfo + 191u * vcgr::offsets::kStreamingInfoStride);
    const uint8_t pcjLoadState = pcjInfo[vcgr::offsets::kStreamingInfoLoadState];

    if (gameState != g_addr->playingGameState) {
        Logf("Frame=%u state=%d (not playing) menu=%u pause=%u/%u cutscene=%u timer=%u pcjState=%u",
            g_frameCounter, gameState, menuActive, userPause, codePause, cutscene, timerMs, pcjLoadState);
        return;
    }

    auto findPed = reinterpret_cast<FindPlayerPedFn>(g_addr->findPlayerPed);
    auto findVeh = reinterpret_cast<FindPlayerVehicleFn>(g_addr->findPlayerVehicle);
    void* ped = findPed();
    if (!ped) {
        Logf("Frame=%u state=%d ped=null", g_frameCounter, gameState);
        return;
    }

    const auto* pb = reinterpret_cast<const BYTE*>(ped);
    const auto* pos = reinterpret_cast<const CVector*>(pb + vcgr::offsets::kEntityMatrixPos);
    const auto* vel = reinterpret_cast<const CVector*>(pb + vcgr::offsets::kPhysicalMoveSpeed);
    const void* rwObj = *reinterpret_cast<const void* const*>(pb + vcgr::offsets::kEntityRwObject);
    const uint8_t pedArea = pb[vcgr::offsets::kEntityAreaCode];
    const uint8_t wepSlot = pb[vcgr::offsets::kPedCurrentWeapon];
    const bool inVeh = pb[vcgr::offsets::kPedInVehicle] != 0;
    int32_t wepType = -1;
    if (wepSlot < 10) {
        wepType = *reinterpret_cast<const int32_t*>(
            pb + vcgr::offsets::kPedWeapons + wepSlot * vcgr::offsets::kWeaponStride + vcgr::offsets::kWeaponType);
    }

    // Read-only screen projection & LOS smoke check above player's head.
    CVector head = { pos->x, pos->y, pos->z + 1.0f };
    CVector camProbe = { pos->x + 5.0f, pos->y, pos->z + 2.0f };
    CVector screen = {};
    float w = 0.0f, h = 0.0f;
    auto calcScreen = reinterpret_cast<CalcScreenCoorsFn>(g_addr->calcScreenCoors);
    const bool onScreen = calcScreen(head, &screen, &w, &h, false);
    auto losFn = reinterpret_cast<GetIsLOSClearFn>(g_addr->getIsLineOfSightClear);
    const bool losClear = losFn(camProbe, head, true, false, false, false, false, false, false);

    if (!g_firstSampleLogged) {
        g_firstSampleLogged = true;
        LogLoadedModulesAndCwd();
    }

    Logf("Frame=%u t=%u state=%d area=%d/%u menu=%u pause=%u/%u cut=%u pos=(%.2f,%.2f,%.2f) vel=(%.2f,%.2f,%.2f) rw=0x%p wepSlot=%u wepType=%d inVeh=%d pcjState=%u scr=(%d %.1f,%.1f) los=%d",
        g_frameCounter, timerMs, gameState, currArea, pedArea, menuActive, userPause, codePause, cutscene,
        pos->x, pos->y, pos->z, vel->x, vel->y, vel->z, rwObj, wepSlot, wepType, inVeh ? 1 : 0, pcjLoadState,
        onScreen ? 1 : 0, screen.x, screen.y, losClear ? 1 : 0);

    void* veh = findVeh();
    if (veh) {
        const auto* vb = reinterpret_cast<const BYTE*>(veh);
        const int16_t modelId = *reinterpret_cast<const int16_t*>(vb + vcgr::offsets::kEntityModelIndex);
        const uint8_t c1 = vb[vcgr::offsets::kVehPrimaryColor];
        const uint8_t c2 = vb[vcgr::offsets::kVehSecondaryColor];
        const float steer = *reinterpret_cast<const float*>(vb + vcgr::offsets::kVehSteerAngle);
        const float hp = *reinterpret_cast<const float*>(vb + vcgr::offsets::kVehHealth);
        const uint8_t lightsOn = (vb[vcgr::offsets::kVehFlagsByte0] & vcgr::offsets::kVehFlagLightsOn) ? 1 : 0;
        const uint8_t siren = vb[vcgr::offsets::kVehSirenOrAlarm];
        const uint32_t vehClass = *reinterpret_cast<const uint32_t*>(vb + vcgr::offsets::kVehClass);
        Logf("  Veh model=%d class=%u col=%u/%u steer=%.3f hp=%.1f lights=%u siren=%u",
            modelId, vehClass, c1, c2, steer, hp, lightsOn, siren);
    }
}

void __cdecl RenderEffectsDetour() {
    if (g_origRenderEffects)
        g_origRenderEffects();
    ++g_frameCounter;
    if (g_frameCounter == 1 || (g_frameCounter % 60) == 0) {
        SampleReadOnlyTelemetry();
    }
}

bool InstallHook() {
    BYTE* site = reinterpret_cast<BYTE*>(g_addr->callSiteRenderEffects);
    std::memcpy(g_origCallBytes, site, 5);
    if (std::memcmp(g_origCallBytes, g_addr->expectedCallRenderEffects, 5) != 0) {
        LogLine("ERROR: call site bytes changed before hook install; skipping hook.");
        return false;
    }

    const int32_t relOrig = *reinterpret_cast<const int32_t*>(g_origCallBytes + 1);
    g_origRenderEffects = reinterpret_cast<RenderEffectsFn>(site + 5 + relOrig);

    g_hookCallBytes[0] = 0xE8;
    const int32_t relNew = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&RenderEffectsDetour) - reinterpret_cast<uintptr_t>(site + 5));
    std::memcpy(g_hookCallBytes + 1, &relNew, 4);

    if (!WriteProtectedBytes(site, g_hookCallBytes, 5)) {
        LogLine("ERROR: VirtualProtect failed while installing hook.");
        return false;
    }
    g_hookInstalled = true;
    Logf("Installed read-only RenderEffects call-site hook @ 0x%08lX -> orig 0x%p",
        g_addr->callSiteRenderEffects, g_origRenderEffects);
    return true;
}

void RemoveHook() {
    if (!g_hookInstalled || !g_addr)
        return;
    BYTE* site = reinterpret_cast<BYTE*>(g_addr->callSiteRenderEffects);
    if (std::memcmp(site, g_hookCallBytes, 5) == 0) {
        WriteProtectedBytes(site, g_origCallBytes, 5);
        LogLine("Removed RenderEffects hook cleanly.");
    }
    g_hookInstalled = false;
}

void InitProbe() {
    OpenProbeLog();
    LogLine("VCGhostRace Phase 0 read-only smoke probe starting...");
    LogLoadedModulesAndCwd();

    g_addr = vcgr::DetectGameAddrs();
    if (!g_addr) {
        LogLine("ERROR: Unsupported GTA Vice City executable (expected JP 0x40758BC6, SizeOfImage 0x00810000).");
        return;
    }
    Logf("Detected JP 2004 (PE timestamp 0x%08lX, SizeOfImage 0x%08lX)",
        g_addr->peTimestamp, g_addr->sizeOfImage);

    const bool sigsOk = VerifySignatures(*g_addr);
    Logf("Signature verification summary: %s", sigsOk ? "ALL OK" : "SOME MISMATCHED");
    if (sigsOk) {
        InstallHook();
    }
}

} // namespace

BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_selfModule = module;
        DisableThreadLibraryCalls(module);
        InitProbe();
    } else if (reason == DLL_PROCESS_DETACH) {
        RemoveHook();
        if (g_logFile != INVALID_HANDLE_VALUE) {
            LogLine("Probe detached.");
            CloseHandle(g_logFile);
            g_logFile = INVALID_HANDLE_VALUE;
        }
    }
    return TRUE;
}
