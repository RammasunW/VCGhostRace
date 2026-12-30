#include "interpolation.h"

#include <cmath>

namespace vcgr {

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
        out.visible = (base.stateFlags & kFlagHiddenMask) == 0;
    };

    // Frozen replay snapshot: keep ghost parked in place with zero extrapolation.
    if ((newest.stateFlags & kFlagReplay) != 0) {
        fillCommon(newest);
        out.pos = newest.pos;
        out.rot = NormalizeQuat(newest.rot);
        return true;
    }

    const uint64_t renderTime = (nowMs > kInterpDelayMs) ? (nowMs - kInterpDelayMs) : 0;

    if (count_ == 1 || renderTime <= AtOldest(0).recvTimeMs) {
        const GhostSample& s = AtOldest(0);
        fillCommon(s);
        out.pos = s.pos;
        out.rot = NormalizeQuat(s.rot);
        return true;
    }

    if (renderTime >= newest.recvTimeMs) {
        fillCommon(newest);
        uint64_t dtMs = renderTime - newest.recvTimeMs;
        if (dtMs > kMaxExtrapMs)
            dtMs = kMaxExtrapMs;
        // CPhysical::m_vecMoveSpeed is in world units per 50 Hz physics step (0.02 s).
        const float steps = (static_cast<float>(dtMs) / 1000.0f) * 50.0f;
        out.pos = {
            newest.pos.x + newest.vel.x * steps,
            newest.pos.y + newest.vel.y * steps,
            newest.pos.z + newest.vel.z * steps
        };
        out.rot = NormalizeQuat(newest.rot);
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
            return true;
        }
    }

    fillCommon(newest);
    out.pos = newest.pos;
    out.rot = NormalizeQuat(newest.rot);
    return true;
}

} // namespace vcgr
