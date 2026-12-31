#pragma once

#include <cstdint>
#include "../shared/protocol.h"

namespace vcgr {

struct GhostSample {
    uint64_t recvTimeMs = 0;
    uint32_t seq = 0;
    bool inVehicle = false;
    uint16_t stateFlags = 0;
    uint8_t currArea = 0;
    uint16_t skinId = 7;
    uint8_t weaponType = 0;
    uint16_t modelId = 0;
    uint8_t color1 = 0;
    uint8_t color2 = 0;
    uint8_t lightSirenFlags = 0;
    float steerAngle = 0.0f;
    float bikeLean = 0.0f;
    float rotorAngle = 0.0f;
    float wheelRot[4]{};
    float doorAngles[6]{};
    uint16_t panelDamageFlags = 0;
    uint8_t missingMask = 0;
    float carGunLR = 0.0f;
    float carGunUD = 0.0f;
    uint8_t extraFlags = 0;
    Quat driverTorsoQuat{ 0.0f, 0.0f, 0.0f, 1.0f };
    Vec3 pos{};
    Vec3 vel{};
    Quat rot{ 0.0f, 0.0f, 0.0f, 1.0f };
    Vec3 pelvisOffset{};
    uint8_t boneCount = 0;
    Quat boneQuat[kMaxBones]{};
};

struct GhostRenderState {
    uint8_t slotId = 0;
    char nickname[kNicknameBufSize] = {};
    bool visible = false;
    bool inVehicle = false;
    bool isFrozenReplay = false;
    uint16_t stateFlags = 0;
    uint8_t currArea = 0;
    uint16_t skinId = 7;
    uint8_t weaponType = 0;
    uint16_t modelId = 0;
    uint8_t color1 = 0;
    uint8_t color2 = 0;
    uint8_t lightSirenFlags = 0;
    float steerAngle = 0.0f;
    float bikeLean = 0.0f;
    float rotorAngle = 0.0f;
    float wheelRot[4]{};
    float doorAngles[6]{};
    uint16_t panelDamageFlags = 0;
    uint8_t missingMask = 0;
    float carGunLR = 0.0f;
    float carGunUD = 0.0f;
    uint8_t extraFlags = 0;
    Quat driverTorsoQuat{ 0.0f, 0.0f, 0.0f, 1.0f };
    Vec3 pos{};
    Quat rot{ 0.0f, 0.0f, 0.0f, 1.0f };
    Vec3 pelvisOffset{};
    uint8_t boneCount = 0;
    Quat boneQuat[kMaxBones]{};
};

class PeerInterpolator {
public:
    static constexpr size_t kRingSize = 16;
    static constexpr uint64_t kInterpDelayMs = 100;
    static constexpr uint64_t kMaxExtrapMs = 150;
    static constexpr float kTeleportSnapDistSq = 25.0f * 25.0f;

    void Reset() {
        count_ = 0;
        writeIdx_ = 0;
        hasSeq_ = false;
        lastSeq_ = 0;
    }

    void Push(const GhostSample& s) {
        if (hasSeq_ && static_cast<int32_t>(s.seq - lastSeq_) <= 0)
            return;
        hasSeq_ = true;
        lastSeq_ = s.seq;
        ring_[writeIdx_] = s;
        writeIdx_ = (writeIdx_ + 1) % kRingSize;
        if (count_ < kRingSize)
            ++count_;
    }

    bool Evaluate(uint64_t nowMs, GhostRenderState& out) const;

private:
    const GhostSample& AtOldest(size_t i) const {
        const size_t start = (count_ < kRingSize) ? 0 : writeIdx_;
        return ring_[(start + i) % kRingSize];
    }

    GhostSample ring_[kRingSize]{};
    size_t count_ = 0;
    size_t writeIdx_ = 0;
    bool hasSeq_ = false;
    uint32_t lastSeq_ = 0;
};

} // namespace vcgr
