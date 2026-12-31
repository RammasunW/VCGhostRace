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
    const wchar_t* lblProgOverlayMode;
    const wchar_t* pmHold;
    const wchar_t* pmAlwaysBottomRight;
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
    const wchar_t* lblHkLobby;
    const wchar_t* lblHkFinish;
    const wchar_t* lblHkProgress;
    const wchar_t* btnConnect;
    const wchar_t* btnDisconnect;
    const wchar_t* btnSave;
    const wchar_t* btnClose;
    const wchar_t* btnOpenLobby;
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
    // Lobby / scoreboard window
    const wchar_t* lobbyTitle;
    const wchar_t* lobbyPhaseIdle;
    const wchar_t* lobbyPhaseCountdownFmt;
    const wchar_t* lobbyPhaseRunningFmt;
    const wchar_t* lobbyPhasePausedSuffix;
    const wchar_t* lobbyPhaseOffline;
    const wchar_t* lobbyHostTag;
    const wchar_t* lobbyHeaderScore;
    const wchar_t* lobbyStatusReady;
    const wchar_t* lobbyStatusNotReady;
    const wchar_t* lobbyStatusInProgress;
    const wchar_t* lobbyStatusDQ;
    const wchar_t* lobbyBtnReady;
    const wchar_t* lobbyBtnUnready;
    const wchar_t* lobbyBtnFinish;
    const wchar_t* lobbyBtnUndoFinish;
    const wchar_t* lobbyBtnResetHost;
    const wchar_t* lobbyBtnVoteResetFmt;
    const wchar_t* lobbyBtnSettings;
    const wchar_t* lobbyBtnExport;
    const wchar_t* lobbyLblLog;
    const wchar_t* lobbyExportedFmt;
    // Event templates (ASCII nickname + untranslated mission name)
    const wchar_t* evtJoinFmt;
    const wchar_t* evtLeaveFmt;
    const wchar_t* evtMissionStartFmt;
    const wchar_t* evtWastedFmt;
    const wchar_t* evtBustedFmt;
    const wchar_t* evtFinishFmt;
    const wchar_t* evtUndoFinishFmt;
    const wchar_t* evtDqFmt;
    const wchar_t* evtCountdownStart;
    const wchar_t* evtCountdownCancel;
    const wchar_t* evtRaceStart;
    const wchar_t* evtRaceReset;
    const wchar_t* evtResetVoteFmt;
};

inline constexpr UiStrings kStringsEn = {
    L"VCGhostRace — Settings & Connection",
    L"Connection (JP / INTL 1.0)",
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
    L"Progress Overlay:",
    L"Hold hotkey (default F5)",
    L"Always shown (bottom-right)",
    L"Show ghosts",
    L"Local loopback self-ghost (solo test)",
    L"Language:",
    L"Auto (System)",
    L"English",
    L"简体中文",
    L"Hotkeys (supports Ctrl+, Alt+, Shift+)",
    L"Settings panel:",
    L"Toggle ghosts:",
    L"Cycle nametag mode:",
    L"Lobby / scoreboard:",
    L"Finish / undo run:",
    L"Progress overlay (hold):",
    L"Connect",
    L"Disconnect",
    L"Save INI",
    L"Hide",
    L"Lobby",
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
    L"VCGhostRace — Lobby & Scoreboard",
    L"Lobby (waiting for everyone to Ready)",
    L"Starting new game in %u...",
    L"Race in progress | Time: %S",
    L" (PAUSED)",
    L"Disconnected — connect in Settings (F8).",
    L" [HOST]",
    L"Name\tTime",
    L"READY",
    L"NOT READY",
    L"IN PROGRESS",
    L"DQ",
    L"Ready",
    L"Unready",
    L"Finish Run",
    L"Undo Finish",
    L"Reset Race",
    L"Vote Reset (%u/%u)",
    L"Settings",
    L"Export TXT",
    L"Lobby Messages:",
    L"Exported: %s",
    L"%s joined the lobby.",
    L"%s left the lobby.",
    L"%s started %s",
    L"%s is wasted.",
    L"%s is busted.",
    L"%s finished the run (%S).",
    L"%s undid finish (back IN PROGRESS).",
    L"%s was disqualified (DQ).",
    L"Everyone is ready! Starting in 10 seconds...",
    L"Countdown cancelled.",
    L"GO! Race started!",
    L"Race reset to lobby.",
    L"%s voted to reset (%u/%u).",
};

inline constexpr UiStrings kStringsZhCN = {
    L"VCGhostRace — 设置与连接",
    L"连接设置（日版 JP / 国际版 INTL 1.0）",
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
    L"进度浮窗模式：",
    L"按住快捷键显示（默认 F5）",
    L"始终显示（右下角小字）",
    L"显示幽灵",
    L"本地回环测试幽灵（单人测试用）",
    L"界面语言：",
    L"自动（跟随系统）",
    L"English",
    L"简体中文",
    L"快捷键（支持 Ctrl+、Alt+、Shift+ 组合）",
    L"设置窗口：",
    L"开关幽灵显示：",
    L"切换昵称模式：",
    L"大厅/计分板：",
    L"完赛/撤销完赛：",
    L"进度浮窗（按住）：",
    L"连接",
    L"断开",
    L"保存配置",
    L"隐藏",
    L"大厅",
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
    L"VCGhostRace — 大厅与计分板",
    L"大厅（等待所有玩家准备）",
    L"倒计时 %u 秒后开始新游戏...",
    L"比赛进行中 | 用时：%S",
    L"（已暂停）",
    L"未连接 — 请先在设置面板（F8）连接服务器。",
    L" [房主]",
    L"Name\tTime",
    L"已准备",
    L"未准备",
    L"IN PROGRESS",
    L"DQ",
    L"准备",
    L"取消准备",
    L"宣布完赛",
    L"撤销完赛",
    L"重置比赛",
    L"投票重置 (%u/%u)",
    L"设置",
    L"导出 TXT",
    L"大厅消息：",
    L"已导出：%s",
    L"%s 加入了大厅。",
    L"%s 离开了大厅。",
    L"%s 开始了任务 %s",
    L"%s 挂了 (Wasted)。",
    L"%s 被捕了 (Busted)。",
    L"%s 完成了比赛（%S）。",
    L"%s 撤销了完赛（继续比赛）。",
    L"%s 失去资格 (DQ)。",
    L"全员已准备！10 秒后自动开始新游戏...",
    L"倒计时已取消。",
    L"GO! 比赛开始！",
    L"比赛已重置到大厅。",
    L"%s 投票重置比赛（%u/%u）。",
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
