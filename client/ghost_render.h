#pragma once

#include <cstdint>
#include "addr_table.h"
#include "client_config.h"
#include "ghost_assets.h"
#include "net_client.h"

namespace vcgr {

class GhostRenderer {
public:
    bool Install(const AddrTable* addr, NetClient* net, const ClientConfig& initialCfg,
        const std::wstring& gameDir, AssetLogFn logFn);
    void Remove(bool destroyRwObjects = true);
    void SetConfig(const ClientConfig& cfg);
    void CycleNametagMode(ClientConfig& outUpdated);
    void ToggleGhosts(ClientConfig& outUpdated);
    bool VerifyRequiredSignatures(const AddrTable& a) const;

private:
    static void __cdecl RenderEffectsDetour();
    static void __cdecl DrawFonts2dDetour();
    static void __cdecl ShutdownRwDetour();

    void OnAfterRenderEffects();
    void OnBeforeDrawFonts2d();
    void OnBeforeShutdownRw();
    void SampleLocalPlayer(uint64_t nowMs);

    const AddrTable* addr_ = nullptr;
    NetClient* net_ = nullptr;
    GhostAssets assets_;
    SRWLOCK cfgLock_ = SRWLOCK_INIT;
    ClientConfig cfg_{};

    AssetLogFn logFn_ = nullptr;
    bool poseDiagLogged_ = false;
    bool camDiagLogged_ = false;
    bool rwShuttingDown_ = false;
    bool hooksInstalled_ = false;
    BYTE origRenderEffects_[5] = {};
    BYTE patchRenderEffects_[5] = {};
    BYTE origDrawFonts_[5] = {};
    BYTE patchDrawFonts_[5] = {};
    BYTE origShutdownRw_[5] = {};
    BYTE patchShutdownRw_[5] = {};
    bool shutdownHookInstalled_ = false;
    void(__cdecl* origRenderEffectsFn_)() = nullptr;
    void(__cdecl* origDrawFontsFn_)() = nullptr;
    void(__cdecl* origShutdownRwFn_)() = nullptr;

    LocalSnapshot lastPreReplaySample_{};
    bool hasPreReplaySample_ = false;
    std::vector<GhostRenderState> frameGhosts_;
    struct LosCacheEntry {
        uint32_t frame = 0;
        bool clear = true;
    };
    LosCacheEntry losCache_[256]{};
    uint32_t frameCount_ = 0;
};

} // namespace vcgr
