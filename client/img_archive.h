#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace vcgr {

// Standalone read-only reader for GTA Vice City models\gta3.dir + models\gta3.img.
// Uses absolute paths only (safe when zz_VC-LocalUserFiles.asi changes process CWD).
// Never touches CStreaming, CTxdStore, or CDStream.
class ImgArchive {
public:
    ImgArchive() = default;
    ~ImgArchive();

    bool Open(const std::wstring& gameDir);
    void Close();
    bool IsOpen() const { return imgFile_ != INVALID_HANDLE_VALUE; }
    size_t EntryCount() const { return entries_.size(); }

    bool HasEntry(const char* name) const;
    bool ReadEntry(const char* name, std::vector<uint8_t>& out) const;

private:
    struct Entry {
        uint32_t offsetSectors;
        uint32_t sizeSectors;
    };

    static std::string NormalizeName(const char* name);

    HANDLE imgFile_ = INVALID_HANDLE_VALUE;
    std::unordered_map<std::string, Entry> entries_;
};

} // namespace vcgr
