#include "ghost_assets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../shared/skin_catalog.h"
#include "../shared/weapon_catalog.h"

namespace vcgr {

namespace {

constexpr float kPi = 3.14159265359f;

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
constexpr size_t kRpObjectFlagsOff = 0x02;   // verified in JP RpClumpRender @ 0x0063FD41
constexpr uint8_t kRpAtomicRenderFlag = 0x04u;
constexpr size_t kRpObjectParentOff = 0x04;
constexpr size_t kRpAtomicGeometryOff = 0x18;
constexpr size_t kRpAtomicRenderCbOff = 0x48; // verified in JP RpClumpRender @ 0x0063FD58
constexpr size_t kRpGeometryFlagsOff = 0x08;
constexpr size_t kRpGeometryMatListPtrOff = 0x20;
constexpr size_t kRpGeometryMatListCountOff = 0x24;
constexpr size_t kRpMaterialColorOff = 0x04;

// Direct3D8 render state constants (d3d8to9 compatible).
constexpr uint32_t kD3drsAlphaTestEnable = 15u;
constexpr uint32_t kD3drsZFunc = 23u;
constexpr uint32_t kD3drsAlphaRef = 24u;
constexpr uint32_t kD3drsAlphaBlendEnable = 27u;
constexpr uint32_t kD3drsColorWriteEnable = 168u;
constexpr uint32_t kD3dcmpLessEqual = 4u;

using RwRenderStateSetFn = int(__cdecl*)(int, void*);
using RwRenderStateGetFn = int(__cdecl*)(int, void*);
using RwD3D8SetRenderStateFn = int(__cdecl*)(uint32_t, uint32_t);
using RwD3D8GetRenderStateFn = void(__cdecl*)(uint32_t, void*);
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
using RpAtomicRenderCbFn = void*(__cdecl*)(void*);
using RpClumpForAllAtomicsFn = void*(__cdecl*)(void*, RpAtomicCallbackFn, void*);
using RwFrameUpdateObjectsFn = void*(__cdecl*)(void*);
using RwFrameGetLtmFn = void*(__cdecl*)(void*);
using RpHAnimFrameGetHierarchyFn = void*(__cdecl*)(void*);
using RpSkinAtomicSetHierarchyFn = void*(__cdecl*)(void*, void*);
using GetFrameNodeNameFn = const char*(__cdecl*)(void*);

uint32_t MakeColor(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(b);
}

std::string ToLowerAscii(const char* s) {
    std::string out;
    if (!s) return out;
    for (; *s; ++s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*s))));
    }
    return out;
}

bool EndsWith(const std::string& s, const char* suffix) {
    const size_t sl = std::strlen(suffix);
    return s.size() >= sl && s.compare(s.size() - sl, sl, suffix) == 0;
}

bool StartsWith(const std::string& s, const char* prefix) {
    const size_t pl = std::strlen(prefix);
    return s.size() >= pl && s.compare(0, pl, prefix) == 0;
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD read = 0;
    const bool ok = ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) &&
                    read == out.size();
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

bool IsLikelyBike(uint16_t modelId) {
    const VehicleEntry* e = FindVehicleById(modelId);
    return e && e->kind == VehicleKind::Bike;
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
void MakeRotX(float rad, Mat& m) {
    const float c = std::cos(rad), s = std::sin(rad);
    m = {};
    m.right = { 1.0f, 0.0f, 0.0f };
    m.up    = { 0.0f, c, s };
    m.at    = { 0.0f, -s, c };
    m.flags = 0x00000003u;
}

template <typename Mat>
void MakeRotY(float rad, Mat& m) {
    const float c = std::cos(rad), s = std::sin(rad);
    m = {};
    m.right = { c, 0.0f, -s };
    m.up    = { 0.0f, 1.0f, 0.0f };
    m.at    = { s, 0.0f, c };
    m.flags = 0x00000003u;
}

template <typename Mat>
void MakeRotZ(float rad, Mat& m) {
    const float c = std::cos(rad), s = std::sin(rad);
    m = {};
    m.right = { c, s, 0.0f };
    m.up    = { -s, c, 0.0f };
    m.at    = { 0.0f, 0.0f, 1.0f };
    m.flags = 0x00000003u;
}

template <typename Mat>
void ScaleMatrixRows(Mat& m, float sx, float sy, float sz) {
    m.right.x *= sx; m.right.y *= sx; m.right.z *= sx;
    m.up.x    *= sy; m.up.y    *= sy; m.up.z    *= sy;
    m.at.x    *= sz; m.at.y    *= sz; m.at.z    *= sz;
    m.flags = 0x00000000u; // non-orthonormal when scaled; NEVER set internal identity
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

    out.flags = (l.flags & p.flags & 0x00000003u); // clear internal identity & orthonormal if scaled
    out.pad1 = 0;
    out.pad2 = 0;
    out.pad3 = 0;
}

template <typename Mat>
Vec3 TransformPoint(const Mat& m, const Vec3& p) {
    return {
        p.x * m.right.x + p.y * m.up.x + p.z * m.at.x + m.pos.x,
        p.x * m.right.y + p.y * m.up.y + p.z * m.at.y + m.pos.y,
        p.x * m.right.z + p.y * m.up.z + p.z * m.at.z + m.pos.z
    };
}

Vec3 Cross(const Vec3& a, const Vec3& b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

Vec3 NormalizeVec(const Vec3& v, const Vec3& fallback) {
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lenSq < 1e-8f) return fallback;
    const float inv = 1.0f / std::sqrt(lenSq);
    return { v.x * inv, v.y * inv, v.z * inv };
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

void ApplyAlphaToAtomic(uint8_t* atomic, uint8_t alpha, std::vector<SavedMaterialState>& saved) {
    uint8_t* geom = *reinterpret_cast<uint8_t* const*>(atomic + kRpAtomicGeometryOff);
    if (!geom)
        return;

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
            me.colorPtr[3] = static_cast<uint8_t>((static_cast<uint32_t>(me.origColor[3]) * alpha) / 255u);
            st.mats.push_back(me);
        }
    }
    saved.push_back(std::move(st));
}

void RestoreSavedMaterials(const std::vector<SavedMaterialState>& saved) {
    for (const SavedMaterialState& st : saved) {
        if (st.geomFlagsPtr)
            std::memcpy(st.geomFlagsPtr, &st.origGeomFlags, 4);
        for (const SavedMaterialState::MatEntry& me : st.mats) {
            std::memcpy(me.colorPtr, me.origColor, 4);
        }
    }
}

struct CollectMatCtx {
    uint8_t alpha;
    std::vector<SavedMaterialState> saved;
};

void* __cdecl ApplyAlphaAtomicCB(void* atomic, void* data) {
    auto* ctx = static_cast<CollectMatCtx*>(data);
    ApplyAlphaToAtomic(static_cast<uint8_t*>(atomic), ctx->alpha, ctx->saved);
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

struct CollectAtomicsCtx {
    std::vector<uint8_t*> list;
};

void* __cdecl CollectAtomicsCB(void* atomic, void* data) {
    static_cast<CollectAtomicsCtx*>(data)->list.push_back(static_cast<uint8_t*>(atomic));
    return atomic;
}

void ClassifyDamagePart(const std::string& lowerName, int8_t& outPanel, int8_t& outDoor) {
    outPanel = -1;
    outDoor = -1;
    if (StartsWith(lowerName, "wing_lf")) outPanel = 0;
    else if (StartsWith(lowerName, "wing_rf")) outPanel = 1;
    else if (StartsWith(lowerName, "wing_lr")) outPanel = 2;
    else if (StartsWith(lowerName, "wing_rr")) outPanel = 3;
    else if (StartsWith(lowerName, "windscreen")) outPanel = 4;
    else if (StartsWith(lowerName, "bump_front")) outPanel = 5;
    else if (StartsWith(lowerName, "bump_rear")) outPanel = 6;
    else if (StartsWith(lowerName, "bonnet")) outDoor = 0;
    else if (StartsWith(lowerName, "boot")) outDoor = 1;
    else if (StartsWith(lowerName, "door_lf")) outDoor = 2;
    else if (StartsWith(lowerName, "door_rf")) outDoor = 3;
    else if (StartsWith(lowerName, "door_lr")) outDoor = 4;
    else if (StartsWith(lowerName, "door_rr")) outDoor = 5;
}

bool IsExtraOrVloName(const std::string& lowerName) {
    return EndsWith(lowerName, "_vlo") ||
           lowerName == "extra1" || lowerName == "extra2" || lowerName == "extra3" ||
           lowerName == "extra4" || lowerName == "extra5" || lowerName == "extra6" ||
           EndsWith(lowerName, "_vlo_ok");
}

} // namespace

GhostAssets::~GhostAssets() {
    Shutdown();
}

void GhostAssets::Bind(const AddrTable* addr, const std::wstring& gameDir, AssetLogFn logFn) {
    Shutdown();
    addr_ = addr;
    gameDir_ = gameDir;
    logFn_ = logFn;
    LoadCarColors(gameDir);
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
        for (auto& kv : vehicleCache_) {
            DestroyVehicleEntry(kv.second);
        }
        DestroyWheels();
    }
    pedCache_.clear();
    weaponCache_.clear();
    vehicleCache_.clear();
    wheelAtomics_.clear();
    wheelsTxd_ = nullptr;
    wheelsClump_ = nullptr;
    wheelsLoaded_ = false;
    wheelsTried_ = false;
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

void GhostAssets::LoadCarColors(const std::wstring& gameDir) {
    for (int i = 0; i < 256; ++i) {
        carCols_[i] = { 200, 200, 200, 255 };
    }
    std::vector<uint8_t> raw;
    if (!ReadFileBytes(gameDir + L"\\data\\carcols.dat", raw)) {
        if (logFn_) logFn_("GhostAssets: WARNING failed to read data\\carcols.dat; using neutral car colors.");
        return;
    }
    std::string text(raw.begin(), raw.end());
    bool inCol = false;
    int idx = 0;
    size_t pos = 0;
    while (pos < text.size() && idx < 256) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        size_t start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos) continue;
        size_t end = line.find_last_not_of(" \t\r");
        line = line.substr(start, end - start + 1);
        std::string low = ToLowerAscii(line.c_str());
        if (!inCol) {
            if (low == "col") inCol = true;
            continue;
        }
        if (low == "end") break;
        int r = 0, g = 0, b = 0;
        if (sscanf_s(line.c_str(), "%d , %d , %d", &r, &g, &b) == 3) {
            carCols_[idx].r = static_cast<uint8_t>((r < 0) ? 0 : ((r > 255) ? 255 : r));
            carCols_[idx].g = static_cast<uint8_t>((g < 0) ? 0 : ((g > 255) ? 255 : g));
            carCols_[idx].b = static_cast<uint8_t>((b < 0) ? 0 : ((b > 255) ? 255 : b));
            carCols_[idx].a = 255;
            ++idx;
        }
    }
    if (logFn_) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "GhostAssets: loaded %d colors from data\\carcols.dat.", idx);
        logFn_(buf);
    }
}

void GhostAssets::DestroyWheels() {
    if (!addr_)
        return;
    if (wheelsClump_) {
        reinterpret_cast<RpClumpDestroyFn>(addr_->rpClumpDestroy)(wheelsClump_);
        wheelsClump_ = nullptr;
    }
    if (wheelsTxd_) {
        reinterpret_cast<RwTexDictDestroyFn>(addr_->rwTexDictDestroy)(wheelsTxd_);
        wheelsTxd_ = nullptr;
    }
    wheelAtomics_.clear();
    wheelsLoaded_ = false;
}

bool GhostAssets::EnsureWheelsLoaded() {
    if (wheelsTried_)
        return wheelsLoaded_;
    if (loadsThisFrame_ >= 1)
        return false;
    wheelsTried_ = true;
    ++loadsThisFrame_;

    std::vector<uint8_t> txdBytes, dffBytes;
    if (!ReadFileBytes(gameDir_ + L"\\models\\generic\\wheels.TXD", txdBytes) ||
        !ReadFileBytes(gameDir_ + L"\\models\\generic\\wheels.DFF", dffBytes)) {
        if (logFn_) logFn_("GhostAssets: FAILED reading models\\generic\\wheels.{TXD,DFF}.");
        return false;
    }
    if (!LoadTxdAndClumpFromBytes("wheels", txdBytes, dffBytes, wheelsTxd_, wheelsClump_)) {
        if (logFn_) logFn_("GhostAssets: FAILED loading wheels clump.");
        return false;
    }

    auto getName = reinterpret_cast<GetFrameNodeNameFn>(addr_->getFrameNodeName);
    CollectAtomicsCtx actx{};
    reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics)(wheelsClump_, &CollectAtomicsCB, &actx);

    static constexpr int16_t kWheelIds[] = { 237, 238, 239, 250, 251, 252, 253, 254, 255, 256 };
    for (uint8_t* atomic : actx.list) {
        void* frm = *reinterpret_cast<void* const*>(atomic + kRpObjectParentOff);
        if (!frm) continue;
        std::string nm = ToLowerAscii(getName(frm));
        for (int16_t wid : kWheelIds) {
            const char* target = WheelFrameNameL0(wid);
            if (target && nm == target) {
                wheelAtomics_[wid] = atomic;
                // Zero parent frame offsets in wheels.DFF (e.g. wheel_saloon sits at y=-5.25, wheel_sport at y=-6.75).
                void* p = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(frm) + kRpObjectParentOff);
                while (p) {
                    const RwMatrix id = MakeIdentity<RwMatrix>();
                    std::memcpy(static_cast<BYTE*>(p) + kRwFrameModellingOff, &id, sizeof(RwMatrix));
                    p = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(p) + kRpObjectParentOff);
                }
            }
        }
    }
    if (void* root = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(wheelsClump_) + kRpObjectParentOff)) {
        reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(root);
    }
    wheelsLoaded_ = !wheelAtomics_.empty();
    if (logFn_) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "GhostAssets: loaded wheels.DFF (%zu/10 L0 wheel atomics).", wheelAtomics_.size());
        logFn_(buf);
    }
    return wheelsLoaded_;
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

void GhostAssets::DestroyVehicleEntry(CachedVehicle& e) {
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
    e.rootFrame = nullptr;
    e.atomics.clear();
    e.mats1.clear();
    e.mats2.clear();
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

void GhostAssets::EvictOldestVehicleIfFull() {
    if (vehicleCache_.size() < kMaxCachedVehicles)
        return;
    auto oldest = vehicleCache_.begin();
    for (auto it = vehicleCache_.begin(); it != vehicleCache_.end(); ++it) {
        if (it->second.lastUsedFrame < oldest->second.lastUsedFrame)
            oldest = it;
    }
    DestroyVehicleEntry(oldest->second);
    vehicleCache_.erase(oldest);
}

bool GhostAssets::LoadTxdAndClumpFromBytes(const char* assetName,
    const std::vector<uint8_t>& txdBytes, const std::vector<uint8_t>& dffBytes,
    void*& outTxd, void*& outClump) {
    outTxd = nullptr;
    outClump = nullptr;
    if (!addr_ || txdBytes.empty() || dffBytes.empty())
        return false;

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

    RwMemory txdMem{ const_cast<uint8_t*>(txdBytes.data()), static_cast<uint32_t>(txdBytes.size()) };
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

    void* prevTxd = txdGetCur();
    txdSetCur(txd);

    RwMemory dffMem{ const_cast<uint8_t*>(dffBytes.data()), static_cast<uint32_t>(dffBytes.size()) };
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
    return LoadTxdAndClumpFromBytes(assetName, txdBytes, dffBytes, outTxd, outClump);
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

    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(entry.clump) + kRpObjectParentOff);
    auto getHier = reinterpret_cast<RpHAnimFrameGetHierarchyFn>(addr_->rpHAnimFrameGetHierarchy);
    auto* hier = static_cast<RwHAnimHierarchy34*>(FindHierarchyRecursive(rootFrame, getHier));
    if (hier && hier->numNodes > 0 && hier->numNodes <= 64 && hier->pNodeInfo) {
        entry.hier = hier;
        AttachHierCtx actx{ reinterpret_cast<RpSkinAtomicSetHierarchyFn>(addr_->rpSkinAtomicSetHAnimHierarchy), hier };
        reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics)(entry.clump, &AttachHierCB, &actx);

        if (!hier->pMatrixArray) {
            entry.matrixStorage.resize(static_cast<size_t>(hier->numNodes) * sizeof(RwMatrix) + 16u, 0);
            uintptr_t rawAddr = reinterpret_cast<uintptr_t>(entry.matrixStorage.data());
            uintptr_t aligned = (rawAddr + 15u) & ~static_cast<uintptr_t>(15u);
            hier->pMatrixArray = reinterpret_cast<RwMatrix*>(aligned);
            hier->pMatrixArrayUnaligned = entry.matrixStorage.data();
            entry.ownsMatrixArray = true;
        }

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

GhostAssets::CachedVehicle* GhostAssets::GetOrLoadVehicle(uint16_t modelId) {
    auto it = vehicleCache_.find(modelId);
    if (it != vehicleCache_.end()) {
        it->second.lastUsedFrame = frameSeq_;
        return (it->second.clump && !it->second.loadFailed) ? &it->second : nullptr;
    }
    if (!archiveOpened_ || loadsThisFrame_ >= 1)
        return nullptr;

    const VehicleEntry* info = FindVehicleById(modelId);
    if (!info)
        return nullptr;

    ++loadsThisFrame_;
    EvictOldestVehicleIfFull();

    const uint32_t chkBefore = !vehStreamingCheckLogged_ ? ComputeStreamingChecksum() : 0;

    CachedVehicle entry{};
    entry.modelId = modelId;
    entry.kind = info->kind;
    entry.wheelId = info->wheelId;
    entry.wheelScale = info->wheelScale;
    entry.hideDriver = info->hideDriver;
    entry.assetName = info->asset;
    entry.lastUsedFrame = frameSeq_;

    if (!LoadTxdAndClump(info->asset, entry.txd, entry.clump)) {
        entry.loadFailed = true;
        if (logFn_) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "GhostAssets: FAILED loading vehicle '%s' (model=%u).",
                info->asset, modelId);
            logFn_(buf);
        }
        vehicleCache_[modelId] = std::move(entry);
        return nullptr;
    }

    auto getName = reinterpret_cast<GetFrameNodeNameFn>(addr_->getFrameNodeName);
    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(entry.clump) + kRpObjectParentOff);
    entry.rootFrame = rootFrame;

    // Walk frame tree with accumulated local-to-clump transform to capture positions & moving frames.
    struct Walk {
        CachedVehicle* v;
        GetFrameNodeNameFn getName;
        void* root;
        void Visit(void* frm, const RwMatrix& parentAcc) {
            if (!frm) return;
            const auto* fb = static_cast<const BYTE*>(frm);
            RwMatrix local{};
            std::memcpy(&local, fb + kRwFrameModellingOff, sizeof(RwMatrix));
            RwMatrix acc{};
            if (frm == root) acc = MakeIdentity<RwMatrix>();
            else MulMatrix(local, parentAcc, acc);

            std::string nm = ToLowerAscii(getName(frm));
            auto saveRef = [&](FrameRef& ref) {
                ref.frame = frm;
                ref.rest = local;
            };

            if (nm == "ped_frontseat") { v->seatPos = { acc.pos.x, acc.pos.y, acc.pos.z }; v->hasSeatPos = true; }
            else if (nm == "headlights") { v->headlightPos = { acc.pos.x, acc.pos.y, acc.pos.z }; v->hasHeadlightPos = true; }
            else if (nm == "taillights") { v->taillightPos = { acc.pos.x, acc.pos.y, acc.pos.z }; v->hasTaillightPos = true; }
            else if (nm == "wheel_lf_dummy") saveRef(v->wheelDummies[0]);
            else if (nm == "wheel_lb_dummy") saveRef(v->wheelDummies[1]);
            else if (nm == "wheel_rf_dummy") saveRef(v->wheelDummies[2]);
            else if (nm == "wheel_rb_dummy") saveRef(v->wheelDummies[3]);
            else if (nm == "wheel_lm_dummy") saveRef(v->wheelDummies[4]);
            else if (nm == "wheel_rm_dummy") saveRef(v->wheelDummies[5]);
            else if (nm == "bonnet_dummy") saveRef(v->doors[0]);
            else if (nm == "boot_dummy") saveRef(v->doors[1]);
            else if (nm == "door_lf_dummy") saveRef(v->doors[2]);
            else if (nm == "door_rf_dummy") saveRef(v->doors[3]);
            else if (nm == "door_lr_dummy") saveRef(v->doors[4]);
            else if (nm == "door_rr_dummy") saveRef(v->doors[5]);
            else if (nm == "toprotor") saveRef(v->topRotor);
            else if (nm == "rearrotor" || nm == "backrotor") saveRef(v->rearRotor);
            else if (nm == "boat_moving_hi") saveRef(v->boatProp);
            else if (nm == "windscreen_dummy") saveRef(v->windscreenTurret);
            else if (nm == "chassis_dummy") saveRef(v->bikeChassis);
            else if (nm == "forks_front") saveRef(v->bikeForksFront);
            else if (nm == "handlebars") saveRef(v->bikeHandlebars);
            else if (nm == "wheel_front") saveRef(v->bikeWheelFront);
            else if (nm == "wheel_rear") saveRef(v->bikeWheelRear);

            void* child = *reinterpret_cast<void* const*>(fb + kRwFrameChildOff);
            while (child) {
                Visit(child, acc);
                child = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(child) + kRwFrameNextOff);
            }
        }
    };
    Walk walker{ &entry, getName, rootFrame };
    walker.Visit(rootFrame, MakeIdentity<RwMatrix>());

    // Index all atomics (damage states, hidden *_vlo / extra*) and editable color materials.
    CollectAtomicsCtx actx{};
    reinterpret_cast<RpClumpForAllAtomicsFn>(addr_->rpClumpForAllAtomics)(entry.clump, &CollectAtomicsCB, &actx);
    entry.atomics.reserve(actx.list.size());
    for (uint8_t* atomic : actx.list) {
        VehicleAtomicInfo ai{};
        ai.atomic = atomic;
        ai.origFlags = atomic[kRpObjectFlagsOff];
        void* frm = *reinterpret_cast<void* const*>(atomic + kRpObjectParentOff);
        std::string nm = frm ? ToLowerAscii(getName(frm)) : std::string();
        if (IsExtraOrVloName(nm)) {
            ai.permHidden = true;
            atomic[kRpObjectFlagsOff] &= static_cast<uint8_t>(~kRpAtomicRenderFlag);
        } else {
            ai.isOk = EndsWith(nm, "_ok");
            ai.isDam = EndsWith(nm, "_dam");
            if (ai.isOk || ai.isDam) {
                ClassifyDamagePart(nm, ai.panelIdx, ai.doorIdx);
            }
            if (ai.isDam) {
                atomic[kRpObjectFlagsOff] &= static_cast<uint8_t>(~kRpAtomicRenderFlag);
            }
        }
        entry.atomics.push_back(ai);

        // Editable color1 (0x3C,0xFF,0x00) and color2 (0xFF,0x00,0xAF) material collection.
        uint8_t* geom = *reinterpret_cast<uint8_t* const*>(atomic + kRpAtomicGeometryOff);
        if (!geom) continue;
        uint8_t** mats = *reinterpret_cast<uint8_t** const*>(geom + kRpGeometryMatListPtrOff);
        const int32_t matCount = *reinterpret_cast<const int32_t*>(geom + kRpGeometryMatListCountOff);
        if (mats && matCount > 0 && matCount < 256) {
            for (int32_t mi = 0; mi < matCount; ++mi) {
                if (!mats[mi]) continue;
                uint8_t* cp = mats[mi] + kRpMaterialColorOff;
                if (cp[0] == 0x3Cu && cp[1] == 0xFFu && cp[2] == 0x00u) {
                    EditableMat em{ cp, { cp[0], cp[1], cp[2], cp[3] } };
                    entry.mats1.push_back(em);
                } else if (cp[0] == 0xFFu && cp[1] == 0x00u && cp[2] == 0xAFu) {
                    EditableMat em{ cp, { cp[0], cp[1], cp[2], cp[3] } };
                    entry.mats2.push_back(em);
                }
            }
        }
    }

    if (!vehStreamingCheckLogged_) {
        vehStreamingCheckLogged_ = true;
        const uint32_t chkAfter = ComputeStreamingChecksum();
        if (logFn_) {
            char buf[240];
            std::snprintf(buf, sizeof(buf),
                "GhostAssets: loaded veh '%s' (id=%u atomics=%zu mats=%zu/%zu seat=%d hl=%d) CStreamingChk=0x%08X->0x%08X (%s)",
                info->asset, modelId, entry.atomics.size(), entry.mats1.size(), entry.mats2.size(),
                entry.hasSeatPos ? 1 : 0, entry.hasHeadlightPos ? 1 : 0,
                chkBefore, chkAfter, (chkBefore == chkAfter) ? "UNCHANGED" : "CHANGED!");
            logFn_(buf);
        }
    } else if (logFn_) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "GhostAssets: loaded veh '%s' (id=%u).", info->asset, modelId);
        logFn_(buf);
    }

    auto inserted = vehicleCache_.emplace(modelId, std::move(entry));
    return &inserted.first->second;
}

void GhostAssets::ApplyPedPose(CachedPed& ped, const GhostRenderState& ghost, const RwMatrix& rootWorld,
    RwMatrix* outHandWorld, bool* outHaveHand) const {
    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(ped.clump) + kRpObjectParentOff);
    if (rootFrame) {
        std::memcpy(static_cast<BYTE*>(rootFrame) + kRwFrameModellingOff, &rootWorld, sizeof(RwMatrix));
        reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(rootFrame);
    }

    RwHAnimHierarchy34* hier = ped.hier;
    const bool localSpace = (hier->flags & kHAnimFlagLocalSpace) != 0;
    RwMatrix stack[64]{};
    int sp = 0;
    RwMatrix curParent = localSpace ? MakeIdentity<RwMatrix>() : rootWorld;
    if (outHaveHand) *outHaveHand = false;

    const bool hasPose = (ghost.boneCount == kCoreBoneCount);
    for (int32_t i = 0; i < hier->numNodes; ++i) {
        const RwHAnimNodeInfo34& ni = hier->pNodeInfo[i];
        if (ni.flags & kHAnimPushParent) {
            if (sp < 63)
                stack[sp++] = curParent;
        }

        RwMatrix local = ped.restMatrices[static_cast<size_t>(i)];
        const int32_t tagIdx = ped.nodeTagIndex[static_cast<size_t>(i)];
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

        if (outHandWorld && outHaveHand && i == ped.rightHandNodeIdx) {
            if (localSpace) MulMatrix(combined, rootWorld, *outHandWorld);
            else *outHandWorld = combined;
            *outHaveHand = true;
        }

        if (ni.flags & kHAnimPopParent) {
            if (sp > 0) curParent = stack[--sp];
        } else {
            curParent = combined;
        }
    }
}

void GhostAssets::ApplySeatedDriverPose(CachedPed& ped, VehicleKind kind, const GhostRenderState& ghost,
    const RwMatrix& seatWorld) const {
    void* rootFrame = *reinterpret_cast<void* const*>(static_cast<const BYTE*>(ped.clump) + kRpObjectParentOff);
    if (rootFrame) {
        std::memcpy(static_cast<BYTE*>(rootFrame) + kRwFrameModellingOff, &seatWorld, sizeof(RwMatrix));
        reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(rootFrame);
    }

    RwHAnimHierarchy34* hier = ped.hier;
    const bool localSpace = (hier->flags & kHAnimFlagLocalSpace) != 0;
    RwMatrix stack[64]{};
    int sp = 0;
    RwMatrix curParent = localSpace ? MakeIdentity<RwMatrix>() : seatWorld;
    const bool isBike = (kind == VehicleKind::Bike);

    // Build upright Biped-space driving pose verified against player.dff frame axes.
    // Vehicle frame: +X right, +Y forward, +Z up.
    // In Biped local frame: +X runs along bone axis, +Y forward, +Z left/right.
    for (int32_t i = 0; i < hier->numNodes; ++i) {
        const RwHAnimNodeInfo34& ni = hier->pNodeInfo[i];
        if (ni.flags & kHAnimPushParent) {
            if (sp < 63) stack[sp++] = curParent;
        }

        RwMatrix local = ped.restMatrices[static_cast<size_t>(i)];
        const RwV3d savedPos = local.pos;
        RwMatrix ry{}, rz{}, rot{}, combinedLocal{};
        switch (ni.nodeID) {
            case 0: // BONE_root: clear duplicate rest basis so Pelvis is not rotated twice
                local = MakeIdentity<RwMatrix>();
                local.pos = savedPos;
                break;
            case 1: // BONE_pelvis: R=+Z (up), U=+Y (forward), A=-X (left), det=+1
                local = {};
                local.right = { 0.0f, 0.0f, 1.0f };
                local.up    = { 0.0f, 1.0f, 0.0f };
                local.at    = { -1.0f, 0.0f, 0.0f };
                local.pos   = { 0.0f, 0.0f, isBike ? 0.02f : -0.10f };
                local.flags = 0x00000003u;
                break;
            case 2: // BONE_spine: slight forward lean on bikes (inherited by torso & thighs)
                MakeRotZ(isBike ? 0.60f : 0.05f, rot);
                MulMatrix(rot, local, combinedLocal);
                combinedLocal.pos = savedPos;
                local = combinedLocal;
                break;
            case 3: // BONE_spine1: synced steering twist / bike rider lean
                if ((ghost.stateFlags & kFlagHasDriverPose) != 0) {
                    QuatToMatrix(ghost.driverTorsoQuat, { 0, 0, 0 }, rot);
                    MulMatrix(rot, local, combinedLocal);
                    combinedLocal.pos = savedPos;
                    local = combinedLocal;
                }
                break;
            case 41: // BONE_l_thigh
            case 51: { // BONE_r_thigh
                const float sgn = (ni.nodeID == 41) ? 1.0f : -1.0f;
                MakeRotY(sgn * (isBike ? 0.22f : 0.12f), ry);
                MakeRotZ(isBike ? 1.15f : 1.45f, rz);
                MulMatrix(ry, rz, rot);
                MulMatrix(rot, local, combinedLocal);
                combinedLocal.pos = savedPos;
                local = combinedLocal;
                break;
            }
            case 42: // BONE_l_calf
            case 52: // BONE_r_calf
                MakeRotZ(isBike ? -1.55f : -1.45f, rot);
                MulMatrix(rot, local, combinedLocal);
                combinedLocal.pos = savedPos;
                local = combinedLocal;
                break;
            case 22: // BONE_r_upperarm (right clavicle is mirrored across Z)
            case 32: { // BONE_l_upperarm
                const float sgn = (ni.nodeID == 32) ? 1.0f : -1.0f;
                MakeRotZ(isBike ? -1.45f : -1.00f, rz);
                MakeRotY(sgn * (isBike ? 1.25f : 1.35f), ry);
                MulMatrix(rz, ry, rot);
                MulMatrix(rot, local, combinedLocal);
                combinedLocal.pos = savedPos;
                local = combinedLocal;
                break;
            }
            case 23: // BONE_r_forearm
            case 33: { // BONE_l_forearm
                const float sgn = (ni.nodeID == 33) ? 1.0f : -1.0f;
                MakeRotZ(isBike ? -0.35f : -0.25f, rz);
                MakeRotY(sgn * (isBike ? 0.05f : 0.10f), ry);
                MulMatrix(rz, ry, rot);
                MulMatrix(rot, local, combinedLocal);
                combinedLocal.pos = savedPos;
                local = combinedLocal;
                break;
            }
            default:
                break;
        }

        RwMatrix combined{};
        MulMatrix(local, curParent, combined);
        hier->pMatrixArray[i] = combined;

        if (ni.flags & kHAnimPopParent) {
            if (sp > 0) curParent = stack[--sp];
        } else {
            curParent = combined;
        }
    }
}

void GhostAssets::UpdateVehicleHierarchy(CachedVehicle& veh, const GhostRenderState& ghost,
    const RwMatrix& rootWorld) const {
    if (!veh.rootFrame)
        return;

    std::memcpy(static_cast<BYTE*>(veh.rootFrame) + kRwFrameModellingOff, &rootWorld, sizeof(RwMatrix));

    // Toggle damaged / missing / ok atomics cleanly via rpATOMICRENDER flag (0x04 at +0x02).
    for (const VehicleAtomicInfo& ai : veh.atomics) {
        if (ai.permHidden)
            continue;
        bool visible = true;
        if (ai.doorIdx >= 0 && ai.doorIdx < 6) {
            const bool missing = (ghost.missingMask & (1u << ai.doorIdx)) != 0;
            const bool damaged = (ghost.panelDamageFlags & (1u << (8 + ai.doorIdx))) != 0;
            if (missing) visible = false;
            else if (ai.isDam) visible = damaged;
            else if (ai.isOk) visible = !damaged;
        } else if (ai.panelIdx >= 0 && ai.panelIdx < 7) {
            const bool missing = (ai.panelIdx == 5 && (ghost.missingMask & (1u << 6)) != 0) ||
                                 (ai.panelIdx == 6 && (ghost.missingMask & (1u << 7)) != 0);
            const bool damaged = (ghost.panelDamageFlags & (1u << ai.panelIdx)) != 0;
            if (missing) visible = false;
            else if (ai.isDam) visible = damaged;
            else if (ai.isOk) visible = !damaged;
        } else if (ai.isDam) {
            visible = false;
        }
        if (visible)
            ai.atomic[kRpObjectFlagsOff] |= kRpAtomicRenderFlag;
        else
            ai.atomic[kRpObjectFlagsOff] &= static_cast<uint8_t>(~kRpAtomicRenderFlag);
    }

    auto setLocalRot = [](const FrameRef& ref, int axis, float angle) {
        if (!ref.frame) return;
        RwMatrix r{};
        if (axis == 0) MakeRotX(angle, r);
        else if (axis == 1) MakeRotY(angle, r);
        else MakeRotZ(angle, r);
        r.pos = ref.rest.pos;
        std::memcpy(static_cast<BYTE*>(ref.frame) + kRwFrameModellingOff, &r, sizeof(RwMatrix));
    };

    if (veh.kind == VehicleKind::Car) {
        // Doors: 0=bonnet(X,-), 1=boot(X,+), 2=LF(Z,-), 3=RF(Z,+), 4=LR(Z,-), 5=RR(Z,+)
        static constexpr int kAxis[6] = { 0, 0, 2, 2, 2, 2 };
        static constexpr float kSign[6] = { -1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f };
        for (int d = 0; d < 6; ++d) {
            if (veh.doors[d].frame) {
                setLocalRot(veh.doors[d], kAxis[d], ghost.doorAngles[d] * kSign[d]);
            }
        }
        if (veh.modelId == 162 && veh.windscreenTurret.frame) { // Rhino tank turret
            setLocalRot(veh.windscreenTurret, 2, ghost.carGunLR);
        }
    } else if (veh.kind == VehicleKind::RealHeli) {
        setLocalRot(veh.topRotor, 2, ghost.rotorAngle);
        setLocalRot(veh.rearRotor, 0, ghost.rotorAngle);
    } else if (veh.kind == VehicleKind::Boat) {
        setLocalRot(veh.boatProp, 1, ghost.rotorAngle);
    } else if (veh.kind == VehicleKind::Bike) {
        if (veh.bikeChassis.frame) {
            RwMatrix lean{};
            MakeRotY(ghost.bikeLean, lean);
            lean.pos = veh.bikeChassis.rest.pos;
            lean.pos.z += (1.0f - std::cos(ghost.bikeLean)) * -0.50f;
            std::memcpy(static_cast<BYTE*>(veh.bikeChassis.frame) + kRwFrameModellingOff, &lean, sizeof(RwMatrix));
        }
        setLocalRot(veh.bikeForksFront, 2, -ghost.steerAngle);
        setLocalRot(veh.bikeHandlebars, 2, -ghost.steerAngle);
        setLocalRot(veh.bikeWheelFront, 0, ghost.wheelRot[0]);
        setLocalRot(veh.bikeWheelRear, 0, ghost.wheelRot[1]);
    }

    reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(veh.rootFrame);
}

void GhostAssets::ComputeCarWheelMatrices(const CachedVehicle& veh, const GhostRenderState& ghost,
    const RwMatrix& rootWorld, RwMatrix outMats[6], bool outValid[6]) const {
    for (int i = 0; i < 6; ++i) {
        outValid[i] = false;
        const FrameRef& dummy = veh.wheelDummies[i];
        if (!dummy.frame || veh.wheelId < 0)
            continue;
        const bool isLeft = (i == 0 || i == 1 || i == 4);
        const bool isFront = (i == 0 || i == 2);
        const int rotIdx = (i == 4) ? 1 : ((i == 5) ? 3 : i);
        const float spin = isLeft ? -ghost.wheelRot[rotIdx] : ghost.wheelRot[rotIdx];
        const float yaw = (isLeft ? kPi : 0.0f) + (isFront ? ghost.steerAngle : 0.0f);

        RwMatrix rx{}, rz{}, local{};
        MakeRotX(spin, rx);
        MakeRotZ(yaw, rz);
        MulMatrix(rx, rz, local);
        ScaleMatrixRows(local, veh.wheelScale, veh.wheelScale, veh.wheelScale);
        local.pos = dummy.rest.pos;
        MulMatrix(local, rootWorld, outMats[i]);
        outValid[i] = true;
    }
}

void GhostAssets::RenderClumpRaw(void* clump) const {
    reinterpret_cast<RpClumpRenderFn>(addr_->rpClumpRender)(clump);
}

void GhostAssets::RenderAtomicAtMatrix(uint8_t* atomic, const RwMatrix& worldMat) const {
    if (!atomic) return;
    void* frm = *reinterpret_cast<void* const*>(atomic + kRpObjectParentOff);
    if (!frm) return;
    std::memcpy(static_cast<BYTE*>(frm) + kRwFrameModellingOff, &worldMat, sizeof(RwMatrix));
    reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(frm);
    reinterpret_cast<RwFrameGetLtmFn>(addr_->rwFrameGetLTM)(frm);
    auto cb = *reinterpret_cast<RpAtomicRenderCbFn const*>(atomic + kRpAtomicRenderCbOff);
    if (cb) cb(atomic);
}

void GhostAssets::RenderClumpTranslucent(void* clump, uint8_t alpha, bool depthPrePass) const {
    auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
    auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);
    auto d3dSet = reinterpret_cast<RwD3D8SetRenderStateFn>(addr_->rwD3D8SetRenderState);
    auto d3dGet = reinterpret_cast<RwD3D8GetRenderStateFn>(addr_->rwD3D8GetRenderState);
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

    if (depthPrePass && alpha < 250) {
        d3dSet(kD3drsColorWriteEnable, 0u);
        setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(1));
        RenderClumpRaw(clump);
        d3dSet(kD3drsColorWriteEnable, prevColorWrite);
    }

    CollectMatCtx matCtx{};
    matCtx.alpha = alpha;
    forAllAtomics(clump, &ApplyAlphaAtomicCB, &matCtx);

    // Keep alpha blending active even at 100% opacity so alpha-cutout/blur textures
    // (helicopter rotor blades, glass, foliage-like ped cards) never turn into solid black quads.
    const bool opaqueGhost = (alpha >= 250);
    d3dSet(kD3drsAlphaTestEnable, opaqueGhost ? 1u : 0u);
    d3dSet(kD3drsAlphaRef, opaqueGhost ? 16u : 0u);
    setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(opaqueGhost ? 1 : 0));
    setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
    setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendInvSrcAlpha));
    d3dSet(kD3drsAlphaBlendEnable, 1u);
    RenderClumpRaw(clump);

    RestoreSavedMaterials(matCtx.saved);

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

void GhostAssets::DrawGlowDisc(const Vec3& worldPos, const Vec3& camPos, float radius,
    uint32_t centerColor, uint32_t edgeColor) const {
    auto xform = reinterpret_cast<RwIm3DTransformFn>(addr_->rwIm3DTransform);
    auto end3d = reinterpret_cast<RwIm3DEndFn>(addr_->rwIm3DEnd);
    auto drawIdx = reinterpret_cast<RwIm3DRenderIndexedPrimitiveFn>(addr_->rwIm3DRenderIndexedPrimitive);

    Vec3 toCam = NormalizeVec({ camPos.x - worldPos.x, camPos.y - worldPos.y, camPos.z - worldPos.z },
        { 0.0f, -1.0f, 0.0f });
    Vec3 right = NormalizeVec(Cross({ 0.0f, 0.0f, 1.0f }, toCam), { 1.0f, 0.0f, 0.0f });
    Vec3 up = Cross(toCam, right);

    constexpr int kSegs = 8;
    RwIm3DVertex verts[kSegs + 1]{};
    verts[0].objVertex = { worldPos.x, worldPos.y, worldPos.z };
    verts[0].color = centerColor;
    for (int i = 0; i < kSegs; ++i) {
        const float a = (static_cast<float>(i) / kSegs) * 2.0f * kPi;
        const float ca = std::cos(a) * radius;
        const float sa = std::sin(a) * radius;
        verts[i + 1].objVertex = {
            worldPos.x + right.x * ca + up.x * sa,
            worldPos.y + right.y * ca + up.y * sa,
            worldPos.z + right.z * ca + up.z * sa
        };
        verts[i + 1].color = edgeColor;
    }
    static uint16_t kFanIdx[kSegs * 3] = {
        0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5,
        0, 5, 6, 0, 6, 7, 0, 7, 8, 0, 8, 1
    };

    RwMatrix id = MakeIdentity<RwMatrix>();
    if (xform(verts, kSegs + 1, &id, kRwIm3DVertexRgba)) {
        drawIdx(kRwPrimTypeTriList, kFanIdx, kSegs * 3);
        end3d();
    }
}

void GhostAssets::RenderVehicleEffects(const CachedVehicle& veh, const GhostRenderState& ghost,
    const RwMatrix& rootWorld, uint8_t alpha, uint64_t nowMs, const Vec3& camPos) const {
    const bool hasHeadlights = ((ghost.lightSirenFlags & kVehLightHeadlightsOn) != 0) && veh.hasHeadlightPos;
    SirenVisualDef siren{};
    const bool hasSiren = ((ghost.lightSirenFlags & kVehLightSirenActive) != 0) &&
                          GetVehicleSirenDef(ghost.modelId, siren);
    const bool hasCannon = (ghost.modelId == 137) && ((ghost.extraFlags & kVehExtraCannonFiring) != 0);
    if (!hasHeadlights && !hasSiren && !hasCannon)
        return;

    auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
    auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);
    auto d3dSet = reinterpret_cast<RwD3D8SetRenderStateFn>(addr_->rwD3D8SetRenderState);
    auto d3dGet = reinterpret_cast<RwD3D8GetRenderStateFn>(addr_->rwD3D8GetRenderState);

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
    uint32_t prevAlphaBlend = 0u, prevAlphaTest = 0u;
    d3dGet(kD3drsAlphaBlendEnable, &prevAlphaBlend);
    d3dGet(kD3drsAlphaTestEnable, &prevAlphaTest);

    setState(kRwRenderStateTextureRaster, nullptr);
    setState(kRwRenderStateZTestEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateShadeMode, reinterpret_cast<void*>(kRwShadeModeGouraud));
    setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
    setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
    setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendOne));
    setState(kRwRenderStateFogEnable, reinterpret_cast<void*>(0));
    setState(kRwRenderStateCullMode, reinterpret_cast<void*>(kRwCullModeNone));
    d3dSet(kD3drsAlphaTestEnable, 0u);
    d3dSet(kD3drsAlphaBlendEnable, 1u);

    const uint8_t glowA = static_cast<uint8_t>((alpha * 210u) / 255u);
    if (hasHeadlights) {
        const uint32_t hlCenter = MakeColor(glowA, 255, 245, 200);
        const uint32_t hlEdge = MakeColor(0, 255, 235, 160);
        if (std::fabs(veh.headlightPos.x) < 0.08f) {
            DrawGlowDisc(TransformPoint(rootWorld, veh.headlightPos), camPos, 0.36f, hlCenter, hlEdge);
        } else {
            const float ax = std::fabs(veh.headlightPos.x);
            if ((ghost.lightSirenFlags & kVehLightFrontLeftBroken) == 0) {
                DrawGlowDisc(TransformPoint(rootWorld, { -ax, veh.headlightPos.y, veh.headlightPos.z }),
                    camPos, 0.40f, hlCenter, hlEdge);
            }
            if ((ghost.lightSirenFlags & kVehLightFrontRightBroken) == 0) {
                DrawGlowDisc(TransformPoint(rootWorld, { ax, veh.headlightPos.y, veh.headlightPos.z }),
                    camPos, 0.40f, hlCenter, hlEdge);
            }
        }
    }
    if (hasSiren) {
        const bool phase = ((nowMs / 180u) & 1u) == 0;
        const Vec3 p1 = TransformPoint(rootWorld, { siren.x1, siren.y1, siren.z1 });
        if (siren.dualBar) {
            const Vec3 p2 = TransformPoint(rootWorld, { siren.x2, siren.y2, siren.z2 });
            const uint8_t a1 = phase ? glowA : static_cast<uint8_t>(glowA / 5);
            const uint8_t a2 = phase ? static_cast<uint8_t>(glowA / 5) : glowA;
            DrawGlowDisc(p1, camPos, 0.48f, MakeColor(a1, siren.r1, siren.g1, siren.b1),
                MakeColor(0, siren.r1, siren.g1, siren.b1));
            DrawGlowDisc(p2, camPos, 0.48f, MakeColor(a2, siren.r2, siren.g2, siren.b2),
                MakeColor(0, siren.r2, siren.g2, siren.b2));
        } else if (phase) {
            DrawGlowDisc(p1, camPos, 0.42f, MakeColor(glowA, siren.r1, siren.g1, siren.b1),
                MakeColor(0, siren.r1, siren.g1, siren.b1));
        }
    }
    if (hasCannon) {
        // Visual-only firetruck water jet (no CWaterCannons pool writes, no physics/audio).
        const float lr = ghost.carGunLR;
        const float ud = ghost.carGunUD;
        Vec3 localOrigin{ 0.0f, 1.5f, 1.9f };
        Vec3 localTip{ std::sin(lr) * std::cos(ud), std::cos(lr) * std::cos(ud), std::sin(ud) };
        Vec3 originW = TransformPoint(rootWorld, localOrigin);
        Vec3 dirW = NormalizeVec({
            localTip.x * rootWorld.right.x + localTip.y * rootWorld.up.x + localTip.z * rootWorld.at.x,
            localTip.x * rootWorld.right.y + localTip.y * rootWorld.up.y + localTip.z * rootWorld.at.y,
            localTip.x * rootWorld.right.z + localTip.y * rootWorld.up.z + localTip.z * rootWorld.at.z
        }, { 0.0f, 1.0f, 0.1f });
        for (int i = 0; i < 12; ++i) {
            const float dist = 0.8f + static_cast<float>(i) * 1.4f;
            const float drop = 0.018f * dist * dist;
            Vec3 p{
                originW.x + dirW.x * dist,
                originW.y + dirW.y * dist,
                originW.z + dirW.z * dist - drop
            };
            const uint8_t jetA = static_cast<uint8_t>((glowA * (13 - i)) / 15u);
            DrawGlowDisc(p, camPos, 0.22f + static_cast<float>(i) * 0.045f,
                MakeColor(jetA, 210, 238, 255), MakeColor(0, 140, 200, 255));
        }
    }

    d3dSet(kD3drsAlphaTestEnable, prevAlphaTest);
    d3dSet(kD3drsAlphaBlendEnable, prevAlphaBlend);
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

void GhostAssets::RenderGhost(const GhostRenderState& ghost, uint8_t alpha, bool depthPrePass,
    uint64_t nowMs, const Vec3& camPos) {
    if (!addr_ || alpha == 0)
        return;

    if (ghost.inVehicle) {
        CachedVehicle* veh = GetOrLoadVehicle(ghost.modelId);
        if (!veh || !veh->clump) {
            RenderPlaceholder(ghost, alpha, nowMs);
            return;
        }

        RwMatrix rootWorld{};
        QuatToMatrix(ghost.rot, ghost.pos, rootWorld);
        UpdateVehicleHierarchy(*veh, ghost, rootWorld);

        uint8_t* wheelAtomic = nullptr;
        RwMatrix wheelMats[6]{};
        bool wheelValid[6]{};
        if (veh->kind == VehicleKind::Car && veh->wheelId >= 0 && EnsureWheelsLoaded()) {
            auto wit = wheelAtomics_.find(veh->wheelId);
            if (wit != wheelAtomics_.end()) {
                wheelAtomic = wit->second;
                ComputeCarWheelMatrices(*veh, ghost, rootWorld, wheelMats, wheelValid);
            }
        }

        CachedPed* driver = nullptr;
        CachedWeapon* driverWep = nullptr;
        if (!veh->hideDriver && veh->hasSeatPos) {
            driver = GetOrLoadPed(ghost.skinId);
            if (driver && driver->clump && driver->hier && driver->hier->pMatrixArray) {
                Vec3 seatLocal = veh->seatPos;
                if (veh->kind != VehicleKind::Boat && veh->kind != VehicleKind::Bike)
                    seatLocal.x = -seatLocal.x;
                RwMatrix seatBase = rootWorld;
                if (veh->kind == VehicleKind::Bike) {
                    RwMatrix lean{};
                    MakeRotY(ghost.bikeLean, lean);
                    lean.pos.z += (1.0f - std::cos(ghost.bikeLean)) * -0.50f;
                    MulMatrix(lean, rootWorld, seatBase);
                }
                RwMatrix seatWorld = seatBase;
                seatWorld.pos = {
                    TransformPoint(seatBase, seatLocal).x,
                    TransformPoint(seatBase, seatLocal).y,
                    TransformPoint(seatBase, seatLocal).z
                };
                if (ghost.boneCount == kCoreBoneCount) {
                    RwMatrix drvHand = seatWorld;
                    bool haveDrvHand = false;
                    ApplyPedPose(*driver, ghost, seatWorld, &drvHand, &haveDrvHand);
                    if (haveDrvHand && ghost.weaponType > 0) {
                        driverWep = GetOrLoadWeapon(ghost.weaponType);
                        if (driverWep && driverWep->clump) {
                            void* wepRoot = *reinterpret_cast<void* const*>(
                                static_cast<const BYTE*>(driverWep->clump) + kRpObjectParentOff);
                            if (wepRoot) {
                                std::memcpy(static_cast<BYTE*>(wepRoot) + kRwFrameModellingOff,
                                    &drvHand, sizeof(RwMatrix));
                                reinterpret_cast<RwFrameUpdateObjectsFn>(addr_->rwFrameUpdateObjects)(wepRoot);
                            }
                        } else {
                            driverWep = nullptr;
                        }
                    }
                } else {
                    ApplySeatedDriverPose(*driver, veh->kind, ghost, seatWorld);
                }
            } else {
                driver = nullptr;
            }
        }

        auto setState = reinterpret_cast<RwRenderStateSetFn>(addr_->rwRenderStateSet);
        auto getState = reinterpret_cast<RwRenderStateGetFn>(addr_->rwRenderStateGet);
        auto d3dSet = reinterpret_cast<RwD3D8SetRenderStateFn>(addr_->rwD3D8SetRenderState);
        auto d3dGet = reinterpret_cast<RwD3D8GetRenderStateFn>(addr_->rwD3D8GetRenderState);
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

        // Pass 1: shared depth-only pre-pass for vehicle + wheels + seated driver.
        if (depthPrePass && alpha < 250) {
            d3dSet(kD3drsColorWriteEnable, 0u);
            setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(1));
            RenderClumpRaw(veh->clump);
            if (wheelAtomic) {
                for (int i = 0; i < 6; ++i) {
                    if (wheelValid[i]) RenderAtomicAtMatrix(wheelAtomic, wheelMats[i]);
                }
            }
            if (driver) RenderClumpRaw(driver->clump);
            if (driverWep) RenderClumpRaw(driverWep->clump);
            d3dSet(kD3drsColorWriteEnable, prevColorWrite);
        }

        // Apply primary / secondary car colors before alpha modulation.
        const RwRGBA c1 = carCols_[ghost.color1];
        const RwRGBA c2 = carCols_[ghost.color2];
        for (const EditableMat& em : veh->mats1) {
            em.colorPtr[0] = c1.r; em.colorPtr[1] = c1.g; em.colorPtr[2] = c1.b;
        }
        for (const EditableMat& em : veh->mats2) {
            em.colorPtr[0] = c2.r; em.colorPtr[1] = c2.g; em.colorPtr[2] = c2.b;
        }

        CollectMatCtx matCtx{};
        matCtx.alpha = alpha;
        forAllAtomics(veh->clump, &ApplyAlphaAtomicCB, &matCtx);
        if (wheelAtomic) ApplyAlphaToAtomic(wheelAtomic, alpha, matCtx.saved);
        if (driver) forAllAtomics(driver->clump, &ApplyAlphaAtomicCB, &matCtx);
        if (driverWep) forAllAtomics(driverWep->clump, &ApplyAlphaAtomicCB, &matCtx);

        // Pass 2: alpha-blended color pass for vehicle + wheels + seated driver.
        // Keep alpha blending active even at 100% opacity so helicopter rotors/glass never turn black.
        const bool opaqueGhost = (alpha >= 250);
        d3dSet(kD3drsAlphaTestEnable, opaqueGhost ? 1u : 0u);
        d3dSet(kD3drsAlphaRef, opaqueGhost ? 16u : 0u);
        setState(kRwRenderStateZWriteEnable, reinterpret_cast<void*>(opaqueGhost ? 1 : 0));
        setState(kRwRenderStateVertexAlphaEnable, reinterpret_cast<void*>(1));
        setState(kRwRenderStateSrcBlend, reinterpret_cast<void*>(kRwBlendSrcAlpha));
        setState(kRwRenderStateDestBlend, reinterpret_cast<void*>(kRwBlendInvSrcAlpha));
        d3dSet(kD3drsAlphaBlendEnable, 1u);

        RenderClumpRaw(veh->clump);
        if (wheelAtomic) {
            for (int i = 0; i < 6; ++i) {
                if (wheelValid[i]) RenderAtomicAtMatrix(wheelAtomic, wheelMats[i]);
            }
        }
        if (driver) RenderClumpRaw(driver->clump);
        if (driverWep) RenderClumpRaw(driverWep->clump);

        RestoreSavedMaterials(matCtx.saved);
        for (const EditableMat& em : veh->mats1) std::memcpy(em.colorPtr, em.origColor, 4);
        for (const EditableMat& em : veh->mats2) std::memcpy(em.colorPtr, em.origColor, 4);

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

        // Pass 3: additive visual-only headlights & sirens (no corona/point-light pool writes).
        RenderVehicleEffects(*veh, ghost, rootWorld, alpha, nowMs, camPos);
        return;
    }

    CachedPed* ped = GetOrLoadPed(ghost.skinId);
    if (!ped || !ped->clump || !ped->hier || !ped->hier->pMatrixArray) {
        RenderPlaceholder(ghost, alpha, nowMs);
        return;
    }

    RwMatrix rootWorld{};
    QuatToMatrix(ghost.rot, ghost.pos, rootWorld);
    RwMatrix handWorldMat = rootWorld;
    bool haveHandWorld = false;
    ApplyPedPose(*ped, ghost, rootWorld, &handWorldMat, &haveHandWorld);

    RenderClumpTranslucent(ped->clump, alpha, depthPrePass);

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
