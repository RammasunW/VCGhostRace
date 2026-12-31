#include "ui_window.h"

#include <CommCtrl.h>
#include <process.h>
#include <cstdio>
#include <cstdlib>
#include "../shared/skin_catalog.h"

#pragma comment(lib, "User32.lib")
#pragma comment(lib, "Gdi32.lib")
#pragma comment(lib, "Comctl32.lib")

namespace vcgr {

namespace {

enum ControlId : int {
    kIdHost = 101,
    kIdPort,
    kIdNick,
    kIdSkin,
    kIdOpacity,
    kIdNametag,
    kIdProgMode,
    kIdGhosts,
    kIdLoopback,
    kIdLang,
    kIdHkPanel,
    kIdHkGhosts,
    kIdHkNametags,
    kIdHkLobby,
    kIdHkFinish,
    kIdHkProgress,
    kIdConnect,
    kIdSave,
    kIdLobby,
    kIdHide,
};

constexpr UINT kMsgToggleVisible = WM_APP + 1;
constexpr UINT kMsgSyncConfig = WM_APP + 2;
constexpr UINT_PTR kTimerStatusId = 1;
constexpr const wchar_t* kWindowClassName = L"VCGhostRaceSettingsWnd";

void SetTextW(HWND h, const wchar_t* text) {
    if (h) SetWindowTextW(h, text);
}

std::wstring GetTextW(HWND h) {
    if (!h) return L"";
    const int len = GetWindowTextLengthW(h);
    if (len <= 0) return L"";
    std::wstring s(static_cast<size_t>(len), L'\0');
    GetWindowTextW(h, &s[0], len + 1);
    return s;
}

HWND MakeCtrl(DWORD exStyle, const wchar_t* cls, const wchar_t* text, DWORD style,
    int x, int y, int w, int h, HWND parent, int id, HFONT font, HMODULE mod) {
    HWND ctrl = CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
        x, y, w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), mod, nullptr);
    if (ctrl && font)
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return ctrl;
}

} // namespace

UiWindow::UiWindow() {
    readyEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

UiWindow::~UiWindow() {
    Stop();
    if (readyEvent_) {
        CloseHandle(readyEvent_);
        readyEvent_ = nullptr;
    }
}

bool UiWindow::Start(HMODULE selfModule, const ClientConfig& initialConfig, UiCallbacks callbacks) {
    if (thread_)
        return true;
    selfModule_ = selfModule;
    AcquireSRWLockExclusive(&cfgLock_);
    cfg_ = initialConfig;
    ReleaseSRWLockExclusive(&cfgLock_);
    cb_ = std::move(callbacks);
    ResetEvent(readyEvent_);
    thread_ = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &ThreadProc, this, 0, nullptr));
    return thread_ != nullptr;
}

void UiWindow::Stop(bool waitForThread) {
    if (hwnd_) {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        PostMessageW(hwnd_, WM_QUIT, 0, 0);
    }
    if (waitForThread && thread_) {
        WaitForSingleObject(thread_, 2000);
    }
    if (thread_) {
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    hwnd_ = nullptr;
    if (font_) {
        DeleteObject(font_);
        font_ = nullptr;
    }
}

void UiWindow::ToggleVisible() {
    if (hwnd_)
        PostMessageW(hwnd_, kMsgToggleVisible, 0, 0);
}

void UiWindow::SyncFromConfig(const ClientConfig& cfg) {
    AcquireSRWLockExclusive(&cfgLock_);
    cfg_ = cfg;
    ReleaseSRWLockExclusive(&cfgLock_);
    if (hwnd_)
        PostMessageW(hwnd_, kMsgSyncConfig, 0, 0);
}

bool UiWindow::IsVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_) != FALSE;
}

unsigned __stdcall UiWindow::ThreadProc(void* param) {
    static_cast<UiWindow*>(param)->RunLoop();
    return 0;
}

void UiWindow::RunLoop() {
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &WndProc;
    wc.hInstance = selfModule_;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&wc);

    font_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");

    constexpr int kWinW = 470;
    constexpr int kWinH = 666;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - kWinW) / 2;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - kWinH) / 2;

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kWindowClassName,
        L"VCGhostRace",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        sx, sy, kWinW, kWinH,
        nullptr, nullptr, selfModule_, this);

    SetEvent(readyEvent_);
    if (!hwnd_)
        return;

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    UnregisterClassW(kWindowClassName, selfModule_);
}

void UiWindow::CreateControls(HWND hwnd) {
    // Connection group
    grpConn_ = MakeCtrl(0, L"BUTTON", L"", BS_GROUPBOX, 12, 10, 430, 132, hwnd, 0, font_, selfModule_);
    lblHost_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 34, 120, 20, hwnd, 0, font_, selfModule_);
    edtHost_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 150, 31, 174, 24, hwnd, kIdHost, font_, selfModule_);
    lblPort_ = MakeCtrl(0, L"STATIC", L"", 0, 332, 34, 40, 20, hwnd, 0, font_, selfModule_);
    edtPort_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, 372, 31, 58, 24, hwnd, kIdPort, font_, selfModule_);
    SendMessageW(edtPort_, EM_LIMITTEXT, 5, 0);
    lblNick_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 68, 120, 20, hwnd, 0, font_, selfModule_);
    edtNick_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 150, 65, 280, 24, hwnd, kIdNick, font_, selfModule_);
    SendMessageW(edtNick_, EM_LIMITTEXT, static_cast<WPARAM>(kMaxNicknameLen), 0);
    lblSkin_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 102, 120, 20, hwnd, 0, font_, selfModule_);
    cmbSkin_ = MakeCtrl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 150, 99, 280, 240, hwnd, kIdSkin, font_, selfModule_);
    for (size_t i = 0; i < kSkinCatalogCount; ++i) {
        SendMessageW(cmbSkin_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Utf8ToWide(kSkinCatalog[i].label).c_str()));
    }

    // Display group
    grpDisp_ = MakeCtrl(0, L"BUTTON", L"", BS_GROUPBOX, 12, 150, 430, 188, hwnd, 0, font_, selfModule_);
    lblOpacity_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 176, 120, 20, hwnd, 0, font_, selfModule_);
    sldOpacity_ = MakeCtrl(0, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, 146, 172, 232, 28, hwnd, kIdOpacity, font_, selfModule_);
    SendMessageW(sldOpacity_, TBM_SETRANGE, TRUE, MAKELPARAM(10, 100));
    SendMessageW(sldOpacity_, TBM_SETTICFREQ, 15, 0);
    lblOpacityVal_ = MakeCtrl(0, L"STATIC", L"45%", SS_RIGHT, 384, 176, 46, 20, hwnd, 0, font_, selfModule_);

    lblNametag_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 212, 120, 20, hwnd, 0, font_, selfModule_);
    cmbNametag_ = MakeCtrl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 150, 209, 280, 120, hwnd, kIdNametag, font_, selfModule_);

    lblProgMode_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 242, 120, 20, hwnd, 0, font_, selfModule_);
    cmbProgMode_ = MakeCtrl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 150, 239, 280, 120, hwnd, kIdProgMode, font_, selfModule_);

    chkGhosts_ = MakeCtrl(0, L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 274, 190, 22, hwnd, kIdGhosts, font_, selfModule_);
    chkLoopback_ = MakeCtrl(0, L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, 218, 274, 214, 22, hwnd, kIdLoopback, font_, selfModule_);

    lblLang_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 304, 120, 20, hwnd, 0, font_, selfModule_);
    cmbLang_ = MakeCtrl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 150, 301, 280, 120, hwnd, kIdLang, font_, selfModule_);

    // Hotkeys group
    grpHk_ = MakeCtrl(0, L"BUTTON", L"", BS_GROUPBOX, 12, 346, 430, 192, hwnd, 0, font_, selfModule_);
    lblHkPanel_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 370, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkPanel_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 367, 250, 22, hwnd, kIdHkPanel, font_, selfModule_);
    lblHkGhosts_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 396, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkGhosts_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 393, 250, 22, hwnd, kIdHkGhosts, font_, selfModule_);
    lblHkNametags_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 422, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkNametags_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 419, 250, 22, hwnd, kIdHkNametags, font_, selfModule_);
    lblHkLobby_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 448, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkLobby_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 445, 250, 22, hwnd, kIdHkLobby, font_, selfModule_);
    lblHkFinish_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 474, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkFinish_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 471, 250, 22, hwnd, kIdHkFinish, font_, selfModule_);
    lblHkProgress_ = MakeCtrl(0, L"STATIC", L"", 0, 24, 500, 150, 20, hwnd, 0, font_, selfModule_);
    edtHkProgress_ = MakeCtrl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 180, 497, 250, 22, hwnd, kIdHkProgress, font_, selfModule_);

    lblHkHint_ = MakeCtrl(0, L"STATIC", L"", 0, 14, 544, 426, 18, hwnd, 0, font_, selfModule_);

    // Buttons & status
    btnConnect_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 14, 566, 120, 28, hwnd, kIdConnect, font_, selfModule_);
    btnSave_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 142, 566, 102, 28, hwnd, kIdSave, font_, selfModule_);
    btnLobby_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 252, 566, 96, 28, hwnd, kIdLobby, font_, selfModule_);
    btnHide_ = MakeCtrl(0, L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 356, 566, 84, 28, hwnd, kIdHide, font_, selfModule_);
    lblStatus_ = MakeCtrl(0, L"STATIC", L"", 0, 14, 600, 428, 22, hwnd, 0, font_, selfModule_);

    ApplyLanguage();
    PopulateFromConfig();
    SetTimer(hwnd, kTimerStatusId, 250, nullptr);
}

void UiWindow::ApplyLanguage() {
    AcquireSRWLockShared(&cfgLock_);
    const LanguageMode lang = cfg_.language;
    const int nm = static_cast<int>(cfg_.nametagMode);
    const int pm = static_cast<int>(cfg_.progressOverlayMode);
    ReleaseSRWLockShared(&cfgLock_);

    const UiStrings& s = GetStrings(lang);
    updating_ = true;

    SetWindowTextW(hwnd_, s.windowTitle);
    SetTextW(grpConn_, s.grpConnection);
    SetTextW(lblHost_, s.lblHost);
    SetTextW(lblPort_, L"Port:");
    SetTextW(lblNick_, s.lblNickname);
    SetTextW(lblSkin_, s.lblSkin);
    SetTextW(grpDisp_, s.grpDisplay);
    SetTextW(lblOpacity_, s.lblOpacity);
    SetTextW(lblNametag_, s.lblNametagMode);
    SetTextW(lblProgMode_, s.lblProgOverlayMode);
    SetTextW(chkGhosts_, s.chkGhostsEnabled);
    SetTextW(chkLoopback_, s.chkLoopback);
    SetTextW(lblLang_, s.lblLanguage);
    SetTextW(grpHk_, s.grpHotkeys);
    SetTextW(lblHkPanel_, s.lblHkPanel);
    SetTextW(lblHkGhosts_, s.lblHkGhosts);
    SetTextW(lblHkNametags_, s.lblHkNametags);
    SetTextW(lblHkLobby_, s.lblHkLobby);
    SetTextW(lblHkFinish_, s.lblHkFinish);
    SetTextW(lblHkProgress_, s.lblHkProgress);
    SetTextW(lblHkHint_, s.statusReplayHint);
    SetTextW(btnSave_, s.btnSave);
    SetTextW(btnLobby_, s.btnOpenLobby);
    SetTextW(btnHide_, s.btnClose);

    SendMessageW(cmbNametag_, CB_RESETCONTENT, 0, 0);
    SendMessageW(cmbNametag_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.nmHidden));
    SendMessageW(cmbNametag_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.nmWithin100));
    SendMessageW(cmbNametag_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.nmAlways));
    SendMessageW(cmbNametag_, CB_SETCURSEL, nm, 0);

    SendMessageW(cmbProgMode_, CB_RESETCONTENT, 0, 0);
    SendMessageW(cmbProgMode_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.pmHold));
    SendMessageW(cmbProgMode_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.pmAlwaysBottomRight));
    SendMessageW(cmbProgMode_, CB_SETCURSEL, pm, 0);

    SendMessageW(cmbLang_, CB_RESETCONTENT, 0, 0);
    SendMessageW(cmbLang_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.langAuto));
    SendMessageW(cmbLang_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.langEn));
    SendMessageW(cmbLang_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.langZhCN));
    SendMessageW(cmbLang_, CB_SETCURSEL, static_cast<int>(lang), 0);

    updating_ = false;
    UpdateStatusText();
}

void UiWindow::PopulateFromConfig() {
    AcquireSRWLockShared(&cfgLock_);
    const ClientConfig c = cfg_;
    ReleaseSRWLockShared(&cfgLock_);

    updating_ = true;
    SetTextW(edtHost_, Utf8ToWide(c.host).c_str());
    wchar_t portBuf[16] = {};
    std::swprintf(portBuf, 16, L"%u", c.port);
    SetTextW(edtPort_, portBuf);
    SetTextW(edtNick_, Utf8ToWide(c.nickname).c_str());
    SendMessageW(cmbSkin_, CB_SETCURSEL, FindSkinIndex(c.skinId), 0);
    SendMessageW(sldOpacity_, TBM_SETPOS, TRUE, c.opacityPercent);
    wchar_t opBuf[16] = {};
    std::swprintf(opBuf, 16, L"%d%%", c.opacityPercent);
    SetTextW(lblOpacityVal_, opBuf);
    SendMessageW(cmbNametag_, CB_SETCURSEL, static_cast<int>(c.nametagMode), 0);
    SendMessageW(cmbProgMode_, CB_SETCURSEL, static_cast<int>(c.progressOverlayMode), 0);
    SendMessageW(chkGhosts_, BM_SETCHECK, c.ghostsEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkLoopback_, BM_SETCHECK, c.loopbackEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(cmbLang_, CB_SETCURSEL, static_cast<int>(c.language), 0);
    SetTextW(edtHkPanel_, Utf8ToWide(FormatHotkey(c.hkTogglePanel)).c_str());
    SetTextW(edtHkGhosts_, Utf8ToWide(FormatHotkey(c.hkToggleGhosts)).c_str());
    SetTextW(edtHkNametags_, Utf8ToWide(FormatHotkey(c.hkCycleNametags)).c_str());
    SetTextW(edtHkLobby_, Utf8ToWide(FormatHotkey(c.hkToggleLobby)).c_str());
    SetTextW(edtHkFinish_, Utf8ToWide(FormatHotkey(c.hkToggleFinish)).c_str());
    SetTextW(edtHkProgress_, Utf8ToWide(FormatHotkey(c.hkHoldProgress)).c_str());
    updating_ = false;
}

bool UiWindow::ReadControlsToConfig(ClientConfig& out, std::wstring& errMsg) {
    AcquireSRWLockShared(&cfgLock_);
    out = cfg_;
    ReleaseSRWLockShared(&cfgLock_);
    const UiStrings& s = GetStrings(out.language);

    out.host = TrimAscii(WideToUtf8(GetTextW(edtHost_)));
    if (out.host.empty()) {
        errMsg = s.statusBadAddr;
        return false;
    }
    const std::string portStr = TrimAscii(WideToUtf8(GetTextW(edtPort_)));
    const int port = std::atoi(portStr.c_str());
    if (port < 1 || port > 65535) {
        errMsg = s.statusBadAddr;
        return false;
    }
    out.port = static_cast<uint16_t>(port);

    SanitizeNickname(WideToUtf8(GetTextW(edtNick_)).c_str(), out.nickname);

    const LRESULT skinIdx = SendMessageW(cmbSkin_, CB_GETCURSEL, 0, 0);
    if (skinIdx >= 0 && static_cast<size_t>(skinIdx) < kSkinCatalogCount)
        out.skinId = kSkinCatalog[skinIdx].id;

    out.opacityPercent = static_cast<int>(SendMessageW(sldOpacity_, TBM_GETPOS, 0, 0));
    const LRESULT nmIdx = SendMessageW(cmbNametag_, CB_GETCURSEL, 0, 0);
    if (nmIdx >= 0 && nmIdx <= 2)
        out.nametagMode = static_cast<NametagMode>(nmIdx);

    const LRESULT pmIdx = SendMessageW(cmbProgMode_, CB_GETCURSEL, 0, 0);
    if (pmIdx >= 0 && pmIdx <= 1)
        out.progressOverlayMode = static_cast<ProgressOverlayMode>(pmIdx);

    out.ghostsEnabled = (SendMessageW(chkGhosts_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    out.loopbackEnabled = (SendMessageW(chkLoopback_, BM_GETCHECK, 0, 0) == BST_CHECKED);

    const LRESULT langIdx = SendMessageW(cmbLang_, CB_GETCURSEL, 0, 0);
    if (langIdx >= 0 && langIdx <= 2)
        out.language = static_cast<LanguageMode>(langIdx);

    HotkeyCombo hkP{}, hkG{}, hkN{}, hkL{}, hkF{}, hkPr{};
    if (!ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkPanel_))), hkP) ||
        !ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkGhosts_))), hkG) ||
        !ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkNametags_))), hkN) ||
        !ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkLobby_))), hkL) ||
        !ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkFinish_))), hkF) ||
        !ParseHotkey(TrimAscii(WideToUtf8(GetTextW(edtHkProgress_))), hkPr)) {
        errMsg = s.statusBadHotkey;
        return false;
    }
    out.hkTogglePanel = hkP;
    out.hkToggleGhosts = hkG;
    out.hkCycleNametags = hkN;
    out.hkToggleLobby = hkL;
    out.hkToggleFinish = hkF;
    out.hkHoldProgress = hkPr;
    return true;
}

void UiWindow::UpdateStatusText() {
    AcquireSRWLockShared(&cfgLock_);
    const LanguageMode lang = cfg_.language;
    ReleaseSRWLockShared(&cfgLock_);
    const UiStrings& s = GetStrings(lang);

    const NetStatus st = cb_.getNetStatus ? cb_.getNetStatus() : NetStatus{};
    const bool connectedOrTrying = (st.state == ConnState::Connected || st.state == ConnState::Connecting);
    SetTextW(btnConnect_, connectedOrTrying ? s.btnDisconnect : s.btnConnect);

    if (!transientStatus_.empty() && GetTickCount64() < transientUntilMs_) {
        SetTextW(lblStatus_, transientStatus_.c_str());
        return;
    }
    transientStatus_.clear();

    wchar_t buf[256] = {};
    switch (st.state) {
        case ConnState::Connecting:
            SetTextW(lblStatus_, s.statusConnecting);
            break;
        case ConnState::Connected:
            std::swprintf(buf, 256, s.statusConnectedFmt,
                st.slotId, st.activeCount, st.maxPlayers, st.tickHz, st.rttMs);
            SetTextW(lblStatus_, buf);
            break;
        case ConnState::Rejected:
            if (st.rejectReason == RejectReason::VersionMismatch) SetTextW(lblStatus_, s.statusRejectedVer);
            else if (st.rejectReason == RejectReason::GameVersionMismatch) SetTextW(lblStatus_, s.statusRejectedGameVer);
            else if (st.rejectReason == RejectReason::RoomFull) SetTextW(lblStatus_, s.statusRejectedFull);
            else SetTextW(lblStatus_, s.statusRejectedBad);
            break;
        case ConnState::TimedOut:
            SetTextW(lblStatus_, s.statusTimeout);
            break;
        case ConnState::BadAddress:
            SetTextW(lblStatus_, s.statusBadAddr);
            break;
        default:
            SetTextW(lblStatus_, s.statusDisconnected);
            break;
    }
}

LRESULT CALLBACK UiWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    UiWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<UiWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<UiWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self)
        return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_CREATE:
            self->CreateControls(hwnd);
            return 0;

        case WM_TIMER:
            if (wParam == kTimerStatusId)
                self->UpdateStatusText();
            return 0;

        case kMsgToggleVisible:
            if (IsWindowVisible(hwnd)) {
                ShowWindow(hwnd, SW_HIDE);
            } else {
                self->PopulateFromConfig();
                ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
                self->UpdateStatusText();
            }
            return 0;

        case kMsgSyncConfig:
            self->ApplyLanguage();
            self->PopulateFromConfig();
            return 0;

        case WM_HSCROLL:
            if (reinterpret_cast<HWND>(lParam) == self->sldOpacity_ && !self->updating_) {
                const int op = static_cast<int>(SendMessageW(self->sldOpacity_, TBM_GETPOS, 0, 0));
                wchar_t opBuf[16] = {};
                std::swprintf(opBuf, 16, L"%d%%", op);
                SetTextW(self->lblOpacityVal_, opBuf);
                AcquireSRWLockExclusive(&self->cfgLock_);
                self->cfg_.opacityPercent = op;
                const ClientConfig updated = self->cfg_;
                ReleaseSRWLockExclusive(&self->cfgLock_);
                if (self->cb_.onConfigChanged)
                    self->cb_.onConfigChanged(updated);
            }
            return 0;

        case WM_COMMAND: {
            if (self->updating_)
                return 0;
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);

            if ((id == kIdGhosts || id == kIdLoopback) && code == BN_CLICKED) {
                AcquireSRWLockExclusive(&self->cfgLock_);
                self->cfg_.ghostsEnabled = (SendMessageW(self->chkGhosts_, BM_GETCHECK, 0, 0) == BST_CHECKED);
                self->cfg_.loopbackEnabled = (SendMessageW(self->chkLoopback_, BM_GETCHECK, 0, 0) == BST_CHECKED);
                const ClientConfig updated = self->cfg_;
                ReleaseSRWLockExclusive(&self->cfgLock_);
                if (self->cb_.onConfigChanged)
                    self->cb_.onConfigChanged(updated);
                return 0;
            }
            if ((id == kIdNametag || id == kIdProgMode || id == kIdSkin) && code == CBN_SELCHANGE) {
                AcquireSRWLockExclusive(&self->cfgLock_);
                const LRESULT nmIdx = SendMessageW(self->cmbNametag_, CB_GETCURSEL, 0, 0);
                if (nmIdx >= 0 && nmIdx <= 2)
                    self->cfg_.nametagMode = static_cast<NametagMode>(nmIdx);
                const LRESULT pmIdx = SendMessageW(self->cmbProgMode_, CB_GETCURSEL, 0, 0);
                if (pmIdx >= 0 && pmIdx <= 1)
                    self->cfg_.progressOverlayMode = static_cast<ProgressOverlayMode>(pmIdx);
                const LRESULT skinIdx = SendMessageW(self->cmbSkin_, CB_GETCURSEL, 0, 0);
                if (skinIdx >= 0 && static_cast<size_t>(skinIdx) < kSkinCatalogCount)
                    self->cfg_.skinId = kSkinCatalog[skinIdx].id;
                const ClientConfig updated = self->cfg_;
                ReleaseSRWLockExclusive(&self->cfgLock_);
                if (self->cb_.onConfigChanged)
                    self->cb_.onConfigChanged(updated);
                return 0;
            }
            if (id == kIdLang && code == CBN_SELCHANGE) {
                const LRESULT langIdx = SendMessageW(self->cmbLang_, CB_GETCURSEL, 0, 0);
                if (langIdx >= 0 && langIdx <= 2) {
                    AcquireSRWLockExclusive(&self->cfgLock_);
                    self->cfg_.language = static_cast<LanguageMode>(langIdx);
                    const ClientConfig updated = self->cfg_;
                    ReleaseSRWLockExclusive(&self->cfgLock_);
                    self->ApplyLanguage();
                    if (self->cb_.onConfigChanged)
                        self->cb_.onConfigChanged(updated);
                }
                return 0;
            }
            if (id == kIdConnect && code == BN_CLICKED) {
                const NetStatus st = self->cb_.getNetStatus ? self->cb_.getNetStatus() : NetStatus{};
                if (st.state == ConnState::Connected || st.state == ConnState::Connecting) {
                    if (self->cb_.onDisconnect)
                        self->cb_.onDisconnect();
                } else {
                    ClientConfig parsed{};
                    std::wstring err;
                    if (!self->ReadControlsToConfig(parsed, err)) {
                        self->transientStatus_ = err;
                        self->transientUntilMs_ = GetTickCount64() + 3500;
                        self->UpdateStatusText();
                        return 0;
                    }
                    AcquireSRWLockExclusive(&self->cfgLock_);
                    self->cfg_ = parsed;
                    ReleaseSRWLockExclusive(&self->cfgLock_);
                    if (self->cb_.onConfigChanged)
                        self->cb_.onConfigChanged(parsed);
                    if (self->cb_.onConnect)
                        self->cb_.onConnect(parsed);
                }
                self->UpdateStatusText();
                return 0;
            }
            if (id == kIdSave && code == BN_CLICKED) {
                ClientConfig parsed{};
                std::wstring err;
                if (!self->ReadControlsToConfig(parsed, err)) {
                    self->transientStatus_ = err;
                    self->transientUntilMs_ = GetTickCount64() + 3500;
                    self->UpdateStatusText();
                    return 0;
                }
                AcquireSRWLockExclusive(&self->cfgLock_);
                self->cfg_ = parsed;
                ReleaseSRWLockExclusive(&self->cfgLock_);
                self->PopulateFromConfig();
                if (self->cb_.onConfigChanged)
                    self->cb_.onConfigChanged(parsed);
                if (self->cb_.onSaveConfig)
                    self->cb_.onSaveConfig();
                self->transientStatus_ = GetStrings(parsed.language).statusSaved;
                self->transientUntilMs_ = GetTickCount64() + 2500;
                self->UpdateStatusText();
                return 0;
            }
            if (id == kIdLobby && code == BN_CLICKED) {
                if (self->cb_.onOpenLobby)
                    self->cb_.onOpenLobby();
                return 0;
            }
            if (id == kIdHide && code == BN_CLICKED) {
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerStatusId);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace vcgr
