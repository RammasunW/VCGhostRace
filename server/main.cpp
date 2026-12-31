// VCGhostRace Windows UDP relay server (single room per port, protocol v4).
// Includes authoritative race state machine, ready/countdown controller, scoreboard
// persistence across disconnects/DQ, unanimous reset voting, and lobby event relay.

#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#include <algorithm>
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

bool SameNickCI(const char* a, const char* b) {
    return _stricmp(a, b) == 0;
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

struct ScoreboardEntry {
    char nickname[vcgr::kNicknameBufSize] = {};
    char currentMission[vcgr::kMissionBufSize] = {};
    uint8_t slotId = vcgr::kInvalidSlot;
    vcgr::RaceRowStatus status = vcgr::RaceRowStatus::NotReady;
    bool connected = false;
    bool votedReset = false;
    uint32_t finishTimeMs = 0;
};

struct RaceManager {
    vcgr::RacePhase phase = vcgr::RacePhase::Idle;
    uint8_t hostSlotId = vcgr::kInvalidSlot;
    uint32_t raceId = 1;
    uint32_t startSeq = 0;
    ULONGLONG countdownStartMs = 0;
    ULONGLONG raceStartMs = 0;
    bool timerPaused = false;
    uint32_t pausedElapsedMs = 0;
    std::vector<ScoreboardEntry> entries;
    ULONGLONG lastBroadcastMs = 0;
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

void BroadcastLobbyEvent(SOCKET sock, const std::vector<PeerSlot>& slots,
    vcgr::LobbyEventKind kind, uint8_t slotId, const char* nickname,
    uint32_t timeMs = 0, const char* text = nullptr) {
    vcgr::LobbyEventPacket evt{};
    evt.header = vcgr::MakeHeader(vcgr::PacketType::LobbyEvent);
    evt.slotId = slotId;
    evt.kind = static_cast<uint8_t>(kind);
    evt.sessionNonce = 0;
    evt.timeMs = timeMs;
    if (nickname)
        std::memcpy(evt.nickname, nickname, vcgr::kNicknameBufSize);
    if (text)
        vcgr::SanitizeLobbyText(text, evt.text);
    for (const PeerSlot& p : slots) {
        if (p.active)
            SendTo(sock, p.endpoint, &evt, sizeof(evt));
    }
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

void EnsureValidHost(RaceManager& race, const std::vector<PeerSlot>& slots) {
    if (race.hostSlotId < slots.size() && slots[race.hostSlotId].active)
        return;
    race.hostSlotId = vcgr::kInvalidSlot;
    for (const PeerSlot& s : slots) {
        if (s.active) {
            race.hostSlotId = s.slotId;
            break;
        }
    }
}

ScoreboardEntry* FindEntryByNick(RaceManager& race, const char* nick) {
    for (ScoreboardEntry& e : race.entries) {
        if (SameNickCI(e.nickname, nick))
            return &e;
    }
    return nullptr;
}

ScoreboardEntry* FindEntryBySlot(RaceManager& race, uint8_t slotId) {
    for (ScoreboardEntry& e : race.entries) {
        if (e.connected && e.slotId == slotId)
            return &e;
    }
    return nullptr;
}

bool AreAllConnectedReady(const RaceManager& race) {
    size_t connected = 0;
    for (const ScoreboardEntry& e : race.entries) {
        if (!e.connected) continue;
        ++connected;
        if (e.status != vcgr::RaceRowStatus::Ready)
            return false;
    }
    return connected >= 1;
}

void CountResetVotes(const RaceManager& race, uint32_t& outYes, uint32_t& outTotal) {
    outYes = 0;
    outTotal = 0;
    for (const ScoreboardEntry& e : race.entries) {
        if (!e.connected) continue;
        ++outTotal;
        if (e.votedReset) ++outYes;
    }
}

void UpdateTimerPauseState(RaceManager& race) {
    if (race.phase != vcgr::RacePhase::Running) {
        race.timerPaused = false;
        race.pausedElapsedMs = 0;
        return;
    }
    size_t connected = 0;
    size_t finished = 0;
    uint32_t maxFinish = 0;
    for (const ScoreboardEntry& e : race.entries) {
        if (!e.connected) continue;
        ++connected;
        if (e.status == vcgr::RaceRowStatus::Finished) {
            ++finished;
            if (e.finishTimeMs > maxFinish)
                maxFinish = e.finishTimeMs;
        }
    }
    if (connected > 0 && finished == connected) {
        race.timerPaused = true;
        race.pausedElapsedMs = maxFinish;
    } else {
        race.timerPaused = false;
    }
}

void SendRaceStateTo(SOCKET sock, const sockaddr_in& to, const RaceManager& race, ULONGLONG nowMs) {
    const uint32_t totalRows = static_cast<uint32_t>(race.entries.size());
    const uint8_t partCount = (totalRows == 0)
        ? 1u
        : static_cast<uint8_t>((totalRows + vcgr::kMaxRaceRowsPerPacket - 1) / vcgr::kMaxRaceRowsPerPacket);

    uint32_t cdRemain = 0;
    if (race.phase == vcgr::RacePhase::Countdown) {
        const ULONGLONG elapsed = (nowMs >= race.countdownStartMs) ? (nowMs - race.countdownStartMs) : 0;
        cdRemain = (elapsed >= vcgr::kCountdownDurationMs)
            ? 0u
            : static_cast<uint32_t>(vcgr::kCountdownDurationMs - elapsed);
    }
    uint32_t elapsedMs = 0;
    if (race.phase == vcgr::RacePhase::Running) {
        if (race.timerPaused) {
            elapsedMs = race.pausedElapsedMs;
        } else if (nowMs >= race.raceStartMs) {
            elapsedMs = static_cast<uint32_t>(nowMs - race.raceStartMs);
        }
    }

    uint32_t yesVotes = 0, totalVotes = 0;
    CountResetVotes(race, yesVotes, totalVotes);

    for (uint8_t p = 0; p < partCount; ++p) {
        vcgr::RaceStatePacket pkt{};
        pkt.header = vcgr::MakeHeader(vcgr::PacketType::RaceState);
        pkt.phase = static_cast<uint8_t>(race.phase);
        pkt.hostSlotId = race.hostSlotId;
        pkt.flags = ((yesVotes > 0) ? vcgr::kRaceStateFlagResetVoteActive : 0u) |
                    (race.timerPaused ? vcgr::kRaceStateFlagTimerPaused : 0u);
        pkt.partIndex = p;
        pkt.partCount = partCount;
        pkt.raceId = race.raceId;
        pkt.countdownRemainMs = cdRemain;
        pkt.elapsedMs = elapsedMs;
        pkt.startSeq = race.startSeq;

        const size_t start = static_cast<size_t>(p) * vcgr::kMaxRaceRowsPerPacket;
        const size_t count = (start < race.entries.size())
            ? std::min<size_t>(vcgr::kMaxRaceRowsPerPacket, race.entries.size() - start)
            : 0u;
        pkt.rowCount = static_cast<uint8_t>(count);
        for (size_t i = 0; i < count; ++i) {
            const ScoreboardEntry& e = race.entries[start + i];
            vcgr::RaceRowWire& w = pkt.rows[i];
            w.slotId = e.connected ? e.slotId : vcgr::kInvalidSlot;
            w.status = static_cast<uint8_t>(e.status);
            w.flags = (e.connected ? vcgr::kRaceRowConnected : 0u) |
                      (e.votedReset ? vcgr::kRaceRowVotedReset : 0u);
            w.finishTimeMs = e.finishTimeMs;
            std::memcpy(w.nickname, e.nickname, sizeof(w.nickname));
            std::memcpy(w.currentMission, e.currentMission, sizeof(w.currentMission));
        }
        SendTo(sock, to, &pkt, vcgr::ExpectedRaceStateSize(pkt.rowCount));
    }
}

void BroadcastRaceState(SOCKET sock, const std::vector<PeerSlot>& slots,
    RaceManager& race, ULONGLONG nowMs) {
    race.lastBroadcastMs = nowMs;
    for (const PeerSlot& p : slots) {
        if (p.active)
            SendRaceStateTo(sock, p.endpoint, race, nowMs);
    }
}

void ResetRaceToLobby(SOCKET sock, const std::vector<PeerSlot>& slots,
    RaceManager& race, ULONGLONG nowMs) {
    race.phase = vcgr::RacePhase::Idle;
    ++race.raceId;
    race.countdownStartMs = 0;
    race.raceStartMs = 0;
    race.timerPaused = false;
    race.pausedElapsedMs = 0;
    race.entries.clear();
    for (const PeerSlot& s : slots) {
        if (!s.active) continue;
        ScoreboardEntry e{};
        std::memcpy(e.nickname, s.nickname, sizeof(e.nickname));
        e.slotId = s.slotId;
        e.status = vcgr::RaceRowStatus::NotReady;
        e.connected = true;
        race.entries.push_back(e);
    }
    BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::RaceReset, vcgr::kInvalidSlot, "");
    BroadcastRaceState(sock, slots, race, nowMs);
}

void OnPlayerJoinedRace(SOCKET sock, const std::vector<PeerSlot>& slots,
    RaceManager& race, const PeerSlot& joined, ULONGLONG nowMs) {
    EnsureValidHost(race, slots);
    if (race.phase == vcgr::RacePhase::Countdown) {
        race.phase = vcgr::RacePhase::Idle;
        race.countdownStartMs = 0;
        BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::CountdownCancel, joined.slotId, joined.nickname);
    }

    ScoreboardEntry* existing = FindEntryByNick(race, joined.nickname);
    if (existing) {
        existing->slotId = joined.slotId;
        existing->connected = true;
        existing->votedReset = false;
        std::memcpy(existing->nickname, joined.nickname, sizeof(existing->nickname));
        if (race.phase == vcgr::RacePhase::Running) {
            if (existing->status == vcgr::RaceRowStatus::DQ) {
                existing->status = vcgr::RaceRowStatus::InProgress;
                existing->finishTimeMs = 0;
            }
            // If Finished, preserve their finishTimeMs!
        } else {
            existing->status = vcgr::RaceRowStatus::NotReady;
            existing->finishTimeMs = 0;
        }
    } else {
        ScoreboardEntry e{};
        std::memcpy(e.nickname, joined.nickname, sizeof(e.nickname));
        e.slotId = joined.slotId;
        e.connected = true;
        e.status = (race.phase == vcgr::RacePhase::Running)
            ? vcgr::RaceRowStatus::InProgress
            : vcgr::RaceRowStatus::NotReady;
        race.entries.push_back(e);
    }

    UpdateTimerPauseState(race);
    BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::PlayerJoin, joined.slotId, joined.nickname);
    BroadcastRaceState(sock, slots, race, nowMs);
}

void OnPlayerLeftRace(SOCKET sock, const std::vector<PeerSlot>& slots,
    RaceManager& race, const PeerSlot& leaving, ULONGLONG nowMs) {
    EnsureValidHost(race, slots);
    if (race.phase == vcgr::RacePhase::Running) {
        ScoreboardEntry* e = FindEntryBySlot(race, leaving.slotId);
        if (!e) e = FindEntryByNick(race, leaving.nickname);
        if (e) {
            e->connected = false;
            e->slotId = vcgr::kInvalidSlot;
            e->votedReset = false;
            if (e->status == vcgr::RaceRowStatus::InProgress) {
                e->status = vcgr::RaceRowStatus::DQ;
                BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::RaceDQ, leaving.slotId, e->nickname);
            }
            // If e->status == Finished, keep their recorded time!
        }
    } else {
        race.entries.erase(
            std::remove_if(race.entries.begin(), race.entries.end(),
                [&](const ScoreboardEntry& e) {
                    return (e.connected && e.slotId == leaving.slotId) || SameNickCI(e.nickname, leaving.nickname);
                }),
            race.entries.end());
        if (race.phase == vcgr::RacePhase::Countdown) {
            race.phase = vcgr::RacePhase::Idle;
            race.countdownStartMs = 0;
            BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::CountdownCancel, leaving.slotId, leaving.nickname);
        }
    }

    UpdateTimerPauseState(race);
    BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::PlayerLeave, leaving.slotId, leaving.nickname);
    BroadcastRaceState(sock, slots, race, nowMs);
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

    RaceManager race{};

    LogMsg(1, cfg.logLevel,
        "VCGhostRaceServer (proto v%u) listening on %s:%u | version=%s | maxPlayers=%u | tick=%u/%u/%u Hz | timeout=%u ms",
        vcgr::kProtocolVersion, cfg.bindIp.c_str(), cfg.port,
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
        tv.tv_usec = 50000;
        const int sel = select(0, &readSet, nullptr, nullptr, &tv);

        const ULONGLONG nowMs = GetTickCount64();
        if (sel > 0 && FD_ISSET(sock, &readSet)) {
            for (int iter = 0; iter < 64; ++iter) {
                sockaddr_in from{};
                int fromLen = sizeof(from);
                const int n = recvfrom(sock, reinterpret_cast<char*>(recvBuf),
                    static_cast<int>(sizeof(recvBuf)), 0,
                    reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (n <= 0)
                    break;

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

                        if (isNewJoin) {
                            OnPlayerJoinedRace(sock, slots, race, *chosen, nowMs);
                            const uint8_t active = CountActive(slots);
                            LogMsg(1, cfg.logLevel, "JOIN slot=%u name='%s' skin=%u addr=%s (%u/%u, %u Hz)",
                                chosen->slotId, chosen->nickname, chosen->skinId,
                                FormatEndpoint(from).c_str(), active, cfg.maxPlayers,
                                ComputeTickRate(cfg, active));
                        } else {
                            SendRaceStateTo(sock, chosen->endpoint, race, nowMs);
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
                        OnPlayerLeftRace(sock, slots, race, leaving, nowMs);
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

                    case vcgr::PacketType::RaceCommand: {
                        if (len != sizeof(vcgr::RaceCommandPacket))
                            break;
                        const auto* cmd = reinterpret_cast<const vcgr::RaceCommandPacket*>(recvBuf);
                        if (!ValidateSenderSlot(slots, cmd->slotId, cmd->sessionNonce, from))
                            break;
                        PeerSlot& s = slots[cmd->slotId];
                        s.lastSeenMs = nowMs;
                        EnsureValidHost(race, slots);
                        ScoreboardEntry* e = FindEntryBySlot(race, s.slotId);
                        if (!e) break;

                        const auto kind = static_cast<vcgr::RaceCmdKind>(cmd->cmd);
                        if (kind == vcgr::RaceCmdKind::SetReady) {
                            if (race.phase == vcgr::RacePhase::Running)
                                break;
                            const bool wantReady = (cmd->arg != 0);
                            e->status = wantReady ? vcgr::RaceRowStatus::Ready : vcgr::RaceRowStatus::NotReady;
                            if (!wantReady && race.phase == vcgr::RacePhase::Countdown) {
                                race.phase = vcgr::RacePhase::Idle;
                                race.countdownStartMs = 0;
                                BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::CountdownCancel, s.slotId, e->nickname);
                            } else if (wantReady && race.phase == vcgr::RacePhase::Idle && AreAllConnectedReady(race)) {
                                race.phase = vcgr::RacePhase::Countdown;
                                race.countdownStartMs = nowMs;
                                BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::CountdownStart, s.slotId, e->nickname);
                                LogMsg(1, cfg.logLevel, "COUNTDOWN started (10s).");
                            }
                            BroadcastRaceState(sock, slots, race, nowMs);
                        } else if (kind == vcgr::RaceCmdKind::ToggleFinish) {
                            if (race.phase != vcgr::RacePhase::Running)
                                break;
                            const uint32_t elapsedMs = (nowMs >= race.raceStartMs)
                                ? static_cast<uint32_t>(nowMs - race.raceStartMs) : 0u;
                            if (e->status == vcgr::RaceRowStatus::InProgress) {
                                e->status = vcgr::RaceRowStatus::Finished;
                                e->finishTimeMs = elapsedMs;
                                BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::RaceFinish,
                                    s.slotId, e->nickname, elapsedMs);
                                char tbuf[24] = {};
                                vcgr::FormatRaceTimeMs(elapsedMs, tbuf);
                                LogMsg(1, cfg.logLevel, "FINISH '%s' -> %s", e->nickname, tbuf);
                            } else if (e->status == vcgr::RaceRowStatus::Finished) {
                                e->status = vcgr::RaceRowStatus::InProgress;
                                e->finishTimeMs = 0;
                                BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::RaceUndoFinish,
                                    s.slotId, e->nickname);
                                LogMsg(1, cfg.logLevel, "UNDO FINISH '%s'", e->nickname);
                            }
                            UpdateTimerPauseState(race);
                            BroadcastRaceState(sock, slots, race, nowMs);
                        } else if (kind == vcgr::RaceCmdKind::RequestReset) {
                            if (s.slotId == race.hostSlotId) {
                                LogMsg(1, cfg.logLevel, "RESET by host '%s'", s.nickname);
                                ResetRaceToLobby(sock, slots, race, nowMs);
                            } else {
                                e->votedReset = (cmd->arg != 0);
                                uint32_t yes = 0, total = 0;
                                CountResetVotes(race, yes, total);
                                if (total > 0 && yes == total) {
                                    LogMsg(1, cfg.logLevel, "RESET unanimous (%u/%u)", yes, total);
                                    ResetRaceToLobby(sock, slots, race, nowMs);
                                } else {
                                    const uint32_t packed = (yes << 16) | (total & 0xFFFFu);
                                    BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::ResetVote,
                                        s.slotId, e->nickname, packed);
                                    BroadcastRaceState(sock, slots, race, nowMs);
                                }
                            }
                        }
                        break;
                    }

                    case vcgr::PacketType::LobbyEvent: {
                        if (len != sizeof(vcgr::LobbyEventPacket))
                            break;
                        const auto* ev = reinterpret_cast<const vcgr::LobbyEventPacket*>(recvBuf);
                        if (!ValidateSenderSlot(slots, ev->slotId, ev->sessionNonce, from))
                            break;
                        PeerSlot& s = slots[ev->slotId];
                        s.lastSeenMs = nowMs;
                        const auto kind = static_cast<vcgr::LobbyEventKind>(ev->kind);
                        // Clients may only originate MissionStart, Wasted, and Busted events.
                        if (kind == vcgr::LobbyEventKind::MissionStart ||
                            kind == vcgr::LobbyEventKind::Wasted ||
                            kind == vcgr::LobbyEventKind::Busted) {
                            char cleanText[vcgr::kLobbyTextBufSize] = {};
                            vcgr::SanitizeLobbyText(ev->text, cleanText);
                            BroadcastLobbyEvent(sock, slots, kind, s.slotId, s.nickname, 0, cleanText);
                            if (kind == vcgr::LobbyEventKind::MissionStart && race.phase == vcgr::RacePhase::Running) {
                                if (ScoreboardEntry* e = FindEntryBySlot(race, s.slotId)) {
                                    vcgr::SanitizeMissionText(cleanText, e->currentMission);
                                    BroadcastRaceState(sock, slots, race, nowMs);
                                }
                            }
                        }
                        break;
                    }

                    default:
                        break;
                }
            }
        }

        // Advance countdown -> Running when 10 seconds elapse.
        if (race.phase == vcgr::RacePhase::Countdown &&
            (nowMs - race.countdownStartMs) >= vcgr::kCountdownDurationMs) {
            race.phase = vcgr::RacePhase::Running;
            race.raceStartMs = nowMs;
            race.timerPaused = false;
            race.pausedElapsedMs = 0;
            ++race.startSeq;
            for (ScoreboardEntry& e : race.entries) {
                e.status = e.connected ? vcgr::RaceRowStatus::InProgress : vcgr::RaceRowStatus::DQ;
                e.finishTimeMs = 0;
                e.votedReset = false;
                e.currentMission[0] = '\0';
            }
            BroadcastLobbyEvent(sock, slots, vcgr::LobbyEventKind::RaceStart, vcgr::kInvalidSlot, "");
            BroadcastRaceState(sock, slots, race, nowMs);
            LogMsg(1, cfg.logLevel, "RACE STARTED (startSeq=%u)", race.startSeq);
        }

        // Expire silent peers.
        for (PeerSlot& s : slots) {
            if (s.active && (nowMs - s.lastSeenMs) >= cfg.timeoutMs) {
                PeerSlot expired = s;
                s.active = false;
                BroadcastPeerEvent(sock, slots, cfg, vcgr::PeerEventKind::Leave, expired, true);
                OnPlayerLeftRace(sock, slots, race, expired, nowMs);
                const uint8_t active = CountActive(slots);
                LogMsg(1, cfg.logLevel, "TIMEOUT slot=%u name='%s' (%u/%u, %u Hz)",
                    expired.slotId, expired.nickname, active, cfg.maxPlayers,
                    ComputeTickRate(cfg, active));
            }
        }

        // Periodic race state broadcast (250 ms during countdown, 1 s otherwise).
        const ULONGLONG raceInterval = (race.phase == vcgr::RacePhase::Countdown) ? 250u : 1000u;
        if ((nowMs - race.lastBroadcastMs) >= raceInterval) {
            BroadcastRaceState(sock, slots, race, nowMs);
        }

        // Periodic metadata / recommendedTickHz refresh.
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
