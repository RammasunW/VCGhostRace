// VCGhostRace Windows UDP relay server (single room per port, shared wire protocol).

#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../shared/config_util.h"
#include "../shared/protocol.h"
#include "../shared/skin_catalog.h"

#pragma comment(lib, "Ws2_32.lib")

namespace {

std::atomic<bool> g_running{ true };

BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
        g_running.store(false);
        return TRUE;
    }
    return FALSE;
}

struct ServerConfig {
    std::string bindIp = "0.0.0.0";
    uint16_t port = vcgr::kDefaultPort;
    uint8_t maxPlayers = vcgr::kDefaultMaxPlayers;
    uint16_t gameVersion = vcgr::kGameVersionJP;
    uint32_t timeoutMs = vcgr::kDefaultTimeoutMs;
    uint8_t tickRateLow = 30;
    uint8_t tickRateMid = 20;
    uint8_t tickRateHigh = 15;
    int logLevel = 1; // 0=warn, 1=info, 2=debug
};

void LogMsg(int level, int cfgLevel, const char* fmt, ...) {
    if (level > cfgLevel)
        return;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    std::printf("[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
    std::fflush(stdout);
}

ServerConfig LoadServerConfig() {
    ServerConfig cfg;
    const std::wstring dir = vcgr::GetModuleDirectoryW(nullptr);
    const std::wstring iniPath = vcgr::JoinPathW(dir, L"server.ini");

    const std::wstring bindW = vcgr::ReadIniStringW(iniPath.c_str(), L"Server", L"BindIP", L"0.0.0.0");
    cfg.bindIp = vcgr::TrimAscii(vcgr::WideToUtf8(bindW));
    if (cfg.bindIp.empty()) cfg.bindIp = "0.0.0.0";

    const int port = vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"Port", cfg.port);
    cfg.port = (port >= 1 && port <= 65535) ? static_cast<uint16_t>(port) : vcgr::kDefaultPort;

    const int maxP = vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"MaxPlayers", cfg.maxPlayers);
    if (maxP < 2) cfg.maxPlayers = 2;
    else if (maxP > vcgr::kAbsMaxPlayers) cfg.maxPlayers = vcgr::kAbsMaxPlayers;
    else cfg.maxPlayers = static_cast<uint8_t>(maxP);

    const std::wstring verW = vcgr::ReadIniStringW(iniPath.c_str(), L"Server", L"GameVersion", L"JP");
    if (_wcsicmp(verW.c_str(), L"INTL") == 0) cfg.gameVersion = vcgr::kGameVersionINTL;
    else cfg.gameVersion = vcgr::kGameVersionJP;

    const int timeout = vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"TimeoutMs", static_cast<int>(cfg.timeoutMs));
    cfg.timeoutMs = (timeout >= 2000 && timeout <= 60000) ? static_cast<uint32_t>(timeout) : vcgr::kDefaultTimeoutMs;

    auto clampHz = [](int v, uint8_t fb) -> uint8_t {
        if (v < 5 || v > 60) return fb;
        return static_cast<uint8_t>(v);
    };
    cfg.tickRateLow = clampHz(vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"TickRateLow", 30), 30);
    cfg.tickRateMid = clampHz(vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"TickRateMid", 20), 20);
    cfg.tickRateHigh = clampHz(vcgr::ReadIniIntW(iniPath.c_str(), L"Server", L"TickRateHigh", 15), 15);

    const std::wstring lvlW = vcgr::ReadIniStringW(iniPath.c_str(), L"Server", L"LogLevel", L"info");
    if (_wcsicmp(lvlW.c_str(), L"debug") == 0) cfg.logLevel = 2;
    else if (_wcsicmp(lvlW.c_str(), L"warn") == 0) cfg.logLevel = 0;
    else cfg.logLevel = 1;

    return cfg;
}

bool SameEndpoint(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

std::string FormatEndpoint(const sockaddr_in& addr) {
    char ip[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip));
    char out[64] = {};
    std::snprintf(out, sizeof(out), "%s:%u", ip, ntohs(addr.sin_port));
    return out;
}

struct PeerSlot {
    bool active = false;
    uint8_t slotId = 0;
    uint16_t skinId = vcgr::kDefaultSkinId;
    uint32_t sessionNonce = 0;
    uint32_t lastSeq = 0;
    bool hasSeq = false;
    ULONGLONG lastSeenMs = 0;
    sockaddr_in endpoint{};
    char nickname[vcgr::kNicknameBufSize] = {};
};

uint8_t ComputeTickRate(const ServerConfig& cfg, uint8_t activeCount) {
    if (activeCount <= 8) return cfg.tickRateLow;
    if (activeCount <= 15) return cfg.tickRateMid;
    return cfg.tickRateHigh;
}

uint8_t CountActive(const std::vector<PeerSlot>& slots) {
    uint8_t count = 0;
    for (const PeerSlot& s : slots) {
        if (s.active) ++count;
    }
    return count;
}

void SendTo(SOCKET sock, const sockaddr_in& addr, const void* data, size_t len) {
    sendto(sock, static_cast<const char*>(data), static_cast<int>(len), 0,
        reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
}

void SendReject(SOCKET sock, const sockaddr_in& addr, const ServerConfig& cfg, vcgr::RejectReason reason) {
    vcgr::RejectPacket pkt{};
    pkt.header = vcgr::MakeHeader(vcgr::PacketType::Reject);
    pkt.reason = static_cast<uint8_t>(reason);
    pkt.expectedGameVersion = cfg.gameVersion;
    pkt.expectedProtocolVersion = vcgr::kProtocolVersion;
    SendTo(sock, addr, &pkt, sizeof(pkt));
}

void BroadcastPeerEvent(SOCKET sock, const std::vector<PeerSlot>& slots,
    const ServerConfig& cfg, vcgr::PeerEventKind kind, const PeerSlot& subject,
    bool skipSubject) {
    const uint8_t active = CountActive(slots);
    vcgr::PeerEventPacket evt{};
    evt.header = vcgr::MakeHeader(vcgr::PacketType::PeerEvent);
    evt.kind = static_cast<uint8_t>(kind);
    evt.slotId = subject.slotId;
    evt.recommendedTickHz = ComputeTickRate(cfg, active);
    evt.activeCount = active;
    evt.skinId = subject.skinId;
    std::memcpy(evt.nickname, subject.nickname, sizeof(evt.nickname));

    for (const PeerSlot& other : slots) {
        if (!other.active) continue;
        if (skipSubject && other.slotId == subject.slotId) continue;
        SendTo(sock, other.endpoint, &evt, sizeof(evt));
    }
}

void SendWelcome(SOCKET sock, const std::vector<PeerSlot>& slots,
    const ServerConfig& cfg, const PeerSlot& joined) {
    const uint8_t active = CountActive(slots);
    const uint8_t tickHz = ComputeTickRate(cfg, active);
    uint8_t buf[vcgr::kMaxDatagramBytes] = {};
    auto* pkt = reinterpret_cast<vcgr::WelcomePacket*>(buf);
    pkt->header = vcgr::MakeHeader(vcgr::PacketType::Welcome);
    pkt->slotId = joined.slotId;
    pkt->maxPlayers = cfg.maxPlayers;
    pkt->recommendedTickHz = tickHz;
    pkt->sessionNonce = joined.sessionNonce;

    auto* summaries = reinterpret_cast<vcgr::PeerSummary*>(buf + sizeof(vcgr::WelcomePacket));
    uint8_t peerCount = 0;
    std::vector<const PeerSlot*> overflow;
    for (const PeerSlot& other : slots) {
        if (!other.active || other.slotId == joined.slotId) continue;
        if (peerCount >= vcgr::kMaxPeersInWelcome) {
            overflow.push_back(&other);
            continue;
        }
        summaries[peerCount].slotId = other.slotId;
        summaries[peerCount].reserved = 0;
        summaries[peerCount].skinId = other.skinId;
        std::memcpy(summaries[peerCount].nickname, other.nickname, sizeof(other.nickname));
        ++peerCount;
    }
    pkt->peerCount = peerCount;
    const size_t totalSize = sizeof(vcgr::WelcomePacket) + peerCount * sizeof(vcgr::PeerSummary);
    SendTo(sock, joined.endpoint, buf, totalSize);

    // Rooms larger than kMaxPeersInWelcome (18) receive remaining peers via immediate Meta events
    // carrying the true activeCount so client peer lists and counts are exact from frame 1.
    for (const PeerSlot* other : overflow) {
        vcgr::PeerEventPacket evt{};
        evt.header = vcgr::MakeHeader(vcgr::PacketType::PeerEvent);
        evt.kind = static_cast<uint8_t>(vcgr::PeerEventKind::Meta);
        evt.slotId = other->slotId;
        evt.recommendedTickHz = tickHz;
        evt.activeCount = active;
        evt.skinId = other->skinId;
        std::memcpy(evt.nickname, other->nickname, sizeof(evt.nickname));
        SendTo(sock, joined.endpoint, &evt, sizeof(evt));
    }
}

void RelayPacket(SOCKET sock, const std::vector<PeerSlot>& slots, uint8_t senderSlot,
    const void* data, size_t len) {
    for (const PeerSlot& other : slots) {
        if (!other.active || other.slotId == senderSlot) continue;
        SendTo(sock, other.endpoint, data, len);
    }
}

bool ValidateSenderSlot(const std::vector<PeerSlot>& slots, uint8_t slotId,
    uint32_t sessionNonce, const sockaddr_in& from) {
    if (slotId >= slots.size())
        return false;
    const PeerSlot& s = slots[slotId];
    return s.active && s.sessionNonce == sessionNonce && SameEndpoint(s.endpoint, from);
}

} // namespace

int main() {
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    const ServerConfig cfg = LoadServerConfig();
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        LogMsg(0, cfg.logLevel, "ERROR: WSAStartup failed.");
        return 1;
    }

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        LogMsg(0, cfg.logLevel, "ERROR: socket() failed (%d).", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    // Increase UDP buffers for smooth bursts up to 20+ racers.
    const int bufBytes = 256 * 1024;
    setsockopt(sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&bufBytes), sizeof(bufBytes));
    setsockopt(sock, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&bufBytes), sizeof(bufBytes));

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_port = htons(cfg.port);
    if (inet_pton(AF_INET, cfg.bindIp.c_str(), &bindAddr.sin_addr) != 1) {
        LogMsg(0, cfg.logLevel, "ERROR: invalid BindIP '%s'.", cfg.bindIp.c_str());
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    if (bind(sock, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        LogMsg(0, cfg.logLevel, "ERROR: bind(%s:%u) failed (%d).",
            cfg.bindIp.c_str(), cfg.port, WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    u_long nonBlocking = 1;
    ioctlsocket(sock, FIONBIO, &nonBlocking);

    std::vector<PeerSlot> slots(cfg.maxPlayers);
    for (uint8_t i = 0; i < cfg.maxPlayers; ++i)
        slots[i].slotId = i;

    LogMsg(1, cfg.logLevel,
        "VCGhostRaceServer listening on %s:%u | version=%s | maxPlayers=%u | tick=%u/%u/%u Hz | timeout=%u ms",
        cfg.bindIp.c_str(), cfg.port,
        (cfg.gameVersion == vcgr::kGameVersionINTL) ? "INTL" : "JP",
        cfg.maxPlayers, cfg.tickRateLow, cfg.tickRateMid, cfg.tickRateHigh, cfg.timeoutMs);

    ULONGLONG lastMetaRefreshMs = GetTickCount64();
    uint8_t lastAdvertisedTickHz = cfg.tickRateLow;

    uint8_t recvBuf[vcgr::kMaxDatagramBytes + 64] = {};
    while (g_running.load()) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(sock, &readSet);
        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 50000; // 50 ms idle wake for timeouts/meta refreshes
        const int sel = select(0, &readSet, nullptr, nullptr, &tv);

        const ULONGLONG nowMs = GetTickCount64();
        if (sel > 0 && FD_ISSET(sock, &readSet)) {
            for (int iter = 0; iter < 64; ++iter) {
                sockaddr_in from{};
                int fromLen = sizeof(from);
                const int n = recvfrom(sock, reinterpret_cast<char*>(recvBuf),
                    static_cast<int>(sizeof(recvBuf)), 0,
                    reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (n <= 0) {
                    const int err = WSAGetLastError();
                    if (err == WSAEWOULDBLOCK || err == WSAECONNRESET)
                        break;
                    break;
                }

                const size_t len = static_cast<size_t>(n);
                if (len < sizeof(vcgr::PacketHeader) || len > vcgr::kMaxDatagramBytes)
                    continue;
                const auto* hdr = reinterpret_cast<const vcgr::PacketHeader*>(recvBuf);
                if (hdr->magic != vcgr::kProtocolMagic)
                    continue;
                if (hdr->protocolVersion != vcgr::kProtocolVersion) {
                    SendReject(sock, from, cfg, vcgr::RejectReason::VersionMismatch);
                    continue;
                }

                const auto type = static_cast<vcgr::PacketType>(hdr->type);
                switch (type) {
                    case vcgr::PacketType::Hello: {
                        if (len != sizeof(vcgr::HelloPacket)) {
                            SendReject(sock, from, cfg, vcgr::RejectReason::BadPacket);
                            break;
                        }
                        const auto* hello = reinterpret_cast<const vcgr::HelloPacket*>(recvBuf);
                        if (hello->gameVersion != cfg.gameVersion) {
                            LogMsg(1, cfg.logLevel, "Rejected %s: gameVersion=%u expected=%u",
                                FormatEndpoint(from).c_str(), hello->gameVersion, cfg.gameVersion);
                            SendReject(sock, from, cfg, vcgr::RejectReason::GameVersionMismatch);
                            break;
                        }

                        // Check if this is an existing session retry or instant reconnect from same endpoint.
                        PeerSlot* chosen = nullptr;
                        bool isNewJoin = true;
                        for (PeerSlot& s : slots) {
                            if (s.active && (s.sessionNonce == hello->sessionNonce || SameEndpoint(s.endpoint, from))) {
                                chosen = &s;
                                isNewJoin = (s.sessionNonce != hello->sessionNonce);
                                break;
                            }
                        }
                        if (!chosen) {
                            for (PeerSlot& s : slots) {
                                if (!s.active) {
                                    chosen = &s;
                                    break;
                                }
                            }
                        }
                        if (!chosen) {
                            LogMsg(1, cfg.logLevel, "Rejected %s: room full (%u/%u)",
                                FormatEndpoint(from).c_str(), cfg.maxPlayers, cfg.maxPlayers);
                            SendReject(sock, from, cfg, vcgr::RejectReason::RoomFull);
                            break;
                        }

                        chosen->active = true;
                        chosen->sessionNonce = hello->sessionNonce;
                        chosen->endpoint = from;
                        chosen->lastSeenMs = nowMs;
                        chosen->skinId = vcgr::SanitizeSkinId(hello->skinId);
                        if (isNewJoin) {
                            chosen->hasSeq = false;
                            chosen->lastSeq = 0;
                        }
                        char cleanName[vcgr::kNicknameBufSize] = {};
                        vcgr::SanitizeNickname(hello->nickname, cleanName);
                        std::memcpy(chosen->nickname, cleanName, sizeof(cleanName));

                        SendWelcome(sock, slots, cfg, *chosen);
                        BroadcastPeerEvent(sock, slots, cfg,
                            isNewJoin ? vcgr::PeerEventKind::Join : vcgr::PeerEventKind::Meta,
                            *chosen, true);

                        const uint8_t active = CountActive(slots);
                        const uint8_t hz = ComputeTickRate(cfg, active);
                        if (isNewJoin) {
                            LogMsg(1, cfg.logLevel, "JOIN slot=%u name='%s' skin=%u addr=%s (%u/%u, %u Hz)",
                                chosen->slotId, chosen->nickname, chosen->skinId,
                                FormatEndpoint(from).c_str(), active, cfg.maxPlayers, hz);
                        }
                        break;
                    }

                    case vcgr::PacketType::Goodbye: {
                        if (len != sizeof(vcgr::GoodbyePacket))
                            break;
                        const auto* bye = reinterpret_cast<const vcgr::GoodbyePacket*>(recvBuf);
                        if (!ValidateSenderSlot(slots, bye->slotId, bye->sessionNonce, from))
                            break;
                        PeerSlot leaving = slots[bye->slotId];
                        slots[bye->slotId].active = false;
                        BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Leave, leaving, true);
                        const uint8_t active = CountActive(slots);
                        LogMsg(1, cfg.logLevel, "LEAVE slot=%u name='%s' (%u/%u, %u Hz)",
                            leaving.slotId, leaving.nickname, active, cfg.maxPlayers,
                            ComputeTickRate(cfg, active));
                        break;
                    }

                    case vcgr::PacketType::Heartbeat: {
                        if (len != sizeof(vcgr::HeartbeatPacket))
                            break;
                        const auto* hb = reinterpret_cast<const vcgr::HeartbeatPacket*>(recvBuf);
                        if (!ValidateSenderSlot(slots, hb->slotId, hb->sessionNonce, from))
                            break;
                        PeerSlot& s = slots[hb->slotId];
                        s.lastSeenMs = nowMs;

                        const uint8_t active = CountActive(slots);
                        vcgr::HeartbeatPacket reply{};
                        reply.header = vcgr::MakeHeader(vcgr::PacketType::Heartbeat);
                        reply.slotId = s.slotId;
                        reply.recommendedTickHz = ComputeTickRate(cfg, active);
                        reply.activeCount = active;
                        reply.isHidden = hb->isHidden;
                        reply.sessionNonce = s.sessionNonce;
                        reply.echoTimeMs = hb->echoTimeMs;
                        SendTo(sock, s.endpoint, &reply, sizeof(reply));
                        break;
                    }

                    case vcgr::PacketType::StatePed: {
                        const auto* pkt = reinterpret_cast<const vcgr::StatePedPacket*>(recvBuf);
                        if (!vcgr::ValidateStatePed(*pkt, len))
                            break;
                        if (!ValidateSenderSlot(slots, pkt->slotId, pkt->sessionNonce, from))
                            break;
                        PeerSlot& s = slots[pkt->slotId];
                        s.lastSeenMs = nowMs;
                        if (s.hasSeq && static_cast<int32_t>(pkt->seq - s.lastSeq) <= 0)
                            break;
                        s.hasSeq = true;
                        s.lastSeq = pkt->seq;
                        if (vcgr::FindSkinById(pkt->skinId) && s.skinId != pkt->skinId) {
                            s.skinId = pkt->skinId;
                            BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Meta, s, true);
                        }
                        // Zero out sessionNonce before relaying so other peers never see it.
                        vcgr::StatePedPacket relayed = *pkt;
                        relayed.sessionNonce = 0;
                        relayed.skinId = s.skinId;
                        RelayPacket(sock, slots, s.slotId, &relayed, len);
                        break;
                    }

                    case vcgr::PacketType::StateVehicle: {
                        const auto* pkt = reinterpret_cast<const vcgr::StateVehiclePacket*>(recvBuf);
                        if (!vcgr::ValidateStateVehicle(*pkt, len))
                            break;
                        if (!ValidateSenderSlot(slots, pkt->slotId, pkt->sessionNonce, from))
                            break;
                        PeerSlot& s = slots[pkt->slotId];
                        s.lastSeenMs = nowMs;
                        if (s.hasSeq && static_cast<int32_t>(pkt->seq - s.lastSeq) <= 0)
                            break;
                        s.hasSeq = true;
                        s.lastSeq = pkt->seq;
                        if (vcgr::FindSkinById(pkt->skinId) && s.skinId != pkt->skinId) {
                            s.skinId = pkt->skinId;
                            BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Meta, s, true);
                        }
                        vcgr::StateVehiclePacket relayed = *pkt;
                        relayed.sessionNonce = 0;
                        relayed.skinId = s.skinId;
                        RelayPacket(sock, slots, s.slotId, &relayed, len);
                        break;
                    }

                    default:
                        break;
                }
            }
        }

        // Expire silent peers.
        for (PeerSlot& s : slots) {
            if (s.active && (nowMs - s.lastSeenMs) >= cfg.timeoutMs) {
                PeerSlot expired = s;
                s.active = false;
                BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Leave, expired, true);
                const uint8_t active = CountActive(slots);
                LogMsg(1, cfg.logLevel, "TIMEOUT slot=%u name='%s' (%u/%u, %u Hz)",
                    expired.slotId, expired.nickname, active, cfg.maxPlayers,
                    ComputeTickRate(cfg, active));
            }
        }

        // Broadcast updated metadata / recommendedTickHz periodically (resilient against UDP loss).
        const uint8_t active = CountActive(slots);
        const uint8_t hz = ComputeTickRate(cfg, active);
        if (hz != lastAdvertisedTickHz || (nowMs - lastMetaRefreshMs) >= 2500) {
            lastAdvertisedTickHz = hz;
            lastMetaRefreshMs = nowMs;
            for (const PeerSlot& s : slots) {
                if (s.active)
                    BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Meta, s, false);
            }
        }
    }

    // Notify remaining peers cleanly on shutdown.
    for (PeerSlot& s : slots) {
        if (s.active) {
            s.active = false;
            BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Leave, s, true);
        }
    }

    LogMsg(1, cfg.logLevel, "Server stopped.");
    closesocket(sock);
    WSACleanup();
    return 0;
}
