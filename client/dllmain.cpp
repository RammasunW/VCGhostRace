// VCGhostRace client ASI entry point (Phase 1).

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <process.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "../shared/config_util.h"
#include "../shared/hotkey.h"
#include "addr_table.h"
#include "client_config.h"
#include "ghost_render.h"
#include "lobby_window.h"
#include "net_client.h"
#include "ui_window.h"

namespace {

HMODULE g_selfModule = nullptr;
std::wstring g_asiDir;
std::wstring g_iniPath;
std::wstring g_logPath;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;

vcgr::ClientConfig g_cfg;
SRWLOCK g_cfgLock = SRWLOCK_INIT;
vcgr::NetClient g_net;
vcgr::GhostRenderer g_renderer;
vcgr::UiWindow g_ui;
vcgr::LobbyWindow g_lobby;

HANDLE g_hotkeyThread = nullptr;
HANDLE g_stopEvent = nullptr;
std::atomic<bool> g_initialized{ false };
std::atomic<bool> g_exportedOnQuit{ false };

void Log(const char* text) {
    if (g_logFile == INVALID_HANDLE_VALUE)
        return;
    AcquireSRWLockExclusive(&g_logLock);
    DWORD written = 0;
    WriteFile(g_logFile, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
    WriteFile(g_logFile, "\r\n", 2, &written, nullptr);
    ReleaseSRWLockExclusive(&g_logLock);
}

void ExportRaceLogOnce() {
    bool expected = false;
    if (!g_exportedOnQuit.compare_exchange_strong(expected, true))
        return;
    const vcgr::RaceStateView rs = g_net.GetRaceState(GetTickCount64());
    std::vector<vcgr::LobbyEventItem> events;
    g_net.GetLobbyEvents(events);
    std::wstring exportedName;
    AcquireSRWLockShared(&g_cfgLock);
    const vcgr::LanguageMode lang = g_cfg.language;
    ReleaseSRWLockShared(&g_cfgLock);
    if (vcgr::ExportRaceLogTxt(g_asiDir, lang, rs, events, exportedName)) {
        char buf[192];
        std::snprintf(buf, sizeof(buf), "Exported scoreboard log: %s", vcgr::WideToUtf8(exportedName).c_str());
        Log(buf);
    }
}

void ApplyConfig(const vcgr::ClientConfig& cfg) {
    AcquireSRWLockExclusive(&g_cfgLock);
    g_cfg = cfg;
    ReleaseSRWLockExclusive(&g_cfgLock);
    g_renderer.SetConfig(cfg);
    g_net.UpdateIdentity(cfg.nickname, cfg.skinId);
    g_net.SetLoopback(cfg.loopbackEnabled, cfg.loopbackDelayMs);
    g_lobby.SetLanguage(cfg.language);
}

void SaveCurrentConfig() {
    AcquireSRWLockShared(&g_cfgLock);
    const vcgr::ClientConfig copy = g_cfg;
    ReleaseSRWLockShared(&g_cfgLock);
    vcgr::SaveClientConfig(g_iniPath, copy);
}

bool IsGameOrPanelFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg)
        return false;
    if (fg == g_ui.GetHwnd() || fg == g_lobby.GetHwnd())
        return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

bool IsTypingInPanelEdit() {
    HWND fg = GetForegroundWindow();
    if (fg != g_ui.GetHwnd() && fg != g_lobby.GetHwnd())
        return false;
    if (fg == g_ui.GetHwnd() && !g_ui.IsVisible())
        return false;
    if (fg == g_lobby.GetHwnd() && !g_lobby.IsVisible())
        return false;
    GUITHREADINFO gti{};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(GetWindowThreadProcessId(fg, nullptr), &gti) || !gti.hwndFocus)
        return false;
    wchar_t cls[32] = {};
    if (GetClassNameW(gti.hwndFocus, cls, 32) > 0 && _wcsicmp(cls, L"Edit") == 0) {
        // Read-only multiline edits in Lobby window should not swallow F7/F9 hotkeys.
        if (fg == g_lobby.GetHwnd())
            return false;
        return true;
    }
    return false;
}

unsigned __stdcall HotkeyThreadProc(void*) {
    bool prevPanel = false;
    bool prevGhosts = false;
    bool prevNametags = false;
    bool prevLobby = false;
    bool prevFinish = false;
    while (WaitForSingleObject(g_stopEvent, 25) == WAIT_TIMEOUT) {
        if (!IsGameOrPanelFocused()) {
            prevPanel = prevGhosts = prevNametags = prevLobby = prevFinish = false;
            g_renderer.SetProgressOverlayHeld(false);
            continue;
        }
        AcquireSRWLockShared(&g_cfgLock);
        const vcgr::HotkeyCombo hkPanel = g_cfg.hkTogglePanel;
        const vcgr::HotkeyCombo hkGhosts = g_cfg.hkToggleGhosts;
        const vcgr::HotkeyCombo hkNametags = g_cfg.hkCycleNametags;
        const vcgr::HotkeyCombo hkLobby = g_cfg.hkToggleLobby;
        const vcgr::HotkeyCombo hkFinish = g_cfg.hkToggleFinish;
        const vcgr::HotkeyCombo hkProgress = g_cfg.hkHoldProgress;
        ReleaseSRWLockShared(&g_cfgLock);

        const bool typing = IsTypingInPanelEdit();
        const bool curPanel = !typing && vcgr::IsHotkeyPressedNow(hkPanel);
        const bool curGhosts = !typing && vcgr::IsHotkeyPressedNow(hkGhosts);
        const bool curNametags = !typing && vcgr::IsHotkeyPressedNow(hkNametags);
        const bool curLobby = !typing && vcgr::IsHotkeyPressedNow(hkLobby);
        const bool curFinish = !typing && vcgr::IsHotkeyPressedNow(hkFinish);
        const bool curProgress = !typing && vcgr::IsHotkeyPressedNow(hkProgress);
        g_renderer.SetProgressOverlayHeld(curProgress);

        if (curPanel && !prevPanel) {
            g_ui.ToggleVisible();
        }
        if (curLobby && !prevLobby) {
            g_lobby.ToggleVisible();
        }
        if (curFinish && !prevFinish) {
            g_net.QueueRaceCommand(vcgr::RaceCmdKind::ToggleFinish, 0);
        }
        if (curGhosts && !prevGhosts) {
            vcgr::ClientConfig updated{};
            g_renderer.ToggleGhosts(updated);
            ApplyConfig(updated);
            g_ui.SyncFromConfig(updated);
        }
        if (curNametags && !prevNametags) {
            vcgr::ClientConfig updated{};
            g_renderer.CycleNametagMode(updated);
            ApplyConfig(updated);
            g_ui.SyncFromConfig(updated);
        }
        prevPanel = curPanel;
        prevGhosts = curGhosts;
        prevNametags = curNametags;
        prevLobby = curLobby;
        prevFinish = curFinish;
    }
    return 0;
}

void Startup() {
    g_asiDir = vcgr::GetModuleDirectoryW(g_selfModule);
    g_iniPath = vcgr::JoinPathW(g_asiDir, L"VCGhostRace.ini");
    g_logPath = vcgr::JoinPathW(g_asiDir, L"VCGhostRace.log");
    g_logFile = CreateFileW(g_logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    Log("VCGhostRace starting...");
    const vcgr::AddrTable* addr = vcgr::DetectGameAddrs();
    if (!addr) {
        Log("ERROR: Unsupported GTA Vice City executable (expected JP 0x40758BC6 or INTL 1.0 0x504D6947).");
        return;
    }

    vcgr::LoadClientConfig(g_iniPath, g_cfg);
    g_net.SetGameVersion(static_cast<uint16_t>(addr->version));
    g_net.SetLoopback(g_cfg.loopbackEnabled, g_cfg.loopbackDelayMs);
    g_net.UpdateIdentity(g_cfg.nickname, g_cfg.skinId);

    const std::wstring gameDir = vcgr::GetModuleDirectoryW(nullptr);
    g_renderer.SetBeforeQuitCallback(&ExportRaceLogOnce);
    if (!g_renderer.Install(addr, &g_net, g_cfg, gameDir, &Log)) {
        Log("ERROR: Signature check or hook install failed; plugin disabled.");
        return;
    }

    g_net.Start();

    vcgr::UiCallbacks cbs{};
    cbs.onConfigChanged = [](const vcgr::ClientConfig& updated) { ApplyConfig(updated); };
    cbs.onSaveConfig = []() { SaveCurrentConfig(); };
    cbs.onConnect = [](const vcgr::ClientConfig& cfg) {
        ApplyConfig(cfg);
        g_net.RequestConnect(cfg.host, cfg.port, cfg.nickname, cfg.skinId);
    };
    cbs.onDisconnect = []() { g_net.RequestDisconnect(); };
    cbs.onOpenLobby = []() { g_lobby.ToggleVisible(); };
    cbs.getNetStatus = []() { return g_net.GetStatus(); };

    if (!g_ui.Start(g_selfModule, g_cfg, std::move(cbs))) {
        Log("WARNING: Settings window failed to start.");
    }

    vcgr::LobbyCallbacks lcbs{};
    lcbs.getNetStatus = []() { return g_net.GetStatus(); };
    lcbs.getRaceState = [](uint64_t nowMs) { return g_net.GetRaceState(nowMs); };
    lcbs.getLobbyEvents = [](std::vector<vcgr::LobbyEventItem>& out) { g_net.GetLobbyEvents(out); };
    lcbs.getLobbyEventSeq = []() { return g_net.GetLobbyEventSeq(); };
    lcbs.sendRaceCommand = [](vcgr::RaceCmdKind cmd, uint8_t arg) { g_net.QueueRaceCommand(cmd, arg); };
    lcbs.onOpenSettings = []() { g_ui.ToggleVisible(); };
    lcbs.getExportDir = []() { return g_asiDir; };

    if (!g_lobby.Start(g_selfModule, g_cfg.language, std::move(lcbs))) {
        Log("WARNING: Lobby window failed to start.");
    }

    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_hotkeyThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &HotkeyThreadProc, nullptr, 0, nullptr));
    g_initialized.store(true);
    Log(addr->version == vcgr::GameVersion::INTL
        ? "VCGhostRace initialized cleanly (INTL 1.0, proto v5)."
        : "VCGhostRace initialized cleanly (JP 2004, proto v5).");
}

void Shutdown(bool processTerminating) {
    if (!g_initialized.load())
        return;
    g_initialized.store(false);

    // Fallback export if ShutdownRenderWare did not already trigger it.
    if (!processTerminating)
        ExportRaceLogOnce();

    g_net.RequestDisconnect();
    if (g_stopEvent)
        SetEvent(g_stopEvent);
    if (!processTerminating && g_hotkeyThread) {
        WaitForSingleObject(g_hotkeyThread, 1000);
    }
    if (g_hotkeyThread) {
        CloseHandle(g_hotkeyThread);
        g_hotkeyThread = nullptr;
    }
    if (g_stopEvent) {
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
    }
    g_lobby.Stop(!processTerminating);
    g_ui.Stop(!processTerminating);
    g_net.Stop(!processTerminating);
    // Always skip RpClumpDestroy/RwTexDictDestroy on DLL_PROCESS_DETACH:
    // quitting from menu runs CGame::ShutdownRenderWare() before ASI unload.
    g_renderer.Remove(false);
    Log("VCGhostRace detached cleanly.");
    if (g_logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_logFile);
        g_logFile = INVALID_HANDLE_VALUE;
    }
}

} // namespace

BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_selfModule = module;
        DisableThreadLibraryCalls(module);
        Startup();
    } else if (reason == DLL_PROCESS_DETACH) {
        Shutdown(reserved != nullptr);
    }
    return TRUE;
}
