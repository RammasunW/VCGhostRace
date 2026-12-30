#include "ghost_assets.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include "../shared/skin_catalog.h"
#include "../shared/weapon_catalog.h"

namespace vcgr {

namespace {

// RenderWare constants verified from plugin-sdk rwplcore.h / rwcore.h / rpworld.h.
constexpr int kRwStreamMemory = 3;
constexpr int kRwStreamRead = 1;
constexpr uint32_t kRwIdClump = 0x10u;
constexpr uint32_t kRwIdTexDictionary = 0x16u;
constexpr uint32_t kRpGeometryModulateMaterialColor = 0x40u;

constexpr int kRwRenderStateTextureRaster = 1;
constexpr int kRwRenderStateZTestEnable = 6;
constexpr int kRwRenderStateShadeMode = 7;
constexpr int kRwRenderStateZWriteEnable = 8;
constexpr int kRwRenderStateSrcBlend = 10;
constexpr int kRwRenderStateDestBlend = 11;
constexpr int kRwRenderStateVertexAlphaEnable = 12;
constexpr int kRwRenderStateFogEnable = 14;
constexpr int kRwRenderStateCullMode = 20;

constexpr int kRwShadeModeGouraud = 2;
constexpr int kRwBlendZero = 1;
constexpr int kRwBlendOne = 2;
constexpr int kRwBlendSrcAlpha = 5;
constexpr int kRwBlendInvSrcAlpha = 6;
constexpr int kRwCullModeNone = 1;
constexpr int kRwPrimTypeTriList = 3;
constexpr uint32_t kRwIm3DVertexRgba = 16;

constexpr int32_t kHAnimPopParent = 0x01;
constexpr int32_t kHAnimPushParent = 0x02;
constexpr int32_t kHAnimFlagLocalSpace = 0x4000;

constexpr size_t kRwFrameModellingOff = 0x10;
constexpr size_t kRwFrameChildOff = 0x98;
constexpr size_t kRwFrameNextOff = 0x9C;
constexpr size_t kRpObjectParentOff = 0x04;
constexpr size_t kRpAtomicGeometryOff = 0x18;
constexpr size_t kRpGeometryFlagsOff = 0x08;
constexpr size_t kRpGeometryMatListPtrOff = 0x20;
constexpr size_t kRpGeometryMatListCountOff = 0x24;
constexpr size_t kRpMaterialColorOff = 0x04;

using RwRenderStateSetFn = int(__cdecl*)(int, void*);
using RwRenderStateGetFn = int(__cdecl*)(int, void*);
using RwD3D8SetRenderStateFn = int(__cdecl*)(uint32_t, uint32_t);
using RwD3D8GetRenderStateFn = void(__cdecl*)(uint32_t, void*);

// Direct3D8 render state constants (d3d8to9 compatible).
constexpr uint32_t kD3drsAlphaTestEnable = 15u;
constexpr uint32_t kD3drsZFunc = 23u;
constexpr uint32_t kD3drsAlphaRef = 24u;
constexpr uint32_t kD3drsAlphaBlendEnable = 27u;
constexpr uint32_t kD3drsColorWriteEnable = 168u;
constexpr uint32_t kD3dcmpLessEqual = 4u;
using RwIm3DTransformFn = void*(__cdecl*)(void*, uint32_t, void*, uint32_t);
using RwIm3DEndFn = int(__cdecl*)();
using RwIm3DRenderIndexedPrimitiveFn = int(__cdecl*)(int, uint16_t*, int);
using RwStreamOpenFn = void*(__cdecl*)(int, int, const void*);
using RwStreamCloseFn = int(__cdecl*)(void*, void*);
using RwStreamFindChunkFn = int(__cdecl*)(void*, uint32_t, uint32_t*, uint32_t*);
using RwTexDictStreamReadFn = void*(__cdecl*)(void*);
using RwTexDictDestroyFn = int(__cdecl*)(void*);
using RwTexDictGetCurrentFn = void*(__cdecl*)();
using RwTexDictSetCurrentFn = void*(__cdecl*)(void*);
using RpClumpStreamReadFn = void*(__cdecl*)(void*);
using RpClumpDestroyFn = int(__cdecl*)(void*);
using RpClumpRenderFn = void*(__cdecl*)(void*);
using RpAtomicCallbackFn = void*(__cdecl*)(void*, void*);
using RpClumpForAllAtomicsFn = void*(__cdecl*)(void*, RpAtomicCallbackFn, void*);
using RwFrameUpdateObjectsFn = void*(__cdecl*)(void*);
using RwFrameCallbackFn = void*(__cdecl*)(void*, void*);
using RwFrameForAllChildrenFn = void*(__cdecl*)(void*, RwFrameCallbackFn, void*);
using RpHAnimFrameGetHierarchyFn = void*(__cdecl*)(void*);
using RpSkinAtomicSetHierarchyFn = void*(__cdecl*)(void*, void*);

uint32_t MakeColor(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(b);
}

bool IsLikelyBike(uint16_t modelId) {
    return modelId == 166 || modelId == 178 || modelId == 191 ||
           modelId == 192 || modelId == 193 || modelId == 198;
}

template <typename Mat>
Mat MakeIdentity() {
    Mat m{};
    m.right = { 1.0f, 0.0f, 0.0f };
    m.up = { 0.0f, 1.0f, 0.0f };
    m.at = { 0.0f, 0.0f, 1.0f };
    m.pos = { 0.0f, 0.0f, 0.0f };
    m.flags = 0x00020003u; // rwMATRIXTYPEORTHONORMAL | rwMATRIXINTERNALIDENTITY
    return m;
}

template <typename Mat>
void QuatToMatrix(const Quat& q, const Vec3& pos, Mat& m) {
    Vec3 r{}, u{}, a{};
    QuatToBasis(q, r, u, a);
    m.right = { r.x, r.y, r.z };
    m.up = { u.x, u.y, u.z };
    m.at = { a.x, a.y, a.z };
    m.pos = { pos.x, pos.y, pos.z };
    m.flags = 0x00000003u; // rwMATRIXTYPEORTHONORMAL (NEVER set rwMATRIXINTERNALIDENTITY!)
    m.pad1 = 0;
    m.pad2 = 0;
    m.pad3 = 0;
}

// RenderWare row-vector multiplication: out = local * parent.
template <typename Mat>
void MulMatrix(const Mat& l, const Mat& p, Mat& out) {
    out.right.x = l.right.x * p.right.x + l.right.y * p.up.x + l.right.z * p.at.x;
    out.right.y = l.right.x * p.right.y + l.right.y * p.up.y + l.right.z * p.at.y;
    out.right.z = l.right.x * p.right.z + l.right.y * p.up.z + l.right.z * p.at.z;

    out.up.x = l.up.x * p.right.x + l.up.y * p.up.x + l.up.z * p.at.x;
    out.up.y = l.up.x * p.right.y + l.up.y * p.up.y + l.up.z * p.at.y;
    out.up.z = l.up.x * p.right.z + l.up.y * p.up.z + l.up.z * p.at.z;

    out.at.x = l.at.x * p.right.x + l.at.y * p.up.x + l.at.z * p.at.x;
    out.at.y = l.at.x * p.right.y + l.at.y * p.up.y + l.at.z * p.at.y;
    out.at.z = l.at.x * p.right.z + l.at.y * p.up.z + l.at.z * p.at.z;

    out.pos.x = l.pos.x * p.right.x + l.pos.y * p.up.x + l.pos.z * p.at.x + p.pos.x;
    out.pos.y = l.pos.x * p.right.y + l.pos.y * p.up.y + l.pos.z * p.at.y + p.pos.y;
    out.pos.z = l.pos.x * p.right.z + l.pos.y * p.up.z + l.pos.z * p.at.z + p.pos.z;

    out.flags = 0x00000003u; // rwMATRIXTYPEORTHONORMAL (NEVER set rwMATRIXINTERNALIDENTITY!)
    out.pad1 = 0;
    out.pad2 = 0;
    out.pad3 = 0;
}

int32_t FindCoreBoneTagIndex(int32_t nodeId) {
    for (size_t i = 0; i < kCoreBoneCount; ++i) {
        if (kCoreBoneTags[i] == nodeId)
            return static_cast<int32_t>(i);
    }
    return -1;
}

void* FindHierarchyRecursive(void* frame, RpHAnimFrameGetHierarchyFn getHier) {
    if (!frame)
        return nullptr;
    if (void* h = getHier(frame))
        return h;
    const auto* fb = static_cast<const BYTE*>(frame);
    void* child = *reinterpret_cast<void* const*>(fb + kRwFrameChildOff);
    while (child) {
        if (void* found = FindHierarchyRecursive(child, getHier))
            return found;
        const auto* cb = static_cast<const BYTE*>(child);
        child = *reinterpret_cast<void* const*>(cb + kRwFrameNextOff);
    }
    return nullptr;
}

void CollectFrameByNodeId(void* frame, int32_t pluginOff, std::unordered_map<int32_t, void*>& out) {
    if (!frame)
        return;
    const auto* fb = static_cast<const BYTE*>(frame);
    const int32_t nodeId = *reinterpret_cast<const int32_t*>(fb + pluginOff);
    if (nodeId >= 0 && out.find(nodeId) == out.end()) {
        out[nodeId] = frame;
    }
    void* child = *reinterpret_cast<void* const*>(fb + kRwFrameChildOff);
    while (child) {
        CollectFrameByNodeId(child, pluginOff, out);
        const auto* cb = static_cast<const BYTE*>(child);
        child = *reinterpret_cast<void* const*>(cb + kRwFrameNextOff);
    }
}

struct SavedMaterialState {
    uint8_t* geomFlagsPtr;
    uint32_t origGeomFlags;
    struct MatEntry {
        uint8_t* colorPtr;
        uint8_t origColor[4];
    };
    std::vector<MatEntry> mats;
};

struct CollectMatCtx {
    uint8_t alpha;
    std::vector<SavedMaterialState> saved;
};

void* __cdecl ApplyAlphaAtomicCB(void* atomic, void* data) {
    auto* ctx = static_cast<CollectMatCtx*>(data);
    uint8_t* geom = *reinterpret_cast<uint8_t* const*>(static_cast<const BYTE*>(atomic) + kRpAtomicGeometryOff);
    if (!geom)
        return atomic;

    SavedMaterialState st{};
    st.geomFlagsPtr = geom + kRpGeometryFlagsOff;
    std::memcpy(&st.origGeomFlags, st.geomFlagsPtr, 4);
    const uint32_t newFlags = st.origGeomFlags | kRpGeometryModulateMaterialColor;
    std::memcpy(st.geomFlagsPtr, &newFlags, 4);

    uint8_t** mats = *reinterpret_cast<uint8_t** const*>(geom + kRpGeometryMatListPtrOff);
    const int32_t matCount = *reinterpret_cast<const int32_t*>(geom + kRpGeometryMatListCountOff);
    if (mats && matCount > 0 && matCount < 256) {
        st.mats.reserve(static_cast<size_t>(matCount));
        for (int32_t i = 0; i < matCount; ++i) {
            if (!mats[i]) continue;
            SavedMaterialState::MatEntry me{};
            me.colorPtr = mats[i] + kRpMaterialColorOff;
            std::memcpy(me.origColor, me.colorPtr, 4);
            // Modulate alpha while keeping original RGB intact.
            me.colorPtr[3] = static_cast<uint8_t>((static_cast<uint32_t>(me.origColor[3]) * ctx->alpha) / 255u);
            st.mats.push_back(me);
        }
    }
    ctx->saved.push_back(std::move(st));
    return atomic;
}

struct AttachHierCtx {
    RpSkinAtomicSetHierarchyFn setFn;
    void* hier;
};

void* __cdecl AttachHierCB(void* atomic, void* data) {
    auto* ctx = static_cast<AttachHierCtx*>(data);
    ctx->setFn(atomic, ctx->hier);
    return atomic;
}

} // namespace

GhostAssets::~GhostAssets() {
    Shutdown();
}

void GhostAssets::Bind(const AddrTable* addr, const std::wstring& gameDir, AssetLogFn logFn) {
    Shutdown();
    addr_ = addr;
    logFn_ = logFn;
    archiveOpened_ = archive_.Open(gameDir);
    if (logFn_) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "GhostAssets: gta3.img archive %s (%zu entries).",
            archiveOpened_ ? "opened" : "FAILED", archive_.EntryCount());
        logFn_(buf);
    }
}

void GhostAssets::Shutdown(bool destroyRwObjects) {
    if (destroyRwObjects) {
        for (auto& kv : pedCache_) {
            DestroyPedEntry(kv.second);
        }
        for (auto& kv : weaponCache_) {
            DestroyWeaponEntry(kv.second);
        }
    }
    pedCache_.clear();
    weaponCache_.clear();
    archive_.Close();
    archiveOpened_ = false;
}

void GhostAssets::BeginFrame() {
    ++frameSeq_;
    loadsThisFrame_ = 0;
}

uint32_t GhostAssets::ComputeStreamingChecksum() const {
    if (!addr_)
        return 0;
    // FNV-1a over models 0..295 (all peds, vehicles, weapons) — read-only non-interference proof.
    uint32_t h = 2166136261u;
    const auto* base = reinterpret_cast<const BYTE*>(addr_->streamingInfo);
    const size_t total = 296u * offsets::kStreamingInfoStride;
    for (size_t i = 0; i < total; ++i) {
        h ^= base[i];
        h *= 16777619u;
    }
    return h;
}

void GhostAssets::DestroyPedEntry(CachedPed& e) {
    if (!addr_)
        return;
    if (e.ownsMatrixArray && e.hier) {
        e.hier->pMatrixArray = nullptr;
        e.hier->pMatrixArrayUnaligned = nullptr;
    }
    if (e.clump) {
        reinterpret_cast<RpClumpDestroyFn>(addr_->rpClumpDestroy)(e.clump);
        e.clump = nullptr;
    }
    if (e.txd) {
        reinterpret_cast<RwTexDictDestroyFn>(addr_->rwTexDictDestroy)(e.txd);
        e.txd = nullptr;
    }
    e.hier = nullptr;
    e.ownsMatrixArray = false;
    e.matrixStorage.clear();
}

void GhostAssets::DestroyWeaponEntry(CachedWeapon& e) {
    if (!addr_)
        return;
    if (e.clump) {
        reinterpret_cast<RpClumpDestroyFn>(addr_->rpClumpDestroy)(e.clump);
        e.clump = nullptr;
    }
    if (e.txd) {
        reinterpret_cast<RwTexDictDestroyFn>(addr_->rwTexDictDestroy)(e.txd);
        e.txd = nullptr;
    }
}

void GhostAssets::EvictOldestPedIfFull() {
    if (pedCache_.size() < kMaxCachedPeds)
        return;
    auto oldest = pedCache_.begin();
    for (auto it = pedCache_.begin(); it != pedCache_.end(); ++it) {
        if (it->second.lastUsedFrame < oldest->second.lastUsedFrame)
            oldest = it;
    }
    DestroyPedEntry(oldest->second);
    pedCache_.erase(oldest);
}

void GhostAssets::EvictOldestWeaponIfFull() {
    if (weaponCache_.size() < kMaxCachedWeapons)
        return;
    auto oldest = weaponCache_.begin();
    for (auto it = weaponCache_.begin(); it != weaponCache_.end(); ++it) {
        if (it->second.lastUsedFrame < oldest->second.lastUsedFrame)
            oldest = it;
    }
    DestroyWeaponEntry(oldest->second);
    weaponCache_.erase(oldest);
}

bool GhostAssets::LoadTxdAndClump(const char* assetName, void*& outTxd, void*& outClump) {
    outTxd = nullptr;
    outClump = nullptr;
    if (!archiveOpened_ || !addr_ || !assetName || !assetName[0])
        return false;

    std::string txdFile = std::string(assetName) + ".txd";
    std::string dffFile = std::string(assetName) + ".dff";
    std::vector<uint8_t> txdBytes, dffBytes;
    if (!archive_.ReadEntry(txdFile.c_str(), txdBytes) ||
        !archive_.ReadEntry(dffFile.c_str(), dffBytes)) {
        return false;
    }

    auto streamOpen = reinterpret_cast<RwStreamOpenFn>(addr_->rwStreamOpen);
    auto streamClose = reinterpret_cast<RwStreamCloseFn>(addr_->rwStreamClose);
    auto findChunk = reinterpret_cast<RwStreamFindChunkFn>(addr_->rwStreamFindChunk);
    auto txdRead = reinterpret_cast<RwTexDictStreamReadFn>(addr_->rwTexDictStreamRead);
    auto txdDestroy = reinterpret_cast<RwTexDictDestroyFn>(addr_->rwTexDictDestroy);
    auto txdGetCur = reinterpret_cast<RwTexDictGetCurrentFn>(addr_->rwTexDictGetCurrent);
    auto txdSetCur = reinterpret_cast<RwTexDictSetCurrentFn>(addr_->rwTexDictSetCurrent);
    auto clumpRead = reinterpret_cast<RpClumpStreamReadFn>(addr_->rpClumpStreamRead);

    auto logFail = [&](const char* stage) {
        if (logFn_) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "GhostAssets: '%s' failed at %s.", assetName, stage);
            logFn_(buf);
        }
    };

    // Load private TXD from memory stream (RwStreamOpen takes RwMemory { start, length }).
    RwMemory txdMem{ txdBytes.data(), static_cast<uint32_t>(txdBytes.size()) };
    void* txdStream = streamOpen(kRwStreamMemory, kRwStreamRead, &txdMem);
    if (!txdStream) {
        logFail("txdStreamOpen");
        return false;
    }
    void* txd = nullptr;
    if (findChunk(txdStream, kRwIdTexDictionary, nullptr, nullptr)) {
        txd = txdRead(txdStream);
    } else {
        logFail("txdFindChunk(0x16)");
    }
    streamClose(txdStream, nullptr);
    if (!txd) {
        logFail("txdRead");
        return false;
    }

    // Bind private TXD only around RpClumpStreamRead, preserving VC's active TXD.
    void* prevTxd = txdGetCur();
    txdSetCur(txd);

    RwMemory dffMem{ dffBytes.data(), static_cast<uint32_t>(dffBytes.size()) };
    void* dffStream = streamOpen(kRwStreamMemory, kRwStreamRead, &dffMem);
    void* clump = nullptr;
    if (dffStream) {
        if (findChunk(dffStream, kRwIdClump, nullptr, nullptr)) {
            clump = clumpRead(dffStream);
        } else {
            logFail("dffFindChunk(0x10)");
        }
        streamClose(dffStream, nullptr);
    } else {
        logFail("dffStreamOpen");
    }

    txdSetCur(prevTxd);

    if (!clump) {
        logFail("clumpRead");
        txdDestroy(txd);
        return false;
    }
    outTxd = txd;
    outClump = clump;
    return true;
}

GhostAssets::CachedPed* GhostAssets::GetOrLoadPed(uint16_t skinId) {
    auto it = pedCache_.find(skinId);
    if (it != pedCache_.end()) {
        it->second.lastUsedFrame = frameSeq_;
        return (it->second.clump && !it->second.loadFailed) ? &it->second : nullptr;
    }
    if (!archiveOpened_ || loadsThisFrame_ >= 1)
        return nullptr;

    const SkinEntry* info = FindSkinById(skinId);
    if (!info)
        return nullptr;

    ++loadsThisFrame_;
    EvictOldestPedIfFull();

    const uint32_t chkBefore = !streamingCheckLogged_ ? ComputeStreamingChecksum() : 0;

    CachedPed entry{};
    entry.skinId = skinId;
    entry.assetName = info->asset;
    entry.lastUsedFrame = frameSeq_;

    if (!LoadTxdAndClump(info->asset, entry.txd, entry.clump)) {
        entry.loadFailed = true;
        if (logFn_) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "GhostAssets: FAILED loading ped '%s' (skin=%u).",
                info->asset, skinId);
            logFn_(buf);
        }
        pedCache_[skinId] = std::move(entry);
        return nullptr;
    }

    // Locate and attach RpHAnimHierarchy for skinning & bone poses.
    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(entry.clump) + kRpObjectParentOff);
    auto getHier = reinterpret_cast<RpHAnimFrameGetHierarchyFn>(addr_->rpHAnimFrameGetHierarchy);
    auto* hier = static_cast<RwHAnimHierarchy34*>(FindHierarchyRecursive(rootFrame, getHier));
    if (hier && hier->numNodes > 0 && hier->numNodes <= 64 && hier->pNodeInfo) {
        entry.hier = hier;
        AttachHierCtx actx{ reinterpret_cast<RpSkinAtomicSetHierarchyFn>(addr_->rpSkinAtomicSetHAnimHierarchy), hier };
        reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics)(entry.clump, &AttachHierCB, &actx);

        // Ensure 16-byte aligned matrix array exists.
        if (!hier->pMatrixArray) {
            entry.matrixStorage.resize(static_cast<size_t>(hier->numNodes) * sizeof(RwMatrix) + 16u, 0);
            uintptr_t rawAddr = reinterpret_cast<uintptr_t>(entry.matrixStorage.data());
            uintptr_t aligned = (rawAddr + 15u) & ~static_cast<uintptr_t>(15u);
            hier->pMatrixArray = reinterpret_cast<RwMatrix*>(aligned);
            hier->pMatrixArrayUnaligned = entry.matrixStorage.data();
            entry.ownsMatrixArray = true;
        }

        // Gather rest-pose matrices from the .dff frame tree (by HAnim node ID).
        const int32_t pluginOff = *reinterpret_cast<const int32_t*>(addr_->hAnimFrameOffsetPtr);
        std::unordered_map<int32_t, void*> framesById;
        CollectFrameByNodeId(rootFrame, pluginOff, framesById);

        entry.restMatrices.resize(static_cast<size_t>(hier->numNodes));
        entry.nodeTagIndex.resize(static_cast<size_t>(hier->numNodes), -1);
        for (int32_t i = 0; i < hier->numNodes; ++i) {
            const int32_t nid = hier->pNodeInfo[i].nodeID;
            entry.nodeTagIndex[static_cast<size_t>(i)] = FindCoreBoneTagIndex(nid);
            if (nid == kBoneTagRightHand)
                entry.rightHandNodeIdx = i;

            void* f = hier->pNodeInfo[i].pFrame;
            if (!f) {
                auto fit = framesById.find(nid);
                if (fit != framesById.end())
                    f = fit->second;
            }
            if (f) {
                std::memcpy(&entry.restMatrices[static_cast<size_t>(i)],
                    static_cast<const BYTE*>(f) + kRwFrameModellingOff, sizeof(RwMatrix));
            } else {
                entry.restMatrices[static_cast<size_t>(i)] = MakeIdentity<RwMatrix>();
            }
        }
    }

    if (!streamingCheckLogged_) {
        streamingCheckLogged_ = true;
        const uint32_t chkAfter = ComputeStreamingChecksum();
        if (logFn_) {
            char buf[220];
            std::snprintf(buf, sizeof(buf),
                "GhostAssets: loaded ped '%s' (hier=%p nodes=%d flags=0x%X rhs=%d) CStreamingChk=0x%08X->0x%08X (%s)",
                info->asset, hier, hier ? hier->numNodes : 0, hier ? hier->flags : 0,
                entry.rightHandNodeIdx, chkBefore, chkAfter,
                (chkBefore == chkAfter) ? "UNCHANGED" : "CHANGED!");
            logFn_(buf);
        }
    } else if (logFn_) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "GhostAssets: loaded ped '%s' (skin=%u).", info->asset, skinId);
        logFn_(buf);
    }

    auto inserted = pedCache_.emplace(skinId, std::move(entry));
    return &inserted.first->second;
}

GhostAssets::CachedWeapon* GhostAssets::GetOrLoadWeapon(uint8_t weaponType) {
    const char* name = WeaponAssetName(weaponType);
    if (!name)
        return nullptr;
    auto it = weaponCache_.find(weaponType);
    if (it != weaponCache_.end()) {
        it->second.lastUsedFrame = frameSeq_;
        return (it->second.clump && !it->second.loadFailed) ? &it->second : nullptr;
    }
    if (!archiveOpened_ || loadsThisFrame_ >= 1)
        return nullptr;

    ++loadsThisFrame_;
    EvictOldestWeaponIfFull();

    CachedWeapon entry{};
    entry.weaponType = weaponType;
    entry.assetName = name;
    entry.lastUsedFrame = frameSeq_;
    if (!LoadTxdAndClump(name, entry.txd, entry.clump)) {
        entry.loadFailed = true;
        if (logFn_) {
            char buf[128];
            std::snprintf(buf, sizeof(buf), "GhostAssets: FAILED loading weapon '%s' (%u).", name, weaponType);
            logFn_(buf);
        }
        weaponCache_[weaponType] = std::move(entry);
        return nullptr;
    }
    if (logFn_) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "GhostAssets: loaded weapon '%s' (%u).", name, weaponType);
        logFn_(buf);
    }
    auto inserted = weaponCache_.emplace(weaponType, std::move(entry));
    return &inserted.first->second;
}

void GhostAssets::RenderClumpTranslucent(void* clump, uint8_t alpha, bool depthPrePass) const {
    auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
    auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);
    auto d3dSet = reinterpret_cast<RwD3D8SetRenderStateFn>(addr_->rwD3D8SetRenderState);
    auto d3dGet = reinterpret_cast<RwD3D8GetRenderStateFn>(addr_->rwD3D8GetRenderState);
    auto clumpRender = reinterpret_cast<RpClumpRenderFn>(addr_->rpClumpRender);
    auto forAllAtomics = reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics);

    void* prevZTest = nullptr;
    void* prevZWrite = nullptr;
    void* prevSrc = nullptr;
    void* prevDst = nullptr;
    void* prevVertAlpha = nullptr;
    getState(kRwRenderStateZTestEnable, &prevZTest);
    getState(kRwRenderStateZWriteEnable, &prevZWrite);
    getState(kRwRenderStateSrcBlend, &prevSrc);
    getState(kRwRenderStateDestBlend, &prevDst);
    getState(kRwRenderStateVertexAlphaEnable, &prevVertAlpha);

    uint32_t prevColorWrite = 0x0Fu;
    uint32_t prevAlphaTest = 0u;
    uint32_t prevAlphaRef = 0u;
    uint32_t prevAlphaBlend = 0u;
    uint32_t prevZFunc = kD3dcmpLessEqual;
    d3dGet(kD3drsColorWriteEnable, &prevColorWrite);
    d3dGet(kD3drsAlphaTestEnable, &prevAlphaTest);
    d3dGet(kD3drsAlphaRef, &prevAlphaRef);
    d3dGet(kD3drsAlphaBlendEnable, &prevAlphaBlend);
    d3dGet(kD3drsZFunc, &prevZFunc);

    setState(kRwRenderStateZTestEnable, reinterpret_cast<void*>(1));
    d3dSet(kD3drsZFunc, kD3dcmpLessEqual);

    // Pass 1: depth-only pre-pass with COLORWRITEENABLE=0 (zero color pixels can leak
    // even if RpSkin/RxD3D8 disables alpha blending on opaque-looking materials).
    if (depthPrePass && alpha < 250) {
        d3dSet(kD3drsColorWriteEnable, 0u);
        setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(1));
        clumpRender(clump);
        d3dSet(kD3drsColorWriteEnable, prevColorWrite);
    }

    // Pass 2: alpha-blended color pass (restores every material & geometry flag afterward).
    CollectMatCtx matCtx{};
    matCtx.alpha = alpha;
    forAllAtomics(clump, &ApplyAlphaAtomicCB, &matCtx);

    d3dSet(kD3drsAlphaTestEnable, 0u);
    d3dSet(kD3drsAlphaRef, 0u);
    setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(alpha >= 250 ? 1 : 0));
    setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
    setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendInvSrcAlpha));
    d3dSet(kD3drsAlphaBlendEnable, alpha >= 250 ? 0u : 1u);
    clumpRender(clump);

    for (const SavedMaterialState& st : matCtx.saved) {
        if (st.geomFlagsPtr)
            std::memcpy(st.geomFlagsPtr, &st.origGeomFlags, 4);
        for (const SavedMaterialState::MatEntry& me : st.mats) {
            std::memcpy(me.colorPtr, me.origColor, 4);
        }
    }

    d3dSet(kD3drsColorWriteEnable, prevColorWrite);
    d3dSet(kD3drsAlphaTestEnable, prevAlphaTest);
    d3dSet(kD3drsAlphaRef, prevAlphaRef);
    d3dSet(kD3drsAlphaBlendEnable, prevAlphaBlend);
    d3dSet(kD3drsZFunc, prevZFunc);
    setState(kRwRenderStateZTestEnable, prevZTest);
    setState(kRwRenderStateZWriteEnable, prevZWrite);
    setState(kRwRenderStateSrcBlend, prevSrc);
    setState(kRwRenderStateDestBlend, prevDst);
    setState(kRwRenderStateVertexAlphaEnable, prevVertAlpha);
}

void GhostAssets::DrawBox(const RwMatrix& m, float hx, float hy, float hz,
    float ox, float oy, float oz, uint32_t color) const {
    auto xform = reinterpret_cast<RwIm3DTransformFn>(addr_->rwIm3DTransform);
    auto end3d = reinterpret_cast<RwIm3DEndFn>(addr_->rwIm3DEnd);
    auto drawIdx = reinterpret_cast<RwIm3DRenderIndexedPrimitiveFn>(addr_->rwIm3DRenderIndexedPrimitive);

    RwIm3DVertex verts[8] = {};
    const float x0 = ox - hx, x1 = ox + hx;
    const float y0 = oy - hy, y1 = oy + hy;
    const float z0 = oz - hz, z1 = oz + hz;

    const RwV3d corners[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 },
        { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 },
    };
    for (int i = 0; i < 8; ++i) {
        verts[i].objVertex = corners[i];
        verts[i].color = color;
    }

    static uint16_t kIndices[36] = {
        0, 2, 1, 0, 3, 2,
        4, 5, 6, 4, 6, 7,
        0, 1, 5, 0, 5, 4,
        2, 3, 7, 2, 7, 6,
        1, 2, 6, 1, 6, 5,
        3, 0, 4, 3, 4, 7,
    };

    RwMatrix mat = m;
    if (xform(verts, 8, &mat, kRwIm3DVertexRgba)) {
        drawIdx(kRwPrimTypeTriList, kIndices, 36);
        end3d();
    }
}

void GhostAssets::RenderPlaceholder(const GhostRenderState& ghost, uint8_t alpha, uint64_t nowMs) const {
    auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
    auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);

    void* prevTex = nullptr;
    void* prevZTest = nullptr;
    void* prevZWrite = nullptr;
    void* prevShade = nullptr;
    void* prevSrc = nullptr;
    void* prevDst = nullptr;
    void* prevVertAlpha = nullptr;
    void* prevFog = nullptr;
    void* prevCull = nullptr;
    getState(kRwRenderStateTextureRaster, &prevTex);
    getState(kRwRenderStateZTestEnable, &prevZTest);
    getState(kRwRenderStateZWriteEnable, &prevZWrite);
    getState(kRwRenderStateShadeMode, &prevShade);
    getState(kRwRenderStateSrcBlend, &prevSrc);
    getState(kRwRenderStateDestBlend, &prevDst);
    getState(kRwRenderStateVertexAlphaEnable, &prevVertAlpha);
    getState(kRwRenderStateFogEnable, &prevFog);
    getState(kRwRenderStateCullMode, &prevCull);

    setState(kRwRenderStateTextureRaster, nullptr);
    setState(kRwRenderStateZTestEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateShadeMode, reinterpret_cast<void*>(kRwShadeModeGouraud));
    setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
    setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendInvSrcAlpha));
    setState(kRwRenderStateFogEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateCullMode, reinterpret_cast<void*>(kRwCullModeNone));

    RwMatrix m{};
    QuatToMatrix(ghost.rot, ghost.pos, m);

    const uint8_t rBase = ghost.isFrozenReplay ? 180 : 100;
    const uint8_t gBase = ghost.isFrozenReplay ? 200 : 210;
    const uint8_t bBase = 255;

    if (ghost.inVehicle) {
        const bool bike = IsLikelyBike(ghost.modelId);
        const uint32_t bodyCol = MakeColor(alpha, rBase, gBase, bBase);
        const uint32_t cabinCol = MakeColor(alpha, 200, 235, 255);
        if (bike) {
            DrawBox(m, 0.30f, 1.00f, 0.40f, 0.0f, 0.0f, -0.05f, bodyCol);
            DrawBox(m, 0.22f, 0.18f, 0.36f, 0.0f, -0.10f, 0.55f, cabinCol);
            DrawBox(m, 0.16f, 0.16f, 0.16f, 0.0f, -0.02f, 1.05f, cabinCol);
        } else {
            DrawBox(m, 0.90f, 2.05f, 0.42f, 0.0f, 0.0f, 0.00f, bodyCol);
            DrawBox(m, 0.78f, 1.05f, 0.32f, 0.0f, -0.15f, 0.65f, cabinCol);
        }

        setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendOne));
        const uint8_t glowA = static_cast<uint8_t>((alpha * 180u) / 255u);
        if ((ghost.lightSirenFlags & kVehLightHeadlightsOn) != 0) {
            const uint32_t hlCol = MakeColor(glowA, 255, 245, 200);
            if (bike) {
                DrawBox(m, 0.14f, 0.20f, 0.14f, 0.0f, 1.08f, 0.25f, hlCol);
            } else {
                if ((ghost.lightSirenFlags & kVehLightFrontLeftBroken) == 0)
                    DrawBox(m, 0.18f, 0.22f, 0.12f, -0.62f, 2.15f, 0.06f, hlCol);
                if ((ghost.lightSirenFlags & kVehLightFrontRightBroken) == 0)
                    DrawBox(m, 0.18f, 0.22f, 0.12f, 0.62f, 2.15f, 0.06f, hlCol);
            }
        }
        if ((ghost.lightSirenFlags & kVehLightSirenActive) != 0) {
            const bool redPhase = ((nowMs / 180u) & 1u) == 0;
            const uint32_t redCol = MakeColor(redPhase ? glowA : (glowA / 4), 255, 45, 45);
            const uint32_t blueCol = MakeColor(redPhase ? (glowA / 4) : glowA, 60, 140, 255);
            DrawBox(m, 0.20f, 0.18f, 0.14f, -0.28f, -0.05f, 1.12f, redCol);
            DrawBox(m, 0.20f, 0.18f, 0.14f, 0.28f, -0.05f, 1.12f, blueCol);
        }
    } else {
        const uint32_t bodyCol = MakeColor(alpha, rBase, gBase, bBase);
        const uint32_t headCol = MakeColor(alpha, 235, 245, 255);
        const uint32_t noseCol = MakeColor(alpha, 255, 190, 90);
        DrawBox(m, 0.22f, 0.16f, 0.42f, 0.0f, 0.0f, -0.52f, bodyCol);
        DrawBox(m, 0.26f, 0.16f, 0.36f, 0.0f, 0.0f, 0.20f, bodyCol);
        DrawBox(m, 0.16f, 0.16f, 0.16f, 0.0f, 0.0f, 0.72f, headCol);
        DrawBox(m, 0.06f, 0.14f, 0.05f, 0.0f, 0.22f, 0.72f, noseCol);
    }

    setState(kRwRenderStateTextureRaster, prevTex);
    setState(kRwRenderStateZTestEnable, prevZTest);
    setState(kRwRenderStateZWriteEnable, prevZWrite);
    setState(kRwRenderStateShadeMode, prevShade);
    setState(kRwRenderStateSrcBlend, prevSrc);
    setState(kRwRenderStateDestBlend, prevDst);
    setState(kRwRenderStateVertexAlphaEnable, prevVertAlpha);
    setState(kRwRenderStateFogEnable, prevFog);
    setState(kRwRenderStateCullMode, prevCull);
}

void GhostAssets::RenderGhost(const GhostRenderState& ghost, uint8_t alpha, bool depthPrePass, uint64_t nowMs) {
    if (!addr_ || alpha == 0)
        return;

    // Vehicles upgrade from placeholder to private gta3.img clumps in Phase 3.
    if (ghost.inVehicle) {
        RenderPlaceholder(ghost, alpha, nowMs);
        return;
    }

    CachedPed* ped = GetOrLoadPed(ghost.skinId);
    if (!ped || !ped->clump || !ped->hier || !ped->hier->pMatrixArray) {
        RenderPlaceholder(ghost, alpha, nowMs);
        return;
    }

    // Update clump root frame world matrix.
    RwMatrix rootWorld{};
    QuatToMatrix(ghost.rot, ghost.pos, rootWorld);
    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(ped->clump) + kRpObjectParentOff);
    if (rootFrame) {
        std::memcpy(static_cast<BYTE*>(rootFrame) + kRwFrameModellingOff, &rootWorld, sizeof(RwMatrix));
        reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(rootFrame);
    }

    // Build skinning matrices via explicit push/pop stack using rest-pose offsets + received bone rotations.
    RwHAnimHierarchy34* hier = ped->hier;
    const bool localSpace = (hier->flags & kHAnimFlagLocalSpace) != 0;
    RwMatrix stack[64]{};
    int sp = 0;
    RwMatrix curParent = localSpace ? MakeIdentity<RwMatrix>() : rootWorld;
    RwMatrix handWorldMat = rootWorld;
    bool haveHandWorld = false;

    const bool hasPose = (ghost.boneCount == kCoreBoneCount);
    for (int32_t i = 0; i < hier->numNodes; ++i) {
        const RwHAnimNodeInfo34& ni = hier->pNodeInfo[i];
        if (ni.flags & kHAnimPushParent) {
            if (sp < 63)
                stack[sp++] = curParent;
        }

        RwMatrix local = ped->restMatrices[static_cast<size_t>(i)];
        const int32_t tagIdx = ped->nodeTagIndex[static_cast<size_t>(i)];
        if (hasPose && tagIdx >= 0 && tagIdx < static_cast<int32_t>(kCoreBoneCount)) {
            Vec3 t = { local.pos.x, local.pos.y, local.pos.z };
            if (ni.nodeID == 1 && (ghost.pelvisOffset.x * ghost.pelvisOffset.x +
                                   ghost.pelvisOffset.y * ghost.pelvisOffset.y +
                                   ghost.pelvisOffset.z * ghost.pelvisOffset.z) > 1e-6f) {
                t = ghost.pelvisOffset;
            }
            QuatToMatrix(ghost.boneQuat[tagIdx], t, local);
        }

        RwMatrix combined{};
        MulMatrix(local, curParent, combined);
        hier->pMatrixArray[i] = combined;

        if (i == ped->rightHandNodeIdx) {
            if (localSpace)
                MulMatrix(combined, rootWorld, handWorldMat);
            else
                handWorldMat = combined;
            haveHandWorld = true;
        }

        if (ni.flags & kHAnimPopParent) {
            if (sp > 0)
                curParent = stack[--sp];
        } else {
            curParent = combined;
        }
    }

    RenderClumpTranslucent(ped->clump, alpha, depthPrePass);

    // Attach and render weapon clump at the ghost's right hand bone.
    if (haveHandWorld && ghost.weaponType > 0) {
        CachedWeapon* wep = GetOrLoadWeapon(ghost.weaponType);
        if (wep && wep->clump) {
            void* wepRoot = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(wep->clump) + kRpObjectParentOff);
            if (wepRoot) {
                std::memcpy(static_cast<BYTE*>(wepRoot) + kRwFrameModellingOff, &handWorldMat, sizeof(RwMatrix));
                reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(wepRoot);
            }
            RenderClumpTranslucent(wep->clump, alpha, depthPrePass);
        }
    }
}

} // namespace vcgr
