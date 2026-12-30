// Unit tests + end-to-end localhost UDP relay verification for VCGhostRace Phase 1.

#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <WS2tcpip.h>
#include <Windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "../shared/hotkey.h"
#include "../shared/protocol.h"
#include "../shared/skin_catalog.h"
#include "../client/interpolation.h"

#pragma comment(lib, "Ws2_32.lib")

namespace {

int g_failures = 0;

void Check(bool cond, const char* msg) {
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        ++g_failures;
    } else {
        std::printf("PASS: %s\n", msg);
    }
}

void TestQuaternionAndMath() {
    using namespace vcgr;
    const Vec3 r{ 1, 0, 0 }, u{ 0, 1, 0 }, a{ 0, 0, 1 };
    const Quat id = BasisToQuat(r, u, a);
    const Quat id2 = UnpackQuat(PackQuat(id));
    Check(std::fabs(id2.w - 1.0f) < 0.01f, "Identity quat round-trip");

    // 90 deg yaw
    const Quat yaw90 = NormalizeQuat({ 0.0f, 0.0f, 0.70710678f, 0.70710678f });
    const Quat yaw90rt = UnpackQuat(PackQuat(yaw90));
    const float dot = std::fabs(yaw90.x * yaw90rt.x + yaw90.y * yaw90rt.y + yaw90.z * yaw90rt.z + yaw90.w * yaw90rt.w);
    Check(dot > 0.9999f, "Yaw-90 quat round-trip precision");

    const Quat nanQ{ std::numeric_limits<float>::quiet_NaN(), 0, 0, 1 };
    const Quat safe = NormalizeQuat(nanQ);
    Check(safe.w == 1.0f && safe.x == 0.0f, "NaN quaternion sanitized to identity");
}

void TestValidationAndNickname() {
    using namespace vcgr;
    char nick[kNicknameBufSize] = {};
    SanitizeNickname("Speed_Runner-1.0!", nick);
    Check(std::strcmp(nick, "Speed_Runner-1.0") == 0, "Nickname ASCII sanitization");
    SanitizeNickname("中文只有空格   ", nick);
    Check(std::strcmp(nick, "Racer") == 0, "Empty/non-ASCII nickname falls back to Racer");

    StatePedPacket p{};
    p.header = MakeHeader(PacketType::StatePed);
    p.boneCount = 0;
    p.pos = { 10.0f, 20.0f, 30.0f };
    p.vel = { 0.1f, 0.0f, 0.0f };
    Check(ValidateStatePed(p, ExpectedStatePedSize(0)), "Valid STATE_PED (0 bones)");
    p.pos.x = std::numeric_limits<float>::infinity();
    Check(!ValidateStatePed(p, ExpectedStatePedSize(0)), "Rejects Inf pos in STATE_PED");
    p.pos.x = 10.0f;
    p.boneCount = kMaxBones + 1;
    Check(!ValidateStatePed(p, sizeof(StatePedPacket)), "Rejects boneCount > kMaxBones");

    StateVehiclePacket v{};
    v.header = MakeHeader(PacketType::StateVehicle);
    v.modelId = 191; // pcj600
    v.pos = { -300.0f, -500.0f, 12.0f };
    Check(ValidateStateVehicle(v, sizeof(v)), "Valid STATE_VEHICLE (pcj600)");
    v.modelId = 8; // invalid ped/missing model
    Check(!ValidateStateVehicle(v, sizeof(v)), "Rejects invalid vehicle modelId");

    Check(FindSkinById(0) == nullptr, "Skin catalog excludes raw ID 0");
    Check(FindSkinById(8) == nullptr, "Skin catalog excludes gap ID 8");
    Check(FindSkinById(107) == nullptr && FindSkinById(108) == nullptr, "Skin catalog excludes gap IDs 107-108");
    Check(FindSkinById(7) != nullptr && FindSkinById(106) != nullptr, "Skin catalog includes valid IDs 7 and 106");
}

void TestHotkeys() {
    using namespace vcgr;
    HotkeyCombo hk{};
    Check(ParseHotkey("F8", hk) && hk.vk == VK_F8 && !hk.ctrl && !hk.shift && !hk.alt, "Parse F8");
    Check(ParseHotkey("Ctrl+Shift+G", hk) && hk.ctrl && hk.shift && !hk.alt && hk.vk == 'G', "Parse Ctrl+Shift+G");
    Check(FormatHotkey(hk) == "Ctrl+Shift+G", "Format Ctrl+Shift+G");
    Check(ParseHotkey("Alt+0", hk) && hk.alt && hk.vk == '0', "Parse Alt+0");
    Check(!ParseHotkey("Ctrl+Shift", hk), "Reject modifier-only hotkey");
    HotkeyCombo f2{};
    Check(ParseHotkey("F2", f2) && IsReservedReplayKey(f2), "Detect reserved replay key F2");
}

void TestInterpolationAndReplayFreeze() {
    using namespace vcgr;
    PeerInterpolator pi;
    GhostSample s1{};
    s1.recvTimeMs = 1000; s1.seq = 1; s1.pos = { 0, 0, 10 };
    GhostSample s2{};
    s2.recvTimeMs = 1100; s2.seq = 2; s2.pos = { 10, 0, 10 };
    pi.Push(s1);
    pi.Push(s2);
    GhostRenderState rs{};
    Check(pi.Evaluate(1150, rs) && std::fabs(rs.pos.x - 5.0f) < 0.05f, "Linear interpolation midpoint");

    GhostSample s3{};
    s3.recvTimeMs = 1200; s3.seq = 3; s3.stateFlags = kFlagReplay;
    s3.pos = { 12, 0, 10 }; s3.vel = { 5, 0, 0 };
    pi.Push(s3);
    Check(pi.Evaluate(1800, rs) && rs.isFrozenReplay && std::fabs(rs.pos.x - 12.0f) < 0.001f,
        "FLAG_REPLAY freezes ghost with zero extrapolation");
}

void SendUdp(SOCKET s, const sockaddr_in& to, const void* data, size_t len) {
    sendto(s, static_cast<const char*>(data), static_cast<int>(len), 0,
        reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

int RecvUdp(SOCKET s, void* buf, size_t maxLen, DWORD timeoutMs) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval tv{ 0, static_cast<long>(timeoutMs * 1000) };
    if (select(0, &set, nullptr, nullptr, &tv) <= 0)
        return -1;
    sockaddr_in from{};
    int fromLen = sizeof(from);
    return recvfrom(s, static_cast<char*>(buf), static_cast<int>(maxLen), 0,
        reinterpret_cast<sockaddr*>(&from), &fromLen);
}

void TestLiveServerRelay() {
    using namespace vcgr;
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    wchar_t cmd[] = L"build\\VCGhostRaceServer.exe";
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        Check(false, "Spawn build\\VCGhostRaceServer.exe");
        return;
    }
    Sleep(250);

    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET c1 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET c2 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET bad = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    sockaddr_in srv{};
    srv.sin_family = AF_INET;
    srv.sin_port = htons(kDefaultPort);
    inet_pton(AF_INET, "127.0.0.1", &srv.sin_addr);

    uint8_t buf[kMaxDatagramBytes] = {};

    // Mismatched INTL client must be rejected by JP server.
    HelloPacket hBad{};
    hBad.header = MakeHeader(PacketType::Hello);
    hBad.gameVersion = kGameVersionINTL;
    hBad.skinId = 7;
    hBad.sessionNonce = 0x1111u;
    SanitizeNickname("IntlGuy", hBad.nickname);
    SendUdp(bad, srv, &hBad, sizeof(hBad));
    int n = RecvUdp(bad, buf, sizeof(buf), 500);
    Check(n == sizeof(RejectPacket) &&
          reinterpret_cast<RejectPacket*>(buf)->reason == static_cast<uint8_t>(RejectReason::GameVersionMismatch),
        "Server rejects mismatched gameVersion (INTL on JP server)");

    // Client 1 joins.
    HelloPacket h1{};
    h1.header = MakeHeader(PacketType::Hello);
    h1.gameVersion = kGameVersionJP;
    h1.skinId = 1;
    h1.sessionNonce = 0xAAA1u;
    SanitizeNickname("Alice", h1.nickname);
    SendUdp(c1, srv, &h1, sizeof(h1));
    n = RecvUdp(c1, buf, sizeof(buf), 500);
    Check(n >= static_cast<int>(sizeof(WelcomePacket)) &&
          ValidateHeader(buf, static_cast<size_t>(n), PacketType::Welcome),
        "Client 1 WELCOME");
    const uint8_t slot1 = reinterpret_cast<WelcomePacket*>(buf)->slotId;

    // Client 2 joins.
    HelloPacket h2{};
    h2.header = MakeHeader(PacketType::Hello);
    h2.gameVersion = kGameVersionJP;
    h2.skinId = 7;
    h2.sessionNonce = 0xBBB2u;
    SanitizeNickname("Bob", h2.nickname);
    SendUdp(c2, srv, &h2, sizeof(h2));
    n = RecvUdp(c2, buf, sizeof(buf), 500);
    Check(n >= static_cast<int>(sizeof(WelcomePacket)) &&
          reinterpret_cast<WelcomePacket*>(buf)->peerCount == 1,
        "Client 2 WELCOME lists Client 1");

    // Client 1 receives PEER_EVENT Join for Bob.
    n = RecvUdp(c1, buf, sizeof(buf), 500);
    Check(n == sizeof(PeerEventPacket) &&
          reinterpret_cast<PeerEventPacket*>(buf)->kind == static_cast<uint8_t>(PeerEventKind::Join) &&
          std::strcmp(reinterpret_cast<PeerEventPacket*>(buf)->nickname, "Bob") == 0,
        "Client 1 receives JOIN for Bob");

    // Client 1 sends STATE_VEHICLE; Client 2 receives it with sessionNonce stripped to 0.
    StateVehiclePacket sv{};
    sv.header = MakeHeader(PacketType::StateVehicle);
    sv.slotId = slot1;
    sv.skinId = 1;
    sv.sessionNonce = 0xAAA1u;
    sv.seq = 1;
    sv.modelId = 156;
    sv.lightSirenFlags = kVehLightHeadlightsOn | kVehLightSirenActive;
    sv.pos = { -190.0f, -470.0f, 10.7f };
    sv.vel = { 0.2f, 0.1f, 0.0f };
    sv.quat = PackQuat({ 0, 0, 0, 1 });
    SendUdp(c1, srv, &sv, sizeof(sv));
    n = RecvUdp(c2, buf, sizeof(buf), 500);
    auto* gotVeh = reinterpret_cast<StateVehiclePacket*>(buf);
    Check(n == sizeof(StateVehiclePacket) && gotVeh->modelId == 156 &&
          gotVeh->sessionNonce == 0 &&
          (gotVeh->lightSirenFlags & kVehLightSirenActive) != 0,
        "Server relays STATE_VEHICLE with siren flag and stripped nonce");

    // Client 1 sends GOODBYE; Client 2 receives LEAVE.
    GoodbyePacket bye{};
    bye.header = MakeHeader(PacketType::Goodbye);
    bye.slotId = slot1;
    bye.sessionNonce = 0xAAA1u;
    SendUdp(c1, srv, &bye, sizeof(bye));
    n = RecvUdp(c2, buf, sizeof(buf), 500);
    Check(n == sizeof(PeerEventPacket) &&
          reinterpret_cast<PeerEventPacket*>(buf)->kind == static_cast<uint8_t>(PeerEventKind::Leave),
        "Client 2 receives LEAVE on GOODBYE");

    closesocket(c1);
    closesocket(c2);
    closesocket(bad);
    WSACleanup();

    TerminateProcess(pi.hProcess, 0);
    WaitForSingleObject(pi.hProcess, 2000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

} // namespace

int main() {
    TestQuaternionAndMath();
    TestValidationAndNickname();
    TestHotkeys();
    TestInterpolationAndReplayFreeze();
    TestLiveServerRelay();
    std::printf("\nTotal failures: %d\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
