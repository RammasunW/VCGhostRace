#pragma once

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>
#include "addr_table.h"
#include "img_archive.h"
#include "interpolation.h"

namespace vcgr {

using AssetLogFn = void(*)(const char*);

// PrivateRenderWare asset cache backed by models\gta3.dir + models\gta3.img.
// Strictly read-only relative to CStreaming / CTxdStore / CCarCtrl::CarFreqArrays.
// Falls back to Phase 1 translucent placeholder silhouettes when an asset is
// not yet cached, failed to load, or is a vehicle (vehicles upgrade in Phase 3).
class GhostAssets {
public:
    static constexpr size_t kMaxCachedPeds = 32;
    static constexpr size_t kMaxCachedWeapons = 24;

    ~GhostAssets();

    void Bind(const AddrTable* addr, const std::wstring& gameDir, AssetLogFn logFn);
    void Shutdown(bool destroyRwObjects = true);

    void BeginFrame();
    void RenderGhost(const GhostRenderState& ghost, uint8_t alpha, bool depthPrePass, uint64_t nowMs);

private:
    struct RwV3d { float x, y, z; };
    struct RwRGBA { uint8_t r, g, b, a; };
    struct RwIm3DVertex {
        RwV3d objVertex;
        RwV3d objNormal;
        uint32_t color;
        float u, v;
    };
    struct RwMatrix {
        RwV3d right; uint32_t flags;
        RwV3d up;    uint32_t pad1;
        RwV3d at;    uint32_t pad2;
        RwV3d pos;   uint32_t pad3;
    };
    struct RwStreamMemory {
        uint32_t position;
        uint32_t nSize;
        uint8_t* memBlock;
    };
    struct RwHAnimNodeInfo34 {
        int32_t nodeID;
        int32_t nodeIndex;
        int32_t flags; // 0x01 = POP, 0x02 = PUSH
        void* pFrame;
    };
    struct RwHAnimHierarchy34 {
        int32_t flags;
        int32_t numNodes;
        RwMatrix* pMatrixArray;
        void* pMatrixArrayUnaligned;
        RwHAnimNodeInfo34* pNodeInfo;
        void* parentFrame;
        RwHAnimHierarchy34* parentHierarchy;
        int32_t rootParentOffset;
        void* currentAnim;
    };

    struct CachedPed {
        uint16_t skinId = 0;
        std::string assetName;
        void* txd = nullptr;
        void* clump = nullptr;
        RwHAnimHierarchy34* hier = nullptr;
        bool ownsMatrixArray = false;
        std::vector<uint8_t> matrixStorage;
        std::vector<RwMatrix> restMatrices;
        std::vector<int32_t> nodeTagIndex; // index into kCoreBoneTags, or -1
        int32_t rightHandNodeIdx = -1;
        bool loadFailed = false;
        uint64_t lastUsedFrame = 0;
    };

    struct CachedWeapon {
        uint8_t weaponType = 0;
        std::string assetName;
        void* txd = nullptr;
        void* clump = nullptr;
        bool loadFailed = false;
        uint64_t lastUsedFrame = 0;
    };

    void DrawBox(const RwMatrix& m, float hx, float hy, float hz,
        float ox, float oy, float oz, uint32_t color) const;
    void RenderPlaceholder(const GhostRenderState& ghost, uint8_t alpha, uint64_t nowMs) const;

    CachedPed* GetOrLoadPed(uint16_t skinId);
    CachedWeapon* GetOrLoadWeapon(uint8_t weaponType);
    bool LoadTxdAndClump(const char* assetName, void*& outTxd, void*& outClump);
    void DestroyPedEntry(CachedPed& entry);
    void DestroyWeaponEntry(CachedWeapon& entry);
    void EvictOldestPedIfFull();
    void EvictOldestWeaponIfFull();
    void RenderClumpTranslucent(void* clump, uint8_t alpha, bool depthPrePass) const;
    uint32_t ComputeStreamingChecksum() const;

    const AddrTable* addr_ = nullptr;
    AssetLogFn logFn_ = nullptr;
    ImgArchive archive_;
    bool archiveOpened_ = false;
    bool streamingCheckLogged_ = false;
    int loadsThisFrame_ = 0;
    uint64_t frameSeq_ = 0;

    std::unordered_map<uint16_t, CachedPed> pedCache_;
    std::unordered_map<uint8_t, CachedWeapon> weaponCache_;
};

} // namespace vcgr
