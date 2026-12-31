#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace vcgr {

inline constexpr uint32_t kProtocolMagic = 0x52474356u; // "VCGR"
inline constexpr uint16_t kProtocolVersion = 5u;
inline constexpr size_t kMaxDatagramBytes = 512u;
inline constexpr size_t kMaxNicknameLen = 23u;
inline constexpr size_t kNicknameBufSize = 24u;
inline constexpr size_t kMaxBones = 24u;
inline constexpr size_t kCoreBoneCount = 22u;

// Canonical VC HAnim bone tags (matches reVC Bones.h).
// StatePedPacket::boneQuat[i] corresponds to kCoreBoneTags[i] when boneCount == kCoreBoneCount.
inline constexpr int32_t kCoreBoneTags[kCoreBoneCount] = {
    0,  // BONE_root
    1,  // BONE_pelvis
    2,  // BONE_spine
    3,  // BONE_spine1
    4,  // BONE_neck
    5,  // BONE_head
    21, // BONE_r_clavicle
    22, // BONE_r_upperarm
    23, // BONE_r_forearm
    24, // BONE_r_hand
    25, // BONE_r_finger
    31, // BONE_l_clavicle
    32, // BONE_l_upperarm
    33, // BONE_l_forearm
    34, // BONE_l_hand
    35, // BONE_l_finger
    41, // BONE_l_thigh
    42, // BONE_l_calf
    43, // BONE_l_foot
    51, // BONE_r_thigh
    52, // BONE_r_calf
    53, // BONE_r_foot
};
inline constexpr int32_t kBoneTagRightHand = 24;
inline constexpr size_t kCoreBoneIndexRightHand = 9;
inline constexpr uint16_t kDefaultPort = 27888u;
inline constexpr uint32_t kDefaultTimeoutMs = 8000u;
inline constexpr uint8_t kDefaultMaxPlayers = 20u;
inline constexpr uint8_t kAbsMaxPlayers = 64u;
inline constexpr uint8_t kInvalidSlot = 0xFFu;

inline constexpr uint16_t kGameVersionJP = 1u;
inline constexpr uint16_t kGameVersionINTL = 2u;

enum class PacketType : uint8_t {
    Hello = 1,
    Welcome = 2,
    Reject = 3,
    Goodbye = 4,
    PeerEvent = 5,
    StatePed = 6,
    StateVehicle = 7,
    Heartbeat = 8,
    RaceCommand = 9,
    RaceState = 10,
    LobbyEvent = 11,
};

enum class RacePhase : uint8_t {
    Idle = 0,
    Countdown = 1,
    Running = 2,
};

enum class RaceRowStatus : uint8_t {
    NotReady = 0,
    Ready = 1,
    InProgress = 2,
    Finished = 3,
    DQ = 4,
};

enum class RaceCmdKind : uint8_t {
    SetReady = 1,
    RequestReset = 2,
    ToggleFinish = 3,
};

enum class LobbyEventKind : uint8_t {
    PlayerJoin = 1,
    PlayerLeave = 2,
    MissionStart = 3,
    Wasted = 4,
    Busted = 5,
    RaceFinish = 6,
    RaceUndoFinish = 7,
    RaceDQ = 8,
    CountdownStart = 9,
    CountdownCancel = 10,
    RaceStart = 11,
    RaceReset = 12,
    ResetVote = 13,
};

inline constexpr uint8_t kVehExtraCannonFiring = 1u << 0;
inline constexpr uint8_t kRaceRowConnected = 1u << 0;
inline constexpr uint8_t kRaceRowVotedReset = 1u << 1;
inline constexpr uint8_t kRaceStateFlagResetVoteActive = 1u << 0;
inline constexpr uint8_t kRaceStateFlagTimerPaused = 1u << 1;
inline constexpr size_t kMissionBufSize = 32u;
inline constexpr size_t kMaxRaceRowsPerPacket = 7u;
inline constexpr size_t kLobbyTextBufSize = 48u;
inline constexpr uint32_t kCountdownDurationMs = 10000u;

enum class RejectReason : uint8_t {
    None = 0,
    VersionMismatch = 1,
    GameVersionMismatch = 2,
    RoomFull = 3,
    BadPacket = 4,
};

enum class PeerEventKind : uint8_t {
    Join = 1,
    Leave = 2,
    Meta = 3,
};

// State packet flags
inline constexpr uint16_t kFlagInMenu = 1u << 0;
inline constexpr uint16_t kFlagPaused = 1u << 1;
inline constexpr uint16_t kFlagCutscene = 1u << 2;
inline constexpr uint16_t kFlagReplay = 1u << 3;
inline constexpr uint16_t kFlagDead = 1u << 4;
inline constexpr uint16_t kFlagCrouching = 1u << 5;
inline constexpr uint16_t kFlagAirborne = 1u << 6;
inline constexpr uint16_t kFlagHasDriverPose = 1u << 7;
inline constexpr uint16_t kFlagHiddenMask = kFlagInMenu | kFlagPaused | kFlagCutscene;

// Vehicle light / siren flags
inline constexpr uint8_t kVehLightHeadlightsOn = 1u << 0;
inline constexpr uint8_t kVehLightFrontLeftBroken = 1u << 1;
inline constexpr uint8_t kVehLightFrontRightBroken = 1u << 2;
inline constexpr uint8_t kVehLightRearLeftBroken = 1u << 3;
inline constexpr uint8_t kVehLightRearRightBroken = 1u << 4;
inline constexpr uint8_t kVehLightSirenActive = 1u << 5;

struct Vec3 {
    float x, y, z;
};

struct Quat {
    float x, y, z, w;
};

#pragma pack(push, 1)

struct PacketHeader {
    uint32_t magic;
    uint16_t protocolVersion;
    uint8_t type;
    uint8_t flags;
};

struct HelloPacket {
    PacketHeader header;
    uint16_t gameVersion;
    uint16_t skinId;
    uint32_t sessionNonce;
    char nickname[kNicknameBufSize];
};

struct PeerSummary {
    uint8_t slotId;
    uint8_t reserved;
    uint16_t skinId;
    char nickname[kNicknameBufSize];
};

struct WelcomePacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t maxPlayers;
    uint8_t recommendedTickHz;
    uint8_t peerCount;
    uint32_t sessionNonce;
    // Followed by peerCount * PeerSummary (bounded so total <= kMaxDatagramBytes)
};

struct RejectPacket {
    PacketHeader header;
    uint8_t reason;
    uint8_t reserved[3];
    uint16_t expectedGameVersion;
    uint16_t expectedProtocolVersion;
};

struct GoodbyePacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t reserved[3];
    uint32_t sessionNonce;
};

struct PeerEventPacket {
    PacketHeader header;
    uint8_t kind; // PeerEventKind
    uint8_t slotId;
    uint8_t recommendedTickHz;
    uint8_t activeCount;
    uint16_t skinId;
    uint16_t reserved;
    char nickname[kNicknameBufSize];
};

struct StatePedPacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t currArea;
    uint8_t weaponType;
    uint8_t boneCount;
    uint16_t stateFlags;
    uint16_t skinId;
    uint32_t sessionNonce;
    uint32_t seq;
    uint32_t clientTimeMs;
    Vec3 pos;
    Vec3 vel;
    uint32_t rootQuat;
    int16_t pelvisOffset[3]; // quantized: value * 1000.0f (millimeters)
    uint32_t boneQuat[kMaxBones];
};

struct StateVehiclePacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t currArea;
    uint8_t weaponType;
    uint8_t color1;
    uint16_t stateFlags;
    uint16_t skinId;
    uint32_t sessionNonce;
    uint32_t seq;
    uint32_t clientTimeMs;
    uint16_t modelId;
    uint8_t color2;
    uint8_t lightSirenFlags;
    Vec3 pos;
    Vec3 vel;
    uint32_t quat;
    int8_t steerAngle;       // quantized: rad * 100.0f, clamped [-127, 127]
    int8_t bikeLean;         // quantized: rad * 100.0f, clamped [-127, 127]
    uint8_t rotorAngle;      // quantized: [0, 2pi) -> [0, 255]
    uint8_t wheelRot[4];     // quantized: [0, 2pi) -> [0, 255]
    uint8_t doorAngles[6];   // quantized: [0, pi] -> [0, 255]
    uint8_t reserved;        // missingMask: bits 0..5 doors, bit 6/7 front/rear bumper
    uint16_t panelDamageFlags;
    uint32_t driverTorsoQuat;
    int16_t carGunLR;        // quantized: rad * 1000.0f (rhino turret / firetruk yaw)
    int16_t carGunUD;        // quantized: rad * 1000.0f (firetruk pitch)
    uint8_t extraFlags;      // bit 0 = kVehExtraCannonFiring
    uint8_t boneCount;       // 0..kMaxBones (22 = full live driver HAnim pose)
    int16_t pelvisOffset[3]; // quantized: value * 1000.0f (millimeters)
    uint32_t boneQuat[kMaxBones];
};

struct HeartbeatPacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t recommendedTickHz;
    uint8_t activeCount;
    uint8_t isHidden;
    uint32_t sessionNonce;
    uint32_t echoTimeMs;
};

struct RaceCommandPacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t cmd; // RaceCmdKind
    uint8_t arg; // 0/1 for SetReady & RequestReset
    uint8_t reserved;
    uint32_t sessionNonce;
};

struct RaceRowWire {
    uint8_t slotId;        // kInvalidSlot if disconnected
    uint8_t status;        // RaceRowStatus
    uint8_t flags;         // kRaceRowConnected | kRaceRowVotedReset
    uint8_t reserved;
    uint32_t finishTimeMs; // valid when status == Finished
    char nickname[kNicknameBufSize];
    char currentMission[kMissionBufSize];
};

struct RaceStatePacket {
    PacketHeader header;
    uint8_t phase;         // RacePhase
    uint8_t hostSlotId;
    uint8_t flags;         // kRaceStateFlagResetVoteActive
    uint8_t partIndex;
    uint8_t partCount;
    uint8_t rowCount;
    uint8_t reserved[2];
    uint32_t raceId;
    uint32_t countdownRemainMs;
    uint32_t elapsedMs;
    uint32_t startSeq;
    RaceRowWire rows[kMaxRaceRowsPerPacket];
};

struct LobbyEventPacket {
    PacketHeader header;
    uint8_t slotId;
    uint8_t kind;          // LobbyEventKind
    uint8_t reserved[2];
    uint32_t sessionNonce; // zeroed before relay
    uint32_t timeMs;       // finish time, or packed (yes<<16 | total) for ResetVote
    char nickname[kNicknameBufSize];
    char text[kLobbyTextBufSize];
};

#pragma pack(pop)

static_assert(sizeof(PacketHeader) == 8, "PacketHeader size mismatch");
static_assert(sizeof(HelloPacket) <= kMaxDatagramBytes, "HelloPacket too large");
static_assert(sizeof(WelcomePacket) + 16 * sizeof(PeerSummary) <= kMaxDatagramBytes, "Welcome batch too large");
static_assert(sizeof(StatePedPacket) <= kMaxDatagramBytes, "StatePedPacket too large");
static_assert(sizeof(StateVehiclePacket) <= kMaxDatagramBytes, "StateVehiclePacket too large");
static_assert(sizeof(HeartbeatPacket) <= kMaxDatagramBytes, "HeartbeatPacket too large");
static_assert(sizeof(RaceCommandPacket) <= kMaxDatagramBytes, "RaceCommandPacket too large");
static_assert(sizeof(RaceStatePacket) <= kMaxDatagramBytes, "RaceStatePacket too large");
static_assert(sizeof(LobbyEventPacket) <= kMaxDatagramBytes, "LobbyEventPacket too large");

inline constexpr size_t kMaxPeersInWelcome =
    (kMaxDatagramBytes - sizeof(WelcomePacket)) / sizeof(PeerSummary);

inline PacketHeader MakeHeader(PacketType type) {
    PacketHeader h{};
    h.magic = kProtocolMagic;
    h.protocolVersion = kProtocolVersion;
    h.type = static_cast<uint8_t>(type);
    h.flags = 0;
    return h;
}

inline bool IsFinite(float v) {
    return std::isfinite(v) != 0;
}

inline bool IsFiniteVec3(const Vec3& v) {
    return IsFinite(v.x) && IsFinite(v.y) && IsFinite(v.z);
}

inline bool IsValidPos(const Vec3& p) {
    return IsFiniteVec3(p) &&
           std::fabs(p.x) < 10000.0f &&
           std::fabs(p.y) < 10000.0f &&
           std::fabs(p.z) < 2000.0f;
}

inline bool IsValidVel(const Vec3& v) {
    return IsFiniteVec3(v) &&
           std::fabs(v.x) < 500.0f &&
           std::fabs(v.y) < 500.0f &&
           std::fabs(v.z) < 500.0f;
}

inline bool IsValidVehicleModel(uint16_t modelId) {
    return modelId >= 130u && modelId <= 239u;
}

inline constexpr uint8_t kWeaponVisualCellphone = 37u;

inline bool IsValidWeaponType(uint8_t weaponType) {
    return weaponType <= kWeaponVisualCellphone;
}

inline void SanitizeNickname(const char* src, char out[kNicknameBufSize]) {
    size_t j = 0;
    if (src) {
        for (size_t i = 0; i < kMaxNicknameLen && src[i] != '\0'; ++i) {
            const unsigned char c = static_cast<unsigned char>(src[i]);
            const bool ok =
                (c >= 'A' && c <= 'Z') ||
                (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') ||
                c == ' ' || c == '_' || c == '.' || c == '-';
            if (ok) {
                out[j++] = static_cast<char>(c);
            }
        }
    }
    while (j > 0 && out[j - 1] == ' ')
        --j;
    if (j == 0) {
        std::memcpy(out, "Racer", 5);
        j = 5;
    }
    while (j < kNicknameBufSize)
        out[j++] = '\0';
}

inline Quat NormalizeQuat(const Quat& q) {
    if (!IsFinite(q.x) || !IsFinite(q.y) || !IsFinite(q.z) || !IsFinite(q.w))
        return { 0.0f, 0.0f, 0.0f, 1.0f };
    const float lenSq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    if (lenSq < 1e-8f)
        return { 0.0f, 0.0f, 0.0f, 1.0f };
    const float invLen = 1.0f / std::sqrt(lenSq);
    return { q.x * invLen, q.y * invLen, q.z * invLen, q.w * invLen };
}

// Smallest-three quaternion compression into 32 bits:
// [31:30] largest component index (0=x, 1=y, 2=z, 3=w)
// [29:20], [19:10], [9:0] remaining three components in [-1/sqrt(2), +1/sqrt(2)] mapped to [-511, 511]
inline uint32_t PackQuat(const Quat& raw) {
    const Quat n = NormalizeQuat(raw);
    float c[4] = { n.x, n.y, n.z, n.w };
    uint32_t largest = 0;
    float absMax = std::fabs(c[0]);
    for (uint32_t i = 1; i < 4; ++i) {
        const float a = std::fabs(c[i]);
        if (a > absMax) {
            absMax = a;
            largest = i;
        }
    }
    const float sign = (c[largest] < 0.0f) ? -1.0f : 1.0f;
    constexpr float kScale = 511.0f * 1.41421356237f; // 511 * sqrt(2)
    uint32_t packed = largest << 30;
    int shift = 20;
    for (uint32_t i = 0; i < 4; ++i) {
        if (i == largest)
            continue;
        float v = c[i] * sign * kScale;
        if (v < -511.0f) v = -511.0f;
        if (v > 511.0f) v = 511.0f;
        const int32_t qval = static_cast<int32_t>(std::lround(v)) + 511; // 0..1022
        packed |= (static_cast<uint32_t>(qval) & 0x3FFu) << shift;
        shift -= 10;
    }
    return packed;
}

inline Quat UnpackQuat(uint32_t packed) {
    const uint32_t largest = (packed >> 30) & 3u;
    constexpr float kInvScale = 0.70710678118f / 511.0f; // (1/sqrt(2)) / 511
    float c[4] = {};
    float sumSq = 0.0f;
    int shift = 20;
    for (uint32_t i = 0; i < 4; ++i) {
        if (i == largest)
            continue;
        const int32_t raw = static_cast<int32_t>((packed >> shift) & 0x3FFu);
        const int32_t clamped = (raw > 1022) ? 1022 : raw;
        const float v = static_cast<float>(clamped - 511) * kInvScale;
        c[i] = v;
        sumSq += v * v;
        shift -= 10;
    }
    const float rem = 1.0f - sumSq;
    c[largest] = (rem > 0.0f) ? std::sqrt(rem) : 0.0f;
    return NormalizeQuat({ c[0], c[1], c[2], c[3] });
}

inline Quat SlerpQuat(const Quat& a, const Quat& bRaw, float t) {
    Quat b = bRaw;
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (dot < 0.0f) {
        dot = -dot;
        b = { -b.x, -b.y, -b.z, -b.w };
    }
    if (dot > 0.9995f) {
        return NormalizeQuat({
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        });
    }
    if (dot > 1.0f) dot = 1.0f;
    const float theta0 = std::acos(dot);
    const float theta = theta0 * t;
    const float sinTheta = std::sin(theta);
    const float sinTheta0 = std::sin(theta0);
    const float s0 = std::cos(theta) - dot * sinTheta / sinTheta0;
    const float s1 = sinTheta / sinTheta0;
    return NormalizeQuat({
        s0 * a.x + s1 * b.x,
        s0 * a.y + s1 * b.y,
        s0 * a.z + s1 * b.z,
        s0 * a.w + s1 * b.w
    });
}

// Convert orthonormal basis (right, up, at) — RenderWare / GTA CMatrix convention — to quaternion.
inline Quat BasisToQuat(const Vec3& right, const Vec3& up, const Vec3& at) {
    const float m00 = right.x, m01 = up.x, m02 = at.x;
    const float m10 = right.y, m11 = up.y, m12 = at.y;
    const float m20 = right.z, m21 = up.z, m22 = at.z;
    const float trace = m00 + m11 + m22;
    Quat q{};
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (m21 - m12) / s;
        q.y = (m02 - m20) / s;
        q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q.w = (m21 - m12) / s;
        q.x = 0.25f * s;
        q.y = (m01 + m10) / s;
        q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q.w = (m02 - m20) / s;
        q.x = (m01 + m10) / s;
        q.y = 0.25f * s;
        q.z = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q.w = (m10 - m01) / s;
        q.x = (m02 + m20) / s;
        q.y = (m12 + m21) / s;
        q.z = 0.25f * s;
    }
    return NormalizeQuat(q);
}

inline void QuatToBasis(const Quat& raw, Vec3& right, Vec3& up, Vec3& at) {
    const Quat q = NormalizeQuat(raw);
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

    right = { 1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy) };
    up    = { 2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx) };
    at    = { 2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy) };
}

inline size_t ExpectedStatePedSize(uint8_t boneCount) {
    if (boneCount > kMaxBones)
        return 0;
    const size_t fixedPrefix = offsetof(StatePedPacket, boneQuat);
    return fixedPrefix + static_cast<size_t>(boneCount) * sizeof(uint32_t);
}

inline size_t ExpectedStateVehicleSize(uint8_t boneCount) {
    if (boneCount > kMaxBones)
        return 0;
    const size_t fixedPrefix = offsetof(StateVehiclePacket, boneQuat);
    return fixedPrefix + static_cast<size_t>(boneCount) * sizeof(uint32_t);
}

inline bool ValidateHeader(const void* data, size_t len, PacketType expectedType) {
    if (len < sizeof(PacketHeader) || len > kMaxDatagramBytes)
        return false;
    const auto* h = static_cast<const PacketHeader*>(data);
    return h->magic == kProtocolMagic &&
           h->protocolVersion == kProtocolVersion &&
           h->type == static_cast<uint8_t>(expectedType);
}

inline bool ValidateStatePed(const StatePedPacket& p, size_t len) {
    if (len < offsetof(StatePedPacket, boneQuat) || len > sizeof(StatePedPacket))
        return false;
    if (p.boneCount > kMaxBones)
        return false;
    if (len != ExpectedStatePedSize(p.boneCount))
        return false;
    if (!IsValidPos(p.pos) || !IsValidVel(p.vel))
        return false;
    if (!IsValidWeaponType(p.weaponType))
        return false;
    return true;
}

inline void SanitizeLobbyText(const char* src, char out[kLobbyTextBufSize]) {
    size_t j = 0;
    if (src) {
        for (size_t i = 0; i + 1 < kLobbyTextBufSize && src[i] != '\0'; ++i) {
            const unsigned char c = static_cast<unsigned char>(src[i]);
            if (c >= 0x20 && c != 0x7F) {
                out[j++] = static_cast<char>(c);
            }
        }
    }
    while (j > 0 && out[j - 1] == ' ')
        --j;
    while (j < kLobbyTextBufSize)
        out[j++] = '\0';
}

inline void SanitizeMissionText(const char* src, char out[kMissionBufSize]) {
    size_t j = 0;
    if (src) {
        for (size_t i = 0; i + 1 < kMissionBufSize && src[i] != '\0'; ++i) {
            const unsigned char c = static_cast<unsigned char>(src[i]);
            if (c >= 0x20 && c != 0x7F) {
                out[j++] = static_cast<char>(c);
            }
        }
    }
    while (j > 0 && out[j - 1] == ' ')
        --j;
    while (j < kMissionBufSize)
        out[j++] = '\0';
}

inline size_t ExpectedRaceStateSize(uint8_t rowCount) {
    if (rowCount > kMaxRaceRowsPerPacket)
        return 0;
    return offsetof(RaceStatePacket, rows) + static_cast<size_t>(rowCount) * sizeof(RaceRowWire);
}

inline bool ValidateRaceState(const RaceStatePacket& p, size_t len) {
    if (len < offsetof(RaceStatePacket, rows) || len > sizeof(RaceStatePacket))
        return false;
    if (p.rowCount > kMaxRaceRowsPerPacket || p.partCount == 0 || p.partIndex >= p.partCount)
        return false;
    if (len != ExpectedRaceStateSize(p.rowCount))
        return false;
    return true;
}

inline void FormatRaceTimeMs(uint32_t ms, char out[24]) {
    const uint32_t totalSec = ms / 1000u;
    const uint32_t sec = totalSec % 60u;
    const uint32_t totalMin = totalSec / 60u;
    if (totalMin >= 60u) {
        const uint32_t hr = totalMin / 60u;
        const uint32_t min = totalMin % 60u;
        out[0] = '\0';
        std::snprintf(out, 24, "%u:%02u:%02u", hr, min, sec);
    } else {
        std::snprintf(out, 24, "%02u:%02u", totalMin, sec);
    }
}

inline bool ValidateStateVehicle(const StateVehiclePacket& p, size_t len) {
    if (len < offsetof(StateVehiclePacket, boneQuat) || len > sizeof(StateVehiclePacket))
        return false;
    if (p.boneCount > kMaxBones)
        return false;
    if (len != ExpectedStateVehicleSize(p.boneCount))
        return false;
    if (!IsValidVehicleModel(p.modelId))
        return false;
    if (!IsValidPos(p.pos) || !IsValidVel(p.vel))
        return false;
    if (!IsValidWeaponType(p.weaponType))
        return false;
    return true;
}

} // namespace vcgr
