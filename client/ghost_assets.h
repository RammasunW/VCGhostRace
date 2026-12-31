#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include "addr_table.h"
#include "img_archive.h"
#include "interpolation.h"
#include "../shared/vehicle_catalog.h"

namespace vcgr {

using AssetLogFn = void(*)(const char*);

// Private RenderWare asset cache backed by models\gta3.dir + models\gta3.img,
// models\generic\wheels.{TXD,DFF}, and data\carcols.dat.
// Strictly read-only relative to CStreaming / CTxdStore / CCarCtrl::CarFreqArrays.
// Falls back to translucent placeholder silhouettes when an asset is not yet cached or fails to load.
class GhostAssets {
public:
    static constexpr size_t kMaxCachedPeds = 32;
    static constexpr size_t kMaxCachedWeapons = 24;
    static constexpr size_t kMaxCachedVehicles = 24;

    ~GhostAssets();

    void Bind(const AddrTable* addr, const std::wstring& gameDir, AssetLogFn logFn);
    void Shutdown(bool destroyRwObjects = true);

    void BeginFrame();
    void RenderGhost(const GhostRenderState& ghost, uint8_t alpha, bool depthPrePass,
        uint64_t nowMs, const Vec3& camPos);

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
    struct RwMemory {
        uint8_t* start;
        uint32_t length;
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

    struct FrameRef {
        void* frame = nullptr;
        RwMatrix rest{};
    };

    struct VehicleAtomicInfo {
        uint8_t* atomic = nullptr;
        uint8_t origFlags = 0;
        bool permHidden = false; // *_vlo, extra1..6
        bool isOk = false;
        bool isDam = false;
        int8_t panelIdx = -1;    // 0..6 (wing_lf, wing_rf, wing_lr, wing_rr, windscreen, bump_front, bump_rear)
        int8_t doorIdx = -1;     // 0..5 (bonnet, boot, door_lf, door_rf, door_lr, door_rr)
    };

    struct EditableMat {
        uint8_t* colorPtr = nullptr;
        uint8_t origColor[4]{};
    };

    struct CachedVehicle {
        uint16_t modelId = 0;
        VehicleKind kind = VehicleKind::Car;
        int16_t wheelId = -1;
        float wheelScale = 1.0f;
        bool hideDriver = false;
        std::string assetName;
        void* txd = nullptr;
        void* clump = nullptr;
        void* rootFrame = nullptr;

        // Wheel dummies: 0=LF, 1=LR, 2=RF, 3=RR, 4=LM, 5=RM
        FrameRef wheelDummies[6]{};
        // Doors: 0=bonnet, 1=boot, 2=FL, 3=FR, 4=RL, 5=RR
        FrameRef doors[6]{};
        // Heli / boat / bike / turret moving frames
        FrameRef topRotor{};
        FrameRef rearRotor{};
        FrameRef boatProp{};
        FrameRef windscreenTurret{};
        FrameRef bikeChassis{};
        FrameRef bikeForksFront{};
        FrameRef bikeHandlebars{};
        FrameRef bikeWheelFront{};
        FrameRef bikeWheelRear{};

        Vec3 seatPos{ 0.4f, 0.0f, 0.0f };
        bool hasSeatPos = false;
        Vec3 headlightPos{ 0.65f, 1.9f, 0.0f };
        bool hasHeadlightPos = false;
        Vec3 taillightPos{ 0.65f, -1.9f, 0.0f };
        bool hasTaillightPos = false;

        std::vector<VehicleAtomicInfo> atomics;
        std::vector<EditableMat> mats1;
        std::vector<EditableMat> mats2;

        bool loadFailed = false;
        uint64_t lastUsedFrame = 0;
    };

    struct SavedMaterialState {
        uint8_t* geomFlagsPtr;
        uint32_t origGeomFlags;
        struct MatEntry {
            uint8_t* colorPtr;
            uint8_t origColor[4];
        };
        std::vector<MatEntry> mats;
    };

    void DrawBox(const RwMatrix& m, float hx, float hy, float hz,
        float ox, float oy, float oz, uint32_t color) const;
    void DrawGlowDisc(const Vec3& worldPos, const Vec3& camPos, float radius, uint32_t centerColor, uint32_t edgeColor) const;
    void RenderPlaceholder(const GhostRenderState& ghost, uint8_t alpha, uint64_t nowMs) const;

    void LoadCarColors(const std::wstring& gameDir);
    bool EnsureWheelsLoaded();
    void DestroyWheels();

    CachedPed* GetOrLoadPed(uint16_t skinId);
    CachedWeapon* GetOrLoadWeapon(uint8_t weaponType);
    CachedVehicle* GetOrLoadVehicle(uint16_t modelId);

    bool LoadTxdAndClumpFromBytes(const char* assetName,
        const std::vector<uint8_t>& txdBytes, const std::vector<uint8_t>& dffBytes,
        void*& outTxd, void*& outClump);
    bool LoadTxdAndClump(const char* assetName, void*& outTxd, void*& outClump);

    void DestroyPedEntry(CachedPed& entry);
    void DestroyWeaponEntry(CachedWeapon& entry);
    void DestroyVehicleEntry(CachedVehicle& entry);
    void EvictOldestPedIfFull();
    void EvictOldestWeaponIfFull();
    void EvictOldestVehicleIfFull();

    void ApplyPedPose(CachedPed& ped, const GhostRenderState& ghost, const RwMatrix& rootWorld,
        RwMatrix* outHandWorld, bool* outHaveHand) const;
    void ApplySeatedDriverPose(CachedPed& ped, VehicleKind kind, const GhostRenderState& ghost,
        const RwMatrix& seatWorld) const;
    void UpdateVehicleHierarchy(CachedVehicle& veh, const GhostRenderState& ghost, const RwMatrix& rootWorld) const;
    void ComputeCarWheelMatrices(const CachedVehicle& veh, const GhostRenderState& ghost,
        const RwMatrix& rootWorld, RwMatrix outMats[6], bool outValid[6]) const;

    void RenderClumpRaw(void* clump) const;
    void RenderAtomicAtMatrix(uint8_t* atomic, const RwMatrix& worldMat) const;
    void RenderClumpTranslucent(void* clump, uint8_t alpha, bool depthPrePass) const;
    void RenderVehicleEffects(const CachedVehicle& veh, const GhostRenderState& ghost,
        const RwMatrix& rootWorld, uint8_t alpha, uint64_t nowMs, const Vec3& camPos) const;
    uint32_t ComputeStreamingChecksum() const;

    const AddrTable* addr_ = nullptr;
    AssetLogFn logFn_ = nullptr;
    std::wstring gameDir_;
    ImgArchive archive_;
    bool archiveOpened_ = false;
    bool streamingCheckLogged_ = false;
    bool vehStreamingCheckLogged_ = false;
    int loadsThisFrame_ = 0;
    uint64_t frameSeq_ = 0;

    RwRGBA carCols_[256]{};
    bool wheelsTried_ = false;
    bool wheelsLoaded_ = false;
    void* wheelsTxd_ = nullptr;
    void* wheelsClump_ = nullptr;
    std::unordered_map<int16_t, uint8_t*> wheelAtomics_;

    std::unordered_map<uint16_t, CachedPed> pedCache_;
    std::unordered_map<uint8_t, CachedWeapon> weaponCache_;
    std::unordered_map<uint16_t, CachedVehicle> vehicleCache_;
};

} // namespace vcgr
