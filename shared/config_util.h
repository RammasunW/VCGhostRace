#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>

namespace vcgr {

inline std::wstring GetModuleDirectoryW(HMODULE module) {
    wchar_t buf[32768] = {};
    const DWORD len = GetModuleFileNameW(module, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (len == 0 || len >= static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])))
        return L"";
    wchar_t* slash = std::wcsrchr(buf, L'\\');
    if (!slash)
        return L"";
    *(slash + 1) = L'\0';
    return buf;
}

inline std::wstring JoinPathW(const std::wstring& dir, const wchar_t* leaf) {
    if (dir.empty())
        return leaf ? leaf : L"";
    if (dir.back() == L'\\' || dir.back() == L'/')
        return dir + leaf;
    return dir + L"\\" + leaf;
}

inline std::wstring ReadIniStringW(const wchar_t* path, const wchar_t* section,
    const wchar_t* key, const wchar_t* fallback) {
    wchar_t buf[512] = {};
    GetPrivateProfileStringW(section, key, fallback, buf,
        static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])), path);
    return buf;
}

inline int ReadIniIntW(const wchar_t* path, const wchar_t* section,
    const wchar_t* key, int fallback) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, path));
}

inline void WriteIniStringW(const wchar_t* path, const wchar_t* section,
    const wchar_t* key, const wchar_t* value) {
    WritePrivateProfileStringW(section, key, value, path);
}

inline void WriteIniIntW(const wchar_t* path, const wchar_t* section,
    const wchar_t* key, int value) {
    wchar_t buf[32] = {};
    std::swprintf(buf, sizeof(buf) / sizeof(buf[0]), L"%d", value);
    WritePrivateProfileStringW(section, key, buf, path);
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty())
        return "";
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1)
        return "";
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &out[0], n, nullptr, nullptr);
    return out;
}

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty())
        return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1)
        return L"";
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], n);
    return out;
}

inline std::string TrimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a])))
        ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    return s.substr(a, b - a);
}

} // namespace vcgr
