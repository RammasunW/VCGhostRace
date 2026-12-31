#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "config_util.h"

namespace vcgr {

inline constexpr size_t kVcMissionCount = 96;
inline constexpr size_t kMissionHashPrefixBytes = 256;

// Verified 1:1 against E:\GTAVCjpcopy\data\main.scm MultiScriptArray[1..96]
// (index 0 in main.scm is the startup 'INITIAL' script and is skipped).
inline constexpr const char* kVcMissionNames[kVcMissionCount] = {
    "Intro",
    "An Old Friend",
    "The Party",
    "Back Alley Brawl",
    "Jury Fury",
    "Riot",
    "Treacherous Swine",
    "Mall Shootout",
    "Guardian Angels",
    "Sir, Yes Sir!",
    "All Hands On Deck!",
    "The Chase",
    "Phnom Penh '86",
    "The Fastest Boat",
    "Supply & Demand",
    "Rub Out",
    "Death Row",
    "Four Iron",
    "Demolition Man",
    "Two Bit Hit",
    "No Escape?",
    "The Shootist",
    "The Driver",
    "The Job",
    "Gun Runner",
    "Boomshine Saigon",
    "Recruitment Drive",
    "Dildo Dodo",
    "Martha's Mug Shot",
    "G-Spotlight",
    "Shakedown",
    "Bar Brawl",
    "Cop Land",
    "Spilling the Beans",
    "Hit the Courier",
    "Printworks buy",
    "Sunshine Autos buy",
    "Porn Studios buy",
    "Cherry Poppers buy",
    "Kaufman Cabs buy",
    "Malibu buy",
    "Boatyard buy",
    "Pole Position buy",
    "El Swanko Casa buy",
    "Links View buy",
    "Hyman Condo buy",
    "Ocean Heights buy",
    "1102 Washington St buy",
    "Vice Point/Mall safehouse buy",
    "Skumole Shack buy",
    "Cap the Collector",
    "Keep Your Friends Close...",
    "Alloy Wheels of Steel",
    "Messing with the Man",
    "Hog Tied",
    "Stunt Boat Challenge",
    "Cannon Fodder",
    "Naval Engagement",
    "Trojan Voodoo",
    "Juju Scramble",
    "Bombs Away!",
    "Dirty Lickin's",
    "Love Juice",
    "Psycho Killer",
    "Publicity Tour",
    "Weapon Range",
    "Road Kill",
    "Waste the Wife",
    "Autocide",
    "Check Out at the Check In",
    "Loose Ends",
    "V.I.P.",
    "Friendly Rivalry",
    "Cabmaggedon",
    "Taxi Driver",
    "Paramedic",
    "Firefighter",
    "Vigilante",
    "Hotring",
    "Bloodring",
    "Dirtring",
    "SSA Races",
    "Distribution",
    "Downtown Chopper Checkpoint",
    "Ocean Beach Chopper Checkpoint",
    "Vice Point Chopper Checkpoint",
    "Little Haiti Chopper Checkpoint",
    "Trial by Dirt",
    "Test Track",
    "PCJ Playground",
    "Cone Crazy",
    "Pizza Boy",
    "RC Raider",
    "RC Bandit",
    "RC Baron",
    "Checkpoint Charlie",
};

inline uint64_t Fnv1a64(const uint8_t* data, size_t len) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

inline bool LoadMainScmMissionHashes(const std::wstring& gameDir, std::vector<uint64_t>& outHashes) {
    outHashes.clear();
    const std::wstring path = JoinPathW(gameDir, L"data\\main.scm");
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(f, &fileSize) || fileSize.QuadPart < 4096 || fileSize.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    std::vector<uint8_t> scm(static_cast<size_t>(fileSize.QuadPart));
    DWORD read = 0;
    const BOOL ok = ReadFile(f, scm.data(), static_cast<DWORD>(scm.size()), &read, nullptr);
    CloseHandle(f);
    if (!ok || read != scm.size())
        return false;

    auto readU32 = [&](size_t off) -> uint32_t {
        uint32_t v = 0;
        std::memcpy(&v, scm.data() + off, 4);
        return v;
    };
    auto readU16 = [&](size_t off) -> uint16_t {
        uint16_t v = 0;
        std::memcpy(&v, scm.data() + off, 2);
        return v;
    };

    if (scm.size() < 16 || scm[0] != 0x02 || scm[1] != 0x00 || scm[2] != 0x01)
        return false;
    const size_t modelOff = readU32(3);
    if (modelOff + 8 > scm.size() || scm[modelOff] != 0x02 || scm[modelOff + 1] != 0x00 || scm[modelOff + 2] != 0x01)
        return false;
    const size_t missionHdrOff = readU32(modelOff + 3);
    if (missionHdrOff + 20 > scm.size() ||
        scm[missionHdrOff] != 0x02 || scm[missionHdrOff + 1] != 0x00 || scm[missionHdrOff + 2] != 0x01)
        return false;

    const uint16_t numMissions = readU16(missionHdrOff + 16);
    if (numMissions == 0 || missionHdrOff + 20 + static_cast<size_t>(numMissions) * 4 > scm.size())
        return false;

    outHashes.resize(numMissions, 0);
    for (uint16_t i = 0; i < numMissions; ++i) {
        const size_t mOff = readU32(missionHdrOff + 20 + static_cast<size_t>(i) * 4);
        if (mOff + kMissionHashPrefixBytes <= scm.size()) {
            outHashes[i] = Fnv1a64(scm.data() + mOff, kMissionHashPrefixBytes);
        }
    }
    return numMissions == (kVcMissionCount + 1);
}

inline int FindMissionIndexByHash(const std::vector<uint64_t>& hashes, uint64_t prefixHash) {
    for (size_t i = 0; i < hashes.size(); ++i) {
        if (hashes[i] != 0 && hashes[i] == prefixHash)
            return static_cast<int>(i);
    }
    return -1;
}

} // namespace vcgr
