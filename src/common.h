#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

struct Col {
    float r = 0.f, g = 0.f, b = 0.f, a = 1.f;
};

inline Col rgba(uint32_t hex, float a = 1.f) {
    return Col{((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, a};
}

inline Col alpha(Col c, float a) {
    c.a = a;
    return c;
}

inline Col mixc(Col a, Col b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return Col{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
               a.a + (b.a - a.a) * t};
}

inline Col brighten(Col c, float k) {
    c.r = std::clamp(c.r * k, 0.f, 1.f);
    c.g = std::clamp(c.g * k, 0.f, 1.f);
    c.b = std::clamp(c.b * k, 0.f, 1.f);
    return c;
}

struct Rect {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool has(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
};

struct Palette {
    Col hi, mid, lo, bg;
};

inline float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float sat(float v) { return std::clamp(v, 0.f, 1.f); }
inline float easeOutCubic(float t) {
    t = sat(t);
    float u = 1.f - t;
    return 1.f - u * u * u;
}
inline float easeInOut(float t) {
    t = sat(t);
    return t * t * (3.f - 2.f * t);
}

inline uint32_t nextCodepoint(const std::string& s, size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
        ++i;
        return c;
    }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
        uint32_t cp = (c & 0x1F) << 6 | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        i += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
        uint32_t cp = (c & 0x0F) << 12 |
                      (static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6 |
                      (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        i += 3;
        return cp;
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
        uint32_t cp = (c & 0x07) << 18 |
                      (static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12 |
                      (static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6 |
                      (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        i += 4;
        return cp;
    }
    ++i;
    return '?';
}

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline uint32_t foldCodepoint(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;
    if (cp == 0x401) return 0x451;
    return cp;
}

inline std::u32string fold32(const std::string& s) {
    std::u32string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) out.push_back(foldCodepoint(nextCodepoint(s, i)));
    return out;
}

inline size_t utf8Count(const std::string& s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size();) {
        nextCodepoint(s, i);
        ++n;
    }
    return n;
}

inline void popLastUtf8(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    s.resize(i);
}

inline std::string formatTime(int seconds) {
    if (seconds < 0) seconds = 0;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", seconds / 60, seconds % 60);
    return buf;
}

inline float pulseValue(double now, double at, float seconds) {
    return clampf(1.f - static_cast<float>((now - at) / seconds), 0.f, 1.f);
}
