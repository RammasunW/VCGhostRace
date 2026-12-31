#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "../shared/config_util.h"
#include "../shared/hotkey.h"
#include "../shared/protocol.h"
#include "../shared/skin_catalog.h"
#include "i18n.h"

namespace vcgr {

enum class NametagMode : int {
    HiddenBehindWalls = 0,
    BehindWallsWithin100 = 1,
    AlwaysVisible = 2,
};

enum class ProgressOverlayMode : int {
    HoldHotkey = 0,
    AlwaysBottomRight = 1,
};

struct ClientConfig {
    std::string host = "127.0.0.1";
    uint16_t port = kDefaultPort;
    char nickname[kNicknameBufSize] = "Racer";
    uint16_t skinId = kDefaultSkinId;
    int opacityPercent = 45;
    NametagMode nametagMode = NametagMode::BehindWallsWithin100;
    ProgressOverlayMode progressOverlayMode = ProgressOverlayMode::HoldHotkey;
    bool ghostsEnabled = true;
    bool depthPrePass = true;
    bool loopbackEnabled = false;
    int loopbackDelayMs = 1000;
    LanguageMode language = LanguageMode::Auto;

    HotkeyCombo hkTogglePanel{ false, false, false, VK_F8 };
    HotkeyCombo hkToggleGhosts{ true, false, true, 'G' };
    HotkeyCombo hkCycleNametags{ true, false, true, 'N' };
    HotkeyCombo hkToggleLobby{ false, false, false, VK_F7 };
    HotkeyCombo hkToggleFinish{ false, false, false, VK_F9 };
    HotkeyCombo hkHoldProgress{ false, false, false, VK_F5 };
};

inline void LoadClientConfig(const std::wstring& iniPath, ClientConfig& cfg) {
    const std::wstring hostW = ReadIniStringW(iniPath.c_str(), L"Network", L"Host", L"127.0.0.1");
    cfg.host = TrimAscii(WideToUtf8(hostW));
    if (cfg.host.empty()) cfg.host = "127.0.0.1";

    const int port = ReadIniIntW(iniPath.c_str(), L"Network", L"Port", kDefaultPort);
    cfg.port = (port >= 1 && port <= 65535) ? static_cast<uint16_t>(port) : kDefaultPort;

    const std::wstring nickW = ReadIniStringW(iniPath.c_str(), L"Player", L"Nickname", L"Racer");
    SanitizeNickname(WideToUtf8(nickW).c_str(), cfg.nickname);

    const int skin = ReadIniIntW(iniPath.c_str(), L"Player", L"SkinId", kDefaultSkinId);
    cfg.skinId = SanitizeSkinId(static_cast<uint16_t>(skin));

    const int op = ReadIniIntW(iniPath.c_str(), L"Display", L"OpacityPercent", 45);
    cfg.opacityPercent = (op < 10) ? 10 : ((op > 100) ? 100 : op);

    const int nm = ReadIniIntW(iniPath.c_str(), L"Display", L"NametagMode", 1);
    cfg.nametagMode = (nm >= 0 && nm <= 2)
        ? static_cast<NametagMode>(nm)
        : NametagMode::BehindWallsWithin100;

    const int pm = ReadIniIntW(iniPath.c_str(), L"Display", L"ProgressOverlayMode", 0);
    cfg.progressOverlayMode = (pm == 1)
        ? ProgressOverlayMode::AlwaysBottomRight
        : ProgressOverlayMode::HoldHotkey;

    cfg.ghostsEnabled = ReadIniIntW(iniPath.c_str(), L"Display", L"GhostsEnabled", 1) != 0;
    cfg.depthPrePass = ReadIniIntW(iniPath.c_str(), L"Display", L"DepthPrePass", 1) != 0;
    cfg.loopbackEnabled = ReadIniIntW(iniPath.c_str(), L"Debug", L"Loopback", 0) != 0;
    const int delay = ReadIniIntW(iniPath.c_str(), L"Debug", L"LoopbackDelayMs", 1000);
    cfg.loopbackDelayMs = (delay < 100) ? 100 : ((delay > 5000) ? 5000 : delay);

    const std::wstring langW = ReadIniStringW(iniPath.c_str(), L"UI", L"Language", L"auto");
    cfg.language = ParseLanguageMode(langW.c_str());

    auto loadHk = [&](const wchar_t* key, const HotkeyCombo& fallback) -> HotkeyCombo {
        const std::wstring sW = ReadIniStringW(iniPath.c_str(), L"Hotkeys", key, L"");
        const std::string s = TrimAscii(WideToUtf8(sW));
        HotkeyCombo parsed{};
        if (!s.empty() && ParseHotkey(s, parsed))
            return parsed;
        return fallback;
    };
    cfg.hkTogglePanel = loadHk(L"TogglePanel", { false, false, false, VK_F8 });
    cfg.hkToggleGhosts = loadHk(L"ToggleGhosts", { true, false, true, 'G' });
    cfg.hkCycleNametags = loadHk(L"CycleNametags", { true, false, true, 'N' });
    cfg.hkToggleLobby = loadHk(L"ToggleLobby", { false, false, false, VK_F7 });
    cfg.hkToggleFinish = loadHk(L"ToggleFinish", { false, false, false, VK_F9 });
    cfg.hkHoldProgress = loadHk(L"HoldProgress", { false, false, false, VK_F5 });
}

inline void SaveClientConfig(const std::wstring& iniPath, const ClientConfig& cfg) {
    WriteIniStringW(iniPath.c_str(), L"Network", L"Host", Utf8ToWide(cfg.host).c_str());
    WriteIniIntW(iniPath.c_str(), L"Network", L"Port", cfg.port);
    WriteIniStringW(iniPath.c_str(), L"Player", L"Nickname", Utf8ToWide(cfg.nickname).c_str());
    WriteIniIntW(iniPath.c_str(), L"Player", L"SkinId", cfg.skinId);
    WriteIniIntW(iniPath.c_str(), L"Display", L"OpacityPercent", cfg.opacityPercent);
    WriteIniIntW(iniPath.c_str(), L"Display", L"NametagMode", static_cast<int>(cfg.nametagMode));
    WriteIniIntW(iniPath.c_str(), L"Display", L"ProgressOverlayMode", static_cast<int>(cfg.progressOverlayMode));
    WriteIniIntW(iniPath.c_str(), L"Display", L"GhostsEnabled", cfg.ghostsEnabled ? 1 : 0);
    WriteIniIntW(iniPath.c_str(), L"Display", L"DepthPrePass", cfg.depthPrePass ? 1 : 0);
    WriteIniIntW(iniPath.c_str(), L"Debug", L"Loopback", cfg.loopbackEnabled ? 1 : 0);
    WriteIniIntW(iniPath.c_str(), L"Debug", L"LoopbackDelayMs", cfg.loopbackDelayMs);
    WriteIniStringW(iniPath.c_str(), L"UI", L"Language", FormatLanguageMode(cfg.language));
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"TogglePanel", Utf8ToWide(FormatHotkey(cfg.hkTogglePanel)).c_str());
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"ToggleGhosts", Utf8ToWide(FormatHotkey(cfg.hkToggleGhosts)).c_str());
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"CycleNametags", Utf8ToWide(FormatHotkey(cfg.hkCycleNametags)).c_str());
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"ToggleLobby", Utf8ToWide(FormatHotkey(cfg.hkToggleLobby)).c_str());
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"ToggleFinish", Utf8ToWide(FormatHotkey(cfg.hkToggleFinish)).c_str());
    WriteIniStringW(iniPath.c_str(), L"Hotkeys", L"HoldProgress", Utf8ToWide(FormatHotkey(cfg.hkHoldProgress)).c_str());
}

} // namespace vcgr
