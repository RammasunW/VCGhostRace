#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <functional>
#include "client_config.h"
#include "net_client.h"

namespace vcgr {

struct UiCallbacks {
    std::function<void(const ClientConfig&)> onConfigChanged;
    std::function<void()> onSaveConfig;
    std::function<void(const ClientConfig&)> onConnect;
    std::function<void()> onDisconnect;
    std::function<void()> onOpenLobby;
    std::function<NetStatus()> getNetStatus;
};

class UiWindow {
public:
    UiWindow();
    ~UiWindow();

    bool Start(HMODULE selfModule, const ClientConfig& initialConfig, UiCallbacks callbacks);
    void Stop(bool waitForThread = true);

    void ToggleVisible();
    void SyncFromConfig(const ClientConfig& cfg);
    HWND GetHwnd() const { return hwnd_; }
    bool IsVisible() const;

private:
    static unsigned __stdcall ThreadProc(void* param);
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void RunLoop();
    void CreateControls(HWND hwnd);
    void ApplyLanguage();
    void PopulateFromConfig();
    bool ReadControlsToConfig(ClientConfig& out, std::wstring& errMsg);
    void UpdateStatusText();
    void RelayoutLabels();

    HMODULE selfModule_ = nullptr;
    HANDLE thread_ = nullptr;
    HANDLE readyEvent_ = nullptr;
    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    UiCallbacks cb_{};
    ClientConfig cfg_{};
    SRWLOCK cfgLock_ = SRWLOCK_INIT;
    bool updating_ = false;
    std::wstring transientStatus_;
    ULONGLONG transientUntilMs_ = 0;

    // Control handles
    HWND grpConn_ = nullptr, lblHost_ = nullptr, edtHost_ = nullptr, lblPort_ = nullptr, edtPort_ = nullptr;
    HWND lblNick_ = nullptr, edtNick_ = nullptr, lblSkin_ = nullptr, cmbSkin_ = nullptr;
    HWND grpDisp_ = nullptr, lblOpacity_ = nullptr, sldOpacity_ = nullptr, lblOpacityVal_ = nullptr;
    HWND lblNametag_ = nullptr, cmbNametag_ = nullptr, chkGhosts_ = nullptr, chkLoopback_ = nullptr;
    HWND lblProgMode_ = nullptr, cmbProgMode_ = nullptr;
    HWND lblLang_ = nullptr, cmbLang_ = nullptr;
    HWND grpHk_ = nullptr, lblHkPanel_ = nullptr, edtHkPanel_ = nullptr;
    HWND lblHkGhosts_ = nullptr, edtHkGhosts_ = nullptr;
    HWND lblHkNametags_ = nullptr, edtHkNametags_ = nullptr;
    HWND lblHkLobby_ = nullptr, edtHkLobby_ = nullptr;
    HWND lblHkFinish_ = nullptr, edtHkFinish_ = nullptr;
    HWND lblHkProgress_ = nullptr, edtHkProgress_ = nullptr;
    HWND lblHkHint_ = nullptr;
    HWND btnConnect_ = nullptr, btnSave_ = nullptr, btnLobby_ = nullptr, btnHide_ = nullptr;
    HWND lblStatus_ = nullptr;
};

} // namespace vcgr
