// Standalone multiplayer bot harness for testing VCGhostRaceServer.exe and VCGhostRace.asi
// on a single PC (1..19 simulated peers, auto-following the real player's relayed position).

#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../shared/protocol.h"
#include "../shared/skin_catalog.h"
#include "../shared/vehicle_catalog.h"

#pragma comment(lib, "Ws2_32.lib")

namespace {

constexpr float kPi = 3.14159265359f;
constexpr float kTwoPi = 6.28318530718f;

std::atomic<bool> g_running{ true };

BOOL WINAPI ConsoleCtrlHandler(DWORD) {
    g_running.store(false);
    return TRUE;
}

enum class BotMode {
    Mix,
    Ped,
    Car,
    Bike,
    Heli,
    Boat,
    Siren,
    Replay,
};

struct BotConfig {
    std::string host = "127.0.0.1";
    uint16_t port = vcgr::kDefaultPort;
    int count = 3;
    BotMode mode = BotMode::Mix;
    float radius = 7.0f;
    bool fixedPos = false;
    vcgr::Vec3 anchor{ -190.0f, -470.0f, 10.7f };
    bool replayCycle = false;
    bool churn = false;
    bool raceMode = false;
    int finishAfterSec = 0;
    uint16_t gameVersion = vcgr::kGameVersionJP;
    int durationSec = 0;
};

struct Bot {
    int index = 0;
    SOCKET sock = INVALID_SOCKET;
    uint32_t sessionNonce = 0;
    uint8_t slotId = vcgr::kInvalidSlot;
    uint8_t tickHz = 20;
    uint32_t seq = 0;
    uint16_t skinId = 7;
    char nickname[vcgr::kNicknameBufSize] = {};
    bool connected = false;
    bool sentReady = false;
    bool sentFinish = false;
    vcgr::RacePhase racePhase = vcgr::RacePhase::Idle;
    uint32_t lastRaceId = 0;
    int missionStep = -1;
    uint64_t raceStartedMs = 0;
    uint64_t nextMissionMs = 0;
    uint64_t lastHelloMs = 0;
    uint64_t lastSendMs = 0;
    uint64_t lastHbMs = 0;
    uint64_t nextChurnMs = 0;
    vcgr::Vec3 lastFrozenPos{};
    bool hasFrozenPos = false;
};

struct TrackedPlayer {
    bool seen = false;
    bool inVehicle = false;
    vcgr::Vec3 pos{ -190.0f, -470.0f, 10.7f };
    uint8_t currArea = 0;
    uint8_t boneCount = 0;
    int16_t pelvisOffset[3]{};
    uint32_t boneQuat[vcgr::kMaxBones]{};
    uint64_t lastSeenMs = 0;
};

void PrintUsage() {
    std::printf(
        "Usage: fake_peer.exe [options]\n"
        "  --host <ip>        Server IP/hostname (default: 127.0.0.1)\n"
        "  --port <port>      Server UDP port (default: 27888)\n"
        "  --game <jp|intl>   Game version handshake (default: jp)\n"
        "  --count <1..19>    Number of bots to spawn (default: 3)\n"
        "  --mode <mode>      mix|ped|car|bike|heli|boat|siren|replay (default: mix)\n"
        "  --radius <meters>  Orbit radius around target (default: 7.0)\n"
        "  --pos <x> <y> <z>  Fixed anchor instead of following real player\n"
        "  --replay-cycle     Toggle FLAG_REPLAY freeze every 5s\n"
        "  --churn            Periodically leave and rejoin\n"
        "  --race             Auto-Ready and cycle mission progress for overlay/scoreboard testing\n"
        "  --finish-after <s> Auto-finish staggered bots after s seconds of Running (0 = stay in progress)\n"
        "  --seconds <n>      Exit automatically after n seconds (0 = until Ctrl+C)\n");
}

bool ParseArgs(int argc, char** argv, BotConfig& cfg) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto needNext = [&](int n) { return i + n < argc; };
        if (a == "--help" || a == "-h") {
            PrintUsage();
            return false;
        } else if (a == "--host" && needNext(1)) {
            cfg.host = argv[++i];
        } else if (a == "--port" && needNext(1)) {
            int p = std::atoi(argv[++i]);
            if (p > 0 && p <= 65535) cfg.port = static_cast<uint16_t>(p);
        } else if (a == "--game" && needNext(1)) {
            std::string g = argv[++i];
            if (g == "jp" || g == "JP") cfg.gameVersion = vcgr::kGameVersionJP;
            else if (g == "intl" || g == "INTL" || g == "en" || g == "EN") cfg.gameVersion = vcgr::kGameVersionINTL;
            else {
                std::printf("Unknown game version '%s'\n", g.c_str());
                return false;
            }
        } else if (a == "--count" && needNext(1)) {
            int c = std::atoi(argv[++i]);
            cfg.count = (c < 1) ? 1 : ((c > 19) ? 19 : c);
        } else if (a == "--mode" && needNext(1)) {
            std::string m = argv[++i];
            if (m == "mix") cfg.mode = BotMode::Mix;
            else if (m == "ped") cfg.mode = BotMode::Ped;
            else if (m == "car") cfg.mode = BotMode::Car;
            else if (m == "bike") cfg.mode = BotMode::Bike;
            else if (m == "heli") cfg.mode = BotMode::Heli;
            else if (m == "boat") cfg.mode = BotMode::Boat;
            else if (m == "siren") cfg.mode = BotMode::Siren;
            else if (m == "replay") cfg.mode = BotMode::Replay;
            else {
                std::printf("Unknown mode '%s'\n", m.c_str());
                return false;
            }
        } else if (a == "--radius" && needNext(1)) {
            float r = static_cast<float>(std::atof(argv[++i]));
            if (r >= 2.0f && r <= 100.0f) cfg.radius = r;
        } else if (a == "--pos" && needNext(3)) {
            cfg.fixedPos = true;
            cfg.anchor.x = static_cast<float>(std::atof(argv[++i]));
            cfg.anchor.y = static_cast<float>(std::atof(argv[++i]));
            cfg.anchor.z = static_cast<float>(std::atof(argv[++i]));
        } else if (a == "--replay-cycle") {
            cfg.replayCycle = true;
        } else if (a == "--churn") {
            cfg.churn = true;
        } else if (a == "--race") {
            cfg.raceMode = true;
        } else if (a == "--finish-after" && needNext(1)) {
            int s = std::atoi(argv[++i]);
            if (s >= 0) cfg.finishAfterSec = s;
        } else if (a == "--seconds" && needNext(1)) {
            int s = std::atoi(argv[++i]);
            if (s >= 0) cfg.durationSec = s;
        } else {
            std::printf("Unknown argument '%s'\n", a.c_str());
            PrintUsage();
            return false;
        }
    }
    return true;
}

bool ResolveIpv4(const std::string& host, uint16_t port, sockaddr_in& out) {
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &out.sin_addr) == 1)
        return true;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res)
        return false;
    out.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return true;
}

vcgr::Quat YawToQuat(float yawRad) {
    const float h = yawRad * 0.5f;
    return vcgr::NormalizeQuat({ 0.0f, 0.0f, std::sin(h), std::cos(h) });
}

void SendUdp(SOCKET s, const sockaddr_in& to, const void* data, size_t len) {
    sendto(s, static_cast<const char*>(data), static_cast<int>(len), 0,
        reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

bool IsBotSlot(const std::vector<Bot>& bots, uint8_t slotId) {
    for (const Bot& b : bots) {
        if (b.connected && b.slotId == slotId)
            return true;
    }
    return false;
}

BotMode EffectiveMode(BotMode base, int idx) {
    if (base != BotMode::Mix) return base;
    switch (idx % 5) {
        case 0: return BotMode::Siren; // police car with headlights & siren
        case 1: return BotMode::Bike;  // pcj600 leaning in circle
        case 2: return BotMode::Ped;   // on-foot switching weapon / cellphone
        case 3: return BotMode::Heli;  // maverick hovering overhead
        default: return BotMode::Car;  // infernus/stinger/cheetah
    }
}

uint16_t PickSkin(int idx) {
    static constexpr uint16_t kSkins[] = { 1, 7, 200, 205, 223, 228, 232, 15, 32, 54 };
    return vcgr::SanitizeSkinId(kSkins[idx % (sizeof(kSkins) / sizeof(kSkins[0]))]);
}

void SendHello(Bot& b, uint16_t gameVersion, const sockaddr_in& srv, uint64_t nowMs) {
    b.lastHelloMs = nowMs;
    vcgr::HelloPacket h{};
    h.header = vcgr::MakeHeader(vcgr::PacketType::Hello);
    h.gameVersion = gameVersion;
    h.skinId = b.skinId;
    h.sessionNonce = b.sessionNonce;
    std::memcpy(h.nickname, b.nickname, sizeof(h.nickname));
    SendUdp(b.sock, srv, &h, sizeof(h));
}

void SendGoodbye(Bot& b, const sockaddr_in& srv) {
    if (!b.connected) return;
    vcgr::GoodbyePacket g{};
    g.header = vcgr::MakeHeader(vcgr::PacketType::Goodbye);
    g.slotId = b.slotId;
    g.sessionNonce = b.sessionNonce;
    SendUdp(b.sock, srv, &g, sizeof(g));
    b.connected = false;
    b.slotId = vcgr::kInvalidSlot;
}

void HandleBotPacket(Bot& b, const uint8_t* data, size_t len,
    const std::vector<Bot>& bots, TrackedPlayer& tracked, uint64_t nowMs) {
    if (len < sizeof(vcgr::PacketHeader) || len > vcgr::kMaxDatagramBytes)
        return;
    const auto* hdr = reinterpret_cast<const vcgr::PacketHeader*>(data);
    if (hdr->magic != vcgr::kProtocolMagic)
        return;

    const auto type = static_cast<vcgr::PacketType>(hdr->type);
    if (type == vcgr::PacketType::Reject && len == sizeof(vcgr::RejectPacket)) {
        const auto* r = reinterpret_cast<const vcgr::RejectPacket*>(data);
        std::printf("[%s] REJECTED reason=%u expectedProto=%u expectedGame=%u\n",
            b.nickname, r->reason, r->expectedProtocolVersion, r->expectedGameVersion);
        return;
    }
    if (hdr->protocolVersion != vcgr::kProtocolVersion)
        return;

    switch (type) {
        case vcgr::PacketType::Welcome: {
            if (len < sizeof(vcgr::WelcomePacket)) return;
            const auto* w = reinterpret_cast<const vcgr::WelcomePacket*>(data);
            if (w->sessionNonce != b.sessionNonce) return;
            b.connected = true;
            b.slotId = w->slotId;
            b.sentReady = false;
            b.sentFinish = false;
            b.missionStep = -1;
            b.tickHz = w->recommendedTickHz ? w->recommendedTickHz : 20;
            std::printf("[%s] JOINED slot=%u active=%u tick=%u Hz\n",
                b.nickname, b.slotId, w->peerCount + 1, b.tickHz);
            break;
        }
        case vcgr::PacketType::RaceState: {
            const auto* rs = reinterpret_cast<const vcgr::RaceStatePacket*>(data);
            if (!vcgr::ValidateRaceState(*rs, len)) return;
            const auto phase = static_cast<vcgr::RacePhase>(rs->phase);
            if (rs->raceId != b.lastRaceId) {
                b.lastRaceId = rs->raceId;
                b.sentReady = false;
                b.sentFinish = false;
                b.missionStep = -1;
                b.raceStartedMs = 0;
            }
            if (phase == vcgr::RacePhase::Running && b.racePhase != vcgr::RacePhase::Running) {
                b.raceStartedMs = nowMs;
                b.nextMissionMs = nowMs + static_cast<uint64_t>(800 + b.index * 450);
                b.missionStep = b.index;
                b.sentFinish = false;
            }
            b.racePhase = phase;
            break;
        }
        case vcgr::PacketType::PeerEvent: {
            if (len != sizeof(vcgr::PeerEventPacket)) return;
            const auto* e = reinterpret_cast<const vcgr::PeerEventPacket*>(data);
            if (e->recommendedTickHz) b.tickHz = e->recommendedTickHz;
            break;
        }
        case vcgr::PacketType::Heartbeat: {
            if (len != sizeof(vcgr::HeartbeatPacket)) return;
            const auto* hb = reinterpret_cast<const vcgr::HeartbeatPacket*>(data);
            if (hb->recommendedTickHz) b.tickHz = hb->recommendedTickHz;
            break;
        }
        case vcgr::PacketType::StatePed: {
            if (b.index != 0) return; // Only bot 0 tracks the real player to avoid redundant updates
            const auto* p = reinterpret_cast<const vcgr::StatePedPacket*>(data);
            if (!vcgr::ValidateStatePed(*p, len) || IsBotSlot(bots, p->slotId))
                return;
            tracked.pos = p->pos;
            tracked.inVehicle = false;
            tracked.currArea = p->currArea;
            tracked.boneCount = p->boneCount;
            std::memcpy(tracked.pelvisOffset, p->pelvisOffset, sizeof(tracked.pelvisOffset));
            std::memcpy(tracked.boneQuat, p->boneQuat, sizeof(uint32_t) * p->boneCount);
            tracked.lastSeenMs = nowMs;
            if (!tracked.seen) {
                tracked.seen = true;
                std::printf("Following live player at (%.1f, %.1f, %.1f)\n",
                    p->pos.x, p->pos.y, p->pos.z);
            }
            break;
        }
        case vcgr::PacketType::StateVehicle: {
            if (b.index != 0) return;
            const auto* p = reinterpret_cast<const vcgr::StateVehiclePacket*>(data);
            if (!vcgr::ValidateStateVehicle(*p, len) || IsBotSlot(bots, p->slotId))
                return;
            tracked.pos = p->pos;
            tracked.inVehicle = true;
            tracked.currArea = p->currArea;
            tracked.boneCount = p->boneCount;
            std::memcpy(tracked.pelvisOffset, p->pelvisOffset, sizeof(tracked.pelvisOffset));
            std::memcpy(tracked.boneQuat, p->boneQuat, sizeof(uint32_t) * p->boneCount);
            tracked.lastSeenMs = nowMs;
            if (!tracked.seen) {
                tracked.seen = true;
                std::printf("Following live player (in veh %u) at (%.1f, %.1f, %.1f)\n",
                    p->modelId, p->pos.x, p->pos.y, p->pos.z);
            }
            break;
        }
        default:
            break;
    }
}

void SendBotState(Bot& b, const BotConfig& cfg, const TrackedPlayer& tracked,
    const sockaddr_in& srv, uint64_t nowMs, uint64_t startMs) {
    const float t = static_cast<float>(nowMs - startMs) * 0.001f;
    const BotMode em = EffectiveMode(cfg.mode, b.index);
    const float ringRadius = cfg.radius + static_cast<float>(b.index / 5) * 3.5f;
    const float omega = (em == BotMode::Ped) ? 0.45f : ((em == BotMode::Bike) ? 0.90f : 0.65f);
    const float phase = (static_cast<float>(b.index) / static_cast<float>(cfg.count)) * kTwoPi;
    const float angle = t * omega + phase;
    const float tangentYaw = angle; // circle counter-clockwise: tangent = (-sin, cos) -> yaw = angle

    const vcgr::Vec3 center = cfg.fixedPos ? cfg.anchor : tracked.pos;
    vcgr::Vec3 pos{
        center.x + std::cos(angle) * ringRadius,
        center.y + std::sin(angle) * ringRadius,
        center.z + ((em == BotMode::Heli) ? 6.0f + std::sin(t * 1.1f) * 1.0f : 0.0f)
    };
    const float speedPerSec = ringRadius * omega;
    vcgr::Vec3 vel{
        -std::sin(angle) * (speedPerSec / 50.0f),
        std::cos(angle) * (speedPerSec / 50.0f),
        0.0f
    };

    const bool replayFreeze = (em == BotMode::Replay) ||
                              (cfg.replayCycle && ((static_cast<uint64_t>(t) / 5u) & 1u) == 1u);
    uint16_t flags = 0;
    if (replayFreeze) {
        if (!b.hasFrozenPos) {
            b.lastFrozenPos = pos;
            b.hasFrozenPos = true;
        }
        pos = b.lastFrozenPos;
        vel = { 0.0f, 0.0f, 0.0f };
        flags |= vcgr::kFlagReplay;
    } else {
        b.hasFrozenPos = false;
    }

    const vcgr::Quat rot = YawToQuat(tangentYaw);
    const uint8_t area = cfg.fixedPos ? 0u : tracked.currArea;

    if (em == BotMode::Ped || em == BotMode::Replay) {
        vcgr::StatePedPacket p{};
        p.header = vcgr::MakeHeader(vcgr::PacketType::StatePed);
        p.slotId = b.slotId;
        p.currArea = area;
        // Cycle colt45 -> uzi -> cellphone -> unarmed every 4s.
        static constexpr uint8_t kWeps[] = { 17, 23, vcgr::kWeaponVisualCellphone, 0 };
        p.weaponType = kWeps[(static_cast<size_t>(t / 4.0f) + b.index) % 4];
        p.stateFlags = flags;
        p.skinId = b.skinId;
        p.sessionNonce = b.sessionNonce;
        p.seq = ++b.seq;
        p.clientTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
        p.pos = pos;
        p.vel = vel;
        p.rootQuat = vcgr::PackQuat(rot);
        if (!tracked.inVehicle && tracked.boneCount == vcgr::kCoreBoneCount && !cfg.fixedPos) {
            p.boneCount = tracked.boneCount;
            std::memcpy(p.pelvisOffset, tracked.pelvisOffset, sizeof(p.pelvisOffset));
            std::memcpy(p.boneQuat, tracked.boneQuat, sizeof(uint32_t) * tracked.boneCount);
        } else {
            p.boneCount = 0;
        }
        SendUdp(b.sock, srv, &p, vcgr::ExpectedStatePedSize(p.boneCount));
        return;
    }

    vcgr::StateVehiclePacket v{};
    v.header = vcgr::MakeHeader(vcgr::PacketType::StateVehicle);
    v.slotId = b.slotId;
    v.currArea = area;
    v.stateFlags = flags;
    v.skinId = b.skinId;
    v.sessionNonce = b.sessionNonce;
    v.seq = ++b.seq;
    v.clientTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
    v.pos = pos;
    v.vel = vel;
    v.quat = vcgr::PackQuat(rot);
    v.lightSirenFlags = vcgr::kVehLightHeadlightsOn;
    v.steerAngle = 22; // ~0.22 rad left turn matching CCW circle

    const uint8_t spinByte = static_cast<uint8_t>(std::fmod(t * 2.5f, 1.0f) * 255.0f);
    for (int i = 0; i < 4; ++i) v.wheelRot[i] = spinByte;

    switch (em) {
        case BotMode::Siren:
            v.modelId = 156; // police
            v.color1 = 1;
            v.color2 = 0;
            v.lightSirenFlags |= vcgr::kVehLightSirenActive;
            break;
        case BotMode::Bike:
            v.modelId = 191; // pcj600
            v.color1 = static_cast<uint8_t>(3 + (b.index * 7) % 60);
            v.color2 = 1;
            v.bikeLean = 28; // lean into CCW turn
            break;
        case BotMode::Heli:
            v.modelId = 217; // maverick
            v.color1 = 3;
            v.color2 = 1;
            v.rotorAngle = static_cast<uint8_t>(std::fmod(t * 6.0f, 1.0f) * 255.0f);
            break;
        case BotMode::Boat:
            v.modelId = 182; // speeder
            v.color1 = 54;
            v.color2 = 1;
            v.rotorAngle = spinByte;
            break;
        default: {
            static constexpr uint16_t kCars[] = { 141, 145, 132, 159, 135 };
            v.modelId = kCars[b.index % 5];
            v.color1 = static_cast<uint8_t>(10 + (b.index * 11) % 70);
            v.color2 = 1;
            break;
        }
    }

    if (tracked.inVehicle && tracked.boneCount == vcgr::kCoreBoneCount && !cfg.fixedPos) {
        v.boneCount = tracked.boneCount;
        std::memcpy(v.pelvisOffset, tracked.pelvisOffset, sizeof(v.pelvisOffset));
        std::memcpy(v.boneQuat, tracked.boneQuat, sizeof(uint32_t) * tracked.boneCount);
    } else {
        v.boneCount = 0;
    }

    SendUdp(b.sock, srv, &v, vcgr::ExpectedStateVehicleSize(v.boneCount));
}

} // namespace

int main(int argc, char** argv) {
    BotConfig cfg{};
    if (!ParseArgs(argc, argv, cfg))
        return 1;

    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::printf("ERROR: WSAStartup failed.\n");
        return 1;
    }

    sockaddr_in srv{};
    if (!ResolveIpv4(cfg.host, cfg.port, srv)) {
        std::printf("ERROR: Invalid server address %s:%u\n", cfg.host.c_str(), cfg.port);
        WSACleanup();
        return 1;
    }

    std::vector<Bot> bots(static_cast<size_t>(cfg.count));
    const uint64_t startMs = GetTickCount64();
    const DWORD pid = GetCurrentProcessId();
    for (int i = 0; i < cfg.count; ++i) {
        Bot& b = bots[static_cast<size_t>(i)];
        b.index = i;
        b.sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        u_long nb = 1;
        ioctlsocket(b.sock, FIONBIO, &nb);
        b.sessionNonce = (pid * 2654435761u) ^ (static_cast<uint32_t>(i + 1) * 0x9E3779B9u) ^ GetTickCount();
        if (!b.sessionNonce) b.sessionNonce = static_cast<uint32_t>(i + 1);
        b.skinId = PickSkin(i);
        char rawName[32];
        std::snprintf(rawName, sizeof(rawName), "Bot%d", i + 1);
        vcgr::SanitizeNickname(rawName, b.nickname);
        b.nextChurnMs = startMs + static_cast<uint64_t>(7000 + i * 2500);
    }

    std::printf("fake_peer: spawning %d bot(s) -> %s:%u (proto v%u, %s). Ctrl+C to stop.\n",
        cfg.count, cfg.host.c_str(), cfg.port, vcgr::kProtocolVersion,
        cfg.fixedPos ? "fixed anchor" : "auto-follow live player");

    TrackedPlayer tracked{};
    tracked.pos = cfg.anchor;
    uint8_t buf[vcgr::kMaxDatagramBytes + 64] = {};

    while (g_running.load()) {
        const uint64_t nowMs = GetTickCount64();
        if (cfg.durationSec > 0 && (nowMs - startMs) >= static_cast<uint64_t>(cfg.durationSec) * 1000u)
            break;

        for (Bot& b : bots) {
            for (int iter = 0; iter < 32; ++iter) {
                sockaddr_in from{};
                int fromLen = sizeof(from);
                const int n = recvfrom(b.sock, reinterpret_cast<char*>(buf),
                    static_cast<int>(sizeof(buf)), 0,
                    reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (n <= 0) break;
                HandleBotPacket(b, buf, static_cast<size_t>(n), bots, tracked, nowMs);
            }

            if (cfg.churn && b.connected && nowMs >= b.nextChurnMs) {
                std::printf("[%s] churn LEAVE\n", b.nickname);
                SendGoodbye(b, srv);
                b.sessionNonce += 17u;
                b.lastHelloMs = nowMs + 1200u; // brief gap before rejoining
                b.nextChurnMs = nowMs + 9000u;
                continue;
            }

            if (!b.connected) {
                if (nowMs >= b.lastHelloMs + 600u) {
                    SendHello(b, cfg.gameVersion, srv, nowMs);
                }
                continue;
            }

            if (cfg.raceMode) {
                if (!b.sentReady && b.racePhase != vcgr::RacePhase::Running) {
                    b.sentReady = true;
                    vcgr::RaceCommandPacket rc{};
                    rc.header = vcgr::MakeHeader(vcgr::PacketType::RaceCommand);
                    rc.slotId = b.slotId;
                    rc.cmd = static_cast<uint8_t>(vcgr::RaceCmdKind::SetReady);
                    rc.arg = 1;
                    rc.sessionNonce = b.sessionNonce;
                    SendUdp(b.sock, srv, &rc, sizeof(rc));
                    std::printf("[%s] READY\n", b.nickname);
                }
                if (b.racePhase == vcgr::RacePhase::Running && !b.sentFinish) {
                    static constexpr const char* kDemoMissions[] = {
                        "An Old Friend",
                        "The Party",
                        "Back Alley Brawl",
                        "Rub Out",
                        "Cop Land",
                        "Little Haiti Chopper Checkpoint",
                        "Demolition Man",
                        "Keep Your Friends Close...",
                    };
                    if (nowMs >= b.nextMissionMs) {
                        const char* mn = kDemoMissions[static_cast<size_t>(b.missionStep) % 8];
                        ++b.missionStep;
                        b.nextMissionMs = nowMs + 8000u;
                        vcgr::LobbyEventPacket ev{};
                        ev.header = vcgr::MakeHeader(vcgr::PacketType::LobbyEvent);
                        ev.slotId = b.slotId;
                        ev.kind = static_cast<uint8_t>(vcgr::LobbyEventKind::MissionStart);
                        ev.sessionNonce = b.sessionNonce;
                        vcgr::SanitizeLobbyText(mn, ev.text);
                        SendUdp(b.sock, srv, &ev, sizeof(ev));
                        std::printf("[%s] started %s\n", b.nickname, mn);
                    }
                    if (cfg.finishAfterSec > 0 && b.raceStartedMs > 0) {
                        const uint64_t waitMs = static_cast<uint64_t>(cfg.finishAfterSec + b.index * 3) * 1000u;
                        if ((nowMs - b.raceStartedMs) >= waitMs) {
                            b.sentFinish = true;
                            vcgr::RaceCommandPacket fin{};
                            fin.header = vcgr::MakeHeader(vcgr::PacketType::RaceCommand);
                            fin.slotId = b.slotId;
                            fin.cmd = static_cast<uint8_t>(vcgr::RaceCmdKind::ToggleFinish);
                            fin.sessionNonce = b.sessionNonce;
                            SendUdp(b.sock, srv, &fin, sizeof(fin));
                            std::printf("[%s] FINISH\n", b.nickname);
                        }
                    }
                }
            }

            if (nowMs - b.lastHbMs >= 1500u) {
                b.lastHbMs = nowMs;
                vcgr::HeartbeatPacket hb{};
                hb.header = vcgr::MakeHeader(vcgr::PacketType::Heartbeat);
                hb.slotId = b.slotId;
                hb.recommendedTickHz = b.tickHz;
                hb.sessionNonce = b.sessionNonce;
                hb.echoTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
                SendUdp(b.sock, srv, &hb, sizeof(hb));
            }

            const uint64_t interval = static_cast<uint64_t>(b.tickHz ? (1000 / b.tickHz) : 50);
            if (nowMs - b.lastSendMs >= (interval < 16u ? 16u : interval)) {
                b.lastSendMs = nowMs;
                SendBotState(b, cfg, tracked, srv, nowMs, startMs);
            }
        }
        Sleep(10);
    }

    for (Bot& b : bots) {
        SendGoodbye(b, srv);
        if (b.sock != INVALID_SOCKET)
            closesocket(b.sock);
    }
    WSACleanup();
    std::printf("fake_peer: stopped cleanly.\n");
    return 0;
}
