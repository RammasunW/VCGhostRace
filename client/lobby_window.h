#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <functional>
#include <string>
#include <vector>
#include "client_config.h"
#include "net_client.h"

namespace vcgr {

struct LobbyCallbacks {
    std::function<NetStatus()> getNetStatus;
    std::function<RaceStateView(uint64_t)> getRaceState;
    std::function<void(std::vector<LobbyEventItem>&)> getLobbyEvents;
    std::function<uint32_t()> getLobbyEventSeq;
    std::function<void(RaceCmdKind, uint8_t)> sendRaceCommand;
    std::function<void()> onOpenSettings;
    std::function<std::wstring()> getExportDir;
};

// Shared formatter/exporter used by both the Export TXT button and auto-export on game quit.
std::wstring FormatLobbyEventLine(const LobbyEventItem& ev, const UiStrings& s);
std::wstring FormatScoreboardText(const RaceStateView& rs, const UiStrings& s);
bool ExportRaceLogTxt(const std::wstring& dir, LanguageMode lang,
    const RaceStateView& rs, const std::vector<LobbyEventItem>& events,
    std::wstring& outFileName);

class LobbyWindow {
public:
    LobbyWindow();
    ~LobbyWindow();

    bool Start(HMODULE selfModule, LanguageMode initialLang, LobbyCallbacks callbacks);
    void Stop(bool waitForThread = true);

    void ToggleVisible();
    void SetLanguage(LanguageMode lang);
    HWND GetHwnd() const { return hwnd_; }
    bool IsVisible() const;

private:
    static unsigned __stdcall ThreadProc(void* param);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RunLoop();
    void CreateControls(HWND hwnd);
    void ApplyLanguage();
    void RefreshView();

    HMODULE selfModule_ = nullptr;
    HANDLE thread_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT monoFont_ = nullptr;
    LobbyCallbacks cb_{};
    SRWLOCK langLock_ = SRWLOCK_INIT;
    LanguageMode lang_ = LanguageMode::Auto;
    uint32_t lastEventSeq_ = 0;
    std::wstring lastScoreText_;
    std::wstring transientStatus_;
    ULONGLONG transientUntilMs_ = 0;

    HWND lblPhase_ = nullptr;
    HWND edtScore_ = nullptr;
    HWND btnReady_ = nullptr;
    HWND btnFinish_ = nullptr;
    HWND btnReset_ = nullptr;
    HWND btnExport_ = nullptr;
    HWND btnSettings_ = nullptr;
    HWND btnHide_ = nullptr;
    HWND lblLog_ = nullptr;
    HWND edtLog_ = nullptr;
    HWND lblInfo_ = nullptr;
};

} // namespace vcgr
