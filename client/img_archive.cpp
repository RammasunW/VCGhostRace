#include "img_archive.h"

#include <cctype>
#include <cstring>
#include "../shared/config_util.h"

namespace vcgr {

namespace {

constexpr uint64_t kSectorSize = 2048u;
constexpr uint32_t kMaxEntryBytes = 16u * 1024u * 1024u;

} // namespace

ImgArchive::~ImgArchive() {
    Close();
}

std::string ImgArchive::NormalizeName(const char* name) {
    std::string out;
    if (!name)
        return out;
    out.reserve(24);
    for (size_t i = 0; i < 24 && name[i] != '\0'; ++i) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(name[i]))));
    }
    return out;
}

bool ImgArchive::Open(const std::wstring& gameDir) {
    Close();
    if (gameDir.empty())
        return false;

    const std::wstring dirPath = JoinPathW(gameDir, L"models\\gta3.dir");
    const std::wstring imgPath = JoinPathW(gameDir, L"models\\gta3.img");

    HANDLE dirFile = CreateFileW(dirPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dirFile == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER dirSize{};
    if (!GetFileSizeEx(dirFile, &dirSize) || dirSize.QuadPart <= 0 || dirSize.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(dirFile);
        return false;
    }

    std::vector<uint8_t> raw(static_cast<size_t>(dirSize.QuadPart));
    DWORD readBytes = 0;
    const BOOL readOk = ReadFile(dirFile, raw.data(), static_cast<DWORD>(raw.size()), &readBytes, nullptr);
    CloseHandle(dirFile);
    if (!readOk || readBytes < 32)
        return false;

    imgFile_ = CreateFileW(imgPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (imgFile_ == INVALID_HANDLE_VALUE)
        return false;

    const size_t recordCount = static_cast<size_t>(readBytes) / 32u;
    entries_.reserve(recordCount);
    for (size_t i = 0; i < recordCount; ++i) {
        const uint8_t* rec = raw.data() + i * 32u;
        Entry e{};
        std::memcpy(&e.offsetSectors, rec + 0, 4);
        std::memcpy(&e.sizeSectors, rec + 4, 4);
        if (e.sizeSectors == 0)
            continue;
        char nameBuf[25] = {};
        std::memcpy(nameBuf, rec + 8, 24);
        std::string key = NormalizeName(nameBuf);
        if (!key.empty()) {
            entries_[key] = e;
        }
    }
    return !entries_.empty();
}

void ImgArchive::Close() {
    if (imgFile_ != INVALID_HANDLE_VALUE) {
        CloseHandle(imgFile_);
        imgFile_ = INVALID_HANDLE_VALUE;
    }
    entries_.clear();
}

bool ImgArchive::HasEntry(const char* name) const {
    return entries_.find(NormalizeName(name)) != entries_.end();
}

bool ImgArchive::ReadEntry(const char* name, std::vector<uint8_t>& out) const {
    out.clear();
    if (imgFile_ == INVALID_HANDLE_VALUE)
        return false;
    auto it = entries_.find(NormalizeName(name));
    if (it == entries_.end())
        return false;

    const uint64_t byteOffset = static_cast<uint64_t>(it->second.offsetSectors) * kSectorSize;
    const uint64_t byteSize = static_cast<uint64_t>(it->second.sizeSectors) * kSectorSize;
    if (byteSize == 0 || byteSize > kMaxEntryBytes)
        return false;

    LARGE_INTEGER seekPos{};
    seekPos.QuadPart = static_cast<LONGLONG>(byteOffset);
    if (!SetFilePointerEx(imgFile_, seekPos, nullptr, FILE_BEGIN))
        return false;

    out.resize(static_cast<size_t>(byteSize));
    DWORD got = 0;
    if (!ReadFile(imgFile_, out.data(), static_cast<DWORD>(byteSize), &got, nullptr) || got != byteSize) {
        out.clear();
        return false;
    }
    return true;
}

} // namespace vcgr
