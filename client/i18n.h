#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstring>

namespace vcgr {

enum class LanguageMode : int {
    Auto = 0,
    English = 1,
    ZhCN = 2,
};

struct UiStrings {
    const wchar_t* windowTitle;
    const wchar_t* grpConnection;
    const wchar_t* lblHost;
    const wchar_t* lblPort;
    const wchar_t* lblNickname;
    const wchar_t* lblSkin;
    const wchar_t* grpDisplay;
    const wchar_t* lblOpacity;
    const wchar_t* lblNametagMode;
    const wchar_t* nmHidden;
    const wchar_t* nmWithin100;
    const wchar_t* nmAlways;
    const wchar_t* chkGhostsEnabled;
    const wchar_t* chkLoopback;
    const wchar_t* lblLanguage;
    const wchar_t* langAuto;
    const wchar_t* langEn;
    const wchar_t* langZhCN;
    const wchar_t* grpHotkeys;
    const wchar_t* lblHkPanel;
    const wchar_t* lblHkGhosts;
    const wchar_t* lblHkNametags;
    const wchar_t* btnConnect;
    const wchar_t* btnDisconnect;
    const wchar_t* btnSave;
    const wchar_t* btnClose;
    const wchar_t* statusDisconnected;
    const wchar_t* statusConnecting;
    const wchar_t* statusConnectedFmt;
    const wchar_t* statusRejectedVer;
    const wchar_t* statusRejectedGameVer;
    const wchar_t* statusRejectedFull;
    const wchar_t* statusRejectedBad;
    const wchar_t* statusTimeout;
    const wchar_t* statusBadAddr;
    const wchar_t* statusSaved;
    const wchar_t* statusBadHotkey;
    const wchar_t* statusReplayHint;
};

inline constexpr UiStrings kStringsEn = {
    L"VCGhostRace — Settings & Connection",
    L"Connection (JP 2004)",
    L"Server IP / Host:",
    L"UDP Port:",
    L"Nickname (ASCII):",
    L"Race Ped Skin:",
    L"Ghost & Nametag Display",
    L"Opacity:",
    L"Nametag Mode:",
    L"Hidden behind walls",
    L"Behind walls within 100 units",
    L"Always visible anywhere",
    L"Show ghosts",
    L"Local loopback self-ghost (solo test)",
    L"Language:",
    L"Auto (System)",
    L"English",
    L"简体中文",
    L"Hotkeys (supports Ctrl+, Alt+, Shift+)",
    L"Toggle panel:",
    L"Toggle ghosts:",
    L"Cycle nametag mode:",
    L"Connect",
    L"Disconnect",
    L"Save INI",
    L"Hide",
    L"Status: Disconnected",
    L"Status: Connecting...",
    L"Connected | Slot %u | %u/%u racers | %u Hz | RTT %u ms",
    L"Rejected: protocol version mismatch.",
    L"Rejected: game version mismatch (JP vs INTL).",
    L"Rejected: room is full.",
    L"Rejected: server reported bad packet.",
    L"Disconnected: server timed out.",
    L"Error: invalid server address or port.",
    L"Settings saved to VCGhostRace.ini.",
    L"Invalid hotkey syntax (example: F8 or Ctrl+Shift+G).",
    L"Note: F1-F3 are reserved for Vice City replays.",
};

inline constexpr UiStrings kStringsZhCN = {
    L"VCGhostRace — 设置与连接",
    L"连接设置（日版 JP）",
    L"服务器 IP / 域名：",
    L"UDP 端口：",
    L"昵称（ASCII 英文）：",
    L"竞速人物皮肤：",
    L"幽灵与昵称显示",
    L"不透明度：",
    L"昵称穿墙模式：",
    L"被墙体遮挡时隐藏",
    L"100 单位内可穿墙显示",
    L"任意距离始终显示",
    L"显示幽灵",
    L"本地回环测试幽灵（单人测试用）",
    L"界面语言：",
    L"自动（跟随系统）",
    L"English",
    L"简体中文",
    L"快捷键（支持 Ctrl+、Alt+、Shift+ 组合）",
    L"打开/隐藏窗口：",
    L"开关幽灵显示：",
    L"切换昵称模式：",
    L"连接",
    L"断开",
    L"保存配置",
    L"隐藏",
    L"状态：未连接",
    L"状态：正在连接...",
    L"已连接 | 槽位 %u | %u/%u 人 | %u Hz | 延迟 %u ms",
    L"连接被拒绝：协议版本不匹配。",
    L"连接被拒绝：游戏版本不匹配（JP 与 INTL 不可混联）。",
    L"连接被拒绝：房间已满。",
    L"连接被拒绝：数据包格式无效。",
    L"已断开：连接超时。",
    L"错误：服务器地址或端口无效。",
    L"配置已保存到 VCGhostRace.ini。",
    L"热键格式无效（示例：F8 或 Ctrl+Shift+G）。",
    L"提示：F1-F3 已保留给罪恶都市回放功能。",
};

inline bool IsSystemSimplifiedChinese() {
    const LANGID lang = GetUserDefaultUILanguage();
    return PRIMARYLANGID(lang) == LANG_CHINESE &&
           (SUBLANGID(lang) == SUBLANG_CHINESE_SIMPLIFIED ||
            SUBLANGID(lang) == SUBLANG_CHINESE_SINGAPORE);
}

inline const UiStrings& GetStrings(LanguageMode mode) {
    if (mode == LanguageMode::ZhCN)
        return kStringsZhCN;
    if (mode == LanguageMode::English)
        return kStringsEn;
    return IsSystemSimplifiedChinese() ? kStringsZhCN : kStringsEn;
}

inline LanguageMode ParseLanguageMode(const wchar_t* s) {
    if (!s) return LanguageMode::Auto;
    if (_wcsicmp(s, L"en") == 0) return LanguageMode::English;
    if (_wcsicmp(s, L"zh-CN") == 0 || _wcsicmp(s, L"zh") == 0 || _wcsicmp(s, L"cn") == 0)
        return LanguageMode::ZhCN;
    return LanguageMode::Auto;
}

inline const wchar_t* FormatLanguageMode(LanguageMode mode) {
    switch (mode) {
        case LanguageMode::English: return L"en";
        case LanguageMode::ZhCN: return L"zh-CN";
        default: return L"auto";
    }
}

} // namespace vcgr
