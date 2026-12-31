#include "interpolation.h"

#include <cmath>

namespace vcgr {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kPi = 3.14159265359f;

float LerpAngleWrapped(float a, float b, float t) {
    float diff = b - a;
    while (diff > kPi) diff -= kTwoPi;
    while (diff < -kPi) diff += kTwoPi;
    float res = a + diff * t;
    while (res < 0.0f) res += kTwoPi;
    while (res >= kTwoPi) res -= kTwoPi;
    return res;
}

void CopyPose(const GhostSample& src, GhostRenderState& dst) {
    dst.pelvisOffset = src.pelvisOffset;
    dst.driverTorsoQuat = NormalizeQuat(src.driverTorsoQuat);
    const uint8_t n = (src.boneCount <= kMaxBones) ? src.boneCount : 0;
    dst.boneCount = n;
    for (uint8_t i = 0; i < n; ++i)
        dst.boneQuat[i] = NormalizeQuat(src.boneQuat[i]);
}

} // namespace

bool PeerInterpolator::Evaluate(uint64_t nowMs, GhostRenderState& out) const {
    if (count_ == 0)
        return false;

    const GhostSample& newest = AtOldest(count_ - 1);
    auto fillCommon = [&](const GhostSample& base) {
        out.inVehicle = base.inVehicle;
        out.stateFlags = base.stateFlags;
        out.isFrozenReplay = (base.stateFlags & kFlagReplay) != 0;
        out.currArea = base.currArea;
        out.skinId = base.skinId;
        out.weaponType = base.weaponType;
        out.modelId = base.modelId;
        out.color1 = base.color1;
        out.color2 = base.color2;
        out.lightSirenFlags = base.lightSirenFlags;
        out.steerAngle = base.steerAngle;
        out.bikeLean = base.bikeLean;
        out.rotorAngle = base.rotorAngle;
        for (int wi = 0; wi < 4; ++wi) out.wheelRot[wi] = base.wheelRot[wi];
        for (int di = 0; di < 6; ++di) out.doorAngles[di] = base.doorAngles[di];
        out.panelDamageFlags = base.panelDamageFlags;
        out.missingMask = base.missingMask;
        out.carGunLR = base.carGunLR;
        out.carGunUD = base.carGunUD;
        out.extraFlags = base.extraFlags;
        out.visible = (base.stateFlags & kFlagHiddenMask) == 0;
    };

    // Frozen replay snapshot: keep ghost parked in place with zero extrapolation.
    if ((newest.stateFlags & kFlagReplay) != 0) {
        fillCommon(newest);
        out.pos = newest.pos;
        out.rot = NormalizeQuat(newest.rot);
        CopyPose(newest, out);
        return true;
    }

    const uint64_t renderTime = (nowMs > kInterpDelayMs) ? (nowMs - kInterpDelayMs) : 0;

    if (count_ == 1 || renderTime <= AtOldest(0).recvTimeMs) {
        const GhostSample& s = AtOldest(0);
        fillCommon(s);
        out.pos = s.pos;
        out.rot = NormalizeQuat(s.rot);
        CopyPose(s, out);
        return true;
    }

    if (renderTime >= newest.recvTimeMs) {
        fillCommon(newest);
        uint64_t dtMs = renderTime - newest.recvTimeMs;
        if (dtMs > kMaxExtrapMs)
            dtMs = kMaxExtrapMs;
        const float steps = (static_cast<float>(dtMs) / 1000.0f) * 50.0f;
        out.pos = {
            newest.pos.x + newest.vel.x * steps,
            newest.pos.y + newest.vel.y * steps,
            newest.pos.z + newest.vel.z * steps
        };
        out.rot = NormalizeQuat(newest.rot);
        CopyPose(newest, out);
        return true;
    }

    for (size_t i = 0; i + 1 < count_; ++i) {
        const GhostSample& a = AtOldest(i);
        const GhostSample& b = AtOldest(i + 1);
        if (renderTime >= a.recvTimeMs && renderTime <= b.recvTimeMs) {
            const float dx = b.pos.x - a.pos.x;
            const float dy = b.pos.y - a.pos.y;
            const float dz = b.pos.z - a.pos.z;
            const float distSq = dx * dx + dy * dy + dz * dz;
            if (distSq > kTeleportSnapDistSq || a.inVehicle != b.inVehicle ||
                (a.stateFlags & kFlagReplay) != (b.stateFlags & kFlagReplay)) {
                fillCommon(b);
                out.pos = b.pos;
                out.rot = NormalizeQuat(b.rot);
                CopyPose(b, out);
                return true;
            }
            const uint64_t span = b.recvTimeMs - a.recvTimeMs;
            const float t = (span > 0)
                ? static_cast<float>(renderTime - a.recvTimeMs) / static_cast<float>(span)
                : 1.0f;
            fillCommon(b);
            out.pos = {
                a.pos.x + dx * t,
                a.pos.y + dy * t,
                a.pos.z + dz * t
            };
            out.rot = SlerpQuat(a.rot, b.rot, t);
            out.steerAngle = a.steerAngle + (b.steerAngle - a.steerAngle) * t;
            out.bikeLean = a.bikeLean + (b.bikeLean - a.bikeLean) * t;
            out.rotorAngle = LerpAngleWrapped(a.rotorAngle, b.rotorAngle, t);
            for (int wi = 0; wi < 4; ++wi)
                out.wheelRot[wi] = LerpAngleWrapped(a.wheelRot[wi], b.wheelRot[wi], t);
            for (int di = 0; di < 6; ++di)
                out.doorAngles[di] = a.doorAngles[di] + (b.doorAngles[di] - a.doorAngles[di]) * t;
            out.carGunLR = LerpAngleWrapped(a.carGunLR, b.carGunLR, t);
            out.carGunUD = a.carGunUD + (b.carGunUD - a.carGunUD) * t;

            if (a.boneCount == b.boneCount && b.boneCount > 0 && b.boneCount <= kMaxBones) {
                out.pelvisOffset = {
                    a.pelvisOffset.x + (b.pelvisOffset.x - a.pelvisOffset.x) * t,
                    a.pelvisOffset.y + (b.pelvisOffset.y - a.pelvisOffset.y) * t,
                    a.pelvisOffset.z + (b.pelvisOffset.z - a.pelvisOffset.z) * t
                };
                out.driverTorsoQuat = SlerpQuat(a.driverTorsoQuat, b.driverTorsoQuat, t);
                out.boneCount = b.boneCount;
                for (uint8_t k = 0; k < b.boneCount; ++k) {
                    out.boneQuat[k] = SlerpQuat(a.boneQuat[k], b.boneQuat[k], t);
                }
            } else {
                CopyPose(b, out);
                out.driverTorsoQuat = SlerpQuat(a.driverTorsoQuat, b.driverTorsoQuat, t);
            }
            return true;
        }
    }

    fillCommon(newest);
    out.pos = newest.pos;
    out.rot = NormalizeQuat(newest.rot);
    CopyPose(newest, out);
    return true;
}

} // namespace vcgr
