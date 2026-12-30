#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace vcgr {

struct HotkeyCombo {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    int vk = 0; // 0 = unbound

    bool IsValid() const { return vk > 0 && vk <= 255; }
};

inline int ParseSingleKeyToken(const std::string& raw) {
    if (raw.empty())
        return 0;

    struct NamedKey { const char* name; int vk; };
    static constexpr NamedKey kNamed[] = {
        { "TAB", VK_TAB }, { "VK_TAB", VK_TAB },
        { "SPACE", VK_SPACE }, { "VK_SPACE", VK_SPACE },
        { "ENTER", VK_RETURN }, { "RETURN", VK_RETURN }, { "VK_RETURN", VK_RETURN },
        { "BACKSPACE", VK_BACK }, { "ESC", VK_ESCAPE }, { "ESCAPE", VK_ESCAPE },
        { "INSERT", VK_INSERT }, { "INS", VK_INSERT },
        { "DELETE", VK_DELETE }, { "DEL", VK_DELETE },
        { "HOME", VK_HOME }, { "END", VK_END },
        { "PGUP", VK_PRIOR }, { "PAGEUP", VK_PRIOR },
        { "PGDN", VK_NEXT }, { "PAGEDOWN", VK_NEXT },
        { "UP", VK_UP }, { "DOWN", VK_DOWN }, { "LEFT", VK_LEFT }, { "RIGHT", VK_RIGHT },
        { "CAPSLOCK", VK_CAPITAL },
        { "NUMPAD0", VK_NUMPAD0 }, { "NUMPAD1", VK_NUMPAD1 }, { "NUMPAD2", VK_NUMPAD2 },
        { "NUMPAD3", VK_NUMPAD3 }, { "NUMPAD4", VK_NUMPAD4 }, { "NUMPAD5", VK_NUMPAD5 },
        { "NUMPAD6", VK_NUMPAD6 }, { "NUMPAD7", VK_NUMPAD7 }, { "NUMPAD8", VK_NUMPAD8 },
        { "NUMPAD9", VK_NUMPAD9 },
        { "OEM_4", VK_OEM_4 }, { "[", VK_OEM_4 },
        { "OEM_6", VK_OEM_6 }, { "]", VK_OEM_6 },
        { "MINUS", VK_OEM_MINUS }, { "-", VK_OEM_MINUS },
        { "PLUS", VK_OEM_PLUS }, { "=", VK_OEM_PLUS },
    };
    for (const NamedKey& k : kNamed) {
        if (_stricmp(raw.c_str(), k.name) == 0)
            return k.vk;
    }

    const char* s = raw.c_str();
    if (_strnicmp(s, "VK_", 3) == 0)
        s += 3;

    if ((s[0] == 'F' || s[0] == 'f') && s[1] != '\0') {
        char* end = nullptr;
        const long n = std::strtol(s + 1, &end, 10);
        if (*end == '\0' && n >= 1 && n <= 24)
            return VK_F1 + static_cast<int>(n) - 1;
    }

    if (s[0] != '\0' && s[1] == '\0') {
        const unsigned char c = static_cast<unsigned char>(s[0]);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            return c;
        if (c >= 'a' && c <= 'z')
            return c - ('a' - 'A');
    }

    char* end = nullptr;
    const long val = std::strtol(raw.c_str(), &end, 0);
    if (*end == '\0' && val > 0 && val <= 255)
        return static_cast<int>(val);

    return 0;
}

inline bool ParseHotkey(const std::string& input, HotkeyCombo& out) {
    HotkeyCombo result{};
    size_t start = 0;
    bool gotKey = false;
    while (start <= input.size()) {
        size_t plus = input.find('+', start);
        std::string tok = (plus == std::string::npos)
            ? input.substr(start)
            : input.substr(start, plus - start);
        // Trim whitespace
        size_t a = 0;
        while (a < tok.size() && std::isspace(static_cast<unsigned char>(tok[a]))) ++a;
        size_t b = tok.size();
        while (b > a && std::isspace(static_cast<unsigned char>(tok[b - 1]))) --b;
        tok = tok.substr(a, b - a);

        if (!tok.empty()) {
            if (_stricmp(tok.c_str(), "CTRL") == 0 || _stricmp(tok.c_str(), "CONTROL") == 0) {
                result.ctrl = true;
            } else if (_stricmp(tok.c_str(), "ALT") == 0 || _stricmp(tok.c_str(), "MENU") == 0) {
                result.alt = true;
            } else if (_stricmp(tok.c_str(), "SHIFT") == 0) {
                result.shift = true;
            } else if (!gotKey) {
                const int vk = ParseSingleKeyToken(tok);
                if (vk == 0)
                    return false;
                result.vk = vk;
                gotKey = true;
            } else {
                return false; // more than one non-modifier key
            }
        }

        if (plus == std::string::npos)
            break;
        start = plus + 1;
    }

    if (!gotKey)
        return false;
    out = result;
    return true;
}

inline std::string FormatHotkey(const HotkeyCombo& hk) {
    if (!hk.IsValid())
        return "";
    std::string out;
    if (hk.ctrl) out += "Ctrl+";
    if (hk.alt) out += "Alt+";
    if (hk.shift) out += "Shift+";

    if (hk.vk >= VK_F1 && hk.vk <= VK_F24) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "F%d", (hk.vk - VK_F1) + 1);
        out += buf;
    } else if ((hk.vk >= 'A' && hk.vk <= 'Z') || (hk.vk >= '0' && hk.vk <= '9')) {
        out.push_back(static_cast<char>(hk.vk));
    } else if (hk.vk >= VK_NUMPAD0 && hk.vk <= VK_NUMPAD9) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "Numpad%d", hk.vk - VK_NUMPAD0);
        out += buf;
    } else {
        switch (hk.vk) {
            case VK_TAB: out += "Tab"; break;
            case VK_SPACE: out += "Space"; break;
            case VK_RETURN: out += "Enter"; break;
            case VK_BACK: out += "Backspace"; break;
            case VK_ESCAPE: out += "Esc"; break;
            case VK_INSERT: out += "Insert"; break;
            case VK_DELETE: out += "Delete"; break;
            case VK_HOME: out += "Home"; break;
            case VK_END: out += "End"; break;
            case VK_PRIOR: out += "PgUp"; break;
            case VK_NEXT: out += "PgDn"; break;
            case VK_UP: out += "Up"; break;
            case VK_DOWN: out += "Down"; break;
            case VK_LEFT: out += "Left"; break;
            case VK_RIGHT: out += "Right"; break;
            default: {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "0x%02X", hk.vk);
                out += buf;
                break;
            }
        }
    }
    return out;
}

inline bool IsHotkeyPressedNow(const HotkeyCombo& hk) {
    if (!hk.IsValid())
        return false;
    if ((GetAsyncKeyState(hk.vk) & 0x8000) == 0)
        return false;
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    return (ctrl == hk.ctrl) && (alt == hk.alt) && (shift == hk.shift);
}

inline bool IsReservedReplayKey(const HotkeyCombo& hk) {
    return !hk.ctrl && !hk.alt && !hk.shift &&
           (hk.vk == VK_F1 || hk.vk == VK_F2 || hk.vk == VK_F3);
}

} // namespace vcgr
