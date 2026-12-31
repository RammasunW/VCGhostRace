#pragma once

#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

#include "../shared/protocol.h"
#include "client_config.h"
#include "interpolation.h"

namespace vcgr {

enum class ConnState : int {
    Disconnected = 0,
    Connecting = 1,
    Connected = 2,
    Rejected = 3,
    TimedOut = 4,
    BadAddress = 5,
};

struct NetStatus {
    ConnState state = ConnState::Disconnected;
    RejectReason rejectReason = RejectReason::None;
    uint8_t slotId = kInvalidSlot;
    uint8_t activeCount = 0;
    uint8_t maxPlayers = kDefaultMaxPlayers;
    uint8_t tickHz = 20;
    uint32_t rttMs = 0;
};

struct LocalSnapshot {
    bool valid = false;
    uint64_t sampleTimeMs = 0;
    bool inVehicle = false;
    uint16_t stateFlags = 0;
    uint8_t currArea = 0;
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

struct RaceRowView {
    uint8_t slotId = kInvalidSlot;
    RaceRowStatus status = RaceRowStatus::NotReady;
    bool connected = false;
    bool votedReset = false;
    uint32_t finishTimeMs = 0;
    char nickname[kNicknameBufSize] = {};
    char currentMission[kMissionBufSize] = {};
};

struct RaceStateView {
    bool valid = false;
    RacePhase phase = RacePhase::Idle;
    uint8_t hostSlotId = kInvalidSlot;
    uint8_t mySlotId = kInvalidSlot;
    bool resetVoteActive = false;
    bool timerPaused = false;
    uint32_t raceId = 0;
    uint32_t startSeq = 0;
    uint32_t countdownRemainMs = 0; // smoothly updated with local clock
    uint32_t elapsedMs = 0;         // smoothly updated with local clock
    std::vector<RaceRowView> rows;
};

struct LobbyEventItem {
    uint32_t seq = 0;
    SYSTEMTIME localTime{};
    LobbyEventKind kind = LobbyEventKind::PlayerJoin;
    uint32_t timeMs = 0;
    bool hasRaceTime = false;
    uint32_t raceTimeMs = 0;
    char nickname[kNicknameBufSize] = {};
    char text[kLobbyTextBufSize] = {};
};

class NetClient {
public:
    NetClient();
    ~NetClient();

    void Start();
    void Stop(bool waitForThread = true);

    void SetGameVersion(uint16_t gameVersion) { gameVersion_.store(gameVersion); }
    void RequestConnect(const std::string& host, uint16_t port, const char* nickname, uint16_t skinId);
    void RequestDisconnect();
    void UpdateIdentity(const char* nickname, uint16_t skinId);
    void SetLoopback(bool enabled, int delayMs);

    void SubmitLocalSample(const LocalSnapshot& sample);
    void GetRenderStates(uint64_t nowMs, std::vector<GhostRenderState>& out);
    NetStatus GetStatus();

    void QueueRaceCommand(RaceCmdKind cmd, uint8_t arg = 0);
    void QueueLobbyEvent(LobbyEventKind kind, const char* text = nullptr);
    RaceStateView GetRaceState(uint64_t nowMs);
    void GetLobbyEvents(std::vector<LobbyEventItem>& out);
    uint32_t GetLobbyEventSeq();

private:
    struct PeerEntry {
        uint8_t slotId = 0;
        uint16_t skinId = kDefaultSkinId;
        char nickname[kNicknameBufSize] = {};
        PeerInterpolator interp;
    };

    struct LoopbackItem {
        uint64_t deliverAtMs = 0;
        GhostSample sample{};
    };

    static unsigned __stdcall ThreadProc(void* param);
    void Run();
    void SendOutgoing(SOCKET sock, const sockaddr_in& serverAddr, uint64_t nowMs);
    void HandlePacket(const uint8_t* data, size_t len, uint64_t nowMs);
    void ResetPeersLocked();
    void CloseSocket();

    SRWLOCK lock_ = SRWLOCK_INIT;
    HANDLE thread_ = nullptr;
    HANDLE stopEvent_ = nullptr;

    std::atomic<uint16_t> gameVersion_{ kGameVersionJP };
    std::atomic<bool> connectRequested_{ false };
    std::atomic<bool> disconnectRequested_{ false };
    std::string cfgHost_ = "127.0.0.1";
    uint16_t cfgPort_ = kDefaultPort;
    char cfgNickname_[kNicknameBufSize] = "Racer";
    uint16_t cfgSkinId_ = kDefaultSkinId;
    bool cfgLoopback_ = false;
    int cfgLoopbackDelayMs_ = 1000;

    LocalSnapshot latestLocal_{};
    NetStatus status_{};
    std::unordered_map<uint8_t, PeerEntry> peers_;
    std::deque<LoopbackItem> loopbackQueue_;
    PeerInterpolator loopbackInterp_;
    uint32_t loopbackSeq_ = 0;

    struct PendingRaceCmd {
        RaceCmdKind cmd;
        uint8_t arg;
    };
    struct PendingLobbyEvt {
        LobbyEventKind kind;
        char text[kLobbyTextBufSize];
    };
    std::deque<PendingRaceCmd> pendingCmds_;
    std::deque<PendingLobbyEvt> pendingEvents_;

    RaceStateView raceState_{};
    uint64_t raceStateRecvMs_ = 0;
    uint32_t assemblingRaceId_ = 0;
    uint8_t assemblingPartsMask_ = 0;
    std::vector<RaceRowView> assemblingRows_;
    std::vector<LobbyEventItem> lobbyEvents_;
    uint32_t lobbyEventSeq_ = 0;

    bool skipJoinOnDestroy_ = false;
    SOCKET sock_ = INVALID_SOCKET;
    uint32_t sessionNonce_ = 0;
    uint32_t seq_ = 0;
    uint64_t lastSendMs_ = 0;
    uint64_t lastHeartbeatSendMs_ = 0;
    uint64_t lastRecvMs_ = 0;
    uint64_t lastHelloSendMs_ = 0;
};

} // namespace vcgr
