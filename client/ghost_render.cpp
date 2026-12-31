#include "ghost_render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../shared/config_util.h"
#include "../shared/mission_catalog.h"
#include "../shared/vehicle_catalog.h"

namespace vcgr {

namespace {

GhostRenderer* g_instance = nullptr;

struct CRGBA {
    uint8_t r, g, b, a;
};

using VoidFn = void(__cdecl*)();
using FindPlayerPedFn = void*(__cdecl*)();
using FindPlayerVehicleFn = void*(__cdecl*)();
using CalcScreenCoorsFn = bool(__cdecl*)(const Vec3&, Vec3*, float*, float*, bool);
using GetIsLOSClearFn = bool(__cdecl*)(
    const Vec3&, const Vec3&, bool, bool, bool, bool, bool, bool, bool);
using FontShortFn = void(__cdecl*)(short);
using FontFloatFn = void(__cdecl*)(float);
using FontFloat2Fn = void(__cdecl*)(float, float);
using FontColorFn = void(__cdecl*)(const CRGBA*);
using FontPrintFn = void(__cdecl*)(float, float, const unsigned short*);
using RpAtomicCB = void*(__cdecl*)(void*, void*);
using RpClumpForAllAtomicsFn = void*(__cdecl*)(void*, RpAtomicCB, void*);
using RpSkinAtomicGetHierFn = void*(__cdecl*)(void*);
using RpHAnimIDGetIndexFn = int32_t(__cdecl*)(void*, int32_t);

struct RwHAnimNodeInfoRead {
    int32_t nodeID;
    int32_t nodeIndex;
    int32_t flags;
    void* pFrame;
};
struct RwHAnimHierarchyRead {
    int32_t flags;
    int32_t numNodes;
    void* pMatrixArray;
    void* pMatrixArrayUnaligned;
    RwHAnimNodeInfoRead* pNodeInfo;
    void* parentFrame;
    void* parentHierarchy;
    int32_t rootParentOffset;
    uint8_t* currentAnim; // +0x20 RtAnimInterpolator*; +0x24 interpKeyFrameSize; +0x48 first frame
};
struct GetSkinHierCtx {
    RpSkinAtomicGetHierFn getFn;
    RwHAnimHierarchyRead* out;
};
void* __cdecl GetSkinHierCB(void* atomic, void* data) {
    auto* ctx = static_cast<GetSkinHierCtx*>(data);
    if (void* h = ctx->getFn(atomic)) {
        ctx->out = static_cast<RwHAnimHierarchyRead*>(h);
        return nullptr;
    }
    return atomic;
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

float DistanceSq(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

Vec3 ReadCameraPos(const AddrTable& a) {
    const uint8_t activeCam = *reinterpret_cast<const uint8_t*>(a.cameraActiveCam);
    if (activeCam < 3u) {
        // CCam stride = 0x1CC, m_vecSource = +0x174 (verified against plugin-sdk CCam.h & CCamera.h).
        const DWORD srcAddr = a.cameraCams + static_cast<DWORD>(activeCam) * 0x1CCu + 0x174u;
        const Vec3 src = *reinterpret_cast<const Vec3*>(srcAddr);
        if (IsValidPos(src) && (src.x * src.x + src.y * src.y + src.z * src.z) > 1.0f)
            return src;
    }
    return *reinterpret_cast<const Vec3*>(a.cameraPos);
}

} // namespace

bool GhostRenderer::VerifyRequiredSignatures(const AddrTable& a) const {
    struct Check { DWORD addr; size_t len; const BYTE* bytes; };
    const Check checks[] = {
        { a.callSiteRenderEffects, 5, a.expectedCallRenderEffects },
        { a.callSiteDrawFonts2d,   5, a.expectedCallDrawFonts2d },
        { a.getIsLineOfSightClear, 8, a.sigGetIsLOSClear },
        { a.calcScreenCoors,       8, a.sigCalcScreenCoors },
        { a.fontPrintStringW,      8, a.sigFontPrintStringW },
        { a.rwRenderStateSet,      8, a.sigRwRenderStateSet },
        { a.rwRenderStateGet,      8, a.sigRwRenderStateGet },
        { a.rwIm3DTransform,       8, a.sigRwIm3DTransform },
        { a.rwIm3DEnd,             8, a.sigRwIm3DEnd },
        { a.rwIm3DRenderIndexedPrimitive, 8, a.sigRwIm3DRenderIndexedPrimitive },
        { a.rwStreamOpen,          8, a.sigRwStreamOpen },
        { a.rpClumpStreamRead,     8, a.sigRpClumpStreamRead },
        { a.rpClumpRender,         8, a.sigRpClumpRender },
        { a.rpClumpDestroy,        8, a.sigRpClumpDestroy },
        { a.rpHAnimFrameGetHierarchy, 8, a.sigRpHAnimFrameGetHierarchy },
        { a.rpSkinAtomicGetHAnimHierarchy, 8, a.sigRpSkinAtomicGetHAnimHierarchy },
        { a.getFrameNodeName,      8, a.sigGetFrameNodeName },
    };
    for (const Check& c : checks) {
        if (!MatchesBytes(c.addr, c.bytes, c.len))
            return false;
    }
    return true;
}

bool GhostRenderer::Install(const AddrTable* addr, NetClient* net, const ClientConfig& initialCfg,
    const std::wstring& gameDir, AssetLogFn logFn) {
    if (hooksInstalled_ || !addr || !net)
        return false;
    if (!VerifyRequiredSignatures(*addr))
        return false;

    addr_ = addr;
    net_ = net;
    cfg_ = initialCfg;
    logFn_ = logFn;
    assets_.Bind(addr, gameDir, logFn);
    if (LoadMainScmMissionHashes(gameDir, missionHashes_)) {
        if (logFn_) {
            char mbuf[96];
            std::snprintf(mbuf, sizeof(mbuf), "MissionWatch: loaded %zu SCM mission hashes from main.scm.", missionHashes_.size());
            logFn_(mbuf);
        }
    } else if (logFn_) {
        logFn_("WARNING: MissionWatch could not load data\\main.scm mission hashes; mission start feed disabled.");
    }
    g_instance = this;

    BYTE* site1 = reinterpret_cast<BYTE*>(addr_->callSiteRenderEffects);
    std::memcpy(origRenderEffects_, site1, 5);
    origRenderEffectsFn_ = reinterpret_cast<VoidFn>(
        site1 + 5 + *reinterpret_cast<const int32_t*>(origRenderEffects_ + 1));
    patchRenderEffects_[0] = 0xE8;
    const int32_t rel1 = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&RenderEffectsDetour) - reinterpret_cast<uintptr_t>(site1 + 5));
    std::memcpy(patchRenderEffects_ + 1, &rel1, 4);

    BYTE* site2 = reinterpret_cast<BYTE*>(addr_->callSiteDrawFonts2d);
    std::memcpy(origDrawFonts_, site2, 5);
    origDrawFontsFn_ = reinterpret_cast<VoidFn>(
        site2 + 5 + *reinterpret_cast<const int32_t*>(origDrawFonts_ + 1));
    patchDrawFonts_[0] = 0xE8;
    const int32_t rel2 = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&DrawFonts2dDetour) - reinterpret_cast<uintptr_t>(site2 + 5));
    std::memcpy(patchDrawFonts_ + 1, &rel2, 4);

    if (!WriteProtectedBytes(site1, patchRenderEffects_, 5))
        return false;
    if (!WriteProtectedBytes(site2, patchDrawFonts_, 5)) {
        WriteProtectedBytes(site1, origRenderEffects_, 5);
        return false;
    }

    // Hook CGame::ShutdownRenderWare so private RW clumps/TXDs are destroyed cleanly before RW teardown.
    BYTE* site3 = reinterpret_cast<BYTE*>(addr_->callSiteShutdownRw);
    if (MatchesBytes(addr_->callSiteShutdownRw, addr_->expectedCallShutdownRw, 5)) {
        std::memcpy(origShutdownRw_, site3, 5);
        origShutdownRwFn_ = reinterpret_cast<VoidFn>(
            site3 + 5 + *reinterpret_cast<const int32_t*>(origShutdownRw_ + 1));
        patchShutdownRw_[0] = 0xE8;
        const int32_t rel3 = static_cast<int32_t>(
            reinterpret_cast<uintptr_t>(&ShutdownRwDetour) - reinterpret_cast<uintptr_t>(site3 + 5));
        std::memcpy(patchShutdownRw_ + 1, &rel3, 4);
        if (WriteProtectedBytes(site3, patchShutdownRw_, 5)) {
            shutdownHookInstalled_ = true;
        }
    } else if (logFn_) {
        logFn_("WARNING: ShutdownRenderWare call site bytes differed; skipping shutdown hook.");
    }

    // Hook FrontendIdle & Pause menu CFont::DrawFonts sites so countdown & auto-New-Game work on menus too.
    BYTE* siteMenu = reinterpret_cast<BYTE*>(addr_->callSiteDrawFontsMenu);
    if (MatchesBytes(addr_->callSiteDrawFontsMenu, addr_->expectedCallDrawFontsMenu, 5)) {
        std::memcpy(origDrawFontsMenu_, siteMenu, 5);
        origDrawFontsMenuFn_ = reinterpret_cast<VoidFn>(
            siteMenu + 5 + *reinterpret_cast<const int32_t*>(origDrawFontsMenu_ + 1));
        patchDrawFontsMenu_[0] = 0xE8;
        const int32_t relM = static_cast<int32_t>(
            reinterpret_cast<uintptr_t>(&DrawFontsMenuDetour) - reinterpret_cast<uintptr_t>(siteMenu + 5));
        std::memcpy(patchDrawFontsMenu_ + 1, &relM, 4);
        if (WriteProtectedBytes(siteMenu, patchDrawFontsMenu_, 5))
            menuHookInstalled_ = true;
    }
    BYTE* sitePause = reinterpret_cast<BYTE*>(addr_->callSiteDrawFontsPause);
    if (MatchesBytes(addr_->callSiteDrawFontsPause, addr_->expectedCallDrawFontsPause, 5)) {
        std::memcpy(origDrawFontsPause_, sitePause, 5);
        origDrawFontsPauseFn_ = reinterpret_cast<VoidFn>(
            sitePause + 5 + *reinterpret_cast<const int32_t*>(origDrawFontsPause_ + 1));
        patchDrawFontsPause_[0] = 0xE8;
        const int32_t relP = static_cast<int32_t>(
            reinterpret_cast<uintptr_t>(&DrawFontsPauseDetour) - reinterpret_cast<uintptr_t>(sitePause + 5));
        std::memcpy(patchDrawFontsPause_ + 1, &relP, 4);
        if (WriteProtectedBytes(sitePause, patchDrawFontsPause_, 5))
            pauseHookInstalled_ = true;
    }

    hooksInstalled_ = true;
    return true;
}

void GhostRenderer::Remove(bool destroyRwObjects) {
    if (!hooksInstalled_ || !addr_)
        return;
    rwShuttingDown_ = true;
    BYTE* site1 = reinterpret_cast<BYTE*>(addr_->callSiteRenderEffects);
    BYTE* site2 = reinterpret_cast<BYTE*>(addr_->callSiteDrawFonts2d);
    if (std::memcmp(site1, patchRenderEffects_, 5) == 0)
        WriteProtectedBytes(site1, origRenderEffects_, 5);
    if (std::memcmp(site2, patchDrawFonts_, 5) == 0)
        WriteProtectedBytes(site2, origDrawFonts_, 5);
    if (menuHookInstalled_) {
        BYTE* siteMenu = reinterpret_cast<BYTE*>(addr_->callSiteDrawFontsMenu);
        if (std::memcmp(siteMenu, patchDrawFontsMenu_, 5) == 0)
            WriteProtectedBytes(siteMenu, origDrawFontsMenu_, 5);
        menuHookInstalled_ = false;
    }
    if (pauseHookInstalled_) {
        BYTE* sitePause = reinterpret_cast<BYTE*>(addr_->callSiteDrawFontsPause);
        if (std::memcmp(sitePause, patchDrawFontsPause_, 5) == 0)
            WriteProtectedBytes(sitePause, origDrawFontsPause_, 5);
        pauseHookInstalled_ = false;
    }
    if (shutdownHookInstalled_) {
        BYTE* site3 = reinterpret_cast<BYTE*>(addr_->callSiteShutdownRw);
        if (std::memcmp(site3, patchShutdownRw_, 5) == 0)
            WriteProtectedBytes(site3, origShutdownRw_, 5);
        shutdownHookInstalled_ = false;
    }
    assets_.Shutdown(destroyRwObjects);
    hooksInstalled_ = false;
    g_instance = nullptr;
}

void GhostRenderer::SetConfig(const ClientConfig& cfg) {
    AcquireSRWLockExclusive(&cfgLock_);
    cfg_ = cfg;
    ReleaseSRWLockExclusive(&cfgLock_);
}

void GhostRenderer::CycleNametagMode(ClientConfig& outUpdated) {
    AcquireSRWLockExclusive(&cfgLock_);
    const int next = (static_cast<int>(cfg_.nametagMode) + 1) % 3;
    cfg_.nametagMode = static_cast<NametagMode>(next);
    outUpdated = cfg_;
    ReleaseSRWLockExclusive(&cfgLock_);
}

void GhostRenderer::ToggleGhosts(ClientConfig& outUpdated) {
    AcquireSRWLockExclusive(&cfgLock_);
    cfg_.ghostsEnabled = !cfg_.ghostsEnabled;
    outUpdated = cfg_;
    ReleaseSRWLockExclusive(&cfgLock_);
}

void __cdecl GhostRenderer::RenderEffectsDetour() {
    if (g_instance && g_instance->origRenderEffectsFn_)
        g_instance->origRenderEffectsFn_();
    if (g_instance)
        g_instance->OnAfterRenderEffects();
}

void __cdecl GhostRenderer::DrawFonts2dDetour() {
    if (g_instance)
        g_instance->OnBeforeDrawFonts2d();
    if (g_instance && g_instance->origDrawFontsFn_)
        g_instance->origDrawFontsFn_();
}

void __cdecl GhostRenderer::DrawFontsMenuDetour() {
    if (g_instance)
        g_instance->OnBeforeDrawFontsOverlay(true);
    if (g_instance && g_instance->origDrawFontsMenuFn_)
        g_instance->origDrawFontsMenuFn_();
}

void __cdecl GhostRenderer::DrawFontsPauseDetour() {
    if (g_instance)
        g_instance->OnBeforeDrawFontsOverlay(true);
    if (g_instance && g_instance->origDrawFontsPauseFn_)
        g_instance->origDrawFontsPauseFn_();
}

void __cdecl GhostRenderer::ShutdownRwDetour() {
    if (g_instance)
        g_instance->OnBeforeShutdownRw();
    if (g_instance && g_instance->origShutdownRwFn_)
        g_instance->origShutdownRwFn_();
}

void GhostRenderer::OnBeforeShutdownRw() {
    if (rwShuttingDown_)
        return;
    rwShuttingDown_ = true;
    if (beforeQuitCb_)
        beforeQuitCb_();
    frameGhosts_.clear();
    assets_.Shutdown(true);
    if (logFn_)
        logFn_("GhostAssets: released all RW objects cleanly before ShutdownRenderWare.");
}

void GhostRenderer::SampleLocalPlayer(uint64_t nowMs) {
    const int32_t gameState = *reinterpret_cast<const int32_t*>(addr_->gGameState);
    const uint8_t cutscene = *reinterpret_cast<const uint8_t*>(addr_->cutsceneRunning);
    const uint8_t replayMode = *reinterpret_cast<const uint8_t*>(addr_->replayMode);
    const uint8_t userPause = *reinterpret_cast<const uint8_t*>(addr_->timerUserPause);
    const uint8_t codePause = *reinterpret_cast<const uint8_t*>(addr_->timerCodePause);
    const uint8_t menuActive = *reinterpret_cast<const uint8_t*>(addr_->menuManager + offsets::kMenuActive);

    uint16_t flags = 0;
    if (gameState != addr_->playingGameState || menuActive != 0)
        flags |= kFlagInMenu;
    if (userPause != 0 || codePause != 0)
        flags |= kFlagPaused;
    if (cutscene != 0)
        flags |= kFlagCutscene;

    // Replay playback: freeze outgoing state at last pre-replay spot with vel=0 and kFlagReplay.
    if (replayMode == 1) {
        if (hasPreReplaySample_) {
            LocalSnapshot frozen = lastPreReplaySample_;
            frozen.sampleTimeMs = nowMs;
            frozen.vel = { 0.0f, 0.0f, 0.0f };
            frozen.stateFlags |= kFlagReplay;
            frozen.stateFlags &= ~static_cast<uint16_t>(kFlagHiddenMask);
            frozen.stateFlags |= (flags & kFlagHiddenMask);
            net_->SubmitLocalSample(frozen);
        } else {
            LocalSnapshot empty{};
            empty.valid = false;
            empty.sampleTimeMs = nowMs;
            empty.stateFlags = flags | kFlagReplay;
            net_->SubmitLocalSample(empty);
        }
        return;
    }

    if ((flags & kFlagInMenu) != 0) {
        if (gameState != addr_->playingGameState) {
            hasPreReplaySample_ = false;
        }
        LocalSnapshot empty{};
        empty.valid = false;
        empty.sampleTimeMs = nowMs;
        empty.stateFlags = flags;
        net_->SubmitLocalSample(empty);
        return;
    }

    auto findPed = reinterpret_cast<FindPlayerPedFn>(addr_->findPlayerPed);
    void* ped = findPed();
    if (!ped)
        return;

    const auto* pb = reinterpret_cast<const BYTE*>(ped);
    const uint8_t area = static_cast<uint8_t>(*reinterpret_cast<const int32_t*>(addr_->currArea));
    // Mirror CPed::Render(): only report a held prop when m_pCurWeaponAtomic is active.
    // During phone calls, AnswerMobile() swaps m_pCurWeaponAtomic to MI_MOBILE (cellphone).
    void* curWepAtomic = *reinterpret_cast<void* const*>(pb + offsets::kPedCurWeaponAtomic);
    const int32_t wepModelId = *reinterpret_cast<const int32_t*>(pb + offsets::kPedWepModelId);
    const uint8_t wepSlot = pb[offsets::kPedCurrentWeapon];
    uint8_t wepType = 0;
    if (curWepAtomic != nullptr) {
        if (wepModelId == offsets::kModelIdCellphone) {
            wepType = kWeaponVisualCellphone;
        } else if (wepSlot < 10) {
            const int32_t wt = *reinterpret_cast<const int32_t*>(
                pb + offsets::kPedWeapons + wepSlot * offsets::kWeaponStride + offsets::kWeaponType);
            if (wt >= 0 && wt <= 36)
                wepType = static_cast<uint8_t>(wt);
        }
    }

    LocalSnapshot snap{};
    snap.valid = true;
    snap.sampleTimeMs = nowMs;
    snap.stateFlags = flags;
    snap.currArea = area;
    snap.weaponType = wepType;

    auto samplePedBones = [&](void* pedPtr, LocalSnapshot& dst) {
        const auto* pedBytes = reinterpret_cast<const BYTE*>(pedPtr);
        void* clump = *reinterpret_cast<void* const*>(pedBytes + offsets::kEntityRwObject);
        if (!clump)
            return;
        GetSkinHierCtx hctx{ reinterpret_cast<RpSkinAtomicGetHierFn>(addr_->rpSkinAtomicGetHAnimHierarchy), nullptr };
        reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics)(clump, &GetSkinHierCB, &hctx);
        RwHAnimHierarchyRead* hier = hctx.out;
        if (!hier || !hier->currentAnim || hier->numNodes <= 0 || hier->numNodes > 64)
            return;
        const int32_t kfSize = *reinterpret_cast<const int32_t*>(hier->currentAnim + 0x24);
        if (kfSize < 0x24 || kfSize > 0x80)
            return;
        const uint8_t* frames = hier->currentAnim + 0x48;
        auto idToIdx = reinterpret_cast<RpHAnimIDGetIndexFn>(addr_->rpHAnimIDGetIndex);
        dst.boneCount = static_cast<uint8_t>(kCoreBoneCount);
        for (size_t i = 0; i < kCoreBoneCount; ++i) {
            const int32_t idx = idToIdx(hier, kCoreBoneTags[i]);
            if (idx >= 0 && idx < hier->numNodes) {
                const uint8_t* kf = frames + static_cast<size_t>(idx) * static_cast<size_t>(kfSize);
                Quat q{};
                std::memcpy(&q, kf + 0x08, sizeof(Quat));
                dst.boneQuat[i] = NormalizeQuat(q);
                if (kCoreBoneTags[i] == 1) { // BONE_pelvis
                    Vec3 t{};
                    std::memcpy(&t, kf + 0x18, sizeof(Vec3));
                    if (IsFiniteVec3(t) && std::fabs(t.x) < 10.0f &&
                        std::fabs(t.y) < 10.0f && std::fabs(t.z) < 10.0f) {
                        dst.pelvisOffset = t;
                    }
                }
            } else {
                dst.boneQuat[i] = { 0.0f, 0.0f, 0.0f, 1.0f };
            }
        }
        if (!poseDiagLogged_ && logFn_) {
            poseDiagLogged_ = true;
            char buf[200];
            std::snprintf(buf, sizeof(buf),
                "PoseSample: hier=%p flags=0x%X nodes=%d kfSize=%d pelvis=(%.3f,%.3f,%.3f) headQ=(%.2f,%.2f,%.2f,%.2f)",
                hier, hier->flags, hier->numNodes, kfSize,
                dst.pelvisOffset.x, dst.pelvisOffset.y, dst.pelvisOffset.z,
                dst.boneQuat[5].x, dst.boneQuat[5].y, dst.boneQuat[5].z, dst.boneQuat[5].w);
            logFn_(buf);
        }
    };

    auto findVeh = reinterpret_cast<FindPlayerVehicleFn>(addr_->findPlayerVehicle);
    void* veh = findVeh();
    const bool inVeh = (pb[offsets::kPedInVehicle] != 0) && (veh != nullptr);
    if (inVeh) {
        const auto* vb = reinterpret_cast<const BYTE*>(veh);
        const auto* right = reinterpret_cast<const Vec3*>(vb + 0x04);
        const auto* up    = reinterpret_cast<const Vec3*>(vb + 0x14);
        const auto* at    = reinterpret_cast<const Vec3*>(vb + 0x24);
        const auto* pos   = reinterpret_cast<const Vec3*>(vb + offsets::kEntityMatrixPos);
        // Verified in Phase 0 live test: read world velocity from vehicle, NOT ped!
        const auto* vel   = reinterpret_cast<const Vec3*>(vb + offsets::kPhysicalMoveSpeed);
        const int16_t modelId = *reinterpret_cast<const int16_t*>(vb + offsets::kEntityModelIndex);
        const uint32_t vehClass = *reinterpret_cast<const uint32_t*>(vb + offsets::kVehClass);
        const VehicleEntry* vinfo = (modelId >= 130 && modelId <= 236)
            ? FindVehicleById(static_cast<uint16_t>(modelId))
            : nullptr;

        snap.inVehicle = true;
        snap.modelId = (modelId >= 130 && modelId <= 239) ? static_cast<uint16_t>(modelId) : 0;
        snap.color1 = vb[offsets::kVehPrimaryColor];
        snap.color2 = vb[offsets::kVehSecondaryColor];
        snap.steerAngle = *reinterpret_cast<const float*>(vb + offsets::kVehSteerAngle);
        if ((vb[offsets::kVehFlagsByte0] & offsets::kVehFlagLightsOn) != 0)
            snap.lightSirenFlags |= kVehLightHeadlightsOn;
        if (vb[offsets::kVehSirenOrAlarm] != 0)
            snap.lightSirenFlags |= kVehLightSirenActive;

        if (vehClass == 5u) { // CBike
            const float wr0 = *reinterpret_cast<const float*>(vb + offsets::kBikeWheelRot);
            const float wr1 = *reinterpret_cast<const float*>(vb + offsets::kBikeWheelRot + 4);
            snap.wheelRot[0] = IsFinite(wr0) ? wr0 : 0.0f;
            snap.wheelRot[1] = IsFinite(wr1) ? wr1 : 0.0f;
            const float wa = *reinterpret_cast<const float*>(vb + offsets::kBikeWheelAngle);
            const float lean = *reinterpret_cast<const float*>(vb + offsets::kBikeLeanLRAngle);
            const float pedLean = *reinterpret_cast<const float*>(vb + offsets::kBikePedLeanLR);
            snap.steerAngle = IsFinite(wa) ? wa : snap.steerAngle;
            snap.bikeLean = IsFinite(lean) ? lean : 0.0f;
            if (IsFinite(pedLean)) {
                const float half = -pedLean * 0.25f;
                snap.driverTorsoQuat = NormalizeQuat({ 0.0f, std::sin(half), 0.0f, std::cos(half) });
                snap.stateFlags |= kFlagHasDriverPose;
            }
        } else if (vehClass == 1u) { // CBoat
            const float pr = *reinterpret_cast<const float*>(vb + offsets::kBoatPropRot);
            snap.rotorAngle = IsFinite(pr) ? pr : 0.0f;
        } else if (vehClass == 0u) { // CAutomobile (cars + player-flyable RealHeli)
            const uint32_t lightBits = *reinterpret_cast<const uint32_t*>(vb + offsets::kAutoLightStatus);
            if ((lightBits & 0x03u) != 0) snap.lightSirenFlags |= kVehLightFrontLeftBroken;
            if ((lightBits & 0x0Cu) != 0) snap.lightSirenFlags |= kVehLightFrontRightBroken;
            if ((lightBits & 0x30u) != 0) snap.lightSirenFlags |= kVehLightRearRightBroken;
            if ((lightBits & 0xC0u) != 0) snap.lightSirenFlags |= kVehLightRearLeftBroken;

            const uint32_t panelBits = *reinterpret_cast<const uint32_t*>(vb + offsets::kAutoPanelStatus);
            uint16_t damFlags = 0;
            uint8_t missMask = 0;
            for (int pi = 0; pi < 7; ++pi) {
                const uint32_t st = (panelBits >> (pi * 4)) & 0x0Fu;
                if (st != 0)
                    damFlags |= static_cast<uint16_t>(1u << pi);
                if (pi == 5 && st == 3)
                    missMask |= (1u << 6); // front bumper missing
                if (pi == 6 && st == 3)
                    missMask |= (1u << 7); // rear bumper missing
            }
            for (int di = 0; di < 6; ++di) {
                const uint8_t dst = vb[offsets::kAutoDoorStatus + di];
                if (dst == 1 || dst == 2)
                    damFlags |= static_cast<uint16_t>(1u << (8 + di));
                else if (dst == 3)
                    missMask |= static_cast<uint8_t>(1u << di);

                const float ang = *reinterpret_cast<const float*>(
                    vb + offsets::kAutoDoors + di * offsets::kDoorStride + offsets::kDoorAngle);
                snap.doorAngles[di] = IsFinite(ang) ? std::fabs(ang) : 0.0f;
            }
            snap.panelDamageFlags = damFlags;
            snap.missingMask = missMask;

            for (int wi = 0; wi < 4; ++wi) {
                const float wr = *reinterpret_cast<const float*>(vb + offsets::kAutoWheelRot + wi * 4);
                snap.wheelRot[wi] = IsFinite(wr) ? wr : 0.0f;
            }
            if (vinfo && vinfo->kind == VehicleKind::RealHeli) {
                snap.rotorAngle = snap.wheelRot[1];
            } else {
                const float gunLR = *reinterpret_cast<const float*>(vb + offsets::kAutoCarGunLR);
                const float gunUD = *reinterpret_cast<const float*>(vb + offsets::kAutoCarGunUD);
                snap.carGunLR = IsFinite(gunLR) ? gunLR : 0.0f;
                snap.carGunUD = IsFinite(gunUD) ? gunUD : 0.0f;
                if (modelId == 137) { // firetruk: read-only check on CWaterCannons::aCannons[3]
                    const uint32_t curTime = *reinterpret_cast<const uint32_t*>(addr_->timerMs);
                    const uint32_t vehId = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(veh));
                    for (size_t ci = 0; ci < offsets::kWaterCannonCount; ++ci) {
                        const BYTE* wc = reinterpret_cast<const BYTE*>(
                            addr_->waterCannons + ci * offsets::kWaterCannonStride);
                        const uint32_t cid = *reinterpret_cast<const uint32_t*>(wc + offsets::kWaterCannonId);
                        const uint32_t tCreated = *reinterpret_cast<const uint32_t*>(wc + offsets::kWaterCannonTimeCreated);
                        if (cid == vehId && (curTime - tCreated) < 120u) {
                            snap.extraFlags |= kVehExtraCannonFiring;
                            break;
                        }
                    }
                }
                const float halfSteer = -snap.steerAngle * 0.25f;
                snap.driverTorsoQuat = NormalizeQuat({ 0.0f, 0.0f, std::sin(halfSteer), std::cos(halfSteer) });
                snap.stateFlags |= kFlagHasDriverPose;
            }
        }

        if (!vinfo || !vinfo->hideDriver) {
            samplePedBones(ped, snap);
        }

        snap.pos = *pos;
        snap.vel = IsValidVel(*vel) ? *vel : Vec3{};
        snap.rot = BasisToQuat(*right, *up, *at);
    } else {
        const auto* right = reinterpret_cast<const Vec3*>(pb + 0x04);
        const auto* up    = reinterpret_cast<const Vec3*>(pb + 0x14);
        const auto* at    = reinterpret_cast<const Vec3*>(pb + 0x24);
        const auto* pos   = reinterpret_cast<const Vec3*>(pb + offsets::kEntityMatrixPos);
        const auto* vel   = reinterpret_cast<const Vec3*>(pb + offsets::kPhysicalMoveSpeed);
        snap.inVehicle = false;
        snap.pos = *pos;
        snap.vel = IsValidVel(*vel) ? *vel : Vec3{};
        snap.rot = BasisToQuat(*right, *up, *at);
        samplePedBones(ped, snap);
    }

    if (IsValidPos(snap.pos)) {
        lastPreReplaySample_ = snap;
        hasPreReplaySample_ = true;
        net_->SubmitLocalSample(snap);
    }
}

void GhostRenderer::OnAfterRenderEffects() {
    if (rwShuttingDown_)
        return;
    ++frameCount_;
    const uint64_t nowMs = GetTickCount64();
    SampleLocalPlayer(nowMs);

    const int32_t gameState = *reinterpret_cast<const int32_t*>(addr_->gGameState);
    const uint8_t cutscene = *reinterpret_cast<const uint8_t*>(addr_->cutsceneRunning);
    const uint8_t menuActive = *reinterpret_cast<const uint8_t*>(addr_->menuManager + offsets::kMenuActive);
    const uint8_t replayMode = *reinterpret_cast<const uint8_t*>(addr_->replayMode);
    if (gameState != addr_->playingGameState || cutscene != 0 || menuActive != 0 || replayMode == 1) {
        frameGhosts_.clear();
        return;
    }

    AcquireSRWLockShared(&cfgLock_);
    const bool enabled = cfg_.ghostsEnabled;
    const int opacityPercent = cfg_.opacityPercent;
    const bool depthPrePass = cfg_.depthPrePass;
    ReleaseSRWLockShared(&cfgLock_);

    if (!enabled) {
        frameGhosts_.clear();
        return;
    }

    assets_.BeginFrame();
    net_->GetRenderStates(nowMs, frameGhosts_);
    const Vec3 camPos = ReadCameraPos(*addr_);
    const float baseAlpha = static_cast<float>(opacityPercent) * 2.55f;

    for (const GhostRenderState& g : frameGhosts_) {
        if (!g.visible || !IsValidPos(g.pos))
            continue;
        const float dist = std::sqrt(DistanceSq(camPos, g.pos));
        float nearFade = 1.0f;
        if (dist < 1.0f)
            nearFade = 0.0f;
        else if (dist < 1.6f)
            nearFade = (dist - 1.0f) / 0.6f;

        const uint8_t alpha = static_cast<uint8_t>(baseAlpha * nearFade);
        if (alpha > 1) {
            assets_.RenderGhost(g, alpha, depthPrePass, nowMs, camPos);
        }
    }
}

void GhostRenderer::ProcessRaceAndLocalEvents(uint64_t nowMs) {
    if (!addr_ || !net_)
        return;

    const NetStatus netSt = net_->GetStatus();
    if (netSt.state != ConnState::Connected) {
        startSeqInitialized_ = false;
        pendingNewGame_ = false;
        pendingGoAfterSpawn_ = false;
        prevWbState_ = 0;
        lastMissionScriptPtr_ = 0;
        lastMissionIdx_ = -1;
        return;
    }

    // 1. Auto-start New Game on server countdown completion (works from ANY menu page or in-game).
    // IMPORTANT: Never set m_bWantToRestart=1 while m_bMenuActive==1 inside DrawFonts!
    // Doing so exits win.cpp's loop before CMenuManager::SwitchMenuOnAndOff() runs, leaving
    // m_bMenuActive=1 and UserPause=1 stuck on the loading screen after InitialiseGame().
    const RaceStateView rs = net_->GetRaceState(nowMs);
    if (rs.valid) {
        if (!startSeqInitialized_) {
            startSeqInitialized_ = true;
            lastSeenStartSeq_ = rs.startSeq;
        } else if (rs.startSeq > lastSeenStartSeq_) {
            lastSeenStartSeq_ = rs.startSeq;
            pendingNewGame_ = true;
            pendingNewGameMs_ = nowMs;
            goBannerUntilMs_ = nowMs + 1600u;
            pendingGoAfterSpawn_ = true;
            if (logFn_)
                logFn_("RaceStart: countdown finished, requesting clean menu close & New Game.");
        }
    }

    if (pendingNewGame_) {
        auto* wantToLoad = reinterpret_cast<uint8_t*>(addr_->menuManager + offsets::kMenuWantToLoad);
        auto* wantToRestart = reinterpret_cast<uint8_t*>(addr_->menuManager + offsets::kMenuWantToRestart);
        auto* shutDownReq = reinterpret_cast<uint8_t*>(addr_->menuManager + offsets::kMenuShutDownReq);
        auto* menuActive = reinterpret_cast<uint8_t*>(addr_->menuManager + offsets::kMenuActive);

        *wantToLoad = 0;
        if (*menuActive != 0) {
            // Step 1: ask CMenuManager::Process() -> SwitchMenuOnAndOff() to cleanly close menu on next frame.
            *shutDownReq = 1;
            if ((nowMs - pendingNewGameMs_) > 2000u) {
                // Safety fallback if camera fade/widescreen blocked SwitchMenuOnAndOff for >2s.
                *menuActive = 0;
                *shutDownReq = 0;
                *reinterpret_cast<uint8_t*>(addr_->timerUserPause) = 0;
                if (logFn_)
                    logFn_("RaceStart: menu close timed out; clearing menuActive fallback.");
            }
        } else {
            // Step 2: menu is cleanly closed (or player was in-game); trigger New Game restart cleanly.
            *shutDownReq = 0;
            *wantToRestart = 1;
            pendingNewGame_ = false;
            goBannerUntilMs_ = 0;
            if (logFn_)
                logFn_("RaceStart: menu closed, launched New Game (m_bWantToRestart=1).");
        }
    }

    const int32_t gameState = *reinterpret_cast<const int32_t*>(addr_->gGameState);
    if (gameState != addr_->playingGameState) {
        lastMissionScriptPtr_ = 0;
        lastMissionIdx_ = -1;
        return;
    }

    if (pendingGoAfterSpawn_ && !pendingNewGame_ &&
        *reinterpret_cast<const uint8_t*>(addr_->menuManager + offsets::kMenuActive) == 0 &&
        *reinterpret_cast<const uint8_t*>(addr_->cutsceneRunning) == 0) {
        pendingGoAfterSpawn_ = false;
        goBannerUntilMs_ = nowMs + 1600u;
    }

    // 2. Wasted / Busted edge detection on local player (CWorld::Players[0].m_WBState).
    const int8_t wbState = *reinterpret_cast<const int8_t*>(addr_->players + offsets::kPlayerWbState);
    if (wbState != prevWbState_) {
        if (wbState == 1)
            net_->QueueLobbyEvent(LobbyEventKind::Wasted);
        else if (wbState == 2)
            net_->QueueLobbyEvent(LobbyEventKind::Busted);
        prevWbState_ = wbState;
    }

    // 3. Read-only SCM mission launch detection (CTheScripts::bAlreadyRunningAMissionScript,
    // pActiveScripts -> m_bIsMissionScript, and 256-byte prefix hash of loaded mission script).
    if (!missionHashes_.empty()) {
        const uint8_t running = *reinterpret_cast<const uint8_t*>(addr_->alreadyRunningMission);
        if (running == 0) {
            lastMissionScriptPtr_ = 0;
            lastMissionIdx_ = -1;
        } else {
            uintptr_t missionScript = 0;
            uintptr_t node = *reinterpret_cast<const uintptr_t*>(addr_->activeScripts);
            for (int iter = 0; iter < 96 && node != 0; ++iter) {
                if (*reinterpret_cast<const uint8_t*>(node + offsets::kScriptIsMission) != 0) {
                    missionScript = node;
                    break;
                }
                node = *reinterpret_cast<const uintptr_t*>(node + offsets::kScriptNext);
            }
            if (missionScript == 0) {
                lastMissionScriptPtr_ = 0;
                lastMissionIdx_ = -1;
            } else {
                const uint64_t prefixHash = Fnv1a64(
                    reinterpret_cast<const uint8_t*>(addr_->missionScriptBase),
                    kMissionHashPrefixBytes);
                const int scmIdx = FindMissionIndexByHash(missionHashes_, prefixHash);
                if (scmIdx >= 1 && scmIdx <= static_cast<int>(kVcMissionCount)) {
                    if (missionScript != lastMissionScriptPtr_ || scmIdx != lastMissionIdx_) {
                        lastMissionScriptPtr_ = missionScript;
                        lastMissionIdx_ = scmIdx;
                        net_->QueueLobbyEvent(LobbyEventKind::MissionStart, kVcMissionNames[scmIdx - 1]);
                    }
                } else if (scmIdx == 0) {
                    // MultiScriptArray[0] is the startup INITIAL script; ignore it.
                    lastMissionScriptPtr_ = missionScript;
                    lastMissionIdx_ = 0;
                }
            }
        }
    }
}

void GhostRenderer::DrawCountdownAndTimer(uint64_t nowMs, bool inGameplay) {
    if (!addr_ || !net_)
        return;
    const NetStatus netSt = net_->GetStatus();
    if (netSt.state != ConnState::Connected)
        return;
    const RaceStateView rs = net_->GetRaceState(nowMs);
    if (!rs.valid)
        return;

    const bool showCountdown = (rs.phase == RacePhase::Countdown && rs.countdownRemainMs > 0);
    const bool showGo = (nowMs < goBannerUntilMs_);
    const bool showTimer = inGameplay && (rs.phase == RacePhase::Running);
    if (!showCountdown && !showGo && !showTimer)
        return;

    BYTE savedDetails[0x60] = {};
    void* detailsPtr = reinterpret_cast<void*>(addr_->fontDetails);
    std::memcpy(savedDetails, detailsPtr, sizeof(savedDetails));

    auto setScale = reinterpret_cast<FontFloat2Fn>(addr_->fontSetScale);
    auto setColor = reinterpret_cast<FontColorFn>(addr_->fontSetColor);
    auto setDropColor = reinterpret_cast<FontColorFn>(addr_->fontSetDropColor);
    auto setDropShadow = reinterpret_cast<FontShortFn>(addr_->fontSetDropShadowPos);
    auto setFontStyle = reinterpret_cast<FontShortFn>(addr_->fontSetFontStyle);
    auto setPropOn = reinterpret_cast<VoidFn>(addr_->fontSetPropOn);
    auto setBgOff = reinterpret_cast<VoidFn>(addr_->fontSetBackgroundOff);
    auto setJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetJustifyOff);
    auto setRightJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetRightJustifyOff);
    auto setCentreOn = reinterpret_cast<VoidFn>(addr_->fontSetCentreOn);
    auto setCentreSize = reinterpret_cast<FontFloatFn>(addr_->fontSetCentreSize);
    auto setAlphaFade = reinterpret_cast<FontFloatFn>(addr_->fontSetAlphaFade);
    auto printW = reinterpret_cast<FontPrintFn>(addr_->fontPrintStringW);

    int32_t resW = *reinterpret_cast<const int32_t*>(addr_->screenWidth);
    int32_t resH = *reinterpret_cast<const int32_t*>(addr_->screenHeight);
    if (resW < 320 || resW > 7680) resW = 640;
    if (resH < 200 || resH > 4320) resH = 448;
    const float sw = static_cast<float>(resW);
    const float sh = static_cast<float>(resH);
    const float fx = sw / 640.0f;
    const float fy = sh / 448.0f;

    setFontStyle(1);
    setPropOn();
    setBgOff();
    setJustifyOff();
    setRightJustifyOff();
    setCentreOn();
    setCentreSize(sw);
    setAlphaFade(255.0f);
    setDropShadow(2);
    const CRGBA shadow{ 0, 0, 0, 235 };
    setDropColor(&shadow);

    auto printAsciiCenter = [&](float x, float y, float sx, float sy, const CRGBA& col, const char* txt) {
        unsigned short ws[32] = {};
        for (size_t i = 0; i < 31 && txt[i] != '\0'; ++i)
            ws[i] = static_cast<unsigned char>(txt[i]);
        setScale(sx, sy);
        setColor(&col);
        printW(x, y, ws);
    };

    if (showCountdown) {
        const uint32_t secs = (rs.countdownRemainMs + 999u) / 1000u;
        char cbuf[16] = {};
        std::snprintf(cbuf, sizeof(cbuf), "%u", secs);
        const CRGBA col = (secs <= 3) ? CRGBA{ 255, 90, 90, 255 } : CRGBA{ 255, 225, 80, 255 };
        printAsciiCenter(sw * 0.5f, sh * 0.34f, 2.0f * fx, 3.8f * fy, col, cbuf);
    } else if (showGo) {
        const CRGBA col{ 80, 255, 130, 255 };
        printAsciiCenter(sw * 0.5f, sh * 0.34f, 2.0f * fx, 3.8f * fy, col, "GO!");
    }

    if (showTimer) {
        char tbuf[24] = {};
        FormatRaceTimeMs(rs.elapsedMs, tbuf);
        if (rs.timerPaused) {
            strncat_s(tbuf, " PAUSED", _TRUNCATE);
        }
        const CRGBA col = rs.timerPaused ? CRGBA{ 80, 255, 130, 245 } : CRGBA{ 245, 245, 255, 235 };
        printAsciiCenter(sw * 0.5f, sh * 0.03f, 0.72f * fx, 1.40f * fy, col, tbuf);
    }

    std::memcpy(detailsPtr, savedDetails, sizeof(savedDetails));
}

void GhostRenderer::DrawProgressOverlay(uint64_t nowMs, bool compactCorner) {
    if (!addr_ || !net_)
        return;
    const NetStatus netSt = net_->GetStatus();
    if (netSt.state != ConnState::Connected)
        return;
    const RaceStateView rs = net_->GetRaceState(nowMs);
    if (!rs.valid || rs.rows.empty())
        return;

    std::vector<RaceRowView> sorted = rs.rows;
    auto sortRank = [](RaceRowStatus st) {
        switch (st) {
            case RaceRowStatus::Finished: return 0;
            case RaceRowStatus::InProgress: return 1;
            case RaceRowStatus::Ready: return 2;
            case RaceRowStatus::NotReady: return 3;
            case RaceRowStatus::DQ: return 4;
            default: return 5;
        }
    };
    std::stable_sort(sorted.begin(), sorted.end(), [&](const RaceRowView& a, const RaceRowView& b) {
        const int ra = sortRank(a.status);
        const int rb = sortRank(b.status);
        if (ra != rb) return ra < rb;
        if (a.status == RaceRowStatus::Finished)
            return a.finishTimeMs < b.finishTimeMs;
        return _stricmp(a.nickname, b.nickname) < 0;
    });

    BYTE savedDetails[0x60] = {};
    void* detailsPtr = reinterpret_cast<void*>(addr_->fontDetails);
    std::memcpy(savedDetails, detailsPtr, sizeof(savedDetails));

    auto setScale = reinterpret_cast<FontFloat2Fn>(addr_->fontSetScale);
    auto setColor = reinterpret_cast<FontColorFn>(addr_->fontSetColor);
    auto setDropColor = reinterpret_cast<FontColorFn>(addr_->fontSetDropColor);
    auto setDropShadow = reinterpret_cast<FontShortFn>(addr_->fontSetDropShadowPos);
    auto setFontStyle = reinterpret_cast<FontShortFn>(addr_->fontSetFontStyle);
    auto setPropOn = reinterpret_cast<VoidFn>(addr_->fontSetPropOn);
    auto setBgOff = reinterpret_cast<VoidFn>(addr_->fontSetBackgroundOff);
    auto setJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetJustifyOff);
    auto setRightJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetRightJustifyOff);
    auto setCentreOff = reinterpret_cast<VoidFn>(addr_->fontSetCentreOff);
    auto setWrapx = reinterpret_cast<FontFloatFn>(addr_->fontSetWrapx);
    auto setAlphaFade = reinterpret_cast<FontFloatFn>(addr_->fontSetAlphaFade);
    auto printW = reinterpret_cast<FontPrintFn>(addr_->fontPrintStringW);

    int32_t resW = *reinterpret_cast<const int32_t*>(addr_->screenWidth);
    int32_t resH = *reinterpret_cast<const int32_t*>(addr_->screenHeight);
    if (resW < 320 || resW > 7680) resW = 640;
    if (resH < 200 || resH > 4320) resH = 448;
    const float sw = static_cast<float>(resW);
    const float sh = static_cast<float>(resH);
    const float fx = sw / 640.0f;
    const float fy = sh / 448.0f;

    setFontStyle(2);
    setPropOn();
    setBgOff();
    setJustifyOff();
    setRightJustifyOff();
    setCentreOff();
    setWrapx(sw * 2.0f);
    setAlphaFade(255.0f);
    setDropShadow(compactCorner ? 1 : 2);
    const CRGBA shadow{ 0, 0, 0, 240 };
    setDropColor(&shadow);

    auto printAsciiLeft = [&](float x, float y, float sx, float sy, const CRGBA& col, const char* txt) {
        unsigned short ws[64] = {};
        for (size_t i = 0; i < 63 && txt[i] != '\0'; ++i)
            ws[i] = static_cast<unsigned char>(txt[i]);
        setScale(sx, sy);
        setColor(&col);
        printW(x, y, ws);
    };

    const size_t maxRows = (sorted.size() > 20) ? 20 : sorted.size();
    const float sx = (compactCorner ? 0.28f : 0.44f) * fx;
    const float sy = (compactCorner ? 0.56f : 0.88f) * fy;
    const float rowH = (compactCorner ? 10.5f : 16.5f) * fy;
    const float xName = compactCorner ? (sw - 230.0f * fx) : (sw * 0.22f);
    const float xProg = compactCorner ? (sw - 122.0f * fx) : (sw * 0.48f);
    float y = compactCorner
        ? (sh - 12.0f * fy - static_cast<float>(maxRows + 1) * rowH)
        : (sh * 0.16f);

    char hdr[64] = "RACE PROGRESS";
    if (compactCorner) {
        std::snprintf(hdr, sizeof(hdr), "PROGRESS");
    }
    if (rs.phase == RacePhase::Running) {
        char tbuf[24] = {};
        FormatRaceTimeMs(rs.elapsedMs, tbuf);
        if (compactCorner) {
            std::snprintf(hdr, sizeof(hdr), rs.timerPaused ? "PROGRESS [%s PAUSED]" : "PROGRESS [%s]", tbuf);
        } else {
            std::snprintf(hdr, sizeof(hdr), rs.timerPaused ? "RACE PROGRESS  [%s PAUSED]" : "RACE PROGRESS  [%s]", tbuf);
        }
    } else if (rs.phase == RacePhase::Countdown) {
        const uint32_t secs = (rs.countdownRemainMs + 999u) / 1000u;
        std::snprintf(hdr, sizeof(hdr), compactCorner ? "START IN %u..." : "STARTING IN %u...", secs);
    }
    const CRGBA hdrCol{ 255, 225, 110, 255 };
    printAsciiLeft(xName, y, sx * (compactCorner ? 1.05f : 1.12f), sy * (compactCorner ? 1.05f : 1.12f), hdrCol, hdr);
    y += rowH * (compactCorner ? 1.15f : 1.35f);

    for (size_t i = 0; i < maxRows; ++i) {
        const RaceRowView& row = sorted[i];
        char nameBuf[kNicknameBufSize] = {};
        if (compactCorner && std::strlen(row.nickname) > 13) {
            std::memcpy(nameBuf, row.nickname, 12);
            nameBuf[12] = '.';
            nameBuf[13] = '\0';
        } else {
            std::memcpy(nameBuf, row.nickname, sizeof(nameBuf));
        }
        char prog[48] = {};
        CRGBA col{ 240, 248, 255, 245 };
        if (row.status == RaceRowStatus::Finished) {
            FormatRaceTimeMs(row.finishTimeMs, prog);
            col = { 100, 255, 145, 255 };
        } else if (row.status == RaceRowStatus::InProgress) {
            if (row.currentMission[0] != '\0')
                std::snprintf(prog, sizeof(prog), "%s", row.currentMission);
            else
                std::snprintf(prog, sizeof(prog), "IN PROGRESS");
        } else if (row.status == RaceRowStatus::Ready) {
            std::snprintf(prog, sizeof(prog), "READY");
            col = { 130, 245, 160, 245 };
        } else if (row.status == RaceRowStatus::NotReady) {
            std::snprintf(prog, sizeof(prog), "NOT READY");
            col = { 210, 210, 210, 230 };
        } else {
            std::snprintf(prog, sizeof(prog), "DQ");
            col = { 255, 115, 115, 245 };
        }
        printAsciiLeft(xName, y, sx, sy, col, nameBuf);
        printAsciiLeft(xProg, y, sx, sy, col, prog);
        y += rowH;
    }

    std::memcpy(detailsPtr, savedDetails, sizeof(savedDetails));
}

void GhostRenderer::OnBeforeDrawFontsOverlay(bool /*allowMenu*/) {
    if (rwShuttingDown_)
        return;
    const uint64_t nowMs = GetTickCount64();
    ProcessRaceAndLocalEvents(nowMs);
    DrawCountdownAndTimer(nowMs, false);
    if (progressOverlayHeld_.load()) {
        DrawProgressOverlay(nowMs, false);
    }
}

void GhostRenderer::OnBeforeDrawFonts2d() {
    if (rwShuttingDown_)
        return;
    const uint64_t nowMs = GetTickCount64();
    ProcessRaceAndLocalEvents(nowMs);

    const int32_t gameState = *reinterpret_cast<const int32_t*>(addr_->gGameState);
    const uint8_t cutscene = *reinterpret_cast<const uint8_t*>(addr_->cutsceneRunning);
    const uint8_t menuActive = *reinterpret_cast<const uint8_t*>(addr_->menuManager + offsets::kMenuActive);
    const uint8_t replayMode = *reinterpret_cast<const uint8_t*>(addr_->replayMode);
    if (gameState == addr_->playingGameState && menuActive == 0) {
        DrawCountdownAndTimer(nowMs, true);
        AcquireSRWLockShared(&cfgLock_);
        const ProgressOverlayMode pmMode = cfg_.progressOverlayMode;
        ReleaseSRWLockShared(&cfgLock_);
        if (progressOverlayHeld_.load()) {
            DrawProgressOverlay(nowMs, false);
        } else if (pmMode == ProgressOverlayMode::AlwaysBottomRight && replayMode != 1) {
            DrawProgressOverlay(nowMs, true);
        }
    }
    if (frameGhosts_.empty())
        return;
    if (gameState != addr_->playingGameState || cutscene != 0 || menuActive != 0 || replayMode == 1)
        return;

    AcquireSRWLockShared(&cfgLock_);
    const bool enabled = cfg_.ghostsEnabled;
    const NametagMode nmMode = cfg_.nametagMode;
    ReleaseSRWLockShared(&cfgLock_);
    if (!enabled)
        return;

    auto calcScreen = reinterpret_cast<CalcScreenCoorsFn>(addr_->calcScreenCoors);
    auto losFn = reinterpret_cast<GetIsLOSClearFn>(addr_->getIsLineOfSightClear);
    const Vec3 camPos = ReadCameraPos(*addr_);

    // Save CFont::Details (JP 0x0097C828..0x0097C887).
    BYTE savedDetails[0x60] = {};
    void* detailsPtr = reinterpret_cast<void*>(addr_->fontDetails);
    std::memcpy(savedDetails, detailsPtr, sizeof(savedDetails));

    auto setScale = reinterpret_cast<FontFloat2Fn>(addr_->fontSetScale);
    auto setColor = reinterpret_cast<FontColorFn>(addr_->fontSetColor);
    auto setDropColor = reinterpret_cast<FontColorFn>(addr_->fontSetDropColor);
    auto setDropShadow = reinterpret_cast<FontShortFn>(addr_->fontSetDropShadowPos);
    auto setFontStyle = reinterpret_cast<FontShortFn>(addr_->fontSetFontStyle);
    auto setPropOn = reinterpret_cast<VoidFn>(addr_->fontSetPropOn);
    auto setBgOff = reinterpret_cast<VoidFn>(addr_->fontSetBackgroundOff);
    auto setJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetJustifyOff);
    auto setRightJustifyOff = reinterpret_cast<VoidFn>(addr_->fontSetRightJustifyOff);
    auto setCentreOn = reinterpret_cast<VoidFn>(addr_->fontSetCentreOn);
    auto setCentreSize = reinterpret_cast<FontFloatFn>(addr_->fontSetCentreSize);
    auto setAlphaFade = reinterpret_cast<FontFloatFn>(addr_->fontSetAlphaFade);
    auto printW = reinterpret_cast<FontPrintFn>(addr_->fontPrintStringW);

    setFontStyle(1);
    setPropOn();
    setBgOff();
    setJustifyOff();
    setRightJustifyOff();
    setCentreOn();
    setCentreSize(640.0f);
    setAlphaFade(255.0f);
    setDropShadow(1);
    const CRGBA shadow{ 0, 0, 0, 220 };
    setDropColor(&shadow);
    const CRGBA textCol{ 230, 248, 255, 240 };
    const CRGBA replayCol{ 200, 220, 255, 210 };

    for (const GhostRenderState& g : frameGhosts_) {
        if (!g.visible || g.nickname[0] == '\0' || !IsValidPos(g.pos))
            continue;
        float zOff = 1.25f;
        if (g.inVehicle) {
            const VehicleEntry* vinfo = FindVehicleById(g.modelId);
            if (vinfo && vinfo->kind == VehicleKind::RealHeli) zOff = 2.15f;
            else if (vinfo && vinfo->kind == VehicleKind::Bike) zOff = 1.45f;
            else zOff = 1.65f;
        }
        Vec3 head = { g.pos.x, g.pos.y, g.pos.z + zOff };
        const float dist = std::sqrt(DistanceSq(camPos, head));
        if (dist < 1.2f)
            continue;

        bool drawTag = true;
        if (nmMode != NametagMode::AlwaysVisible) {
            const bool bypassWithin100 = (nmMode == NametagMode::BehindWallsWithin100 && dist <= 100.0f);
            if (!bypassWithin100) {
                LosCacheEntry& entry = losCache_[g.slotId];
                if (entry.frame == 0 || (frameCount_ - entry.frame) >= 2) {
                    entry.frame = frameCount_;
                    entry.clear = losFn(camPos, head, true, false, false, false, false, false, false);
                }
                drawTag = entry.clear;
            }
        }
        if (!camDiagLogged_ && logFn_) {
            camDiagLogged_ = true;
            char buf[200];
            std::snprintf(buf, sizeof(buf),
                "NametagDiag: activeCam=%u cam=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f) dist=%.2f mode=%d draw=%d",
                *reinterpret_cast<const uint8_t*>(addr_->cameraActiveCam),
                camPos.x, camPos.y, camPos.z, head.x, head.y, head.z, dist,
                static_cast<int>(nmMode), drawTag ? 1 : 0);
            logFn_(buf);
        }
        if (!drawTag)
            continue;

        Vec3 screen{};
        float sw = 0.0f, sh = 0.0f;
        if (!calcScreen(head, &screen, &sw, &sh, false))
            continue;

        float scale = 0.78f;
        if (dist > 20.0f) {
            scale = 0.78f - (dist - 20.0f) * 0.0024f;
            if (scale < 0.54f) scale = 0.54f;
        }
        setScale(scale, scale * 1.95f);
        setColor(g.isFrozenReplay ? &replayCol : &textCol);

        unsigned short wname[kNicknameBufSize] = {};
        for (size_t i = 0; i < kMaxNicknameLen && g.nickname[i] != '\0'; ++i)
            wname[i] = static_cast<unsigned char>(g.nickname[i]);
        printW(screen.x, screen.y - 26.0f, wname);
    }

    std::memcpy(detailsPtr, savedDetails, sizeof(savedDetails));
}

} // namespace vcgr
