#include "lobby_window.h"

#include <CommCtrl.h>
#include <process.h>
#include <algorithm>
#include <cstdio>
#include "../shared/config_util.h"

#pragma comment(lib, "User32.lib")
#pragma comment(lib, "Gdi32.lib")

namespace vcgr {

namespace {

enum LobbyCtrlId : int {
    kIdReady = 201,
    kIdFinish,
    kIdReset,
    kIdExport,
    kIdSettings,
    kIdHide,
};

constexpr UINT kMsgToggleLobby = WM_APP + 11;
constexpr UINT kMsgSyncLang = WM_APP + 12;
constexpr UINT_PTR kTimerLobbyId = 2;
constexpr const wchar_t* kLobbyClassName = L"VCGhostRaceLobbyWnd";

void SetTextW(HWND h, const wchar_t* text) {
    if (h) SetWindowTextW(h, text);
}

HWND MakeCtrl(DWORD exStyle, const wchar_t* cls, const wchar_t* text, DWORD style,
    int x, int y, int w, int h, HWND parent, int id, HFONT font, HMODULE mod) {
    HWND ctrl = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), mod, nullptr);
    if (ctrl && font)
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return ctrl;
}

int SortRank(RaceRowStatus st) {
    switch (st) {
        case RaceRowStatus::Finished: return 0;
        case RaceRowStatus::InProgress: return 1;
        case RaceRowStatus::Ready: return 2;
        case RaceRowStatus::NotReady: return 3;
        case RaceRowStatus::DQ: return 4;
        default: return 5;
    }
}

} // namespace

std::wstring FormatLobbyEventLine(const LobbyEventItem& ev, const UiStrings& s) {
    const std::wstring nickW = Utf8ToWide(ev.nickname);
    const std::wstring textW = Utf8ToWide(ev.text);
    wchar_t body[256] = {};
    switch (ev.kind) {
        case LobbyEventKind::PlayerJoin:
            std::swprintf(body, 256, s.evtJoinFmt, nickW.c_str());
            break;
        case LobbyEventKind::PlayerLeave:
            std::swprintf(body, 256, s.evtLeaveFmt, nickW.c_str());
            break;
        case LobbyEventKind::MissionStart:
            std::swprintf(body, 256, s.evtMissionStartFmt, nickW.c_str(), textW.c_str());
            break;
        case LobbyEventKind::Wasted:
            std::swprintf(body, 256, s.evtWastedFmt, nickW.c_str());
            break;
        case LobbyEventKind::Busted:
            std::swprintf(body, 256, s.evtBustedFmt, nickW.c_str());
            break;
        case LobbyEventKind::RaceFinish: {
            char tbuf[24] = {};
            FormatRaceTimeMs(ev.timeMs, tbuf);
            std::swprintf(body, 256, s.evtFinishFmt, nickW.c_str(), tbuf);
            break;
        }
        case LobbyEventKind::RaceUndoFinish:
            std::swprintf(body, 256, s.evtUndoFinishFmt, nickW.c_str());
            break;
        case LobbyEventKind::RaceDQ:
            std::swprintf(body, 256, s.evtDqFmt, nickW.c_str());
            break;
        case LobbyEventKind::CountdownStart:
            std::swprintf(body, 256, L"%s", s.evtCountdownStart);
            break;
        case LobbyEventKind::CountdownCancel:
            std::swprintf(body, 256, L"%s", s.evtCountdownCancel);
            break;
        case LobbyEventKind::RaceStart:
            std::swprintf(body, 256, L"%s", s.evtRaceStart);
            break;
        case LobbyEventKind::RaceReset:
            std::swprintf(body, 256, L"%s", s.evtRaceReset);
            break;
        case LobbyEventKind::ResetVote: {
            const uint32_t yes = ev.timeMs >> 16;
            const uint32_t total = ev.timeMs & 0xFFFFu;
            std::swprintf(body, 256, s.evtResetVoteFmt, nickW.c_str(), yes, total);
            break;
        }
        default:
            return L"";
    }
    wchar_t line[352] = {};
    if (ev.hasRaceTime) {
        char rtBuf[24] = {};
        FormatRaceTimeMs(ev.raceTimeMs, rtBuf);
        std::swprintf(line, 352, L"[%02u:%02u:%02u] [%S] %s",
            ev.localTime.wHour, ev.localTime.wMinute, ev.localTime.wSecond, rtBuf, body);
    } else {
        std::swprintf(line, 352, L"[%02u:%02u:%02u] %s",
            ev.localTime.wHour, ev.localTime.wMinute, ev.localTime.wSecond, body);
    }
    return line;
}

std::wstring FormatScoreboardText(const RaceStateView& rs, const UiStrings& s) {
    std::vector<RaceRowView> sorted = rs.rows;
    std::stable_sort(sorted.begin(), sorted.end(), [](const RaceRowView& a, const RaceRowView& b) {
        const int ra = SortRank(a.status);
        const int rb = SortRank(b.status);
        if (ra != rb) return ra < rb;
        if (a.status == RaceRowStatus::Finished)
            return a.finishTimeMs < b.finishTimeMs;
        return _stricmp(a.nickname, b.nickname) < 0;
    });

    std::wstring out;
    out += L"Name                    Time\r\n";
    out += L"----------------------------\r\n";
    for (const RaceRowView& row : sorted) {
        std::wstring name = Utf8ToWide(row.nickname);
        if (rs.phase != RacePhase::Running && row.connected && row.slotId == rs.hostSlotId) {
            name += s.lobbyHostTag;
        }
        if (name.size() < 24)
            name.append(24 - name.size(), L' ');
        else
            name += L' ';

        std::wstring col;
        switch (row.status) {
            case RaceRowStatus::Finished: {
                char tbuf[24] = {};
                FormatRaceTimeMs(row.finishTimeMs, tbuf);
                col = Utf8ToWide(tbuf);
                break;
            }
            case RaceRowStatus::InProgress:
                col = (row.currentMission[0] != '\0')
                    ? Utf8ToWide(row.currentMission)
                    : std::wstring(s.lobbyStatusInProgress);
                break;
            case RaceRowStatus::Ready:
                col = s.lobbyStatusReady;
                break;
            case RaceRowStatus::NotReady:
                col = s.lobbyStatusNotReady;
                break;
            case RaceRowStatus::DQ:
                col = s.lobbyStatusDQ;
                break;
        }
        out += name;
        out += col;
        out += L"\r\n";
    }
    return out;
}

bool ExportRaceLogTxt(const std::wstring& dir, LanguageMode lang,
    const RaceStateView& rs, const std::vector<LobbyEventItem>& events,
    std::wstring& outFileName) {
    if (rs.rows.empty() && events.empty())
        return false;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t fname[64] = {};
    std::swprintf(fname, 64, L"Race[%04u-%02u-%02u-%02u-%02u].txt",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    outFileName = fname;

    const UiStrings& s = GetStrings(lang);
    std::wstring body = FormatScoreboardText(rs, s);
    body += L"\r\n--- Lobby Log ---\r\n";
    for (const LobbyEventItem& ev : events) {
        std::wstring line = FormatLobbyEventLine(ev, s);
        if (!line.empty()) {
            body += line;
            body += L"\r\n";
        }
    }

    const std::string utf8 = WideToUtf8(body);
    const std::wstring fullPath = JoinPathW(dir, outFileName.c_str());
    HANDLE h = CreateFileW(fullPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    static const unsigned char kBom[3] = { 0xEF, 0xBB, 0xBF };
    DWORD written = 0;
    WriteFile(h, kBom, 3, &written, nullptr);
    if (!utf8.empty()) {
        WriteFile(h, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
    CloseHandle(h);
    return true;
}

LobbyWindow::LobbyWindow() = default;

LobbyWindow::~LobbyWindow() {
    Stop();
}

bool LobbyWindow::Start(HMODULE selfModule, LanguageMode initialLang, LobbyCallbacks callbacks) {
    if (thread_)
        return true;
    selfModule_ = selfModule;
    AcquireSRWLockExclusive(&langLock_);
    lang_ = initialLang;
    ReleaseSRWLockExclusive(&langLock_);
    cb_ = std::move(callbacks);
    thread_ = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &ThreadProc, this, 0, nullptr));
    return thread_ != nullptr;
}

void LobbyWindow::Stop(bool waitForThread) {
    if (hwnd_) {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        PostMessageW(hwnd_, WM_QUIT, 0, 0);
    }
    if (waitForThread && thread_)
        WaitForSingleObject(thread_, 2000);
    if (thread_) {
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    hwnd_ = nullptr;
    if (uiFont_) { DeleteObject(uiFont_); uiFont_ = nullptr; }
    if (monoFont_) { DeleteObject(monoFont_); monoFont_ = nullptr; }
}

void LobbyWindow::ToggleVisible() {
    if (hwnd_)
        PostMessageW(hwnd_, kMsgToggleLobby, 0, 0);
}

void LobbyWindow::SetLanguage(LanguageMode lang) {
    AcquireSRWLockExclusive(&langLock_);
    lang_ = lang;
    ReleaseSRWLockExclusive(&langLock_);
    if (hwnd_)
        PostMessageW(hwnd_, kMsgSyncLang, 0, 0);
}

bool LobbyWindow::IsVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_) != FALSE;
}

unsigned __stdcall LobbyWindow::ThreadProc(void* param) {
    static_cast<LobbyWindow*>(param)->RunLoop();
    return 0;
}

void LobbyWindow::RunLoop() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &WndProc;
    wc.hInstance = selfModule_;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = kLobbyClassName;
    RegisterClassExW(&wc);

    uiFont_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    monoFont_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

    constexpr int kWinW = 520;
    constexpr int kWinH = 540;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - kWinW) / 2 + 40;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - kWinH) / 2;

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kLobbyClassName,
        L"VCGhostRace Lobby",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        sx, sy, kWinW, kWinH,
        nullptr, nullptr, selfModule_, this);
    if (!hwnd_)
        return;

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    UnregisterClassW(kLobbyClassName, selfModule_);
}

void LobbyWindow::CreateControls(HWND hwnd) {
    lblPhase_ = MakeCtrl(0, L"STATIC", L"", 0, 14, 10, 476, 22, hwnd, 0, uiFont_, selfModule_);
    edtScore_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"",
        ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        14, 34, 476, 170, hwnd, 0, monoFont_, selfModule_);

    btnReady_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 14, 212, 112, 28, hwnd, kIdReady, uiFont_, selfModule_);
    btnFinish_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 134, 212, 120, 28, hwnd, kIdFinish, uiFont_, selfModule_);
    btnReset_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 262, 212, 136, 28, hwnd, kIdReset, uiFont_, selfModule_);
    btnExport_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 406, 212, 84, 28, hwnd, kIdExport, uiFont_, selfModule_);

    lblLog_ = MakeCtrl(0, L"STATIC", L"", 0, 14, 248, 260, 20, hwnd, 0, uiFont_, selfModule_);
    edtLog_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"",
        ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        14, 270, 476, 190, hwnd, 0, uiFont_, selfModule_);

    btnSettings_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 14, 468, 120, 26, hwnd, kIdSettings, uiFont_, selfModule_);
    btnHide_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 142, 468, 100, 26, hwnd, kIdHide, uiFont_, selfModule_);
    lblInfo_ = MakeCtrl(0, L"STATIC", L"", 0, 252, 472, 238, 22, hwnd, 0, uiFont_, selfModule_);

    ApplyLanguage();
    RefreshView();
    SetTimer(hwnd, kTimerLobbyId, 200, nullptr);
}

void LobbyWindow::ApplyLanguage() {
    AcquireSRWLockShared(&langLock_);
    const LanguageMode lang = lang_;
    ReleaseSRWLockShared(&langLock_);
    const UiStrings& s = GetStrings(lang);

    SetWindowTextW(hwnd_, s.lobbyTitle);
    SetTextW(lblLog_, s.lobbyLblLog);
    SetTextW(btnExport_, s.lobbyBtnExport);
    SetTextW(btnSettings_, s.lobbyBtnSettings);
    SetTextW(btnHide_, s.btnClose);
    lastEventSeq_ = 0; // force re-render of localized lobby log
    lastScoreText_.clear();
}

void LobbyWindow::RefreshView() {
    AcquireSRWLockShared(&langLock_);
    const LanguageMode lang = lang_;
    ReleaseSRWLockShared(&langLock_);
    const UiStrings& s = GetStrings(lang);

    const NetStatus netSt = cb_.getNetStatus ? cb_.getNetStatus() : NetStatus{};
    const bool connected = (netSt.state == ConnState::Connected);
    const RaceStateView rs = cb_.getRaceState ? cb_.getRaceState(GetTickCount64()) : RaceStateView{};

    wchar_t phaseBuf[160] = {};
    if (!connected) {
        std::swprintf(phaseBuf, 160, L"%s", s.lobbyPhaseOffline);
    } else if (rs.phase == RacePhase::Countdown) {
        const uint32_t secs = (rs.countdownRemainMs + 999u) / 1000u;
        std::swprintf(phaseBuf, 160, s.lobbyPhaseCountdownFmt, secs);
    } else if (rs.phase == RacePhase::Running) {
        char tbuf[24] = {};
        FormatRaceTimeMs(rs.elapsedMs, tbuf);
        std::swprintf(phaseBuf, 160, s.lobbyPhaseRunningFmt, tbuf);
        if (rs.timerPaused) {
            wcsncat_s(phaseBuf, s.lobbyPhasePausedSuffix, _TRUNCATE);
        }
    } else {
        std::swprintf(phaseBuf, 160, L"%s", s.lobbyPhaseIdle);
    }
    SetTextW(lblPhase_, phaseBuf);

    // Find own row.
    bool amReady = false;
    bool amFinished = false;
    uint32_t yesVotes = 0, totalConn = 0;
    for (const RaceRowView& row : rs.rows) {
        if (row.connected) {
            ++totalConn;
            if (row.votedReset) ++yesVotes;
            if (row.slotId == rs.mySlotId) {
                amReady = (row.status == RaceRowStatus::Ready);
                amFinished = (row.status == RaceRowStatus::Finished);
            }
        }
    }
    const bool amHost = connected && (rs.mySlotId == rs.hostSlotId);

    EnableWindow(btnReady_, connected && rs.phase != RacePhase::Running);
    SetTextW(btnReady_, amReady ? s.lobbyBtnUnready : s.lobbyBtnReady);

    EnableWindow(btnFinish_, connected && rs.phase == RacePhase::Running);
    SetTextW(btnFinish_, amFinished ? s.lobbyBtnUndoFinish : s.lobbyBtnFinish);

    EnableWindow(btnReset_, connected && !rs.rows.empty());
    if (amHost) {
        SetTextW(btnReset_, s.lobbyBtnResetHost);
    } else {
        wchar_t rb[64] = {};
        std::swprintf(rb, 64, s.lobbyBtnVoteResetFmt, yesVotes, totalConn);
        SetTextW(btnReset_, rb);
    }

    const std::wstring scoreText = FormatScoreboardText(rs, s);
    if (scoreText != lastScoreText_) {
        lastScoreText_ = scoreText;
        SetTextW(edtScore_, scoreText.c_str());
    }

    const uint32_t curSeq = cb_.getLobbyEventSeq ? cb_.getLobbyEventSeq() : 0;
    if (curSeq != lastEventSeq_ && cb_.getLobbyEvents) {
        lastEventSeq_ = curSeq;
        std::vector<LobbyEventItem> events;
        cb_.getLobbyEvents(events);
        std::wstring logText;
        for (const LobbyEventItem& ev : events) {
            std::wstring line = FormatLobbyEventLine(ev, s);
            if (!line.empty()) {
                logText += line;
                logText += L"\r\n";
            }
        }
        SetTextW(edtLog_, logText.c_str());
        const int len = GetWindowTextLengthW(edtLog_);
        SendMessageW(edtLog_, EM_SETSEL, len, len);
        SendMessageW(edtLog_, EM_SCROLLCARET, 0, 0);
    }

    if (!transientStatus_.empty() && GetTickCount64() < transientUntilMs_) {
        SetTextW(lblInfo_, transientStatus_.c_str());
    } else {
        transientStatus_.clear();
        SetTextW(lblInfo_, L"");
    }
}

LRESULT CALLBACK LobbyWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    LobbyWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<LobbyWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<LobbyWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self)
        return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_CREATE:
            self->CreateControls(hwnd);
            return 0;

        case WM_TIMER:
            if (wParam == kTimerLobbyId)
                self->RefreshView();
            return 0;

        case kMsgToggleLobby:
            if (IsWindowVisible(hwnd)) {
                ShowWindow(hwnd, SW_HIDE);
            } else {
                self->RefreshView();
                ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
            }
            return 0;

        case kMsgSyncLang:
            self->ApplyLanguage();
            self->RefreshView();
            return 0;

        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (code != BN_CLICKED) break;

            const RaceStateView rs = self->cb_.getRaceState
                ? self->cb_.getRaceState(GetTickCount64()) : RaceStateView{};
            if (id == kIdReady && self->cb_.sendRaceCommand) {
                bool amReady = false;
                for (const RaceRowView& row : rs.rows) {
                    if (row.connected && row.slotId == rs.mySlotId)
                        amReady = (row.status == RaceRowStatus::Ready);
                }
                self->cb_.sendRaceCommand(RaceCmdKind::SetReady, amReady ? 0 : 1);
                return 0;
            }
            if (id == kIdFinish && self->cb_.sendRaceCommand) {
                self->cb_.sendRaceCommand(RaceCmdKind::ToggleFinish, 0);
                return 0;
            }
            if (id == kIdReset && self->cb_.sendRaceCommand) {
                bool amVoted = false;
                for (const RaceRowView& row : rs.rows) {
                    if (row.connected && row.slotId == rs.mySlotId)
                        amVoted = row.votedReset;
                }
                self->cb_.sendRaceCommand(RaceCmdKind::RequestReset, amVoted ? 0 : 1);
                return 0;
            }
            if (id == kIdExport && self->cb_.getExportDir && self->cb_.getLobbyEvents) {
                std::vector<LobbyEventItem> events;
                self->cb_.getLobbyEvents(events);
                AcquireSRWLockShared(&self->langLock_);
                const LanguageMode lang = self->lang_;
                ReleaseSRWLockShared(&self->langLock_);
                std::wstring fname;
                if (ExportRaceLogTxt(self->cb_.getExportDir(), lang, rs, events, fname)) {
                    wchar_t buf[128] = {};
                    std::swprintf(buf, 128, GetStrings(lang).lobbyExportedFmt, fname.c_str());
                    self->transientStatus_ = buf;
                    self->transientUntilMs_ = GetTickCount64() + 3000;
                    self->RefreshView();
                }
                return 0;
            }
            if (id == kIdSettings && self->cb_.onOpenSettings) {
                self->cb_.onOpenSettings();
                return 0;
            }
            if (id == kIdHide) {
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerLobbyId);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace vcgr
