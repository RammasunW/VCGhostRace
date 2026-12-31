#include "net_client.h"

#include <WS2tcpip.h>
#include <process.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#pragma comment(lib, "Ws2_32.lib")

namespace vcgr {

namespace {

uint32_t MakeSessionNonce() {
    LARGE_INTEGER qpc{};
    QueryPerformanceCounter(&qpc);
    const uint32_t pid = GetCurrentProcessId();
    uint32_t v = static_cast<uint32_t>(qpc.QuadPart) ^ static_cast<uint32_t>(qpc.QuadPart >> 32);
    v ^= (pid * 2654435761u) ^ GetTickCount();
    return v ? v : 0x13579BDFu;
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

int8_t QuantizeSignedRad(float rad) {
    if (!IsFinite(rad)) return 0;
    float v = rad * 100.0f;
    if (v < -127.0f) v = -127.0f;
    if (v > 127.0f) v = 127.0f;
    return static_cast<int8_t>(std::lround(v));
}

float UnquantizeSignedRad(int8_t v) {
    return static_cast<float>(v) * 0.01f;
}

uint8_t QuantizeAngle2Pi(float rad) {
    if (!IsFinite(rad)) return 0;
    constexpr float kTwoPi = 6.28318530718f;
    float a = std::fmod(rad, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    int v = static_cast<int>(std::lround((a / kTwoPi) * 255.0f));
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return static_cast<uint8_t>(v);
}

float UnquantizeAngle2Pi(uint8_t v) {
    constexpr float kTwoPi = 6.28318530718f;
    return (static_cast<float>(v) / 255.0f) * kTwoPi;
}

uint8_t QuantizeDoorAngle(float rad) {
    if (!IsFinite(rad)) return 0;
    constexpr float kPi = 3.14159265359f;
    float a = std::fabs(rad);
    if (a > kPi) a = kPi;
    return static_cast<uint8_t>(std::lround((a / kPi) * 255.0f));
}

float UnquantizeDoorAngle(uint8_t v) {
    constexpr float kPi = 3.14159265359f;
    return (static_cast<float>(v) / 255.0f) * kPi;
}

int16_t QuantizeGunRad(float rad) {
    if (!IsFinite(rad)) return 0;
    constexpr float kTwoPi = 6.28318530718f;
    constexpr float kPi = 3.14159265359f;
    float a = std::fmod(rad, kTwoPi);
    if (a > kPi) a -= kTwoPi;
    if (a < -kPi) a += kTwoPi;
    int v = static_cast<int>(std::lround(a * 1000.0f));
    if (v < -32767) v = -32767;
    if (v > 32767) v = 32767;
    return static_cast<int16_t>(v);
}

float UnquantizeGunRad(int16_t v) {
    return static_cast<float>(v) * 0.001f;
}

} // namespace

NetClient::NetClient() {
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

NetClient::~NetClient() {
    Stop(!skipJoinOnDestroy_);
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
}

void NetClient::Start() {
    if (thread_)
        return;
    skipJoinOnDestroy_ = false;
    ResetEvent(stopEvent_);
    thread_ = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &ThreadProc, this, 0, nullptr));
}

void NetClient::Stop(bool waitForThread) {
    if (!waitForThread)
        skipJoinOnDestroy_ = true;
    if (!thread_)
        return;
    disconnectRequested_.store(true);
    SetEvent(stopEvent_);
    if (waitForThread)
        WaitForSingleObject(thread_, 2000);
    CloseHandle(thread_);
    thread_ = nullptr;
    CloseSocket();
}

void NetClient::RequestConnect(const std::string& host, uint16_t port, const char* nickname, uint16_t skinId) {
    AcquireSRWLockExclusive(&lock_);
    cfgHost_ = host;
    cfgPort_ = port;
    SanitizeNickname(nickname, cfgNickname_);
    cfgSkinId_ = SanitizeSkinId(skinId);
    status_.rejectReason = RejectReason::None;
    ReleaseSRWLockExclusive(&lock_);
    disconnectRequested_.store(false);
    connectRequested_.store(true);
}

void NetClient::RequestDisconnect() {
    connectRequested_.store(false);
    disconnectRequested_.store(true);
}

void NetClient::UpdateIdentity(const char* nickname, uint16_t skinId) {
    AcquireSRWLockExclusive(&lock_);
    SanitizeNickname(nickname, cfgNickname_);
    cfgSkinId_ = SanitizeSkinId(skinId);
    ReleaseSRWLockExclusive(&lock_);
}

void NetClient::SetLoopback(bool enabled, int delayMs) {
    AcquireSRWLockExclusive(&lock_);
    cfgLoopback_ = enabled;
    cfgLoopbackDelayMs_ = (delayMs < 100) ? 100 : ((delayMs > 5000) ? 5000 : delayMs);
    if (!enabled) {
        loopbackQueue_.clear();
        loopbackInterp_.Reset();
    }
    ReleaseSRWLockExclusive(&lock_);
}

void NetClient::SubmitLocalSample(const LocalSnapshot& sample) {
    AcquireSRWLockExclusive(&lock_);
    latestLocal_ = sample;
    if (cfgLoopback_ && sample.valid) {
        GhostSample gs{};
        gs.recvTimeMs = sample.sampleTimeMs;
        gs.seq = ++loopbackSeq_;
        gs.inVehicle = sample.inVehicle;
        gs.stateFlags = sample.stateFlags;
        gs.currArea = sample.currArea;
        gs.skinId = cfgSkinId_;
        gs.weaponType = sample.weaponType;
        gs.modelId = sample.modelId;
        gs.color1 = sample.color1;
        gs.color2 = sample.color2;
        gs.lightSirenFlags = sample.lightSirenFlags;
        gs.steerAngle = sample.steerAngle;
        gs.bikeLean = sample.bikeLean;
        gs.rotorAngle = sample.rotorAngle;
        for (int wi = 0; wi < 4; ++wi) gs.wheelRot[wi] = sample.wheelRot[wi];
        for (int di = 0; di < 6; ++di) gs.doorAngles[di] = sample.doorAngles[di];
        gs.panelDamageFlags = sample.panelDamageFlags;
        gs.missingMask = sample.missingMask;
        gs.carGunLR = sample.carGunLR;
        gs.carGunUD = sample.carGunUD;
        gs.extraFlags = sample.extraFlags;
        gs.driverTorsoQuat = sample.driverTorsoQuat;
        gs.pos = sample.pos;
        gs.vel = sample.vel;
        gs.rot = sample.rot;
        gs.pelvisOffset = sample.pelvisOffset;
        gs.boneCount = (sample.boneCount <= kMaxBones) ? sample.boneCount : 0;
        for (uint8_t i = 0; i < gs.boneCount; ++i)
            gs.boneQuat[i] = sample.boneQuat[i];

        LoopbackItem item{};
        item.deliverAtMs = sample.sampleTimeMs + static_cast<uint64_t>(cfgLoopbackDelayMs_);
        item.sample = gs;
        loopbackQueue_.push_back(item);
        while (loopbackQueue_.size() > 600)
            loopbackQueue_.pop_front();
    }
    ReleaseSRWLockExclusive(&lock_);
}

void NetClient::GetRenderStates(uint64_t nowMs, std::vector<GhostRenderState>& out) {
    out.clear();
    AcquireSRWLockExclusive(&lock_);
    if (cfgLoopback_) {
        while (!loopbackQueue_.empty() && loopbackQueue_.front().deliverAtMs <= nowMs) {
            GhostSample delivered = loopbackQueue_.front().sample;
            delivered.recvTimeMs = nowMs;
            loopbackInterp_.Push(delivered);
            loopbackQueue_.pop_front();
        }
        GhostRenderState rs{};
        if (loopbackInterp_.Evaluate(nowMs, rs) && rs.visible) {
            rs.slotId = 254;
            std::memcpy(rs.nickname, "Loopback", 9);
            out.push_back(rs);
        }
    }

    if (status_.state == ConnState::Connected) {
        for (const auto& kv : peers_) {
            const PeerEntry& p = kv.second;
            GhostRenderState rs{};
            if (p.interp.Evaluate(nowMs, rs) && rs.visible) {
                rs.slotId = p.slotId;
                std::memcpy(rs.nickname, p.nickname, sizeof(rs.nickname));
                out.push_back(rs);
            }
        }
    }
    ReleaseSRWLockExclusive(&lock_);
}

NetStatus NetClient::GetStatus() {
    AcquireSRWLockShared(&lock_);
    const NetStatus copy = status_;
    ReleaseSRWLockShared(&lock_);
    return copy;
}

void NetClient::QueueRaceCommand(RaceCmdKind cmd, uint8_t arg) {
    AcquireSRWLockExclusive(&lock_);
    if (status_.state == ConnState::Connected && pendingCmds_.size() < 32) {
        pendingCmds_.push_back({ cmd, arg });
    }
    ReleaseSRWLockExclusive(&lock_);
}

void NetClient::QueueLobbyEvent(LobbyEventKind kind, const char* text) {
    AcquireSRWLockExclusive(&lock_);
    if (status_.state == ConnState::Connected && pendingEvents_.size() < 32) {
        PendingLobbyEvt ev{};
        ev.kind = kind;
        if (text) SanitizeLobbyText(text, ev.text);
        pendingEvents_.push_back(ev);
    }
    ReleaseSRWLockExclusive(&lock_);
}

RaceStateView NetClient::GetRaceState(uint64_t nowMs) {
    AcquireSRWLockShared(&lock_);
    RaceStateView copy = raceState_;
    copy.mySlotId = status_.slotId;
    if (copy.valid && nowMs > raceStateRecvMs_) {
        const uint64_t dt = nowMs - raceStateRecvMs_;
        if (copy.phase == RacePhase::Countdown) {
            copy.countdownRemainMs = (dt >= copy.countdownRemainMs)
                ? 0u : static_cast<uint32_t>(copy.countdownRemainMs - dt);
        } else if (copy.phase == RacePhase::Running && !copy.timerPaused) {
            copy.elapsedMs += static_cast<uint32_t>(dt);
        }
    }
    ReleaseSRWLockShared(&lock_);
    return copy;
}

void NetClient::GetLobbyEvents(std::vector<LobbyEventItem>& out) {
    AcquireSRWLockShared(&lock_);
    out = lobbyEvents_;
    ReleaseSRWLockShared(&lock_);
}

uint32_t NetClient::GetLobbyEventSeq() {
    AcquireSRWLockShared(&lock_);
    const uint32_t s = lobbyEventSeq_;
    ReleaseSRWLockShared(&lock_);
    return s;
}

void NetClient::ResetPeersLocked() {
    peers_.clear();
}

void NetClient::CloseSocket() {
    if (sock_ != INVALID_SOCKET) {
        closesocket(sock_);
        sock_ = INVALID_SOCKET;
    }
}

unsigned __stdcall NetClient::ThreadProc(void* param) {
    static_cast<NetClient*>(param)->Run();
    return 0;
}

void NetClient::SendOutgoing(SOCKET sock, const sockaddr_in& serverAddr, uint64_t nowMs) {
    LocalSnapshot local{};
    uint8_t slotId = kInvalidSlot;
    uint8_t tickHz = 20;
    uint16_t skinId = kDefaultSkinId;
    uint32_t nonce = 0;

    AcquireSRWLockShared(&lock_);
    local = latestLocal_;
    slotId = status_.slotId;
    tickHz = status_.tickHz ? status_.tickHz : 20;
    skinId = cfgSkinId_;
    nonce = sessionNonce_;
    ReleaseSRWLockShared(&lock_);

    AcquireSRWLockExclusive(&lock_);
    std::deque<PendingRaceCmd> cmds;
    cmds.swap(pendingCmds_);
    std::deque<PendingLobbyEvt> evts;
    evts.swap(pendingEvents_);
    ReleaseSRWLockExclusive(&lock_);

    for (const PendingRaceCmd& c : cmds) {
        RaceCommandPacket cp{};
        cp.header = MakeHeader(PacketType::RaceCommand);
        cp.slotId = slotId;
        cp.cmd = static_cast<uint8_t>(c.cmd);
        cp.arg = c.arg;
        cp.sessionNonce = nonce;
        sendto(sock, reinterpret_cast<const char*>(&cp), sizeof(cp), 0,
            reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
    }
    for (const PendingLobbyEvt& ev : evts) {
        LobbyEventPacket lp{};
        lp.header = MakeHeader(PacketType::LobbyEvent);
        lp.slotId = slotId;
        lp.kind = static_cast<uint8_t>(ev.kind);
        lp.sessionNonce = nonce;
        std::memcpy(lp.text, ev.text, sizeof(lp.text));
        sendto(sock, reinterpret_cast<const char*>(&lp), sizeof(lp), 0,
            reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
    }

    const bool stale = !local.valid || (nowMs > local.sampleTimeMs && (nowMs - local.sampleTimeMs) > 150);
    const bool hidden = stale || ((local.stateFlags & kFlagHiddenMask) != 0);

    // Heartbeat at 2 Hz when hidden/stale, or every 1.5s during active gameplay for RTT.
    const uint64_t hbIntervalMs = hidden ? 500 : 1500;
    if ((nowMs - lastHeartbeatSendMs_) >= hbIntervalMs) {
        lastHeartbeatSendMs_ = nowMs;
        HeartbeatPacket hb{};
        hb.header = MakeHeader(PacketType::Heartbeat);
        hb.slotId = slotId;
        hb.recommendedTickHz = tickHz;
        hb.isHidden = hidden ? 1 : 0;
        hb.sessionNonce = nonce;
        hb.echoTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
        sendto(sock, reinterpret_cast<const char*>(&hb), sizeof(hb), 0,
            reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
    }

    if (hidden)
        return;

    // Replay freeze keeps transmitting at normal/low rate so newly joined peers also see the frozen ghost.
    const uint64_t stateIntervalMs = ((local.stateFlags & kFlagReplay) != 0)
        ? 250
        : static_cast<uint64_t>(std::max<int>(16, 1000 / static_cast<int>(tickHz)));
    if ((nowMs - lastSendMs_) < stateIntervalMs)
        return;
    lastSendMs_ = nowMs;

    auto clampMm = [](float meters) -> int16_t {
        if (!IsFinite(meters)) return 0;
        float mm = meters * 1000.0f;
        if (mm < -32767.0f) mm = -32767.0f;
        if (mm > 32767.0f) mm = 32767.0f;
        return static_cast<int16_t>(std::lround(mm));
    };

    if (local.inVehicle && IsValidVehicleModel(local.modelId)) {
        StateVehiclePacket pkt{};
        pkt.header = MakeHeader(PacketType::StateVehicle);
        pkt.slotId = slotId;
        pkt.currArea = local.currArea;
        pkt.weaponType = IsValidWeaponType(local.weaponType) ? local.weaponType : 0;
        pkt.color1 = local.color1;
        pkt.color2 = local.color2;
        pkt.stateFlags = local.stateFlags;
        pkt.skinId = skinId;
        pkt.sessionNonce = nonce;
        pkt.seq = ++seq_;
        pkt.clientTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
        pkt.modelId = local.modelId;
        pkt.lightSirenFlags = local.lightSirenFlags;
        pkt.pos = local.pos;
        pkt.vel = local.vel;
        pkt.quat = PackQuat(local.rot);
        pkt.steerAngle = QuantizeSignedRad(local.steerAngle);
        pkt.bikeLean = QuantizeSignedRad(local.bikeLean);
        pkt.rotorAngle = QuantizeAngle2Pi(local.rotorAngle);
        for (int wi = 0; wi < 4; ++wi)
            pkt.wheelRot[wi] = QuantizeAngle2Pi(local.wheelRot[wi]);
        for (int di = 0; di < 6; ++di)
            pkt.doorAngles[di] = QuantizeDoorAngle(local.doorAngles[di]);
        pkt.reserved = local.missingMask;
        pkt.panelDamageFlags = local.panelDamageFlags;
        pkt.driverTorsoQuat = PackQuat(local.driverTorsoQuat);
        pkt.carGunLR = QuantizeGunRad(local.carGunLR);
        pkt.carGunUD = QuantizeGunRad(local.carGunUD);
        pkt.extraFlags = local.extraFlags;
        pkt.boneCount = (local.boneCount <= kMaxBones) ? local.boneCount : 0;
        pkt.pelvisOffset[0] = clampMm(local.pelvisOffset.x);
        pkt.pelvisOffset[1] = clampMm(local.pelvisOffset.y);
        pkt.pelvisOffset[2] = clampMm(local.pelvisOffset.z);
        for (uint8_t i = 0; i < pkt.boneCount; ++i)
            pkt.boneQuat[i] = PackQuat(local.boneQuat[i]);
        const size_t sendLen = ExpectedStateVehicleSize(pkt.boneCount);
        sendto(sock, reinterpret_cast<const char*>(&pkt), static_cast<int>(sendLen), 0,
            reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
    } else {
        StatePedPacket pkt{};
        pkt.header = MakeHeader(PacketType::StatePed);
        pkt.slotId = slotId;
        pkt.currArea = local.currArea;
        pkt.weaponType = IsValidWeaponType(local.weaponType) ? local.weaponType : 0;
        pkt.boneCount = (local.boneCount <= kMaxBones) ? local.boneCount : 0;
        pkt.stateFlags = local.stateFlags;
        pkt.skinId = skinId;
        pkt.sessionNonce = nonce;
        pkt.seq = ++seq_;
        pkt.clientTimeMs = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
        pkt.pos = local.pos;
        pkt.vel = local.vel;
        pkt.rootQuat = PackQuat(local.rot);
        pkt.pelvisOffset[0] = clampMm(local.pelvisOffset.x);
        pkt.pelvisOffset[1] = clampMm(local.pelvisOffset.y);
        pkt.pelvisOffset[2] = clampMm(local.pelvisOffset.z);
        for (uint8_t i = 0; i < pkt.boneCount; ++i) {
            pkt.boneQuat[i] = PackQuat(local.boneQuat[i]);
        }
        const size_t sendLen = ExpectedStatePedSize(pkt.boneCount);
        sendto(sock, reinterpret_cast<const char*>(&pkt), static_cast<int>(sendLen), 0,
            reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
    }
}

void NetClient::HandlePacket(const uint8_t* data, size_t len, uint64_t nowMs) {
    if (len < sizeof(PacketHeader) || len > kMaxDatagramBytes)
        return;
    const auto* hdr = reinterpret_cast<const PacketHeader*>(data);
    if (hdr->magic != kProtocolMagic)
        return;

    const auto type = static_cast<PacketType>(hdr->type);
    if (type == PacketType::Reject && len == sizeof(RejectPacket)) {
        const auto* r = reinterpret_cast<const RejectPacket*>(data);
        AcquireSRWLockExclusive(&lock_);
        status_.state = ConnState::Rejected;
        status_.rejectReason = static_cast<RejectReason>(r->reason);
        status_.slotId = kInvalidSlot;
        ResetPeersLocked();
        ReleaseSRWLockExclusive(&lock_);
        CloseSocket();
        return;
    }

    if (hdr->protocolVersion != kProtocolVersion)
        return;

    switch (type) {
        case PacketType::Welcome: {
            if (len < sizeof(WelcomePacket))
                return;
            const auto* w = reinterpret_cast<const WelcomePacket*>(data);
            if (w->sessionNonce != sessionNonce_)
                return;
            const size_t expected = sizeof(WelcomePacket) + static_cast<size_t>(w->peerCount) * sizeof(PeerSummary);
            if (len != expected || w->peerCount > kMaxPeersInWelcome)
                return;

            const auto* summaries = reinterpret_cast<const PeerSummary*>(data + sizeof(WelcomePacket));
            AcquireSRWLockExclusive(&lock_);
            status_.state = ConnState::Connected;
            status_.slotId = w->slotId;
            status_.maxPlayers = w->maxPlayers;
            status_.tickHz = w->recommendedTickHz ? w->recommendedTickHz : 20;
            status_.activeCount = static_cast<uint8_t>(w->peerCount + 1);
            status_.rejectReason = RejectReason::None;
            ResetPeersLocked();
            for (uint8_t i = 0; i < w->peerCount; ++i) {
                PeerEntry pe{};
                pe.slotId = summaries[i].slotId;
                pe.skinId = SanitizeSkinId(summaries[i].skinId);
                SanitizeNickname(summaries[i].nickname, pe.nickname);
                peers_[pe.slotId] = pe;
            }
            lastRecvMs_ = nowMs;
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::PeerEvent: {
            if (len != sizeof(PeerEventPacket))
                return;
            const auto* e = reinterpret_cast<const PeerEventPacket*>(data);
            AcquireSRWLockExclusive(&lock_);
            if (status_.state != ConnState::Connected) {
                ReleaseSRWLockExclusive(&lock_);
                return;
            }
            lastRecvMs_ = nowMs;
            status_.tickHz = e->recommendedTickHz ? e->recommendedTickHz : status_.tickHz;
            status_.activeCount = e->activeCount;
            if (e->slotId != status_.slotId) {
                const auto kind = static_cast<PeerEventKind>(e->kind);
                if (kind == PeerEventKind::Leave) {
                    peers_.erase(e->slotId);
                } else {
                    PeerEntry& pe = peers_[e->slotId];
                    pe.slotId = e->slotId;
                    pe.skinId = SanitizeSkinId(e->skinId);
                    SanitizeNickname(e->nickname, pe.nickname);
                }
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::Heartbeat: {
            if (len != sizeof(HeartbeatPacket))
                return;
            const auto* hb = reinterpret_cast<const HeartbeatPacket*>(data);
            AcquireSRWLockExclusive(&lock_);
            if (status_.state == ConnState::Connected && hb->sessionNonce == sessionNonce_) {
                lastRecvMs_ = nowMs;
                status_.tickHz = hb->recommendedTickHz ? hb->recommendedTickHz : status_.tickHz;
                status_.activeCount = hb->activeCount;
                const uint32_t nowLow = static_cast<uint32_t>(nowMs & 0xFFFFFFFFu);
                const uint32_t rtt = nowLow - hb->echoTimeMs;
                if (rtt < 10000u)
                    status_.rttMs = rtt;
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::StatePed: {
            const auto* p = reinterpret_cast<const StatePedPacket*>(data);
            if (!ValidateStatePed(*p, len))
                return;
            AcquireSRWLockExclusive(&lock_);
            if (status_.state == ConnState::Connected && p->slotId != status_.slotId) {
                lastRecvMs_ = nowMs;
                PeerEntry& pe = peers_[p->slotId];
                pe.slotId = p->slotId;
                pe.skinId = SanitizeSkinId(p->skinId);
                if (pe.nickname[0] == '\0')
                    std::memcpy(pe.nickname, "Racer", 6);
                GhostSample s{};
                s.recvTimeMs = nowMs;
                s.seq = p->seq;
                s.inVehicle = false;
                s.stateFlags = p->stateFlags;
                s.currArea = p->currArea;
                s.skinId = pe.skinId;
                s.weaponType = p->weaponType;
                s.pos = p->pos;
                s.vel = p->vel;
                s.rot = UnpackQuat(p->rootQuat);
                s.pelvisOffset = {
                    static_cast<float>(p->pelvisOffset[0]) * 0.001f,
                    static_cast<float>(p->pelvisOffset[1]) * 0.001f,
                    static_cast<float>(p->pelvisOffset[2]) * 0.001f
                };
                s.boneCount = p->boneCount;
                for (uint8_t i = 0; i < p->boneCount; ++i) {
                    s.boneQuat[i] = UnpackQuat(p->boneQuat[i]);
                }
                pe.interp.Push(s);
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::StateVehicle: {
            const auto* p = reinterpret_cast<const StateVehiclePacket*>(data);
            if (!ValidateStateVehicle(*p, len))
                return;
            AcquireSRWLockExclusive(&lock_);
            if (status_.state == ConnState::Connected && p->slotId != status_.slotId) {
                lastRecvMs_ = nowMs;
                PeerEntry& pe = peers_[p->slotId];
                pe.slotId = p->slotId;
                pe.skinId = SanitizeSkinId(p->skinId);
                if (pe.nickname[0] == '\0')
                    std::memcpy(pe.nickname, "Racer", 6);
                GhostSample s{};
                s.recvTimeMs = nowMs;
                s.seq = p->seq;
                s.inVehicle = true;
                s.stateFlags = p->stateFlags;
                s.currArea = p->currArea;
                s.skinId = pe.skinId;
                s.weaponType = p->weaponType;
                s.modelId = p->modelId;
                s.color1 = p->color1;
                s.color2 = p->color2;
                s.lightSirenFlags = p->lightSirenFlags;
                s.steerAngle = UnquantizeSignedRad(p->steerAngle);
                s.bikeLean = UnquantizeSignedRad(p->bikeLean);
                s.rotorAngle = UnquantizeAngle2Pi(p->rotorAngle);
                for (int wi = 0; wi < 4; ++wi)
                    s.wheelRot[wi] = UnquantizeAngle2Pi(p->wheelRot[wi]);
                for (int di = 0; di < 6; ++di)
                    s.doorAngles[di] = UnquantizeDoorAngle(p->doorAngles[di]);
                s.missingMask = p->reserved;
                s.panelDamageFlags = p->panelDamageFlags;
                s.carGunLR = UnquantizeGunRad(p->carGunLR);
                s.carGunUD = UnquantizeGunRad(p->carGunUD);
                s.extraFlags = p->extraFlags;
                s.driverTorsoQuat = UnpackQuat(p->driverTorsoQuat);
                s.pelvisOffset = {
                    static_cast<float>(p->pelvisOffset[0]) * 0.001f,
                    static_cast<float>(p->pelvisOffset[1]) * 0.001f,
                    static_cast<float>(p->pelvisOffset[2]) * 0.001f
                };
                s.boneCount = p->boneCount;
                for (uint8_t i = 0; i < p->boneCount; ++i)
                    s.boneQuat[i] = UnpackQuat(p->boneQuat[i]);
                s.pos = p->pos;
                s.vel = p->vel;
                s.rot = UnpackQuat(p->quat);
                pe.interp.Push(s);
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::RaceState: {
            const auto* p = reinterpret_cast<const RaceStatePacket*>(data);
            if (!ValidateRaceState(*p, len))
                return;
            AcquireSRWLockExclusive(&lock_);
            if (status_.state == ConnState::Connected) {
                lastRecvMs_ = nowMs;
                if (p->partCount == 1) {
                    raceState_.valid = true;
                    raceState_.phase = static_cast<RacePhase>(p->phase);
                    raceState_.hostSlotId = p->hostSlotId;
                    raceState_.resetVoteActive = (p->flags & kRaceStateFlagResetVoteActive) != 0;
                    raceState_.timerPaused = (p->flags & kRaceStateFlagTimerPaused) != 0;
                    raceState_.raceId = p->raceId;
                    raceState_.startSeq = p->startSeq;
                    raceState_.countdownRemainMs = p->countdownRemainMs;
                    raceState_.elapsedMs = p->elapsedMs;
                    raceState_.rows.resize(p->rowCount);
                    for (uint8_t i = 0; i < p->rowCount; ++i) {
                        RaceRowView rv{};
                        rv.slotId = p->rows[i].slotId;
                        rv.status = static_cast<RaceRowStatus>(p->rows[i].status);
                        rv.connected = (p->rows[i].flags & kRaceRowConnected) != 0;
                        rv.votedReset = (p->rows[i].flags & kRaceRowVotedReset) != 0;
                        rv.finishTimeMs = p->rows[i].finishTimeMs;
                        SanitizeNickname(p->rows[i].nickname, rv.nickname);
                        SanitizeMissionText(p->rows[i].currentMission, rv.currentMission);
                        raceState_.rows[i] = rv;
                    }
                    raceStateRecvMs_ = nowMs;
                } else {
                    if (p->partIndex == 0 || assemblingRaceId_ != p->raceId) {
                        assemblingRaceId_ = p->raceId;
                        assemblingPartsMask_ = 0;
                        assemblingRows_.clear();
                    }
                    const size_t base = static_cast<size_t>(p->partIndex) * kMaxRaceRowsPerPacket;
                    if (assemblingRows_.size() < base + p->rowCount)
                        assemblingRows_.resize(base + p->rowCount);
                    for (uint8_t i = 0; i < p->rowCount; ++i) {
                        RaceRowView rv{};
                        rv.slotId = p->rows[i].slotId;
                        rv.status = static_cast<RaceRowStatus>(p->rows[i].status);
                        rv.connected = (p->rows[i].flags & kRaceRowConnected) != 0;
                        rv.votedReset = (p->rows[i].flags & kRaceRowVotedReset) != 0;
                        rv.finishTimeMs = p->rows[i].finishTimeMs;
                        SanitizeNickname(p->rows[i].nickname, rv.nickname);
                        SanitizeMissionText(p->rows[i].currentMission, rv.currentMission);
                        assemblingRows_[base + i] = rv;
                    }
                    if (p->partIndex < 8) {
                        assemblingPartsMask_ |= static_cast<uint8_t>(1u << p->partIndex);
                    }
                    const uint8_t needMask = (p->partCount >= 8)
                        ? 0xFFu : static_cast<uint8_t>((1u << p->partCount) - 1u);
                    if ((assemblingPartsMask_ & needMask) == needMask) {
                        raceState_.valid = true;
                        raceState_.phase = static_cast<RacePhase>(p->phase);
                        raceState_.hostSlotId = p->hostSlotId;
                        raceState_.resetVoteActive = (p->flags & kRaceStateFlagResetVoteActive) != 0;
                        raceState_.timerPaused = (p->flags & kRaceStateFlagTimerPaused) != 0;
                        raceState_.raceId = p->raceId;
                        raceState_.startSeq = p->startSeq;
                        raceState_.countdownRemainMs = p->countdownRemainMs;
                        raceState_.elapsedMs = p->elapsedMs;
                        raceState_.rows = assemblingRows_;
                        raceStateRecvMs_ = nowMs;
                    }
                }
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        case PacketType::LobbyEvent: {
            if (len != sizeof(LobbyEventPacket))
                return;
            const auto* ev = reinterpret_cast<const LobbyEventPacket*>(data);
            AcquireSRWLockExclusive(&lock_);
            if (status_.state == ConnState::Connected) {
                lastRecvMs_ = nowMs;
                LobbyEventItem item{};
                item.seq = ++lobbyEventSeq_;
                GetLocalTime(&item.localTime);
                item.kind = static_cast<LobbyEventKind>(ev->kind);
                item.timeMs = ev->timeMs;
                if (item.kind == LobbyEventKind::RaceStart) {
                    item.hasRaceTime = true;
                    item.raceTimeMs = 0;
                } else if (item.kind == LobbyEventKind::RaceFinish) {
                    item.hasRaceTime = true;
                    item.raceTimeMs = ev->timeMs;
                } else if (item.kind != LobbyEventKind::RaceReset &&
                           item.kind != LobbyEventKind::CountdownStart &&
                           item.kind != LobbyEventKind::CountdownCancel &&
                           raceState_.valid && raceState_.phase == RacePhase::Running) {
                    item.hasRaceTime = true;
                    if (raceState_.timerPaused) {
                        item.raceTimeMs = raceState_.elapsedMs;
                    } else {
                        const uint64_t dt = (nowMs > raceStateRecvMs_) ? (nowMs - raceStateRecvMs_) : 0;
                        item.raceTimeMs = raceState_.elapsedMs + static_cast<uint32_t>(dt);
                    }
                }
                if (ev->nickname[0] != '\0')
                    SanitizeNickname(ev->nickname, item.nickname);
                SanitizeLobbyText(ev->text, item.text);
                lobbyEvents_.push_back(item);
                if (lobbyEvents_.size() > 512) {
                    lobbyEvents_.erase(lobbyEvents_.begin());
                }
            }
            ReleaseSRWLockExclusive(&lock_);
            break;
        }

        default:
            break;
    }
}

void NetClient::Run() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return;

    sockaddr_in serverAddr{};
    uint8_t recvBuf[kMaxDatagramBytes + 64] = {};

    while (WaitForSingleObject(stopEvent_, 0) != WAIT_OBJECT_0) {
        const uint64_t nowMs = GetTickCount64();

        if (disconnectRequested_.exchange(false)) {
            if (sock_ != INVALID_SOCKET) {
                AcquireSRWLockShared(&lock_);
                const bool wasConnected = (status_.state == ConnState::Connected);
                const uint8_t slotId = status_.slotId;
                const uint32_t nonce = sessionNonce_;
                ReleaseSRWLockShared(&lock_);
                if (wasConnected) {
                    GoodbyePacket bye{};
                    bye.header = MakeHeader(PacketType::Goodbye);
                    bye.slotId = slotId;
                    bye.sessionNonce = nonce;
                    sendto(sock_, reinterpret_cast<const char*>(&bye), sizeof(bye), 0,
                        reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
                }
                CloseSocket();
            }
            AcquireSRWLockExclusive(&lock_);
            status_.state = ConnState::Disconnected;
            status_.slotId = kInvalidSlot;
            status_.activeCount = 0;
            status_.rttMs = 0;
            ResetPeersLocked();
            ReleaseSRWLockExclusive(&lock_);
        }

        if (connectRequested_.exchange(false)) {
            CloseSocket();
            std::string host;
            uint16_t port = kDefaultPort;
            AcquireSRWLockShared(&lock_);
            host = cfgHost_;
            port = cfgPort_;
            ReleaseSRWLockShared(&lock_);

            if (!ResolveIpv4(host, port, serverAddr)) {
                AcquireSRWLockExclusive(&lock_);
                status_.state = ConnState::BadAddress;
                status_.slotId = kInvalidSlot;
                ResetPeersLocked();
                ReleaseSRWLockExclusive(&lock_);
            } else {
                sock_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                if (sock_ != INVALID_SOCKET) {
                    u_long nb = 1;
                    ioctlsocket(sock_, FIONBIO, &nb);
                    sessionNonce_ = MakeSessionNonce();
                    seq_ = 0;
                    lastHelloSendMs_ = 0;
                    lastRecvMs_ = nowMs;
                    lastSendMs_ = 0;
                    lastHeartbeatSendMs_ = 0;
                    AcquireSRWLockExclusive(&lock_);
                    status_.state = ConnState::Connecting;
                    status_.slotId = kInvalidSlot;
                    status_.activeCount = 0;
                    status_.rttMs = 0;
                    ResetPeersLocked();
                    ReleaseSRWLockExclusive(&lock_);
                }
            }
        }

        if (sock_ == INVALID_SOCKET) {
            WaitForSingleObject(stopEvent_, 20);
            continue;
        }

        // Receive available datagrams.
        for (int iter = 0; iter < 32; ++iter) {
            sockaddr_in from{};
            int fromLen = sizeof(from);
            const int n = recvfrom(sock_, reinterpret_cast<char*>(recvBuf),
                static_cast<int>(sizeof(recvBuf)), 0,
                reinterpret_cast<sockaddr*>(&from), &fromLen);
            if (n <= 0)
                break;
            if (from.sin_addr.s_addr == serverAddr.sin_addr.s_addr && from.sin_port == serverAddr.sin_port) {
                HandlePacket(recvBuf, static_cast<size_t>(n), GetTickCount64());
            }
        }

        if (sock_ == INVALID_SOCKET)
            continue;

        const uint64_t t = GetTickCount64();
        AcquireSRWLockShared(&lock_);
        const ConnState st = status_.state;
        const uint64_t lastRx = lastRecvMs_;
        char nick[kNicknameBufSize] = {};
        std::memcpy(nick, cfgNickname_, sizeof(nick));
        const uint16_t skinId = cfgSkinId_;
        ReleaseSRWLockShared(&lock_);

        if (st == ConnState::Connecting) {
            if ((t - lastRx) >= kDefaultTimeoutMs) {
                CloseSocket();
                AcquireSRWLockExclusive(&lock_);
                status_.state = ConnState::TimedOut;
                ResetPeersLocked();
                ReleaseSRWLockExclusive(&lock_);
            } else if ((t - lastHelloSendMs_) >= 500) {
                lastHelloSendMs_ = t;
                HelloPacket hello{};
                hello.header = MakeHeader(PacketType::Hello);
                hello.gameVersion = gameVersion_.load();
                hello.skinId = skinId;
                hello.sessionNonce = sessionNonce_;
                std::memcpy(hello.nickname, nick, sizeof(hello.nickname));
                sendto(sock_, reinterpret_cast<const char*>(&hello), sizeof(hello), 0,
                    reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr));
            }
        } else if (st == ConnState::Connected) {
            if ((t - lastRx) >= kDefaultTimeoutMs) {
                CloseSocket();
                AcquireSRWLockExclusive(&lock_);
                status_.state = ConnState::TimedOut;
                status_.slotId = kInvalidSlot;
                status_.activeCount = 0;
                ResetPeersLocked();
                ReleaseSRWLockExclusive(&lock_);
            } else {
                SendOutgoing(sock_, serverAddr, t);
            }
        }

        WaitForSingleObject(stopEvent_, 10);
    }

    CloseSocket();
    WSACleanup();
}

} // namespace vcgr
