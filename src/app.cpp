#include "app.h"

#include "region_ids.h"
#include "smtc.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <shellapi.h>

namespace {

constexpr const char* kYandexOAuthClientId = "23cabbbdc6cd418abb4b39c32c41195d";
constexpr const char* kYandexOAuthClientSecret = "53bc75238f0c4d08a118e51fe9203300";

bool containsInt(const std::vector<int>& v, int value) {
    return std::find(v.begin(), v.end(), value) != v.end();
}

std::string tracksWord(int n) {
    int a = std::abs(n) % 100;
    int b = a % 10;
    if (a > 10 && a < 20) return "треков";
    if (b == 1) return "трек";
    if (b >= 2 && b <= 4) return "трека";
    return "треков";
}

std::string countLabel(int n) {
    return std::to_string(n) + " " + tracksWord(n);
}

std::string trimSpaces(const std::string& text) {
    size_t a = 0;
    size_t b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t' || text[a] == '\r' || text[a] == '\n')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t' || text[b - 1] == '\r' ||
                     text[b - 1] == '\n')) {
        --b;
    }
    return text.substr(a, b - a);
}

std::string waveTitleFor(const Prefs& prefs) {
    const int values[4] = {prefs.act, prefs.chr, prefs.mood, prefs.lang};
    const auto& groups = waveGroups();
    for (int g = 0; g < 4 && g < static_cast<int>(groups.size()); ++g) {
        if (values[g] >= 0 && values[g] < static_cast<int>(groups[g].options.size())) {
            return groups[g].options[values[g]];
        }
    }
    return "Моя волна";
}

std::string coverSafeId(const std::string& id) {
    std::string safe;
    for (char c : id) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        safe.push_back(ok ? c : '_');
        if (safe.size() >= 90) break;
    }
    return safe;
}

std::string liveTrackCoverPath(const std::string& baseDir, const std::string& yandexId) {
    return baseDir + ".ymaui-cache/live/cover_" + coverSafeId(yandexId) + ".jpg";
}

std::string livePlaylistCoverPath(const std::string& baseDir, const std::string& uid, int kind) {
    return baseDir + ".ymaui-cache/live/playlist_" + coverSafeId(uid) + "_" +
           std::to_string(kind) + ".jpg";
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring wide(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), wide.data(), n);
    return wide;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n =
        WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

bool readTextFileUtf8(const std::string& path, std::string& out) {
    out.clear();
    const std::wstring wide = utf8ToWide(path);
    if (wide.empty()) return false;
    HANDLE h = CreateFileW(wide.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = out.empty() ||
                    (ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) &&
                     read == out.size());
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

std::string readTextFileUtf8(const std::string& path) {
    std::string out;
    readTextFileUtf8(path, out);
    return out;
}

bool writeTextFileUtf8(const std::string& path, const std::string& data) {
    const std::wstring wide = utf8ToWide(path);
    if (wide.empty()) return false;
    const std::wstring tmp = wide + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = data.empty() ||
              (WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
               written == data.size());
    if (ok) ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    if (ok) {
        ok = MoveFileExW(tmp.c_str(), wide.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

bool ensureDirectoryUtf8(const std::string& path) {
    if (path.empty()) return false;
    std::wstring wide = utf8ToWide(path);
    for (wchar_t& c : wide) {
        if (c == L'/') c = L'\\';
    }
    CreateDirectoryW(wide.c_str(), nullptr);
    const DWORD attr = GetFileAttributesW(wide.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool deleteUtf8File(const std::string& path) {
    if (path.empty()) return false;
    std::wstring wide = utf8ToWide(path);
    for (wchar_t& c : wide) {
        if (c == L'/') c = L'\\';
    }
    return DeleteFileW(wide.c_str()) != 0;
}

bool fileExistsUtf8(const std::string& path) {
    if (path.empty()) return false;
    std::wstring wide = utf8ToWide(path);
    for (wchar_t& c : wide) {
        if (c == L'/') c = L'\\';
    }
    const DWORD attr = GetFileAttributesW(wide.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::string pinsStoragePath(const std::string& baseDir, const std::string& fileName) {
    wchar_t local[1024]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    if (n) {
        std::wstring dir(local, n);
        dir += L"\\Ymaui";
        if (ensureDirectoryUtf8(wideToUtf8(dir))) {
            const std::wstring file = dir + L"\\" + utf8ToWide(fileName);
            const HANDLE h = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE,
                                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
                return wideToUtf8(file);
            }
        }
    }
    const std::string cacheDir = baseDir + ".ymaui-cache";
    if (ensureDirectoryUtf8(cacheDir)) return cacheDir + "/" + fileName;
    return baseDir + "Ymaui-" + fileName;
}

std::string pinEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for (const unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[(c >> 4) & 0xF]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

int pinHexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool pinDecode(const std::string& s, std::string& out) {
    out.clear();
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') {
            out.push_back(s[i]);
            continue;
        }
        if (i + 2 >= s.size()) return false;
        const int hi = pinHexValue(s[i + 1]);
        const int lo = pinHexValue(s[i + 2]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
    }
    return true;
}

bool parsePinnedNumberKey(const std::string& key, char prefix, int& value) {
    if (key.size() < 2 || key[0] != prefix) return false;
    char* end = nullptr;
    const long v = std::strtol(key.c_str() + 1, &end, 10);
    if (end == key.c_str() + 1 || *end != '\0' || v <= 0 || v > 1000000) return false;
    value = static_cast<int>(v);
    return true;
}

bool parsePlaylistPinKey(const std::string& key, int& kind) {
    if (key.empty()) return false;
    const size_t colon = key.find(':');
    if (colon != std::string::npos) {
        if (colon == 0 || colon + 1 >= key.size()) return false;
        for (size_t i = 0; i < colon; ++i) {
            const unsigned char c = static_cast<unsigned char>(key[i]);
            if (c < 33 || c == ':' || c == '\t') return false;
        }
        if (key.find(':', colon + 1) != std::string::npos) return false;
    }
    const size_t start = colon == std::string::npos ? 0 : colon + 1;
    char* end = nullptr;
    const long value = std::strtol(key.c_str() + start, &end, 10);
    if (end == key.c_str() + start || *end != '\0' || value <= 0 || value > 1000000) {
        return false;
    }
    kind = static_cast<int>(value);
    return true;
}

}  // namespace

namespace {

float wrapHue(float h) {
    h = std::fmod(h, 360.f);
    return h < 0.f ? h + 360.f : h;
}

float pick01(float seed) {
    const float v = std::sin(seed * 12.9898f + 78.233f) * 43758.5453f;
    return v - std::floor(v);
}

Col hueColor(float h, float saturation, float lightness) {
    const float hh = wrapHue(h) / 60.f;
    const float c = (1.f - std::fabs(2.f * lightness - 1.f)) * saturation;
    const float x = c * (1.f - std::fabs(std::fmod(hh, 2.f) - 1.f));
    float r = 0.f, g = 0.f, b = 0.f;
    if (hh < 1.f) r = c, g = x;
    else if (hh < 2.f) r = x, g = c;
    else if (hh < 3.f) g = c, b = x;
    else if (hh < 4.f) g = x, b = c;
    else if (hh < 5.f) r = x, b = c;
    else r = c, b = x;
    const float m = lightness - 0.5f * c;
    return Col{r + m, g + m, b + m, 1.f};
}

float rgbHue(const Col& c) {
    const float mx = std::max({c.r, c.g, c.b});
    const float mn = std::min({c.r, c.g, c.b});
    const float d = mx - mn;
    if (d < 0.0001f) return 300.f;
    float h = 0.f;
    if (mx == c.r) h = 60.f * std::fmod((c.g - c.b) / d, 6.f);
    else if (mx == c.g) h = 60.f * ((c.b - c.r) / d + 2.f);
    else h = 60.f * ((c.r - c.g) / d + 4.f);
    return wrapHue(h);
}

void parseVersionInto(const std::string& text, int* out) {
    out[0] = out[1] = out[2] = 0;
    size_t i = 0;
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (i < text.size() && (text[i] == 'v' || text[i] == 'V')) ++i;
    for (int part = 0; part < 3; ++part) {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '.')) ++i;
        int value = 0;
        bool any = false;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
            any = true;
            if (value < 1000000) value = value * 10 + (text[i] - '0');
            ++i;
        }
        out[part] = any ? value : 0;
    }
}

int compareVersions(const std::string& left, const std::string& right) {
    int a[3]{};
    int b[3]{};
    parseVersionInto(left, a);
    parseVersionInto(right, b);
    for (int i = 0; i < 3; ++i) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    const size_t cutA = left.find('-');
    const size_t cutB = right.find('-');
    const std::string suffixA = cutA == std::string::npos ? std::string() : left.substr(cutA + 1);
    const std::string suffixB = cutB == std::string::npos ? std::string() : right.substr(cutB + 1);
    if (suffixA.empty() != suffixB.empty()) return suffixA.empty() ? 1 : -1;
    if (suffixA != suffixB) return suffixA < suffixB ? -1 : 1;
    return 0;
}

std::string updateStorageDir(const std::string& baseDir) {
    const std::string logPath = pinsStoragePath(baseDir, "update.log");
    if (logPath.empty()) return {};
    const size_t slash = logPath.find_last_of("/\\");
    if (slash == std::string::npos) return {};
    std::string dir = logPath.substr(0, slash) + "/updates";
    if (!ensureDirectoryUtf8(dir)) return {};
    return dir + "/";
}

std::string psQuoted(const std::string& text) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((text.size() + 2) / 3) * 4);
    for (size_t i = 0; i < text.size(); i += 3) {
        const unsigned a = static_cast<unsigned char>(text[i]);
        const unsigned b = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
        const unsigned c = i + 2 < text.size() ? static_cast<unsigned char>(text[i + 2]) : 0;
        const unsigned value = (a << 16) | (b << 8) | c;
        encoded.push_back(alphabet[(value >> 18) & 63]);
        encoded.push_back(alphabet[(value >> 12) & 63]);
        encoded.push_back(i + 1 < text.size() ? alphabet[(value >> 6) & 63] : '=');
        encoded.push_back(i + 2 < text.size() ? alphabet[value & 63] : '=');
    }
    return "([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('" + encoded + "')))";
}

std::string readTrimmedTextFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    char data[256]{};
    DWORD read = 0;
    const BOOL ok = ReadFile(h, data, static_cast<DWORD>(sizeof(data) - 1), &read, nullptr);
    CloseHandle(h);
    if (!ok || !read) return {};
    std::string value(data, read);
    const size_t lineEnd = value.find_first_of("\r\n");
    if (lineEnd != std::string::npos) value.resize(lineEnd);
    return trimSpaces(value);
}

bool validDiscordClientId(const std::string& id) {
    if (id.size() < 10 || id.size() > 32) return false;
    for (const unsigned char c : id) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

std::string readDiscordClientId(const std::string& baseDir) {
    // Application "Ymaui" in the Discord Developer Portal. Environment and files can
    // still override it for a custom Rich Presence application.
    constexpr char kDefaultDiscordClientId[] = "1587798577948917804";
    wchar_t envValue[128]{};
    const DWORD n = GetEnvironmentVariableW(L"YMAUI_DISCORD_CLIENT_ID", envValue,
                                            static_cast<DWORD>(std::size(envValue)));
    if (n) {
        const std::string value = trimSpaces(wideToUtf8(std::wstring(envValue, n)));
        if (validDiscordClientId(value)) return value;
    }
    auto tryFile = [](const std::wstring& path) {
        const std::string value = readTrimmedTextFile(path);
        return validDiscordClientId(value) ? value : std::string();
    };
    std::string value = tryFile(utf8ToWide(baseDir + "discord_client_id.txt"));
    if (!value.empty()) return value;
    wchar_t local[1024]{};
    const DWORD m = GetEnvironmentVariableW(L"LOCALAPPDATA", local,
                                            static_cast<DWORD>(std::size(local)));
    if (m) {
        std::wstring path(local, m);
        path += L"\\Ymaui\\discord_client_id.txt";
        value = tryFile(path);
        if (!value.empty()) return value;
    }
    return kDefaultDiscordClientId;
}

}  // namespace

float App::trackHueFor(int index) const {
    auto it = hueEnergyOverrides_.find(index);
    if (it != hueEnergyOverrides_.end() && it->second.first >= 0.f) return it->second.first;
    const Track& t = track(index);
    if (t.hue >= 0.f) return t.hue;
    const float derived = rgbHue(t.pal.hi);
    return derived >= 0.f ? derived : 300.f;
}

float App::trackEnergyFor(int index) const {
    auto it = hueEnergyOverrides_.find(index);
    if (it != hueEnergyOverrides_.end() && it->second.second > 0.f) return it->second.second;
    const Track& t = track(index);
    return t.energy > 0.f ? t.energy : 0.7f;
}

Palette App::wavePaletteFor(int index) const {
    // Same hue triples Yandex Music's vibe animation derives from the track
    // hue and the account's collection hue: three two-colour bands, smoothly
    // keyed from the current track instead of a fixed magenta ramp.
    const float trackHue = waveFixedHue_ >= 0.f ? wrapHue(waveFixedHue_) : trackHueFor(index);
    const float base = wrapHue(trackHue + 280.f);
    const float seed = trackHue * 0.071f + static_cast<float>(index) * 1.73f;
    float middleStart = wrapHue(base + 40.f + 40.f * pick01(seed + 1.f));
    const float topEnd = wrapHue(base + 30.f + 10.f * pick01(seed + 2.f));
    const float middleEnd = wrapHue(middleStart + 30.f + 10.f * pick01(seed + 3.f));
    const float collection =
        wrapHue((waveFixedHue_ >= 0.f ? wrapHue(waveFixedHue_) : yandexCollectionHue()) + 280.f);
    const float bottomEnd = wrapHue(collection + 30.f + 10.f * pick01(seed + 4.f));

    Palette p;
    p.hi = mixc(hueColor(base, 0.64f, 0.58f), hueColor(topEnd, 0.64f, 0.58f), 0.5f);
    p.mid = mixc(hueColor(middleStart, 0.62f, 0.43f),
                 hueColor(middleEnd, 0.62f, 0.43f), 0.5f);
    p.lo = mixc(hueColor(base, 0.54f, 0.22f), hueColor(topEnd, 0.54f, 0.22f), 0.5f);
    // The bottom band in the Yandex shader is the dim base layer: keep its
    // collection-hue tint in the background instead of flooding the whole mesh.
    p.bg = mixc(hueColor(collection, 0.34f, 0.065f),
                hueColor(bottomEnd, 0.34f, 0.065f), 0.5f);
    return p;
}

App::App() {
    const auto& tracks = allTracks();
    liked_.assign(tracks.size(), 0);
    coverTried_.assign(tracks.size(), 0);
    coverAttempts_.assign(tracks.size(), 0);
    coverRetryAt_.assign(tracks.size(), 0.0);
    staticCoverUrls_.assign(tracks.size(), {});
    staticCoverPaths_.assign(tracks.size(), {});
    staticCoverQueued_.assign(tracks.size(), 0);
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) queue_.push_back(i);
    current_ = queue_.empty() ? -1 : queue_[0];
    queueIndex_ = 0;
    queueContext_ = 0;
    rng_.seed(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() & 0xffffffffu));
}

App::~App() { shutdown(); }

void App::init(Renderer& renderer, const std::string& baseDir) {
    renderer_ = &renderer;
    baseDir_ = baseDir;
    if (!baseDir_.empty() && baseDir_.back() != '/' && baseDir_.back() != '\\') baseDir_.push_back('/');
        appVersion_ = "0.5.1";
    {
        const std::string version = readTextFileUtf8(baseDir_ + "VERSION");
        const size_t lineEnd = version.find_first_of("\r\n");
        const std::string line = trimSpaces(version.substr(0, lineEnd));
        if (!line.empty()) appVersion_ = line;
    }
    width_ = renderer.width();
    height_ = renderer.height();
    loadAppSettings();
    introActive_ = !disableIntroAnimation_;
    introStartedAt_ = -1.0;
    loadRendererAssets();
    audio_.init(baseDir_);
    {
        const std::string discordId = readDiscordClientId(baseDir_);
        if (!discordId.empty()) discord_.start(discordId);
    }
    audio_.setVolume(volume_);
    likeToken_ = audio_.token();
    likeWorker_ = std::thread([this] { likeWorkerMain(); });
    loadWavePresets();
    loadPins();
    loadPinnedOrder();
    static const struct {
        const char* id;
        float hue;
        float energy;
    } initialHues[] = {
        {"149121495", 188.f, 0.881f}, {"14496707", 32.f, 0.956f},
        {"134046699", 70.f, 0.85f},   {"120544628", 53.f, 0.85f},
        {"134907332", 160.f, 0.85f},  {"45702395", 128.f, 0.718f},
    };
    for (const auto& entry : initialHues) {
        const auto& all = allTracks();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            if (all[i].yandexId == entry.id) {
                hueEnergyOverrides_[i] = {entry.hue, entry.energy};
                break;
            }
        }
    }
    if (!likeToken_.empty()) {
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            LikeJob job;
            job.refresh = true;
            likeJobs_.push_back(job);
        }
        likeCv_.notify_one();
        requestWaveSession(false, playing_);
        requestAccountLibrary();
    } else {
        showAuthOverlay();
        hasInstalledSession_ = !yandexInstalledMusicToken().empty();
    }
    requestUpdateCheck();
}

void App::loadRendererAssets() {
    if (!renderer_) return;
    renderer_->loadCoverImage(likedSlot(), baseDir_ + "assets/covers/liked.jpg");
    static const struct {
        int slot;
        const char* file;
    } icons[] = {
        {ICON_NAV_VIBE, "nav_vibe"},         {ICON_NAV_COLLECTION, "nav_collection"},
        {ICON_LIKE, "like"},                 {ICON_LIKED, "liked"},
        {ICON_SHUFFLE, "shuffle"},           {ICON_DOWNLOAD, "download"},
        {ICON_MORE, "more"},                 {ICON_SEARCH, "search"},
        {ICON_VOLUME, "volume"},             {ICON_VOLUME_OFF, "volume_off"},
        {ICON_PREV, "prev"},                 {ICON_NEXT, "next"},
        {ICON_CLOSE, "close"},               {ICON_RESET, "reset"},
        {ICON_ARROW_RIGHT, "arrow_right"},   {ICON_PLAY_PLAIN, "play_plain"},
        {ICON_PAUSE_PLAIN, "pause_plain"},   {ICON_LIGHTNING, "lightning"},
        {ICON_ARROW_LEFT, "arrow_left"},     {ICON_BRAND, "Ymaui_wordmark_small"},
        {ICON_BRAND_LARGE, "Ymaui_wordmark"}, {ICON_PIN, "pin"},
        {ICON_REPEAT, "repeat"},             {ICON_CHEVRON_DOWN, "chevron_down"},
        {ICON_MENU_ADD_PLAYLIST, "menu_add_playlist"}, {ICON_MENU_WAVE, "menu_wave"},
        {ICON_MENU_DISLIKE, "menu_dislike"},           {ICON_MENU_TRASH, "menu_trash"},
        {ICON_MENU_EDIT, "menu_edit"},                 {ICON_MENU_PLUS, "menu_plus"},
        {ICON_MENU_CHEVRON_RIGHT, "menu_chevron_right"},
    };
    for (const auto& ic : icons) {
        const int iconDim = (ic.slot == ICON_BRAND || ic.slot == ICON_BRAND_LARGE) ? 0 : 64;
        renderer_->loadCoverImage(ic.slot, baseDir_ + "assets/icons/" + ic.file + ".png", iconDim);
    }
}

void App::onRendererResumed() {
    if (!renderer_) return;
    loadRendererAssets();
    // Suspending released every cover/icon texture. Force the prefetcher to
    // fetch the visible track covers again instead of trusting old "tried" flags.
    std::fill(coverTried_.begin(), coverTried_.end(), 0);
    std::fill(coverAttempts_.begin(), coverAttempts_.end(), 0);
    std::fill(coverRetryAt_.begin(), coverRetryAt_.end(), 0.0);
    std::fill(playlistCoverLoaded_.begin(), playlistCoverLoaded_.end(), 0);
}

void App::loadAppSettings() {
    disableIntroAnimation_ = false;
    coverAnimationEnabled_ = true;
    waveVibrationEnabled_ = true;
    waveFixedHue_ = -1.f;
    appBrightness_ = 100;
    std::istringstream f(readTextFileUtf8(baseDir_ + "Ymaui-settings.ini"));
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.rfind("intro_animation=", 0) == 0) {
            disableIntroAnimation_ = line.substr(16) == "0";
        } else if (line.rfind("cover_animation=", 0) == 0) {
            coverAnimationEnabled_ = line.substr(16) != "0";
        } else if (line.rfind("wave_vibration=", 0) == 0) {
            waveVibrationEnabled_ = line.substr(15) != "0";
        } else if (line.rfind("wave_hue=", 0) == 0) {
            waveFixedHue_ = std::strtof(line.substr(9).c_str(), nullptr);
            if (waveFixedHue_ < 0.f) waveFixedHue_ = -1.f;
        } else if (line.rfind("collection_view=", 0) == 0) {
            collectionListView_ = line.substr(16) == "list";
        } else if (line.rfind("app_brightness=", 0) == 0) {
            char* end = nullptr;
            const long value = std::strtol(line.c_str() + 15, &end, 10);
            if (end && end != line.c_str() + 15) {
                appBrightness_ = static_cast<int>(std::clamp(value, 0L, 100L));
            }
        }
    }
}

void App::saveAppSettings() {
    std::ostringstream f;
    f << "intro_animation=" << (disableIntroAnimation_ ? 0 : 1) << "\n";
    f << "cover_animation=" << (coverAnimationEnabled_ ? 1 : 0) << "\n";
    f << "wave_vibration=" << (waveVibrationEnabled_ ? 1 : 0) << "\n";
    f << "wave_hue=" << waveFixedHue_ << "\n";
    f << "collection_view=" << (collectionListView_ ? "list" : "grid") << "\n";
    f << "app_brightness=" << appBrightness_ << "\n";
    writeTextFileUtf8(baseDir_ + "Ymaui-settings.ini", f.str());
}

void App::loadPins() {
    pinsPath_ = pinsStoragePath(baseDir_, "pins.dat");
    pinnedPlaylistKeys_.clear();
    pinnedTracks_.clear();
    likedPinned_ = false;
    std::istringstream f(readTextFileUtf8(pinsPath_));
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> fields;
        size_t start = 0;
        for (;;) {
            const size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                fields.push_back(line.substr(start));
                break;
            }
            fields.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (fields[0] == "P" && fields.size() >= 2) {
            int kind = 0;
            if (!parsePlaylistPinKey(fields[1], kind)) continue;
            if (std::find(pinnedPlaylistKeys_.begin(), pinnedPlaylistKeys_.end(), fields[1]) ==
                    pinnedPlaylistKeys_.end() &&
                pinnedPlaylistKeys_.size() < 5000) {
                pinnedPlaylistKeys_.push_back(fields[1]);
            }
        } else if (fields[0] == "L") {
            likedPinned_ = true;
        } else if (fields[0] == "T" && fields.size() >= 6) {
            PinnedTrack pin;
            if (!pinDecode(fields[1], pin.yandexId) || pin.yandexId.empty()) continue;
            if (isTrackPinned(pin.yandexId)) continue;
            pinDecode(fields[2], pin.title);
            pinDecode(fields[3], pin.artist);
            pinDecode(fields[5], pin.coverUrl);
            char* end = nullptr;
            const long duration = std::strtol(fields[4].c_str(), &end, 10);
            pin.duration = (end == fields[4].c_str() || duration < 1)
                               ? 1
                               : static_cast<int>(std::min<long>(duration, 24 * 3600));
            if (pinnedTracks_.size() < 5000) pinnedTracks_.push_back(std::move(pin));
        }
    }
    for (const auto& pin : pinnedTracks_) {
        YandexWaveTrack wt;
        wt.id = pin.yandexId;
        wt.title = pin.title;
        wt.artist = pin.artist;
        wt.coverUrl = pin.coverUrl;
        wt.durationMs = pin.duration * 1000;
        ensureLiveTrack(wt);
    }
}

bool App::savePins() {
    if (pinsPath_.empty()) return false;
    std::ostringstream f;
    if (likedPinned_) f << "L\t1\n";
    for (const auto& key : pinnedPlaylistKeys_) f << "P\t" << key << "\n";
    for (const auto& pin : pinnedTracks_) {
        f << "T\t" << pinEncode(pin.yandexId) << "\t" << pinEncode(pin.title) << "\t"
          << pinEncode(pin.artist) << "\t" << pin.duration << "\t" << pinEncode(pin.coverUrl) << "\n";
    }
    return writeTextFileUtf8(pinsPath_, f.str());
}

void App::loadWavePresets() {
    wavePresetsPath_ = pinsStoragePath(baseDir_, "waves.dat");
    wavePresets_.clear();
    nextWavePresetId_ = 1;
    std::istringstream f(readTextFileUtf8(wavePresetsPath_));
    std::string line;
    const auto& groups = waveGroups();
    auto parseOption = [&](const std::string& text, int group) {
        char* end = nullptr;
        const long value = std::strtol(text.c_str(), &end, 10);
        if (end == text.c_str()) return -1;
        if (value < 0 || value >= static_cast<long>(groups[group].options.size())) return -1;
        return static_cast<int>(value);
    };
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> fields;
        size_t start = 0;
        for (;;) {
            const size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                fields.push_back(line.substr(start));
                break;
            }
            fields.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (fields[0] != "W" || fields.size() < 9) continue;
        char* end = nullptr;
        const long id = std::strtol(fields[1].c_str(), &end, 10);
        if (end == fields[1].c_str() || id <= 0 || id > 1000000) continue;
        bool duplicate = false;
        for (const auto& existing : wavePresets_) {
            if (existing.id == static_cast<int>(id)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate || wavePresets_.size() >= 200) continue;
        WavePreset preset;
        preset.id = static_cast<int>(id);
        preset.prefs.act = parseOption(fields[2], 0);
        preset.prefs.chr = parseOption(fields[3], 1);
        preset.prefs.mood = parseOption(fields[4], 2);
        preset.prefs.lang = parseOption(fields[5], 3);
        end = nullptr;
        const long color = std::strtol(fields[6].c_str(), &end, 10);
        preset.color = static_cast<int>(std::clamp<long>(color, 0, 7));
        preset.pinned = fields[7] == "1";
        if (!pinDecode(fields[8], preset.title)) preset.title.clear();
        if (preset.title.empty()) preset.title = waveTitleFor(preset.prefs);
        if (preset.title.size() > 300) preset.title.resize(300);
        wavePresets_.push_back(std::move(preset));
        nextWavePresetId_ = std::max(nextWavePresetId_, static_cast<int>(id) + 1);
    }
}

bool App::saveWavePresets() {
    if (wavePresetsPath_.empty()) return false;
    std::ostringstream f;
    for (const auto& preset : wavePresets_) {
        f << "W\t" << preset.id << "\t" << preset.prefs.act << "\t" << preset.prefs.chr << "\t"
          << preset.prefs.mood << "\t" << preset.prefs.lang << "\t" << preset.color << "\t"
          << (preset.pinned ? 1 : 0) << "\t" << pinEncode(preset.title) << "\n";
    }
    return writeTextFileUtf8(wavePresetsPath_, f.str());
}

std::vector<std::string> App::defaultPinnedKeys() const {
    std::vector<std::string> keys;
    keys.reserve(pinnedPlaylistKeys_.size() + wavePresets_.size() + pinnedTracks_.size() + 1);
    if (likedPinned_) keys.push_back("L");
    for (const auto& key : pinnedPlaylistKeys_) keys.push_back("P" + key);
    for (const auto& preset : wavePresets_) {
        if (preset.pinned) keys.push_back("W" + std::to_string(preset.id));
    }
    for (const auto& pin : pinnedTracks_) {
        if (indexForYandexId(pin.yandexId) >= 0) keys.push_back("T" + pin.yandexId);
    }
    return keys;
}

void App::loadPinnedOrder() {
    pinOrderPath_ = pinsStoragePath(baseDir_, "pin_order.dat");
    pinnedOrder_.clear();
    pinnedOrderCustom_ = false;
    std::string contents;
    if (!readTextFileUtf8(pinOrderPath_, contents)) return;
    pinnedOrderCustom_ = true;
    std::unordered_set<std::string> seen;
    std::istringstream f(contents);
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty() || line.size() > 220) continue;
        const char prefix = line[0];
        if (prefix == 'L') {
            if (line != "L") continue;
        } else if (prefix == 'W') {
            int value = 0;
            if (!parsePinnedNumberKey(line, prefix, value)) continue;
        } else if (prefix == 'P') {
            int kind = 0;
            if (!parsePlaylistPinKey(line.substr(1), kind)) continue;
        } else if (prefix == 'T') {
            if (line.size() < 2) continue;
            bool clean = true;
            for (size_t i = 1; i < line.size(); ++i) {
                if (static_cast<unsigned char>(line[i]) < 33) {
                    clean = false;
                    break;
                }
            }
            if (!clean) continue;
        } else {
            continue;
        }
        if (!seen.insert(line).second) continue;
        pinnedOrder_.push_back(line);
        if (pinnedOrder_.size() >= 10000) break;
    }
    syncPinnedOrder();
}

bool App::savePinnedOrder() {
    if (pinOrderPath_.empty()) return false;
    std::ostringstream f;
    for (const auto& key : pinnedOrder_) f << key << "\n";
    return writeTextFileUtf8(pinOrderPath_, f.str());
}

void App::syncPinnedOrder() {
    std::vector<std::string> defaults = defaultPinnedKeys();
    std::vector<std::string> next;
    if (!pinnedOrderCustom_) {
        next = std::move(defaults);
    } else {
        const std::unordered_set<std::string> valid(defaults.begin(), defaults.end());
        std::unordered_set<std::string> seen;
        next.reserve(defaults.size());
        for (const auto& key : pinnedOrder_) {
            if (valid.count(key) > 0 && seen.insert(key).second) next.push_back(key);
        }
        for (const auto& key : defaults) {
            if (seen.insert(key).second) next.push_back(key);
        }
    }
    const bool changed = next != pinnedOrder_;
    pinnedOrder_ = std::move(next);
    if (!pinnedOrderCustom_) return;
    if (pinnedOrder_.empty()) {
        pinnedOrderCustom_ = false;
        deleteUtf8File(pinOrderPath_);
    } else if (changed) {
        savePinnedOrder();
    }
}

void App::updatePinnedDrag() {
    if (!pinDragActive_) return;
    const float listTop = 270.f;
    const float listBottom = static_cast<float>(height_) - 74.f;
    const float rowH = 46.f;
    if (mouseY_ < listTop + 30.f) {
        pinnedScroll_ -= static_cast<float>(dt_) * 360.f;
    } else if (mouseY_ > listBottom - 30.f) {
        pinnedScroll_ += static_cast<float>(dt_) * 360.f;
    }
    pinnedScroll_ = clampf(pinnedScroll_, 0.f, pinnedMaxScroll_);
    if (pinnedOrder_.empty()) return;
    int target = static_cast<int>(
        std::floor((static_cast<float>(mouseY_) - listTop + pinnedScroll_) / rowH));
    target = std::clamp(target, 0, static_cast<int>(pinnedOrder_.size()) - 1);
    auto it = std::find(pinnedOrder_.begin(), pinnedOrder_.end(), pinDragKey_);
    if (it == pinnedOrder_.end()) return;
    const int current = static_cast<int>(it - pinnedOrder_.begin());
    if (target == current) return;
    pinnedOrder_.erase(it);
    target = std::clamp(target, 0, static_cast<int>(pinnedOrder_.size()));
    pinnedOrder_.insert(pinnedOrder_.begin() + target, pinDragKey_);
    pinnedOrderCustom_ = true;
    pinDragReordered_ = true;
}

void App::finishPinnedDrag(bool commit) {
    if (commit && pinDragActive_ && pinDragReordered_) {
        pinnedOrderCustom_ = true;
        savePinnedOrder();
    }
    pinDragKey_.clear();
    pinDragArmed_ = false;
    pinDragActive_ = false;
    pinDragReordered_ = false;
}

bool App::isPlaylistPinned(const std::string& key) const {
    return std::find(pinnedPlaylistKeys_.begin(), pinnedPlaylistKeys_.end(), key) !=
           pinnedPlaylistKeys_.end();
}

bool App::isTrackPinned(const std::string& yandexId) const {
    for (const auto& pin : pinnedTracks_) {
        if (pin.yandexId == yandexId) return true;
    }
    return false;
}

std::string App::coverUrlForTrack(int index) const {
    const int staticN = static_cast<int>(allTracks().size());
    if (index >= staticN) {
        const size_t d = static_cast<size_t>(index - staticN);
        return d < dynamicCoverUrls_.size() ? dynamicCoverUrls_[d] : std::string();
    }
    return index >= 0 && index < static_cast<int>(staticCoverUrls_.size())
               ? staticCoverUrls_[index]
               : std::string();
}

std::string App::playlistKey(const Playlist& pl) const {
    if (pl.liked) return pl.ownerUid + ":" + std::to_string(pl.kind);
    return std::to_string(pl.kind);
}

int App::accountPlaylistIndexForKey(const std::string& key) const {
    for (int i = 0; i < static_cast<int>(accountPlaylists_.size()); ++i) {
        if (playlistKey(accountPlaylists_[i]) == key) return i;
    }
    return -1;
}

void App::togglePlaylistPin(int playlistIndex) {
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const std::string key = playlistKey(accountPlaylists_[playlistIndex]);
    const auto it = std::find(pinnedPlaylistKeys_.begin(), pinnedPlaylistKeys_.end(), key);
    const bool wasPinned = it != pinnedPlaylistKeys_.end();
    if (wasPinned) {
        pinnedPlaylistKeys_.erase(it);
    } else if (pinnedPlaylistKeys_.size() < 5000) {
        pinnedPlaylistKeys_.push_back(key);
        pinnedEntering_.insert("P" + key);
    }
    toast(savePins() ? (wasPinned ? "Плейлист откреплён" : "Плейлист закреплён")
                     : "Не удалось сохранить закреплённое");
}

void App::toggleTrackPin(int trackIndex) {
    if (trackIndex < 0 || trackIndex >= trackCount()) return;
    const Track& t = track(trackIndex);
    if (t.yandexId.empty()) return;
    const auto it = std::find_if(pinnedTracks_.begin(), pinnedTracks_.end(),
                                 [&](const PinnedTrack& p) { return p.yandexId == t.yandexId; });
    const bool wasPinned = it != pinnedTracks_.end();
    if (wasPinned) {
        pinnedTracks_.erase(it);
    } else if (pinnedTracks_.size() < 5000) {
        PinnedTrack pin;
        pin.yandexId = t.yandexId;
        pin.title = t.title;
        pin.artist = t.artist;
        pin.coverUrl = coverUrlForTrack(trackIndex);
        pin.duration = std::max(1, t.duration);
        pinnedEntering_.insert("T" + pin.yandexId);
        pinnedTracks_.push_back(std::move(pin));
    }
    toast(savePins() ? (wasPinned ? "Трек откреплён" : "Трек закреплён")
                     : "Не удалось сохранить закреплённое");
}

void App::unpinPinnedPlaylist(int pinnedPos) {
    if (pinnedPos < 0 || pinnedPos >= static_cast<int>(pinnedPlaylistKeys_.size())) return;
    pinnedPlaylistKeys_.erase(pinnedPlaylistKeys_.begin() + pinnedPos);
    if (!savePins()) toast("Не удалось сохранить закреплённое");
}

void App::unpinPinnedTrack(int pinnedPos) {
    if (pinnedPos < 0 || pinnedPos >= static_cast<int>(pinnedTracks_.size())) return;
    pinnedTracks_.erase(pinnedTracks_.begin() + pinnedPos);
    if (!savePins()) toast("Не удалось сохранить закреплённое");
}

void App::openPinnedPlaylist(int pinnedPos) {
    if (pinnedPos < 0 || pinnedPos >= static_cast<int>(pinnedPlaylistKeys_.size())) return;
    const std::string key = pinnedPlaylistKeys_[pinnedPos];
    const int index = accountPlaylistIndexForKey(key);
    if (index < 0) {
        toast("Плейлист недоступен");
        return;
    }
    selectedPlaylist_ = index;
    Playlist& pl = accountPlaylists_[index];
    if (!pl.tracks.empty()) {
        pendingPinnedPlaylistPlay_ = false;
        startQueue(3, pl.tracks, pl.tracks[0]);
        return;
    }
    if (!hasAccount()) {
        toast("В плейлисте нет доступных треков");
        return;
    }
    pendingPinnedPlaylistPlay_ = true;
    pendingPinnedPlaylistKey_ = key;
    requestPlaylistTracks(index);
    toast("Загружаю плейлист…");
}

void App::cancelPendingPinnedPlay() {
    pendingPinnedPlaylistPlay_ = false;
    pendingPinnedPlaylistKey_.clear();
}

void App::playPinnedTrack(int pinnedPos) {
    if (pinnedPos < 0 || pinnedPos >= static_cast<int>(pinnedTracks_.size())) return;
    std::vector<int> ids;
    int target = -1;
    for (int i = 0; i < static_cast<int>(pinnedTracks_.size()); ++i) {
        const int index = indexForYandexId(pinnedTracks_[i].yandexId);
        if (index < 0) continue;
        ids.push_back(index);
        if (i == pinnedPos) target = index;
    }
    if (target < 0) {
        toast("Закреплённый трек недоступен");
        return;
    }
    startQueue(5, ids, target);
}

std::vector<int> App::allLikedIds() const {
    std::vector<int> ids;
    if (!accountLibraryLoaded_) return ids;
    for (const int i : accountLikedOrder_) {
        if (i < 0 || i >= trackCount() || i >= static_cast<int>(liked_.size()) || !liked_[i]) {
            continue;
        }
        ids.push_back(i);
    }
    return ids;
}

void App::toggleLikedPin() {
    const bool wasPinned = likedPinned_;
    likedPinned_ = !wasPinned;
    if (!wasPinned) pinnedEntering_.insert("L");
    toast(savePins() ? (wasPinned ? "«Мне нравится» откреплено" : "«Мне нравится» закреплено")
                     : "Не удалось сохранить закреплённое");
}

void App::playPinnedLiked() {
    const std::vector<int> ids = allLikedIds();
    if (ids.empty()) {
        toast("В «Мне нравится» пока нет треков");
        return;
    }
    startQueue(2, ids, ids[0]);
}

void App::toggleWavePin(int presetIndex) {
    if (presetIndex < 0 || presetIndex >= static_cast<int>(wavePresets_.size())) return;
    WavePreset& preset = wavePresets_[presetIndex];
    const bool wasPinned = preset.pinned;
    preset.pinned = !wasPinned;
    if (!wasPinned) pinnedEntering_.insert("W" + std::to_string(preset.id));
    toast(saveWavePresets() ? (wasPinned ? "Волна откреплена" : "Волна закреплена")
                            : "Не удалось сохранить закреплённое");
}

void App::openWavePreset(int presetIndex) {
    if (presetIndex < 0 || presetIndex >= static_cast<int>(wavePresets_.size())) return;
    const WavePreset preset = wavePresets_[presetIndex];
    prefs_ = preset.prefs;
    applyWavePrefs();
    goScreen(SCR_WAVE);
}

void App::deleteWavePreset(int presetIndex) {
    if (presetIndex < 0 || presetIndex >= static_cast<int>(wavePresets_.size())) return;
    wavePresets_.erase(wavePresets_.begin() + presetIndex);
    toast(saveWavePresets() ? "Волна удалена" : "Не удалось сохранить волны");
}

void App::beginWaveRemoval(int waveId) {
    bool exists = false;
    for (const auto& preset : wavePresets_) {
        if (preset.id == waveId) {
            exists = true;
            break;
        }
    }
    if (!exists) return;
    for (const auto& removal : removals_) {
        if (removal.kind == 0 && removal.id == waveId) return;
    }
    PendingRemoval removal;
    removal.kind = 0;
    removal.id = waveId;
    removals_.push_back(removal);
}

void App::beginPlaylistRemoval(const std::string& key) {
    if (accountPlaylistIndexForKey(key) < 0) return;
    for (const auto& removal : removals_) {
        if (removal.kind == 1 && removal.key == key) return;
    }
    PendingRemoval removal;
    removal.kind = 1;
    removal.key = key;
    removals_.push_back(std::move(removal));
}

float App::waveRemovalProgress(int waveId) const {
    for (const auto& removal : removals_) {
        if (removal.kind == 0 && removal.id == waveId) {
            return std::clamp(removal.progress, 0.f, 1.f);
        }
    }
    return 0.f;
}

float App::playlistRemovalProgress(const std::string& key) const {
    for (const auto& removal : removals_) {
        if (removal.kind == 1 && removal.key == key) {
            return std::clamp(removal.progress, 0.f, 1.f);
        }
    }
    return 0.f;
}

bool App::hasPendingPlaylistRemoval() const {
    for (const auto& removal : removals_) {
        if (removal.kind == 1) return true;
    }
    return false;
}

void App::removeAccountPlaylistLocal(int index) {
    if (index < 0 || index >= static_cast<int>(accountPlaylists_.size())) return;
    const std::string key = playlistKey(accountPlaylists_[index]);
    const bool removedSelected = selectedPlaylist_ == index;
    accountPlaylists_.erase(accountPlaylists_.begin() + index);
    auto eraseAt = [&](auto& values) {
        if (index < static_cast<int>(values.size())) values.erase(values.begin() + index);
    };
    eraseAt(playlistCoverUrls_);
    eraseAt(playlistCoverPaths_);
    eraseAt(playlistCoverLoaded_);
    eraseAt(playlistCoverTried_);
    eraseAt(playlistCoverQueued_);
    eraseAt(playlistCoverAttempts_);
    eraseAt(playlistCoverRetryAt_);
    for (int i = index; i < static_cast<int>(playlistCoverLoaded_.size()); ++i) {
        playlistCoverLoaded_[i] = 0;
        playlistCoverTried_[i] = 0;
        playlistCoverQueued_[i] = 0;
        if (i < static_cast<int>(playlistCoverPaths_.size())) playlistCoverPaths_[i].clear();
        if (i < static_cast<int>(playlistCoverAttempts_.size())) {
            playlistCoverAttempts_[i] = 0;
        }
        if (i < static_cast<int>(playlistCoverRetryAt_.size())) {
            playlistCoverRetryAt_[i] = 0.0;
        }
    }
    playlistLoading_ = false;
    playlistLoadingIndex_ = -1;
    ++playlistLoadGen_;
    if (selectedPlaylist_ == index) {
        selectedPlaylist_ = std::min(index, static_cast<int>(accountPlaylists_.size()) - 1);
    } else if (selectedPlaylist_ > index) {
        --selectedPlaylist_;
    }
    if (selectedPlaylist_ < 0) selectedPlaylist_ = 0;
    if (queueContext_ == 3) {
        if (queuePlaylistIndex_ == index) queuePlaylistIndex_ = -1;
        else if (queuePlaylistIndex_ > index) --queuePlaylistIndex_;
    }
    if (playlistMenuIndex_ == index) {
        playlistMenuPage_ = -1;
        playlistMenuIndex_ = -1;
        playlistMenuKey_.clear();
        playlistMenuClosing_ = false;
        playlistMenuAnim_ = 0.f;
    } else if (playlistMenuIndex_ > index) {
        --playlistMenuIndex_;
    }
    if (pendingPinnedPlaylistPlay_ && pendingPinnedPlaylistKey_ == key) {
        pendingPinnedPlaylistPlay_ = false;
        pendingPinnedPlaylistKey_.clear();
    }
    const auto pin = std::find(pinnedPlaylistKeys_.begin(), pinnedPlaylistKeys_.end(), key);
    if (pin != pinnedPlaylistKeys_.end()) {
        pinnedPlaylistKeys_.erase(pin);
        savePins();
    }
    if (removedSelected && screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
}

void App::updateRemovals(double dt) {
    if (playlistTrackGhost_.playlistIndex >= 0) {
        const float before = clampf(playlistTrackGhost_.progress, 0.f, 1.f) * 0.32f;
        playlistTrackGhost_.progress += static_cast<float>(dt) / 0.32f;
        const float after = clampf(playlistTrackGhost_.progress, 0.f, 1.f) * 0.32f;
        // The removed row fades away in place first; only then does the rest
        // of the list slide up, so two rows never visibly overlap.
        auto slideRemain = [](float elapsed) {
            const float p = clampf((elapsed - 0.05f) / 0.27f, 0.f, 1.f);
            return 1.f - p * p * (3.f - 2.f * p);
        };
        const float beforeRemain = slideRemain(before);
        const float afterRemain = slideRemain(after);
        const float scale = beforeRemain > 0.001f ? afterRemain / beforeRemain : 0.f;
        for (auto it = playlistRowOffsets_.begin(); it != playlistRowOffsets_.end();) {
            it->second *= scale;
            if (it->second < 0.35f) {
                it = playlistRowOffsets_.erase(it);
            } else {
                ++it;
            }
        }
        if (playlistTrackGhost_.progress >= 1.f) {
            playlistTrackGhost_ = TrackRemovalGhost{};
            playlistRowOffsets_.clear();
        }
    }
    bool removedPlaylist = false;
    for (auto it = removals_.begin(); it != removals_.end();) {
        it->progress += static_cast<float>(dt / 0.32);
        if (it->progress < 1.f) {
            ++it;
            continue;
        }
        const int kind = it->kind;
        const int id = it->id;
        const std::string key = it->key;
        it = removals_.erase(it);
        if (kind == 0) {
            for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
                if (wavePresets_[i].id == id) {
                    deleteWavePreset(i);
                    break;
                }
            }
        } else if (kind == 1) {
            const int playlistIndex = accountPlaylistIndexForKey(key);
            if (playlistIndex >= 0) {
                removeAccountPlaylistLocal(playlistIndex);
                removedPlaylist = true;
            }
        }
    }
    if ((removedPlaylist || libraryRefreshDeferred_) && !hasPendingPlaylistRemoval()) {
        libraryRefreshDeferred_ = false;
        if (accountLibraryLoaded_ && !likeToken_.empty()) requestAccountLibrary();
    }
}

void App::requestUpdateCheck(bool userInitiated) {
    if (updatePhase_ != UPDATE_IDLE) return;
    updateCheckNotify_ = userInitiated;
    if (userInitiated) updateStatus_.clear();
    updateAllowHttp_ = false;
    std::string apiUrl = "https://api.github.com/repos/rpstsup-ctrl/Ymaui/releases/latest";
#ifdef YMAUI_CONSOLE
    if (const char* overrideUrl = std::getenv("YMAUI_UPDATE_API_URL");
        overrideUrl && *overrideUrl) {
        apiUrl = overrideUrl;
        updateAllowHttp_ = apiUrl.rfind("http://", 0) == 0;
    }
#endif
    LikeJob job;
    job.waveOp = 100;
    job.gen = ++updateGen_;
    job.updateApiUrl = apiUrl;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    updatePhase_ = UPDATE_CHECKING;
}

void App::startUpdateDownload() {
    if (updatePhase_ != UPDATE_AVAILABLE) return;
    if (updateZipUrl_.empty() || updateShaUrl_.empty()) {
        toast("Ссылка на обновление не найдена");
        return;
    }
    const std::string updates = updateStorageDir(baseDir_);
    if (updates.empty()) {
        toast("Не удалось подготовить обновление");
        return;
    }
    updateZipPath_ =
        updates + "Ymaui-update-" + std::to_string(GetCurrentProcessId()) + ".zip";
    LikeJob job;
    job.waveOp = 101;
    job.gen = updateGen_;
    job.updateZipUrl = updateZipUrl_;
    job.updateShaUrl = updateShaUrl_;
    job.updateZipPath = updateZipPath_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    updatePhase_ = UPDATE_DOWNLOADING;
}

bool App::launchSelfUpdate() {
    updateError_.clear();
    const std::string updates = updateStorageDir(baseDir_);
    if (updates.empty()) {
        updateError_ = "Не удалось подготовить папку обновления";
        return false;
    }
    std::string installDir = baseDir_;
    while (installDir.size() > 3 &&
           (installDir.back() == '/' || installDir.back() == '\\')) {
        installDir.pop_back();
    }
    const std::string scriptPath =
        updates + "Ymaui-update-" + std::to_string(GetCurrentProcessId()) + ".ps1";
    std::string logPath = pinsStoragePath(baseDir_, "update.log");
    if (logPath.empty()) logPath = updates + "Ymaui-update.log";

    // The helper waits for this process to exit, verifies the extracted exe is
    // present, swaps all package files, and relaunches Ymaui. The old exe is
    // restored and relaunched if anything fails.
    std::string script = R"PS($ErrorActionPreference = 'Stop'
$log = __LOG__
function Write-UpdateLog([string]$m) {
    try {
        Add-Content -LiteralPath $log -Value ("[{0}] {1}" -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $m) -Encoding UTF8
    } catch {}
}
$oldPid = __OLD_PID__
$zip = __ZIP__
$install = __INSTALL__
$updates = __UPDATES__
$exe = Join-Path $install 'Ymaui.exe'
$stage = Join-Path $updates ('stage-' + [guid]::NewGuid().ToString('N'))
$backup = Join-Path $updates ('backup-' + [guid]::NewGuid().ToString('N') + '.exe')
$started = $false
try {
    Write-UpdateLog "waiting for process $oldPid"
    $deadline = (Get-Date).AddSeconds(120)
    while (Get-Process -Id $oldPid -ErrorAction SilentlyContinue) {
        if ((Get-Date) -gt $deadline) { throw 'the running app did not exit in time' }
        Start-Sleep -Milliseconds 150
    }
    Write-UpdateLog 'extracting update'
    New-Item -ItemType Directory -Force -Path $stage | Out-Null
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::ExtractToDirectory($zip, $stage)
    $newExe = Join-Path $stage 'Ymaui.exe'
    if (-not (Test-Path -LiteralPath $newExe -PathType Leaf)) {
        throw 'Ymaui.exe is missing from the update archive'
    }
    $probe = Start-Process -FilePath $newExe -ArgumentList '--selftest' -PassThru -Wait -WindowStyle Hidden
    if ($probe.ExitCode -ne 0) {
        throw 'the new version failed its self-test'
    }
    if (Test-Path -LiteralPath $exe -PathType Leaf) {
        Copy-Item -LiteralPath $exe -Destination $backup -Force
    }
    $stageRoot = (Resolve-Path -LiteralPath $stage).Path
    Get-ChildItem -LiteralPath $stageRoot -Recurse -File | ForEach-Object {
        $relative = $_.FullName.Substring($stageRoot.Length).TrimStart('\')
        if ($relative -ieq 'Ymaui.exe') { return }
        $destination = Join-Path $install $relative
        $parent = Split-Path -Parent $destination
        if (-not (Test-Path -LiteralPath $parent)) {
            New-Item -ItemType Directory -Path $parent -Force | Out-Null
        }
        Copy-Item -LiteralPath $_.FullName -Destination $destination -Force
    }
    Copy-Item -LiteralPath $newExe -Destination $exe -Force
    Write-UpdateLog 'files installed'
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.WorkingDirectory = $install
    $psi.UseShellExecute = $false
    $psi.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Normal
    [System.Diagnostics.Process]::Start($psi) | Out-Null
    $started = $true
    Write-UpdateLog 'new version started'
} catch {
    Write-UpdateLog ("failed: " + $_.Exception.Message)
    if (-not $started -and (Test-Path -LiteralPath $backup -PathType Leaf)) {
        try {
            Copy-Item -LiteralPath $backup -Destination $exe -Force
            Write-UpdateLog 'previous executable restored'
        } catch {
            Write-UpdateLog ("restore failed: " + $_.Exception.Message)
        }
    }
    if (-not $started) {
        try {
            if (Test-Path -LiteralPath $exe -PathType Leaf) {
                $psi = New-Object System.Diagnostics.ProcessStartInfo
                $psi.FileName = $exe
                $psi.WorkingDirectory = $install
                $psi.UseShellExecute = $false
                $psi.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Normal
                [System.Diagnostics.Process]::Start($psi) | Out-Null
            }
        } catch {
            Write-UpdateLog ("relaunch failed: " + $_.Exception.Message)
        }
    }
} finally {
    try { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue } catch {}
    try { Remove-Item -LiteralPath $zip -Force -ErrorAction SilentlyContinue } catch {}
    try { Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue } catch {}
    try { Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue } catch {}
}
)PS";
    auto replaceAll = [&](const std::string& from, const std::string& to) {
        size_t pos = 0;
        while ((pos = script.find(from, pos)) != std::string::npos) {
            script.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replaceAll("__LOG__", psQuoted(logPath));
    replaceAll("__OLD_PID__", std::to_string(GetCurrentProcessId()));
    replaceAll("__ZIP__", psQuoted(updateZipPath_));
    replaceAll("__INSTALL__", psQuoted(installDir));
    replaceAll("__UPDATES__", psQuoted(updates));

    std::string scriptBytes = "\xEF\xBB\xBF";
    scriptBytes += script;
    if (!writeTextFileUtf8(scriptPath, scriptBytes)) {
        updateError_ = "Не удалось записать установщик обновления";
        return false;
    }

    wchar_t systemRoot[512]{};
    const DWORD rootLen =
        GetEnvironmentVariableW(L"SystemRoot", systemRoot, static_cast<DWORD>(std::size(systemRoot)));
    std::wstring powershell = L"powershell.exe";
    if (rootLen && rootLen < std::size(systemRoot)) {
        powershell.assign(systemRoot, rootLen);
        powershell += L"\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";
    }
    std::wstring command = L"\"" + powershell +
                           L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" +
                           utf8ToWide(scriptPath) + L"\"";
    std::vector<wchar_t> commandLine(command.begin(), command.end());
    commandLine.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startup, &process)) {
        updateError_ = "Не удалось запустить установщик (код " +
                       std::to_string(GetLastError()) + ")";
        DeleteFileW(utf8ToWide(scriptPath).c_str());
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void App::createWaveDraft() {
    const bool any = waveDraft_.act >= 0 || waveDraft_.chr >= 0 || waveDraft_.mood >= 0 ||
                     waveDraft_.lang >= 0;
    if (!any) {
        toast("Выберите хотя бы одну настройку волны");
        return;
    }
    if (wavePresets_.size() >= 200) {
        toast("Слишком много заготовок волны");
        return;
    }
    WavePreset preset;
    preset.id = nextWavePresetId_++;
    preset.prefs = waveDraft_;
    preset.title = waveTitleFor(waveDraft_);
    preset.color = std::clamp(waveDraftColor_, 0, 7);
    const std::string title = preset.title;
    const int color = preset.color;
    wavePresets_.push_back(std::move(preset));
    const bool saved = saveWavePresets();
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] preset color=%d title='%s' saved=%d\n", color, title.c_str(),
                 saved ? 1 : 0);
#endif
    dismissAddDialog();
    toast(saved ? "Волна «" + title + "» создана" : "Не удалось сохранить волну");
}

void App::openWaveRename(int presetIndex) {
    if (presetIndex < 0 || presetIndex >= static_cast<int>(wavePresets_.size())) return;
    waveRenameId_ = wavePresets_[presetIndex].id;
    waveRenameText_ = wavePresets_[presetIndex].title;
    waveRenameOpen_ = true;
    waveRenameClosing_ = false;
    waveRenameAnim_ = 0.f;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    searchFocused_ = false;
}

void App::closeWaveRename() {
    if (waveRenameOpen_) waveRenameClosing_ = true;
}

void App::submitWaveRename() {
    if (!waveRenameOpen_) return;
    const std::string clean = trimSpaces(waveRenameText_);
    if (clean.empty()) {
        toast("Введите название волны");
        return;
    }
    if (utf8Count(clean) > 40) {
        toast("Название волны — до 40 символов");
        return;
    }
    bool found = false;
    for (auto& preset : wavePresets_) {
        if (preset.id == waveRenameId_) {
            preset.title = clean;
            found = true;
            break;
        }
    }
    if (!found) {
        toast("Волна не найдена");
        closeWaveRename();
        return;
    }
    const bool saved = saveWavePresets();
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] rename id=%d title='%s' saved=%d\n", waveRenameId_,
                 clean.c_str(), saved ? 1 : 0);
#endif
    closeWaveRename();
    toast(saved ? "Волна переименована" : "Не удалось сохранить название");
}

void App::closeTrackMenu() {
    if (trackMenuIndex_ < 0 && !newPlaylistOpen_) return;
    trackMenuClosing_ = true;
}

void App::closePlaylistMenu() {
    if (playlistMenuPage_ < 0) return;
    playlistMenuClosing_ = true;
}

void App::dismissAddDialog() {
    if (addDialogMode_ == 0) return;
    addDialogClosing_ = true;
}

void App::dismissContextMenu() {
    if (!contextMenuOpen_) return;
    contextMenuOpen_ = false;
}

bool App::anyOverlayClosing() const {
    return trackMenuClosing_ || playlistMenuClosing_ || addDialogClosing_ ||
           waveRenameClosing_ ||
           (contextMenuKind_ != 0 && !contextMenuOpen_);
}

void App::scheduleTrackCoverRetry(int index) {
    if (index < 0 || index >= trackCount()) return;
    if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 0;
    if (index >= static_cast<int>(coverAttempts_.size()) ||
        index >= static_cast<int>(coverRetryAt_.size())) {
        if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
        return;
    }
    static constexpr double kRetryDelays[] = {2.0, 5.0, 10.0, 20.0};
    constexpr int kRetryCount = static_cast<int>(sizeof(kRetryDelays) / sizeof(kRetryDelays[0]));
    const int failed = ++coverAttempts_[index];
    if (failed > kRetryCount) {
        coverTried_[index] = 1;
        coverRetryAt_[index] = 0.0;
        return;
    }
    coverRetryAt_[index] = now_ + kRetryDelays[failed - 1];
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[cover] retry track=%s attempt=%d in %.0fs\n",
                 track(index).yandexId.c_str(), failed, kRetryDelays[failed - 1]);
#endif
}

void App::ensureCover(int index) {
    if (!renderer_ || renderer_->suspended() || index < 0 || index >= trackCount()) return;
    drainEvictedCovers();
    if (index < static_cast<int>(coverTried_.size()) && coverTried_[index]) return;
    if (renderer_->hasCoverImage(index)) return;
    const int staticN = static_cast<int>(allTracks().size());
    if (index < staticN) {
        if (index >= static_cast<int>(staticCoverUrls_.size()) ||
            index >= static_cast<int>(staticCoverPaths_.size()) ||
            index >= static_cast<int>(staticCoverQueued_.size())) {
            return;
        }
        if (!staticCoverUrls_[index].empty()) {
            if (staticCoverPaths_[index].empty()) {
                const std::string cached = liveTrackCoverPath(baseDir_, track(index).yandexId);
                if (fileExistsUtf8(cached)) staticCoverPaths_[index] = cached;
            }
            if (index < static_cast<int>(coverRetryAt_.size()) && coverRetryAt_[index] > now_) return;
            if (!staticCoverPaths_[index].empty()) {
                if (renderer_->loadCoverImage(index, staticCoverPaths_[index])) {
                    if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
                    if (index < static_cast<int>(coverAttempts_.size())) coverAttempts_[index] = 0;
                    return;
                }
                deleteUtf8File(staticCoverPaths_[index]);
                staticCoverPaths_[index].clear();
                staticCoverQueued_[index] = 0;
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[cover] unreadable track=%s, scheduling retry\n",
                             track(index).yandexId.c_str());
#endif
                scheduleTrackCoverRetry(index);
                return;
            }
            if (!staticCoverQueued_[index]) {
                queueCoverDownload(index, staticCoverUrls_[index],
                                   liveTrackCoverPath(baseDir_, track(index).yandexId), false);
                staticCoverQueued_[index] = 1;
            }
            return;
        }
        if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
        renderer_->loadCoverImage(index, baseDir_ + "assets/covers/" + allTracks()[index].id + ".jpg");
        return;
    }
    const size_t d = static_cast<size_t>(index - staticN);
    if (d >= dynamicCoverPaths_.size()) return;
    if (dynamicCoverPaths_[d].empty()) {
        const std::string cached = liveTrackCoverPath(baseDir_, track(index).yandexId);
        if (fileExistsUtf8(cached)) dynamicCoverPaths_[d] = cached;
    }
    if (index < static_cast<int>(coverRetryAt_.size()) && coverRetryAt_[index] > now_) return;
    if (!dynamicCoverPaths_[d].empty()) {
        if (renderer_->loadCoverImage(index, dynamicCoverPaths_[d])) {
            if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
            if (index < static_cast<int>(coverAttempts_.size())) coverAttempts_[index] = 0;
            return;
        }
        // A broken cached image (or a transient texture failure) must not stick forever.
        deleteUtf8File(dynamicCoverPaths_[d]);
        dynamicCoverPaths_[d].clear();
        if (d < dynamicCoverQueued_.size()) dynamicCoverQueued_[d] = 0;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] unreadable track=%s, scheduling retry\n",
                     track(index).yandexId.c_str());
#endif
        scheduleTrackCoverRetry(index);
        return;
    }
    if (d < dynamicCoverUrls_.size() && !dynamicCoverUrls_[d].empty()) {
        if (d < dynamicCoverQueued_.size() && !dynamicCoverQueued_[d]) {
            queueCoverDownload(index, dynamicCoverUrls_[d],
                               liveTrackCoverPath(baseDir_, track(index).yandexId), false);
            dynamicCoverQueued_[d] = 1;
        }
    } else if (index < static_cast<int>(coverTried_.size())) {
        coverTried_[index] = 1;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] no url for track=%s\n", track(index).yandexId.c_str());
#endif
    }
}

void App::drainEvictedCovers() {
    if (!renderer_ || renderer_->suspended()) return;
    int slot = -1;
    while (renderer_->popEvictedCoverSlot(slot)) {
        if (slot >= 0 && slot < static_cast<int>(coverTried_.size())) coverTried_[slot] = 0;
    }
}

void App::prefetchCovers() {
    if (!renderer_ || renderer_->suspended()) return;
    drainEvictedCovers();
    auto ready = [&](int id) {
        return id >= 0 && id < trackCount() && id < static_cast<int>(coverTried_.size()) &&
               coverTried_[id];
    };
    int one = -1;
    if (screen_ == SCR_WAVE) {
        const int candidates[4] = {
            current_,
            queue_.empty() ? -1 : queue_[(queueIndex_ + static_cast<int>(queue_.size()) - 1) %
                                         static_cast<int>(queue_.size())],
            queue_.empty() ? -1 : queue_[(queueIndex_ + 1) % static_cast<int>(queue_.size())],
            queue_.empty() ? -1 : queue_[(queueIndex_ + 2) % static_cast<int>(queue_.size())],
        };
        for (int id : candidates) {
            if (!ready(id)) {
                one = id;
                break;
            }
        }
        if (one >= 0) ensureCover(one);
        return;
    }
    if (lastListTop_ < 0.f) return;
    std::vector<int> ids;
    if (screen_ == SCR_LIKED) {
        ids = visibleLikedIds();
    } else if (screen_ == SCR_PLAYLIST) {
        const auto& playlists = playlistsNow();
        if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
        ids = playlists[selectedPlaylist_].tracks;
    } else {
        return;
    }
    const float rowH = 58.f;
    const float viewBottom = static_cast<float>(height_) - 92.f;
    const int first = std::max(0, static_cast<int>(std::floor((scroll_ - lastListTop_) / rowH)));
    const int last =
        static_cast<int>(std::ceil((scroll_ + viewBottom - lastListTop_) / rowH));
    for (int i = last + 1; i < static_cast<int>(ids.size()) && i <= last + 12; ++i) {
        if (!ready(ids[i])) {
            ensureCover(ids[i]);
            return;
        }
    }
    for (int i = first - 1; i >= 0 && i >= first - 6 && i < static_cast<int>(ids.size()); --i) {
        if (!ready(ids[i])) {
            ensureCover(ids[i]);
            return;
        }
    }
}

void App::likeWorkerMain() {
    for (;;) {
        LikeJob job;
        std::string token;
        {
            std::unique_lock<std::mutex> lock(likeMutex_);
            likeCv_.wait(lock, [&] { return likeQuit_ || !likeJobs_.empty(); });
            if (likeQuit_) return;
            token = likeToken_;
            job = likeJobs_.front();
            likeJobs_.pop_front();
        }
        LikeOutcome out;
        out.index = job.index;
        out.target = job.target;
        out.gen = job.gen;
        out.refresh = job.refresh;
        out.waveOp = job.waveOp;
        out.playlistKind = job.playlistKind;
        out.playlistKey = job.playlistKey;
        out.playlistTitle = job.playlistTitle;
        out.trackId = job.trackId;
        out.fromIndex = job.fromIndex;
        out.toIndex = job.toIndex;
        if (job.waveOp != 0) {
            YandexWaveResult wr;
            if (job.waveOp == 1) {
                out.ok = yandexWaveNewSession(token, job.waveSeeds, wr, out.error);
            } else if (job.waveOp == 2) {
                out.ok = yandexWaveNextTracks(token, job.waveSessionId, wr, out.error);
            } else if (job.waveOp == 3) {
                out.ok = yandexWaveSendFeedback(token, job.waveSessionId, job.waveFeedback,
                                                out.error);
            } else if (job.waveOp == 4) {
                out.ok = yandexValidateToken(job.authToken, out.accountUid, out.accountName,
                                             out.error);
            } else if (job.waveOp == 5) {
                out.ok = yandexDownloadCover(job.coverUrl, job.coverPath, out.error);
            } else if (job.waveOp == 6) {
                out.ok = yandexFetchAccountLibrary(token, out.library, out.error);
            } else if (job.waveOp == 7) {
                out.ok = yandexFetchPlaylistTracks(token, job.playlistUid, job.playlistKind,
                                                   out.playlistTracks, &out.revision, out.error);
            } else if (job.waveOp == 8) {
                int kind = 0;
                long long revision = 0;
                out.ok = yandexCreatePlaylist(token, job.playlistUid, job.playlistTitle, kind,
                                              revision, out.error);
                out.createdKind = kind;
                out.revision = revision;
                if (out.ok && !job.trackId.empty()) {
                    long long newRevision = revision;
                    out.ok = yandexAddTrackToPlaylist(token, job.playlistUid, kind, revision,
                                                      job.trackId, newRevision, out.error);
                    out.revision = newRevision;
                }
            } else if (job.waveOp == 9) {
                long long newRevision = job.revision;
                out.ok = yandexAddTrackToPlaylist(token, job.playlistUid, job.playlistKind,
                                                  job.revision, job.trackId, newRevision, out.error);
                out.revision = newRevision;
            } else if (job.waveOp == 10) {
                out.ok = yandexSetTrackDislike(token, job.trackId, job.target, out.error);
            } else if (job.waveOp == 11) {
                out.ok = yandexSearchTracks(token, job.query, out.searchTracks, out.error);
            } else if (job.waveOp == 12) {
                out.ok = yandexRemoveTrackFromPlaylist(token, job.playlistUid, job.playlistKind,
                                                       job.trackId, out.revision, out.error);
            } else if (job.waveOp == 13) {
                out.ok = yandexRenamePlaylist(token, job.playlistUid, job.playlistKind,
                                              job.playlistTitle, out.error);
            } else if (job.waveOp == 14) {
                out.ok = yandexDeletePlaylist(token, job.playlistUid, job.playlistKind,
                                              out.error);
            } else if (job.waveOp == 15) {
                long long newRevision = job.revision;
                out.ok = yandexMoveTrackInPlaylist(token, job.playlistUid, job.playlistKind,
                                                   job.revision, job.fromIndex, job.toIndex,
                                                   job.trackId, newRevision, out.error);
                out.revision = newRevision;
            } else if (job.waveOp == 16) {
                out.ok = yandexRemovePlaylistLike(token, job.playlistUid, job.playlistOwnerUid,
                                                  job.playlistKind, out.error);
            } else if (job.waveOp == 102) {
                out.ok = yandexDeviceCode(kYandexOAuthClientId, out.deviceCode, out.userCode,
                                          out.verificationUrl, out.pollInterval, out.expiresIn,
                                          out.error);
            } else if (job.waveOp == 103) {
                int interval = job.pollInterval;
                out.ok = yandexDeviceToken(kYandexOAuthClientId, kYandexOAuthClientSecret,
                                           job.deviceCode, out.loginToken, out.pending, interval,
                                           out.error);
                out.pollInterval = interval;
            } else if (job.waveOp == 100) {
                out.ok = ymauiFetchLatestRelease(job.updateApiUrl, out.updateTag,
                                                 out.updateZipUrl, out.updateShaUrl, out.error);
            } else if (job.waveOp == 101) {
                out.ok = ymauiDownloadUpdate(job.updateZipUrl, job.updateShaUrl,
                                             job.updateZipPath, out.error);
            }
            out.query = job.query;
            if (job.waveOp == 1 || job.waveOp == 2) {
                out.waveSessionId = wr.sessionId.empty() ? job.waveSessionId : wr.sessionId;
                out.waveBatchId = wr.batchId;
                out.waveName = wr.name;
                out.waveSeeds = wr.seeds;
                out.waveTracks = std::move(wr.tracks);
            }
        } else if (job.refresh) {
            out.ok = yandexFetchLikedTrackIds(token, out.likedIds, out.error);
        } else {
            out.ok = yandexSetTrackLike(token, job.trackId, job.target, out.error);
        }
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            likeOutcomes_.push_back(std::move(out));
        }
    }
}

int App::indexForYandexId(const std::string& yandexId) const {
    const auto& all = allTracks();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        if (all[i].yandexId == yandexId) return i;
    }
    const auto it = dynamicByYandexId_.find(yandexId);
    return it == dynamicByYandexId_.end() ? -1 : it->second;
}

std::vector<int> App::visibleLikedIds() const {
    std::vector<int> ids;
    if (!accountLibraryLoaded_) return ids;
    const bool useFilter = filter_ > 0 && filter_ < static_cast<int>(likedFilters_.size());
    const uint32_t filterBit =
        useFilter ? (1u << static_cast<uint32_t>(filter_ - 1)) : 0u;
    for (const int i : accountLikedOrder_) {
        if (i < 0 || i >= trackCount() || i >= static_cast<int>(liked_.size()) || !liked_[i]) {
            continue;
        }
        if (useFilter) {
            const auto it = likedFilterMasks_.find(track(i).yandexId);
            if (it == likedFilterMasks_.end() || (it->second & filterBit) == 0) continue;
        }
        if (trackMatchesQuery(track(i), query_)) ids.push_back(i);
    }
    return ids;
}

int App::ensureLiveTrack(const YandexWaveTrack& wt) {
    const int existing = indexForYandexId(wt.id);
    if (existing >= 0) {
        if (wt.hue >= 0.f) hueEnergyOverrides_[existing] = {wt.hue, wt.energy};
        const int staticN = static_cast<int>(allTracks().size());
        if (existing >= staticN && !wt.coverUrl.empty()) {
            const size_t d = static_cast<size_t>(existing - staticN);
            if (d < dynamicCoverUrls_.size() && dynamicCoverUrls_[d].empty()) {
                dynamicCoverUrls_[d] = wt.coverUrl;
            }
        } else if (existing < staticN && !wt.coverUrl.empty() &&
                   existing < static_cast<int>(staticCoverUrls_.size()) &&
                   staticCoverUrls_[existing].empty()) {
            staticCoverUrls_[existing] = wt.coverUrl;
            if (existing < static_cast<int>(coverTried_.size())) coverTried_[existing] = 0;
            if (existing < static_cast<int>(coverAttempts_.size())) coverAttempts_[existing] = 0;
            if (existing < static_cast<int>(coverRetryAt_.size())) coverRetryAt_[existing] = 0.0;
            if (existing < static_cast<int>(staticCoverQueued_.size())) {
                staticCoverQueued_[existing] = 0;
            }
            if (existing < static_cast<int>(staticCoverPaths_.size())) {
                staticCoverPaths_[existing].clear();
            }
        }
        return existing;
    }
    // Slots 770..3799 belong to runtime tracks; liked/playlist/icon art starts at 3800.
    if (dynamicTracks_.size() >= 3000) return -1;
    const int staticN = static_cast<int>(allTracks().size());
    Track t;
    t.id = "live_" + wt.id;
    t.yandexId = wt.id;
    t.title = wt.title.empty() ? "Без названия" : wt.title;
    t.artist = wt.artist.empty() ? "Яндекс Музыка" : wt.artist;
    t.duration = std::max(1, wt.durationMs / 1000);
    t.art = ART_ORB;
    t.pal = moodPalette(0);
    t.hue = wt.hue;
    t.energy = wt.energy;
    const int index = staticN + static_cast<int>(dynamicTracks_.size());
    dynamicTracks_.push_back(std::move(t));
    dynamicCoverPaths_.push_back(wt.coverPath);
    dynamicCoverUrls_.push_back(wt.coverUrl);
    dynamicCoverQueued_.push_back(0);
    dynamicByYandexId_[wt.id] = index;
    liked_.push_back(wt.liked ? 1 : 0);
    coverTried_.push_back(0);
    coverAttempts_.push_back(0);
    coverRetryAt_.push_back(0.0);
    if (wt.hue >= 0.f) hueEnergyOverrides_[index] = {wt.hue, wt.energy};
    return index;
}

std::vector<std::string> App::waveSeedsFromPrefs() const {
    static const char* activities[] = {
        "activity:wake-up", "activity:road-trip", "activity:work-background",
        "activity:workout", "activity:fall-asleep",
    };
    static const char* diversity[] = {
        "settingDiversity:favorite", "settingDiversity:discover", "settingDiversity:popular",
    };
    static const char* moods[] = {
        "settingMoodEnergy:active", "settingMoodEnergy:fun", "settingMoodEnergy:calm",
        "settingMoodEnergy:sad",
    };
    static const char* languages[] = {
        "settingLanguage:russian", "settingLanguage:not-russian", "settingLanguage:without-words",
    };
    std::vector<std::string> seeds{"user:onyourwave"};
    if (prefs_.act >= 0 && prefs_.act < 5) seeds.emplace_back(activities[prefs_.act]);
    if (prefs_.chr >= 0 && prefs_.chr < 3) seeds.emplace_back(diversity[prefs_.chr]);
    if (prefs_.mood >= 0 && prefs_.mood < 4) seeds.emplace_back(moods[prefs_.mood]);
    if (prefs_.lang >= 0 && prefs_.lang < 3) seeds.emplace_back(languages[prefs_.lang]);
    return seeds;
}

void App::queueWaveFeedback(const std::string& type, int index, double played, double total) {
    if (!waveSessionActive_ || waveSessionId_.empty() || queueContext_ != 0 || index < 0) return;
    const auto it = waveTrackBatch_.find(index);
    if (it == waveTrackBatch_.end() || it->second.empty()) return;
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    YandexWaveFeedback fb;
    fb.type = type;
    fb.trackId = track(index).yandexId;
    fb.batchId = it->second;
    fb.from = "user:onyourwave";
    fb.playedSeconds = played;
    fb.totalSeconds = total;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 3;
        job.waveSessionId = waveSessionId_;
        job.waveFeedback = fb;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::noteWavePlaybackStarted() {
    if (queueContext_ != 0 || !waveSessionActive_) return;
    if (waveStarted_.insert(current_).second) queueWaveFeedback("trackStarted", current_);
}

void App::requestWaveSession(bool userRequest, bool keepPlaying) {
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    if (userRequest && queueContext_ == 0 && waveSessionActive_ && waveStarted_.count(current_)) {
        queueWaveFeedback("skip", current_, progress_, currentDuration());
        waveStarted_.erase(current_);
    }
    const unsigned long long gen = ++waveNewGen_;
    ++waveNextGen_;
    waveCreating_ = true;
    waveFetching_ = false;
    waveRequestUser_ = userRequest;
    waveRequestPlaying_ = keepPlaying;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    hasSavedWave_ = false;
    savedWaveQueue_.clear();
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 1;
        job.gen = gen;
        job.waveSeeds = waveSeedOverride_.empty() ? waveSeedsFromPrefs() : waveSeedOverride_;
        likeJobs_.push_back(std::move(job));
    }
    waveSeedOverride_.clear();
    likeCv_.notify_one();
}

void App::requestWaveNext(bool urgent) {
    if (queueContext_ != 0 || !waveSessionActive_ || waveSessionId_.empty()) return;
    if (waveFetching_ || waveCreating_ || likeToken_.empty() || !likeWorker_.joinable()) return;
    if (now_ < waveNextAt_) return;
    if (!urgent && now_ - waveNextAt_ < 1.8) return;
    waveFetching_ = true;
    waveNextAt_ = now_;
    const unsigned long long gen = ++waveNextGen_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 2;
        job.gen = gen;
        job.waveSessionId = waveSessionId_;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyWaveSession(const LikeOutcome& outcome) {
    if (!outcome.ok || outcome.waveSessionId.empty()) return;
    if (!waveRequestUser_ && (queueContext_ != 0 || audioState_ != AUDIO_EMPTY || audioTrack_ >= 0 ||
                              playing_)) {
        waveSessionActive_ = false;
        return;
    }
    std::vector<int> ids;
    for (const auto& wt : outcome.waveTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || containsInt(ids, idx)) continue;
        ids.push_back(idx);
        waveTrackBatch_[idx] = wt.batchId.empty() ? outcome.waveBatchId : wt.batchId;
    }
    if (ids.empty()) {
        waveSessionActive_ = false;
        return;
    }
    waveSessionActive_ = true;
    waveSessionId_ = outcome.waveSessionId;
    waveName_ = outcome.waveName.empty() ? "Моя волна" : outcome.waveName;
    waveSeeds_ = outcome.waveSeeds.empty() ? waveSeedsFromPrefs() : outcome.waveSeeds;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] session name='%s' tracks=%zu seeds=%zu first=%d id=%s\n",
                 waveName_.c_str(), ids.size(), waveSeeds_.size(), ids[0],
                 track(ids[0]).yandexId.c_str());
#endif
    waveCreating_ = false;
    waveFetching_ = false;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    waveNextAt_ = -10.0;
    ++waveNextGen_;
    hasSavedWave_ = false;
    savedWaveQueue_.clear();
    waveStarted_.clear();
    waveTrackBatch_.clear();
    for (const auto& wt : outcome.waveTracks) {
        const int idx = indexForYandexId(wt.id);
        if (idx >= 0) waveTrackBatch_[idx] = wt.batchId.empty() ? outcome.waveBatchId : wt.batchId;
    }
    queueContext_ = 0;
    repeatTrack_ = false;
    queue_ = ids;
    queueIndex_ = 0;
    current_ = queue_[0];
    progress_ = 0.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    if (waveRequestUser_) {
        playing_ = waveRequestPlaying_;
        beginAudio(current_, playing_);
    }
}

void App::appendWaveBatch(const std::vector<YandexWaveTrack>& tracks) {
    int added = 0;
    for (const auto& wt : tracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || containsInt(queue_, idx)) continue;
        queue_.push_back(idx);
        waveTrackBatch_[idx] = wt.batchId.empty() ? std::string() : wt.batchId;
        ++added;
    }
    if (added == 0) {
        waveNextAt_ = now_ + 1.2;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] appended=0 (all duplicates) queue=%zu\n", queue_.size());
#endif
        return;
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] appended=%d queue=%zu remaining=%zu\n", added, queue_.size(),
                 queue_.size() - static_cast<size_t>(queueIndex_ + 1));
#endif
    if (!wavePendingAdvance_) return;
    const bool autoAdv = wavePendingAdvanceAuto_;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    if (queueIndex_ + 1 >= static_cast<int>(queue_.size())) return;
    ++queueIndex_;
    current_ = queue_[queueIndex_];
    progress_ = 0.0;
    if (autoAdv) playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::saveWaveForSource() {
    if (queueContext_ != 0 || !waveSessionActive_ || hasWaveSource() || queue_.empty()) return;
    hasSavedWave_ = true;
    savedWaveQueue_ = queue_;
    savedWaveIndex_ = queueIndex_ + 1;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] save for source: queue=%zu resume=%d\n", queue_.size(),
                 savedWaveIndex_);
#endif
    if (waveStarted_.erase(current_)) queueWaveFeedback("skip", current_, progress_, currentDuration());
}

bool App::resumeSavedWave() {
    if (!hasSavedWave_ || savedWaveQueue_.empty() || !waveSessionActive_) return false;
    hasSavedWave_ = false;
    queueContext_ = 0;
    queue_ = savedWaveQueue_;
    savedWaveQueue_.clear();
    progress_ = 0.0;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    waveNextAt_ = -10.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    if (savedWaveIndex_ >= 0 && savedWaveIndex_ < static_cast<int>(queue_.size())) {
        queueIndex_ = savedWaveIndex_;
        current_ = queue_[queueIndex_];
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] resume: queue=%zu index=%d current=%d\n", queue_.size(),
                     queueIndex_, current_);
#endif
        beginAudio(current_, playing_);
    } else {
        queueIndex_ = static_cast<int>(queue_.size()) - 1;
        current_ = queue_[queueIndex_];
        wavePendingAdvance_ = true;
        wavePendingAdvanceAuto_ = false;
        audio_.stop();
        audioState_ = AUDIO_EMPTY;
        audioTrack_ = -1;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] resume at end: queue=%zu, requesting next batch\n",
                     queue_.size());
#endif
        requestWaveNext(true);
    }
    return true;
}

const std::vector<Playlist>& App::playlistsNow() const {
    return accountPlaylists_;
}

std::vector<std::string> App::likedFilterNamesNow() const {
    if (likedFilters_.empty()) return {"Всё"};
    std::vector<std::string> names;
    names.reserve(likedFilters_.size());
    for (const auto& filter : likedFilters_) names.push_back(filter.name);
    return names;
}

void App::applyLikedFilters(const std::vector<YandexTrackFilter>& incoming) {
    std::string activeId;
    if (filter_ >= 0 && filter_ < static_cast<int>(likedFilters_.size())) {
        activeId = likedFilters_[filter_].id;
    }
    const YandexTrackFilter* all = nullptr;
    for (const auto& filter : incoming) {
        if (filter.id == "all") {
            all = &filter;
            break;
        }
    }
    std::vector<YandexTrackFilter> selected;
    if (all && incoming.size() >= 3) {
        selected.push_back(*all);
        for (const auto& filter : incoming) {
            if (filter.id == "all" || filter.trackIds.size() < 8) continue;
            if (selected.size() >= 8) break;
            selected.push_back(filter);
        }
    }
    if (selected.size() < 3) {
        selected.clear();
        YandexTrackFilter fallback;
        fallback.id = "all";
        fallback.name = "Всё";
        selected.push_back(std::move(fallback));
    }
    likedFilters_ = std::move(selected);
    likedFilterMasks_.clear();
    for (size_t i = 1; i < likedFilters_.size(); ++i) {
        const uint32_t bit = 1u << static_cast<uint32_t>(i - 1);
        for (const std::string& id : likedFilters_[i].trackIds) likedFilterMasks_[id] |= bit;
    }
    filter_ = 0;
    for (size_t i = 0; i < likedFilters_.size(); ++i) {
        if (likedFilters_[i].id == activeId) {
            filter_ = static_cast<int>(i);
            break;
        }
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] filters=%zu active=%d\n", likedFilters_.size(), filter_);
#endif
}

void App::openPlaylist(int index) {
    const auto& playlists = playlistsNow();
    if (index < 0 || index >= static_cast<int>(playlists.size())) return;
    cancelPendingPinnedPlay();
    if (selectedPlaylist_ != index) {
        playlistTrackGhost_ = TrackRemovalGhost{};
        playlistRowOffsets_.clear();
    }
    selectedPlaylist_ = index;
    goScreen(SCR_PLAYLIST);
    if (accountLibraryLoaded_ && index < static_cast<int>(accountPlaylists_.size())) {
        requestPlaylistTracks(index);
    }
}

void App::queueCoverDownload(int index, const std::string& url, const std::string& path,
                             bool playlist) {
    if (!likeWorker_.joinable() || url.empty() || path.empty()) return;
    LikeJob job;
    job.waveOp = 5;
    job.index = playlist ? -1 - index : index;
    if (playlist && index >= 0 && index < static_cast<int>(accountPlaylists_.size())) {
        job.playlistKind = accountPlaylists_[index].kind;
        job.playlistKey = playlistKey(accountPlaylists_[index]);
        job.playlistUid = accountPlaylists_[index].ownerUid.empty()
                              ? accountUid_
                              : accountPlaylists_[index].ownerUid;
    }
    job.coverUrl = url;
    job.coverPath = path;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::schedulePlaylistCoverRetry(int index) {
    if (index < 0 || index >= static_cast<int>(playlistCoverTried_.size())) return;
    playlistCoverTried_[index] = 0;
    if (index >= static_cast<int>(playlistCoverAttempts_.size()) ||
        index >= static_cast<int>(playlistCoverRetryAt_.size())) {
        playlistCoverTried_[index] = 1;
        return;
    }
    static constexpr double kRetryDelays[] = {2.0, 5.0, 10.0, 20.0};
    constexpr int kRetryCount = static_cast<int>(sizeof(kRetryDelays) / sizeof(kRetryDelays[0]));
    const int failed = ++playlistCoverAttempts_[index];
    if (failed > kRetryCount) {
        playlistCoverTried_[index] = 1;
        playlistCoverRetryAt_[index] = 0.0;
        return;
    }
    playlistCoverRetryAt_[index] = now_ + kRetryDelays[failed - 1];
#ifdef YMAUI_CONSOLE
    const int kind = index < static_cast<int>(accountPlaylists_.size())
                         ? accountPlaylists_[index].kind
                         : 0;
    std::fprintf(stderr, "[cover] retry playlist kind=%d attempt=%d in %.0fs\n", kind, failed,
                 kRetryDelays[failed - 1]);
#endif
}

void App::ensurePlaylistCover(int index) {
    if (!accountLibraryLoaded_ || index < 0 ||
        index >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    if (!renderer_ || renderer_->suspended()) return;
    const size_t n = accountPlaylists_.size();
    if (playlistCoverUrls_.size() < n) {
        playlistCoverUrls_.resize(n);
        playlistCoverPaths_.resize(n);
        playlistCoverTried_.resize(n, 0);
        playlistCoverQueued_.resize(n, 0);
        playlistCoverLoaded_.resize(n, 0);
        playlistCoverAttempts_.resize(n, 0);
        playlistCoverRetryAt_.resize(n, 0.0);
    }
    if (playlistCoverLoaded_[index]) return;
    if (playlistCoverTried_[index]) return;
    const std::string coverOwner = accountPlaylists_[index].ownerUid.empty()
                                       ? accountUid_
                                       : accountPlaylists_[index].ownerUid;
    if (playlistCoverPaths_[index].empty()) {
        const std::string cached =
            livePlaylistCoverPath(baseDir_, coverOwner, accountPlaylists_[index].kind);
        if (fileExistsUtf8(cached)) playlistCoverPaths_[index] = cached;
    }
    if (index < static_cast<int>(playlistCoverRetryAt_.size()) &&
        playlistCoverRetryAt_[index] > now_) {
        return;
    }
    if (!playlistCoverPaths_[index].empty()) {
        if (renderer_ &&
            renderer_->loadCoverImage(kPlaylistCoverBase + index, playlistCoverPaths_[index])) {
            playlistCoverLoaded_[index] = 1;
            if (index < static_cast<int>(playlistCoverAttempts_.size())) {
                playlistCoverAttempts_[index] = 0;
            }
            return;
        }
        deleteUtf8File(playlistCoverPaths_[index]);
        playlistCoverPaths_[index].clear();
        playlistCoverQueued_[index] = 0;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] unreadable playlist kind=%d, scheduling retry\n",
                     accountPlaylists_[index].kind);
#endif
        schedulePlaylistCoverRetry(index);
        return;
    }
    if (!playlistCoverUrls_[index].empty() && !playlistCoverQueued_[index]) {
        const std::string path = livePlaylistCoverPath(baseDir_, coverOwner,
                                                       accountPlaylists_[index].kind);
        queueCoverDownload(index, playlistCoverUrls_[index], path, true);
        playlistCoverQueued_[index] = 1;
    } else if (playlistCoverUrls_[index].empty()) {
        playlistCoverTried_[index] = 1;
    }
}

void App::requestAccountLibrary() {
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    if (accountLibraryFetching_) {
        libraryRefreshPending_ = true;
        return;
    }
    accountLibraryFetching_ = true;
    LikeJob job;
    job.waveOp = 6;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyAccountLibrary(const LikeOutcome& outcome) {
    accountLibraryFetching_ = false;
    if (outcome.ok && !accountUid_.empty() && !outcome.library.uid.empty() &&
        outcome.library.uid != accountUid_) {
        if (libraryRefreshPending_) {
            libraryRefreshPending_ = false;
            requestAccountLibrary();
        }
        return;
    }
    if (!outcome.ok) {
        if (!accountLibraryLoaded_ &&
            (outcome.error.find("401") != std::string::npos ||
             outcome.error.find("403") != std::string::npos)) {
            showAuthOverlay();
            authError_ = "Сохранённый вход больше не действует — вставьте новый токен.";
            hasInstalledSession_ = !yandexInstalledMusicToken().empty();
        }
        return;
    }
    if (hasPendingPlaylistRemoval()) {
        libraryRefreshDeferred_ = true;
        return;
    }
    accountUid_ = outcome.library.uid;
    accountName_ = outcome.library.name;
    accountLibraryLoaded_ = true;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] account=%s own=%zu liked-playlists=%zu liked=%zu\n",
                 accountName_.c_str(), outcome.library.playlists.size(),
                 outcome.library.likedPlaylists.size(), outcome.library.likedTracks.size());
#endif
    libraryRefreshAt_ = now_;
    if (outcome.library.likedPlaylistsFetched) {
        likedFetchFailures_ = 0;
        likedRefreshRetryAt_ = -10.0;
    } else {
        likedFetchFailures_ = std::min(6, likedFetchFailures_ + 1);
        likedRefreshRetryAt_ = now_ + std::min(60.0, 5.0 * likedFetchFailures_);
    }
    const std::vector<Playlist> oldPlaylists = accountPlaylists_;
    const std::vector<std::string> oldCoverUrls = playlistCoverUrls_;
    const std::vector<std::string> oldCoverPaths = playlistCoverPaths_;
    const std::vector<uint8_t> oldCoverLoaded = playlistCoverLoaded_;
    const std::vector<uint8_t> oldCoverTried = playlistCoverTried_;
    const std::vector<uint8_t> oldCoverQueued = playlistCoverQueued_;
    const std::vector<uint8_t> oldCoverAttempts = playlistCoverAttempts_;
    const std::vector<double> oldCoverRetryAt = playlistCoverRetryAt_;
    const std::string oldSelectedKey =
        (selectedPlaylist_ >= 0 && selectedPlaylist_ < static_cast<int>(oldPlaylists.size()))
            ? playlistKey(oldPlaylists[selectedPlaylist_])
            : std::string();
    const std::string oldQueueKey =
        (queueContext_ == 3 && queuePlaylistIndex_ >= 0 &&
         queuePlaylistIndex_ < static_cast<int>(oldPlaylists.size()))
            ? playlistKey(oldPlaylists[queuePlaylistIndex_])
            : std::string();
    const bool sameAccount = libraryUid_.empty() || libraryUid_ == outcome.library.uid;
    std::vector<YandexAccountPlaylist> preservedLiked;
    if (!outcome.library.likedPlaylistsFetched && sameAccount && !oldPlaylists.empty()) {
        preservedLiked.reserve(oldPlaylists.size());
        for (size_t i = 0; i < oldPlaylists.size(); ++i) {
            const Playlist& old = oldPlaylists[i];
            if (!old.liked) continue;
            YandexAccountPlaylist p;
            p.kind = old.kind;
            p.title = old.title;
            p.trackCount = old.trackCount;
            p.revision = old.revision;
            p.ownerUid = old.ownerUid;
            p.liked = true;
            if (i < oldCoverUrls.size()) p.coverUrl = oldCoverUrls[i];
            preservedLiked.push_back(std::move(p));
        }
    }
    std::vector<const YandexAccountPlaylist*> sources;
    sources.reserve(kMaxAccountPlaylists);
    std::unordered_set<std::string> sourceKeys;
    for (const auto& p : outcome.library.playlists) {
        if (sources.size() >= 50) break;
        sources.push_back(&p);
        sourceKeys.insert(p.ownerUid + ":" + std::to_string(p.kind));
    }
    auto appendLiked = [&](const YandexAccountPlaylist& p) {
        if (sources.size() >= kMaxAccountPlaylists) return;
        const std::string key = p.ownerUid + ":" + std::to_string(p.kind);
        if (sourceKeys.insert(key).second) sources.push_back(&p);
    };
    if (outcome.library.likedPlaylistsFetched) {
        for (const auto& p : outcome.library.likedPlaylists) appendLiked(p);
    } else {
        for (const auto& p : preservedLiked) appendLiked(p);
    }
    accountPlaylists_.clear();
    for (const auto* p : sources) {
        Playlist pl;
        pl.title = p->title;
        pl.kind = p->kind;
        pl.trackCount = p->trackCount;
        pl.revision = p->revision;
        pl.ownerUid = p->ownerUid;
        if (pl.ownerUid.empty()) pl.ownerUid = accountUid_;
        pl.liked = p->liked;
        accountPlaylists_.push_back(std::move(pl));
    }
    playlistCoverUrls_.clear();
    playlistCoverPaths_.clear();
    playlistCoverLoaded_.clear();
    playlistCoverTried_.clear();
    playlistCoverQueued_.clear();
    playlistCoverAttempts_.clear();
    playlistCoverRetryAt_.clear();
    for (size_t i = 0; i < accountPlaylists_.size() && i < sources.size();
         ++i) {
        const auto& p = *sources[i];
        playlistCoverUrls_.push_back(p.coverUrl);
        playlistCoverPaths_.push_back({});
        playlistCoverLoaded_.push_back(0);
        playlistCoverTried_.push_back(0);
        playlistCoverQueued_.push_back(0);
        playlistCoverAttempts_.push_back(0);
        playlistCoverRetryAt_.push_back(0.0);
        for (size_t old = 0; old < oldPlaylists.size(); ++old) {
            if (playlistKey(oldPlaylists[old]) != playlistKey(accountPlaylists_[i])) continue;
            if (!oldPlaylists[old].ownerUid.empty() && !accountPlaylists_[i].ownerUid.empty() &&
                oldPlaylists[old].ownerUid != accountPlaylists_[i].ownerUid) {
                continue;
            }
            accountPlaylists_[i].tracks = oldPlaylists[old].tracks;
            accountPlaylists_[i].revision =
                std::max(accountPlaylists_[i].revision, oldPlaylists[old].revision);
            accountPlaylists_[i].trackCount =
                std::max(accountPlaylists_[i].trackCount,
                         static_cast<int>(oldPlaylists[old].tracks.size()));
            if (old == i && old < oldCoverUrls.size() && oldCoverUrls[old] == p.coverUrl &&
                old < oldCoverPaths.size()) {
                playlistCoverPaths_[i] = oldCoverPaths[old];
                if (old < oldCoverLoaded.size()) playlistCoverLoaded_[i] = oldCoverLoaded[old];
                if (old < oldCoverTried.size()) playlistCoverTried_[i] = oldCoverTried[old];
                if (old < oldCoverQueued.size()) playlistCoverQueued_[i] = oldCoverQueued[old];
                if (old < oldCoverAttempts.size()) {
                    playlistCoverAttempts_[i] = oldCoverAttempts[old];
                }
                if (old < oldCoverRetryAt.size()) playlistCoverRetryAt_[i] = oldCoverRetryAt[old];
            }
            break;
        }
    }
    const size_t ownUsed =
        std::min<size_t>(outcome.library.playlists.size(), static_cast<size_t>(50));
    const size_t likedUsed = sources.size() > ownUsed ? sources.size() - ownUsed : 0;
    const bool playlistListComplete =
        outcome.library.likedPlaylistsFetched && outcome.library.playlists.size() <= 50 &&
        outcome.library.likedPlaylists.size() <= likedUsed;
    if (playlistListComplete) {
        const size_t before = pinnedPlaylistKeys_.size();
        pinnedPlaylistKeys_.erase(
            std::remove_if(pinnedPlaylistKeys_.begin(), pinnedPlaylistKeys_.end(),
                           [&](const std::string& key) {
                               return accountPlaylistIndexForKey(key) < 0;
                           }),
            pinnedPlaylistKeys_.end());
        if (pinnedPlaylistKeys_.size() != before) savePins();
    }
    bool selectedPlaylistMissing = false;
    if (!oldSelectedKey.empty()) {
        const int resolved = accountPlaylistIndexForKey(oldSelectedKey);
        if (resolved >= 0) selectedPlaylist_ = resolved;
        else {
            selectedPlaylist_ = 0;
            selectedPlaylistMissing = true;
        }
    }
    if (!oldQueueKey.empty()) {
        const int resolved = accountPlaylistIndexForKey(oldQueueKey);
        queuePlaylistIndex_ = resolved;
    }
    if (selectedPlaylistMissing && screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
    if (pendingPinnedPlaylistPlay_ && !pendingPinnedPlaylistKey_.empty() &&
        accountPlaylistIndexForKey(pendingPinnedPlaylistKey_) < 0) {
        pendingPinnedPlaylistPlay_ = false;
        pendingPinnedPlaylistKey_.clear();
    }
    std::vector<std::pair<int, uint8_t>> pendingLiked;
    for (const int idx : pendingLikes_) {
        if (idx >= 0 && idx < static_cast<int>(liked_.size())) {
            pendingLiked.push_back({idx, liked_[idx]});
        }
    }
    std::fill(liked_.begin(), liked_.end(), 0);
    std::vector<int> order;
    for (const auto& wt : outcome.library.likedTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || idx >= static_cast<int>(liked_.size())) continue;
        if (!containsInt(order, idx)) order.push_back(idx);
    }
    for (const int idx : order) liked_[idx] = 1;
    for (const auto& pending : pendingLiked) {
        const int idx = pending.first;
        if (idx < 0 || idx >= static_cast<int>(liked_.size())) continue;
        liked_[idx] = pending.second;
        order.erase(std::remove(order.begin(), order.end(), idx), order.end());
        if (pending.second) order.insert(order.begin(), idx);
    }
    accountLikedOrder_ = std::move(order);
    dislikedYandexIds_.clear();
    for (const std::string& id : outcome.library.dislikedIds) dislikedYandexIds_.insert(id);
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] liked-order=%zu first=%s\n", accountLikedOrder_.size(),
                 accountLikedOrder_.empty() ? "" : track(accountLikedOrder_.front()).yandexId.c_str());
#endif
    if (!sameAccount) {
        likedFilters_.clear();
        likedFilterMasks_.clear();
        filter_ = 0;
    }
    if (outcome.library.filtersFetched) {
        applyLikedFilters(outcome.library.filters);
    } else if (likedFilters_.empty()) {
        filter_ = 0;
    }
    if (selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) selectedPlaylist_ = 0;
    playlistLoading_ = false;
    playlistLoadingIndex_ = -1;
    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
        accountPlaylists_[selectedPlaylist_].tracks.empty()) {
        requestPlaylistTracks(selectedPlaylist_);
    }
    if (selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) selectedPlaylist_ = 0;
    if (!playlistMenuKey_.empty()) {
        const int resolved = accountPlaylistIndexForKey(playlistMenuKey_);
        if (resolved >= 0) {
            playlistMenuIndex_ = resolved;
        } else {
            playlistMenuPage_ = -1;
            playlistMenuIndex_ = -1;
            playlistMenuKey_.clear();
            playlistMenuClosing_ = false;
            playlistMenuAnim_ = 0.f;
        }
    } else if (playlistMenuIndex_ >= static_cast<int>(accountPlaylists_.size())) {
        playlistMenuPage_ = -1;
        playlistMenuIndex_ = -1;
        playlistMenuClosing_ = false;
        playlistMenuAnim_ = 0.f;
    }
    if (libraryRefreshPending_) {
        libraryRefreshPending_ = false;
        requestAccountLibrary();
    }
    libraryUid_ = outcome.library.uid;
}

void App::requestPlaylistTracks(int index) {
    if (!accountLibraryLoaded_ || index < 0 || index >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    if (accountPlaylists_[index].kind <= 0) return;
    if (playlistLoading_ && playlistLoadingIndex_ == index) return;
    playlistLoading_ = true;
    playlistLoadingIndex_ = index;
    LikeJob job;
    job.waveOp = 7;
    job.index = index;
    job.gen = ++playlistLoadGen_;
    job.playlistUid = accountPlaylists_[index].ownerUid.empty()
                          ? accountUid_
                          : accountPlaylists_[index].ownerUid;
    job.playlistKind = accountPlaylists_[index].kind;
    job.playlistKey = playlistKey(accountPlaylists_[index]);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyPlaylistTracks(const LikeOutcome& outcome) {
    if (outcome.gen != playlistLoadGen_) return;
    playlistLoading_ = false;
    playlistLoadingIndex_ = -1;
    const int index = !outcome.playlistKey.empty()
                          ? accountPlaylistIndexForKey(outcome.playlistKey)
                          : outcome.index;
    if (!outcome.ok || index < 0 || index >= static_cast<int>(accountPlaylists_.size())) {
        if (pendingPinnedPlaylistPlay_ && outcome.playlistKey == pendingPinnedPlaylistKey_) {
            pendingPinnedPlaylistPlay_ = false;
            pendingPinnedPlaylistKey_.clear();
        }
        if (!outcome.ok) toast("Не удалось загрузить плейлист");
        return;
    }
    Playlist& pl = accountPlaylists_[index];
    pl.tracks.clear();
    for (const auto& wt : outcome.playlistTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx >= 0 && !containsInt(pl.tracks, idx)) pl.tracks.push_back(idx);
    }
    pl.trackCount = static_cast<int>(pl.tracks.size());
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] playlist=%d kind=%d tracks=%d\n", index,
                 accountPlaylists_[index].kind, pl.trackCount);
#endif
    if (selectedPlaylist_ == index && pl.trackCount == 0) toast("В плейлисте нет доступных треков");
    if (pendingPinnedPlaylistPlay_ && pendingPinnedPlaylistKey_ == outcome.playlistKey) {
        pendingPinnedPlaylistPlay_ = false;
        pendingPinnedPlaylistKey_.clear();
        if (selectedPlaylist_ == index && !pl.tracks.empty()) {
            startQueue(3, pl.tracks, pl.tracks[0]);
        }
    }
}

void App::openTrackMenu(int index) {
    if (index < 0 || index >= trackCount()) return;
    trackMenuIndex_ = index;
    trackMenuAnchorX_ = static_cast<float>(mouseX_);
    trackMenuAnchorY_ = static_cast<float>(mouseY_);
    trackMenuPreferLeft_ = false;
    trackMenuPage_ = 0;
    trackMenuScroll_ = 0;
    trackMenuAnim_ = 0.f;
    trackSubmenuAnim_ = 0.f;
    trackMenuClosing_ = false;
    playlistName_.clear();
    newPlaylistOpen_ = false;
    playlistMenuPage_ = -1;
    playlistMenuIndex_ = -1;
    playlistMenuKey_.clear();
    playlistMenuClosing_ = false;
    playlistMenuAnim_ = 0.f;
    contextMenuOpen_ = false;
    contextMenuKind_ = 0;
    contextMenuIndex_ = -1;
    contextMenuPlaylistKey_.clear();
    contextMenuWaveId_ = 0;
    contextMenuAnim_ = 0.f;
    settingsOpen_ = false;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    searchFocused_ = false;
}

std::vector<int> App::waveSearchResults() const {
    std::vector<int> ids;
    if (waveQuery_.empty()) return ids;
    if (waveSearchFor_ == waveQuery_) {
        for (const int index : waveSearchApiResults_) {
            if (index >= 0 && index < trackCount() && !containsInt(ids, index)) ids.push_back(index);
        }
    }
    for (int i = 0; i < trackCount(); ++i) {
        if (!containsInt(ids, i) && trackMatchesQuery(track(i), waveQuery_)) ids.push_back(i);
    }
    return ids;
}

void App::requestTrackSearch(const std::string& query) {
    if (query.empty() || likeToken_.empty() || !likeWorker_.joinable()) return;
    waveSearchLoading_ = true;
    waveSearchFailed_ = false;
    LikeJob job;
    job.waveOp = 11;
    job.gen = ++waveSearchGen_;
    job.query = query;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::requestAddToPlaylist(int trackIndex, int playlistIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (trackIndex < 0 || trackIndex >= trackCount() || playlistIndex < 0 ||
        playlistIndex >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0 || pl.liked) return;
    LikeJob job;
    job.waveOp = 9;
    job.index = trackIndex;
    job.trackId = track(trackIndex).yandexId;
    job.playlistUid = pl.ownerUid.empty() ? accountUid_ : pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    job.revision = pl.revision;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Добавляю в «" + pl.title + "»…");
}

void App::requestCreatePlaylist(const std::string& title, int trackIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    std::string clean = title;
    while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\t')) clean.erase(clean.begin());
    while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\t' || clean.back() == '\r' ||
                              clean.back() == '\n')) {
        clean.pop_back();
    }
    if (clean.empty() || utf8Count(clean) > 60) {
        toast("Введите название плейлиста (до 60 символов)");
        return;
    }
    if (trackIndex >= trackCount()) return;
    LikeJob job;
    job.waveOp = 8;
    job.index = trackIndex;
    if (trackIndex >= 0) job.trackId = track(trackIndex).yandexId;
    job.playlistUid = accountUid_;
    job.playlistTitle = clean;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Создаю плейлист «" + clean + "»…");
}

void App::requestRemoveTrackFromPlaylist(int trackIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (screen_ != SCR_PLAYLIST || selectedPlaylist_ < 0 ||
        selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    if (trackIndex < 0 || trackIndex >= trackCount()) return;
    Playlist& pl = accountPlaylists_[selectedPlaylist_];
    if (pl.kind <= 0 || pl.liked) return;
    const auto row = std::find(pl.tracks.begin(), pl.tracks.end(), trackIndex);
    if (row == pl.tracks.end()) return;
    LikeJob job;
    job.waveOp = 12;
    job.index = selectedPlaylist_;
    job.playlistUid = pl.ownerUid.empty() ? accountUid_ : pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    job.trackId = track(trackIndex).yandexId;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    // Remove the row immediately and let the list collapse while the request
    // is in flight. A failed request reloads the server's copy of the playlist.
    const int position = static_cast<int>(row - pl.tracks.begin());
    pl.tracks.erase(row);
    if (pl.trackCount > 0) --pl.trackCount;
    playlistTrackGhost_ = TrackRemovalGhost{selectedPlaylist_, trackIndex, position, 0.f};
    for (int i = position; i < static_cast<int>(pl.tracks.size()); ++i) {
        playlistRowOffsets_[pl.tracks[i]] += 58.f;
    }
    toast("Удаляю трек из плейлиста…");
}

void App::requestRenamePlaylist(int playlistIndex, const std::string& title) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0 || pl.liked) return;
    const std::string clean = trimSpaces(title);
    if (clean.empty() || utf8Count(clean) > 60) {
        toast("Введите название плейлиста (до 60 символов)");
        return;
    }
    LikeJob job;
    job.waveOp = 13;
    job.index = playlistIndex;
    job.playlistUid = pl.ownerUid.empty() ? accountUid_ : pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    job.playlistTitle = clean;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Переименовываю плейлист…");
}

void App::requestDeletePlaylist(int playlistIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0 || pl.liked) return;
    LikeJob job;
    job.waveOp = 14;
    job.index = playlistIndex;
    job.playlistUid = pl.ownerUid.empty() ? accountUid_ : pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Удаляю плейлист «" + pl.title + "»…");
}

void App::requestRemovePlaylistLike(int playlistIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (!pl.liked || pl.kind <= 0 || pl.ownerUid.empty()) return;
    LikeJob job;
    job.waveOp = 16;
    job.index = playlistIndex;
    job.playlistUid = accountUid_;
    job.playlistOwnerUid = pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Убираю лайк с плейлиста…");
}

void App::requestPlaylistReorder(int playlistIndex, int fromIndex, int toIndex) {
    if (playlistReorderBusy_ || !accountLibraryLoaded_) return;
    if (playlistLoading_ && playlistLoadingIndex_ == playlistIndex) return;
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0 || pl.liked) return;
    const int count = static_cast<int>(pl.tracks.size());
    if (fromIndex < 0 || toIndex < 0 || fromIndex >= count || toIndex >= count ||
        fromIndex == toIndex) {
        return;
    }
    const int movedIndex = pl.tracks[fromIndex];
    const std::string trackId = track(movedIndex).yandexId;
    if (trackId.empty()) {
        toast("Не удалось определить трек");
        return;
    }
    LikeJob job;
    job.waveOp = 15;
    job.index = playlistIndex;
    job.fromIndex = fromIndex;
    job.toIndex = toIndex;
    job.trackId = trackId;
    job.playlistUid = pl.ownerUid.empty() ? accountUid_ : pl.ownerUid;
    job.playlistKind = pl.kind;
    job.playlistKey = playlistKey(pl);
    job.revision = pl.revision;
    playlistReorderBusy_ = true;
    pl.tracks.erase(pl.tracks.begin() + fromIndex);
    pl.tracks.insert(pl.tracks.begin() + toIndex, movedIndex);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::submitPlaylistRename() {
    if (playlistMenuPage_ != 1 || playlistMenuIndex_ < 0 ||
        playlistMenuIndex_ >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const std::string clean = trimSpaces(playlistRename_);
    if (clean.empty()) {
        toast("Введите название плейлиста");
        return;
    }
    if (utf8Count(clean) > 60) {
        toast("Название плейлиста — до 60 символов");
        return;
    }
    const int index = playlistMenuIndex_;
    closePlaylistMenu();
    requestRenamePlaylist(index, clean);
}

void App::requestToggleDislike(int trackIndex) {
    if (likeToken_.empty() || trackIndex < 0 || trackIndex >= trackCount()) {
        if (likeToken_.empty()) toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    const std::string id = track(trackIndex).yandexId;
    const bool target = dislikedYandexIds_.count(id) == 0;
    LikeJob job;
    job.waveOp = 10;
    job.index = trackIndex;
    job.trackId = id;
    job.target = target;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast(target ? "Ставлю «не нравится»…" : "Убираю «не нравится»…");
}

void App::requestWaveByTrack(int trackIndex) {
    if (likeToken_.empty() || trackIndex < 0 || trackIndex >= trackCount()) {
        if (likeToken_.empty()) toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    waveByTrack_ = true;
    waveByTrackSeed_ = trackIndex;
    waveByTrackTitle_ = track(trackIndex).title;
    prefs_ = Prefs{};
    waveSeedOverride_.clear();
    waveSeedOverride_.push_back("track:" + track(trackIndex).yandexId);
    requestWaveSession(true, playing_);
    goScreen(SCR_WAVE);
}

void App::pastePlaylistName() {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(playlistName_) >= 60) break;
                appendUtf8(playlistName_, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

void App::pasteWaveSearch() {
    const bool wasEmpty = waveQuery_.empty();
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(waveQuery_) >= 72) break;
                appendUtf8(waveQuery_, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    waveSearchScroll_ = 0;
    waveSearchLastInputAt_ = now_;
    if (wasEmpty) searchAnim_ = 0.f;
}

void App::pasteInto(std::string& destination, size_t maxChars) {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(destination) >= maxChars) break;
                appendUtf8(destination, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

void App::submitAuthToken(const std::string& token) {
    std::string t = token;
    const auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!t.empty() && isSpace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
    while (!t.empty() && isSpace(static_cast<unsigned char>(t.back()))) t.pop_back();
    if (t.size() < 30 || t.rfind("y0_", 0) != 0) {
        authError_ = "Нужен OAuth-токен Яндекса, начинающийся с y0_";
        return;
    }
    if (authBusy_) return;
    authDeviceActive_ = false;
    authDevicePolling_ = false;
    authPendingToken_ = std::move(t);
    authBusy_ = true;
    authError_.clear();
    LikeJob job;
    job.waveOp = 4;
    job.gen = ++authSeq_;
    job.authToken = authPendingToken_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::pasteAuthFromClipboard() {
    if (!OpenClipboard(nullptr)) {
        authError_ = "Не удалось открыть буфер обмена";
        return;
    }
    std::string token;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            bool inToken = false;
            for (const wchar_t* p = w; *p; ++p) {
                if (!inToken && p[0] == L'y' && p[1] == L'0' && p[2] == L'_') inToken = true;
                if (inToken) {
                    const wchar_t c = *p;
                    const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                                    (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
                    if (!ok) break;
                    token.push_back(static_cast<char>(c));
                }
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    if (token.empty()) {
        authError_ = "В буфере нет токена (скопируйте его и нажмите ещё раз)";
        return;
    }
    submitAuthToken(token);
}

void App::importInstalledAuth() {
    const std::string installed = yandexInstalledMusicToken();
    if (installed.empty()) {
        authError_ = "Яндекс Музыка на этом ПК не найдена или в неё не входили";
        hasInstalledSession_ = false;
        return;
    }
    submitAuthToken(installed);
}

void App::requestDeviceLogin() {
    if (authBusy_ || authDevicePolling_) return;
    authError_.clear();
    authDeviceActive_ = false;
    authDevicePolling_ = false;
    authDeviceCode_.clear();
    authUserCode_.clear();
    authVerifyUrl_.clear();
    authBusy_ = true;
    authDeviceGen_ = ++authSeq_;
    LikeJob job;
    job.waveOp = 102;
    job.gen = authDeviceGen_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::showAuthOverlay() {
    if (!authOverlay_) {
        authOverlay_ = true;
        authAnim_ = 0.f;
    }
    authClosing_ = false;
}

void App::dismissAuthOverlay() {
    if (!authOverlay_) return;
    authClosing_ = true;
    authDevicePolling_ = false;
    ++authSeq_;
    ++authDeviceGen_;
}

void App::finishAuthClose() {
    authOverlay_ = false;
    authClosing_ = false;
    authAnim_ = 0.f;
    authBusy_ = false;
    authDeviceActive_ = false;
    authDevicePolling_ = false;
    authDeviceCode_.clear();
    authUserCode_.clear();
    authVerifyUrl_.clear();
    authError_.clear();
    if (!authPendingToken_.empty()) {
        SecureZeroMemory(authPendingToken_.data(), authPendingToken_.size());
        authPendingToken_.clear();
    }
    authCopiedAt_ = -10.0;
}

bool App::authAnimating() const {
    return authOverlay_ && (authClosing_ || authAnim_ < 1.f);
}

bool App::copyAuthCode() {
    if (authUserCode_.empty()) return false;
    const std::wstring wide = utf8ToWide(authUserCode_);
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (h) {
        void* dst = GlobalLock(h);
        if (dst) {
            std::memcpy(dst, wide.c_str(), bytes);
            GlobalUnlock(h);
            if (SetClipboardData(CF_UNICODETEXT, h)) ok = true;
        }
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}

void App::completeLogin(const LikeOutcome& outcome) {
    authBusy_ = false;
    if (!outcome.ok) {
        authError_ = outcome.error.empty() ? "Токен не подошёл" : outcome.error;
        SecureZeroMemory(authPendingToken_.data(), authPendingToken_.size());
        authPendingToken_.clear();
        return;
    }
    std::string saveErr;
    if (!authSaveToken(authPendingToken_, baseDir_, saveErr)) {
        authError_ = saveErr;
        return;
    }
    audio_.setToken(authPendingToken_);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeToken_ = authPendingToken_;
        LikeJob job;
        job.refresh = true;
        likeJobs_.push_back(job);
    }
    SecureZeroMemory(authPendingToken_.data(), authPendingToken_.size());
    authPendingToken_.clear();
    authError_.clear();
    authDeviceActive_ = false;
    dismissAuthOverlay();
    std::fill(liked_.begin(), liked_.end(), 0);
    filter_ = 0;
    likedFilters_.clear();
    likedFilterMasks_.clear();
    accountUid_ = outcome.accountUid;
    accountName_ = outcome.accountName;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[auth] login ok account=%s\n", accountName_.c_str());
#endif
    likeCv_.notify_one();
    requestWaveSession(true, playing_);
    requestAccountLibrary();
}

void App::shutdown() {
    discord_.shutdown();
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeQuit_ = true;
    }
    likeCv_.notify_all();
    if (likeWorker_.joinable()) likeWorker_.join();
    audio_.shutdown();
}

void App::resize(int width, int height) {
    width_ = std::max(320, width);
    height_ = std::max(240, height);
    if (screen_ != SCR_WAVE) scrollTarget_ = std::min(scrollTarget_, maxScroll_);
}

int App::trackCount() const {
    return static_cast<int>(allTracks().size() + dynamicTracks_.size());
}
const Track& App::track(int index) const {
    const auto& tracks = allTracks();
    if (index >= static_cast<int>(tracks.size()) && index < trackCount()) {
        return dynamicTracks_[static_cast<size_t>(index - static_cast<int>(tracks.size()))];
    }
    return tracks[std::clamp(index, 0, static_cast<int>(tracks.size()) - 1)];
}

int App::likedSlot() const { return kLikedCoverSlot; }

float App::sidebarW() const {
    if (width_ < 1100) return 200.f;
    return 236.f;
}

float App::pagePad() const {
    if (width_ >= 1500) return 48.f;
    if (width_ >= 1200) return 38.f;
    return 28.f;
}

double App::currentDuration() const {
    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && audio_.duration() > 0.2) {
        return audio_.duration();
    }
    return static_cast<double>(track(current_).duration);
}

double App::shownProgress() const {
        if ((drag_ == DRAG_SEEK_HERO || drag_ == DRAG_SEEK_MINI ||
             drag_ == DRAG_SEEK_EXPANDED) &&
            seekPreview_ >= 0.0) {
        return seekPreview_;
    }
    return progress_;
}

bool App::isPreviewClip() const {
    return audioState_ == AUDIO_READY && audioTrack_ == current_ && audio_.duration() > 0.2 &&
           audio_.duration() < static_cast<double>(track(current_).duration) - 1.5;
}

float App::settingsEase() const { return settingsAnim_; }

float App::pageIntro() const {
    return easeOutCubic(static_cast<float>((now_ - screenChangedAt_) / 0.34));
}

float App::scrollY() const {
    return scroll_ + (screen_ == SCR_WAVE ? 0.f : (1.f - pageIntro()) * 24.f);
}

float App::waveRound() const { return height_ < 760 ? 42.f : 46.f; }

void App::addRegion(int id, Rect rect, int cursor) {
    if (regionsSuppressed_) return;
    regions_.push_back(Region{id, rect, cursor});
}

int App::hitIndex(float x, float y) const {
    for (int i = static_cast<int>(regions_.size()) - 1; i >= 0; --i) {
        if (regions_[i].rect.has(x, y)) return i;
    }
    return -1;
}

const App::Region* App::findRegion(int id) const {
    for (int i = static_cast<int>(regions_.size()) - 1; i >= 0; --i) {
        if (regions_[i].id == id) return &regions_[i];
    }
    return nullptr;
}

void App::updateHover() {
    int idx = hitIndex(static_cast<float>(mouseX_), static_cast<float>(mouseY_));
    if (idx >= 0) {
        hoverId_ = regions_[idx].id;
        cursor_ = regions_[idx].cursor;
    } else {
        hoverId_ = 0;
        cursor_ = CUR_ARROW;
    }
}

void App::setHoverAfterFrame() { updateHover(); }

float App::hoverAmt(int id) const {
    auto it = hoverAnim_.find(id);
    return it == hoverAnim_.end() ? 0.f : it->second;
}

Col App::mixHover(Col base, Col hovered, int id, float maxHover) const {
    return mixc(base, hovered, clampf(hoverAmt(id) * maxHover, 0.f, 1.f));
}

void App::toast(const std::string& message) {
    toast_ = message;
    toastAt_ = now_;
    toastUntil_ = now_ + 2.9;
}

void App::tick(double now, double dt) {
    now_ = now;
    dt_ = std::clamp(dt, 0.0, 0.25);
    if (authOverlay_) {
        const float step = static_cast<float>(dt_) / 0.22f;
        if (authClosing_) {
            authAnim_ = std::max(0.f, authAnim_ - step);
            if (authAnim_ <= 0.f) finishAuthClose();
        } else {
            authAnim_ = std::min(1.f, authAnim_ + step);
        }
    }
    audio_.tickFade(static_cast<float>(dt_));
    updateRemovals(dt_);
    if (authOverlay_ && !authClosing_ && authDeviceActive_ && !authBusy_ && !authDevicePolling_ &&
        now_ >= authDeviceNextPollAt_) {
        if (now_ >= authDeviceExpiresAt_) {
            authDeviceActive_ = false;
            authError_ = "Код истёк — получите новый";
        } else {
            LikeJob job;
            job.waveOp = 103;
            job.gen = authDeviceGen_;
            job.deviceCode = authDeviceCode_;
            job.pollInterval = authDeviceInterval_;
            {
                std::lock_guard<std::mutex> lock(likeMutex_);
                likeJobs_.push_back(std::move(job));
            }
            likeCv_.notify_one();
            authDevicePolling_ = true;
            authDeviceNextPollAt_ = now_ + authDeviceInterval_;
        }
    }
    if (pinDragActive_) updatePinnedDrag();
    if (introActive_) {
        if (introStartedAt_ < 0.0) introStartedAt_ = now_;
        if (now_ - introStartedAt_ >= 1.90) introActive_ = false;
    }
    const float k = std::min(1.f, static_cast<float>(dt_) * 15.f);
    const float target = settingsOpen_ ? 1.f : 0.f;
    settingsAnim_ += (target - settingsAnim_) * k;
    if (!settingsOpen_ && settingsAnim_ < 0.004f) settingsAnim_ = 0.f;
    if (settingsOpen_ && settingsAnim_ > 0.996f) settingsAnim_ = 1.f;
    auto stepMenuAnim = [&](float& value, bool open, float openSpeed = 15.f,
                            float closeSpeed = 15.f) {
        const float menuK = std::min(1.f, static_cast<float>(dt_) * (open ? openSpeed : closeSpeed));
        const float menuTarget = open ? 1.f : 0.f;
        value += (menuTarget - value) * menuK;
        if (open && value > 0.996f) value = 1.f;
        if (!open && value < 0.004f) value = 0.f;
    };
    stepMenuAnim(trackMenuAnim_, (trackMenuIndex_ >= 0 || newPlaylistOpen_) && !trackMenuClosing_,
                 15.f, 28.f);
    stepMenuAnim(trackSubmenuAnim_,
                 trackMenuIndex_ >= 0 && trackMenuPage_ == 1 && !trackMenuClosing_ &&
                     !newPlaylistOpen_,
                 20.f, 26.f);
    {
        const bool modal =
            authOverlay_ || addDialogMode_ != 0 || trackMenuIndex_ >= 0 || newPlaylistOpen_ ||
            playlistMenuPage_ >= 0 || waveRenameOpen_ || contextMenuKind_ != 0 || settingsOpen_ ||
            settingsAnim_ > 0.004f || likedMenuOpen_;
        Rect hover = volumeButtonRect_;
        if (volumeOpen_ && volumePopoverRect_.w > 1.f) {
            const float x0 = std::min(hover.x, volumePopoverRect_.x);
            const float y0 = std::min(hover.y, volumePopoverRect_.y);
            const float x1 = std::max(hover.x + hover.w, volumePopoverRect_.x + volumePopoverRect_.w);
            const float y1 = std::max(hover.y + hover.h, volumePopoverRect_.y + volumePopoverRect_.h);
            hover = Rect{x0, y0, x1 - x0, y1 - y0};
        }
        if (hover.w > 1.f) hover = Rect{hover.x - 6.f, hover.y - 6.f, hover.w + 12.f, hover.h + 12.f};
        const bool overVolume =
            hover.w > 1.f && hover.has(static_cast<float>(mouseX_), static_cast<float>(mouseY_));
        const bool dragging = drag_ == DRAG_VOLUME;
        if (!overVolume && !dragging) volumeHoverSuppressed_ = false;
        volumeOpen_ = dragging || (!modal && !volumeHoverSuppressed_ && overVolume);
    }
    stepMenuAnim(volumeAnim_, volumeOpen_, 18.f, 24.f);
    expandedAnim_ = clampf(expandedAnim_ + (expandedOpen_ ? 1.f : -1.f) * static_cast<float>(dt_) *
                                                  (expandedOpen_ ? 1.f / 0.26f : 1.f / 0.20f),
                           0.f, 1.f);
    {
        const float target = playing_ ? 1.f : 0.f;
        const float step = static_cast<float>(dt_) / 0.18f;
        if (playVisual_ < target) playVisual_ = std::min(target, playVisual_ + step);
        else if (playVisual_ > target) playVisual_ = std::max(target, playVisual_ - step);
    }
    {
        const bool overCover =
            expandedOpen_ && expandedAnim_ > 0.82f && expandedCoverRect_.w > 1.f &&
            mouseX_ >= expandedCoverRect_.x &&
            mouseX_ <= expandedCoverRect_.right() && mouseY_ >= expandedCoverRect_.y &&
            mouseY_ <= expandedCoverRect_.bottom();
        const float hk = std::min(1.f, static_cast<float>(dt_) * 18.f);
        const float target = overCover ? 1.f : 0.f;
        expandedControlsAnim_ += (target - expandedControlsAnim_) * hk;
        if (target > 0.5f && expandedControlsAnim_ > 0.996f) expandedControlsAnim_ = 1.f;
        if (target < 0.5f && expandedControlsAnim_ < 0.004f) expandedControlsAnim_ = 0.f;
    }
    if (collectionViewAnim_ < 1.f) {
        collectionViewAnim_ =
            std::min(1.f, collectionViewAnim_ + static_cast<float>(dt_) * 4.f);
    }
    if (trackMenuClosing_ && trackMenuAnim_ <= 0.004f) {
        trackMenuClosing_ = false;
        trackMenuIndex_ = -1;
        newPlaylistOpen_ = false;
        trackMenuPage_ = 0;
        trackMenuAnim_ = 0.f;
        trackSubmenuAnim_ = 0.f;
        playlistName_.clear();
    }
    stepMenuAnim(playlistMenuAnim_, playlistMenuPage_ >= 0 && !playlistMenuClosing_, 15.f, 28.f);
    if (playlistMenuClosing_ && playlistMenuAnim_ <= 0.004f) {
        playlistMenuClosing_ = false;
        playlistMenuPage_ = -1;
        playlistMenuIndex_ = -1;
        playlistMenuKey_.clear();
        playlistMenuAnim_ = 0.f;
    }
    stepMenuAnim(addDialogAnim_, addDialogMode_ != 0 && !addDialogClosing_, 15.f, 24.f);
    if (addDialogClosing_ && addDialogAnim_ <= 0.004f) {
        addDialogClosing_ = false;
        addDialogMode_ = 0;
        addDialogAnim_ = 0.f;
    }
    stepMenuAnim(contextMenuAnim_, contextMenuOpen_, 15.f, 24.f);
    if (!contextMenuOpen_ && contextMenuKind_ != 0 && contextMenuAnim_ <= 0.004f) {
        contextMenuKind_ = 0;
        contextMenuIndex_ = -1;
        contextMenuPlaylistKey_.clear();
        contextMenuWaveId_ = 0;
        contextMenuAnim_ = 0.f;
    }
    stepMenuAnim(waveRenameAnim_, waveRenameOpen_ && !waveRenameClosing_, 15.f, 24.f);
    if (waveRenameClosing_ && waveRenameAnim_ <= 0.004f) {
        waveRenameClosing_ = false;
        waveRenameOpen_ = false;
        waveRenameId_ = 0;
        waveRenameText_.clear();
        waveRenameAnim_ = 0.f;
    }
    if (!waveQuery_.empty()) {
        searchDismissQuery_ = waveQuery_;
        searchDismissIds_ = waveSearchResults();
    }
    stepMenuAnim(searchAnim_, !waveQuery_.empty(), 15.f, 24.f);
    if (waveQuery_.empty() && searchAnim_ <= 0.004f) {
        searchDismissQuery_.clear();
        searchDismissIds_.clear();
    }
    const float pillTarget = hasWaveSource() ? 1.f : 0.f;
    wavePillAnim_ += (pillTarget - wavePillAnim_) * std::min(1.f, static_cast<float>(dt_) * 12.f);
    if (pillTarget > 0.f && wavePillAnim_ > 0.996f) wavePillAnim_ = 1.f;
    if (pillTarget == 0.f && wavePillAnim_ < 0.006f) wavePillAnim_ = 0.f;

    updateHover();
    const float hk = std::min(1.f, static_cast<float>(dt_) * 18.f);
    if (hoverId_ != 0) {
        float& v = hoverAnim_[hoverId_];
        v += (1.f - v) * hk;
        if (v > 0.995f) v = 1.f;
    }
    for (auto it = hoverAnim_.begin(); it != hoverAnim_.end();) {
        if (it->first == hoverId_) {
            ++it;
            continue;
        }
        it->second += (0.f - it->second) * hk;
        if (it->second < 0.01f) it = hoverAnim_.erase(it);
        else ++it;
    }

    if (screen_ == SCR_WAVE && settingsAnim_ < 0.55f) {
        const float sw = sidebarW();
        const float mainW = static_cast<float>(width_) - sw;
        const float cx = sw + mainW * 0.5f;
        pointerTargetX_ = clampf((static_cast<float>(mouseX_) - cx) / (mainW * 0.5f), -1.f, 1.f);
        pointerTargetY_ = clampf((static_cast<float>(mouseY_) - static_cast<float>(height_) * 0.43f) /
                                     (static_cast<float>(height_) * 0.55f),
                                 -1.f, 1.f);
    } else {
        pointerTargetX_ = 0.f;
        pointerTargetY_ = 0.f;
    }
    const float pk = std::min(1.f, static_cast<float>(dt_) * 3.0f);
    pointerX_ += (pointerTargetX_ - pointerX_) * pk;
    pointerY_ += (pointerTargetY_ - pointerY_) * pk;

    {
        const Palette targetPal = wavePaletteFor(current_);
        if (!auraPalInit_) {
            auraPal_ = targetPal;
            auraPalInit_ = true;
        }
        const float ck = 1.f - std::exp(-static_cast<float>(dt_) * 0.95f);
        auraPal_.hi = mixc(auraPal_.hi, targetPal.hi, ck);
        auraPal_.mid = mixc(auraPal_.mid, targetPal.mid, ck);
        auraPal_.lo = mixc(auraPal_.lo, targetPal.lo, ck);
        auraPal_.bg = mixc(auraPal_.bg, targetPal.bg, ck);
        const float targetEnergy = playing_ ? trackEnergyFor(current_) : 0.2f;
        auraEnergy_ += (targetEnergy - auraEnergy_) *
                       (1.f - std::exp(-static_cast<float>(dt_) * 3.f));
        auraActivity_ += ((playing_ ? 1.f : 0.f) - auraActivity_) *
                         (1.f - std::exp(-static_cast<float>(dt_) * 6.f));
        auraTime_ += dt_ * (playing_ ? std::max(0.35f, auraEnergy_) : 0.2f);
        if (screen_ == SCR_WAVE) {
            const bool fast = settingsOpen_ || settingsAnim_ > 0.004f || volumeOpen_ ||
                              likedMenuOpen_ || hoverId_ != 0 || pressedId_ != 0 ||
                              drag_ != DRAG_NONE || (now_ - coverSwapAt_) < 0.6 ||
                              (now_ - titlePulseAt_) < 0.6 || (now_ - auraPulseAt_) < 0.6 ||
                              (wavePillAnim_ > 0.006f && wavePillAnim_ < 0.994f) ||
                              (now_ - screenChangedAt_) < 0.4;
            if (fast) lastWaveFastAt_ = now_;
        }
    }

    scrollTarget_ = clampf(scrollTarget_, 0.f, std::max(0.f, maxScroll_));
    const float sk = 1.f - std::exp(-static_cast<float>(dt_) * 13.f);
    scroll_ += (scrollTarget_ - scroll_) * sk;
    if (std::fabs(scrollTarget_ - scroll_) < 0.25f) scroll_ = scrollTarget_;

    if (audioState_ == AUDIO_LOADING) {
        std::string err;
        const int status = audio_.poll(err);
        if (status == 1) {
            audioState_ = AUDIO_READY;
            progress_ = 0.0;
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[audio] ready track=%d dur=%.2f output=%d\n", audioTrack_,
                         audio_.duration(), audio_.audioAvailable() ? 1 : 0);
#endif
            if (!audio_.audioAvailable()) {
                if (!noDeviceWarned_) {
                    noDeviceWarned_ = true;
                    toast("Нет устройства вывода — беззвучный режим");
                }
            } else if (playing_) {
                audio_.startAt(0.0);
            }
        } else if (status < 0) {
            audioState_ = AUDIO_ERROR;
            audioError_ = err.empty() ? "неизвестная ошибка" : err;
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[audio] error track=%d: %s\n", audioTrack_, err.c_str());
#endif
            audio_.stop();
            playing_ = false;
            toast("Не удалось включить трек: " + audioError_);
        }
    }

    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && playing_) {
        noteWavePlaybackStarted();
        const double dur = audio_.duration();
        if (dur > 0.1) {
            progress_ += dt_;
            if (progress_ >= dur - 0.025) {
                if (repeatTrack_) {
                    progress_ = 0.0;
                    audio_.startAt(0.0);
                } else {
                    if (queueContext_ == 0 && waveSessionActive_ &&
                        waveStarted_.erase(current_) > 0) {
                        queueWaveFeedback("trackFinished", current_, dur, dur);
                    }
                    nextTrack(true);
                }
            }
        }
    }
    {
        float rawLevel = 0.f;
        if (waveVibrationEnabled_ && playing_ && audioState_ == AUDIO_READY &&
            audioTrack_ == current_) {
            rawLevel = audio_.levelAt(progress_);
        }
        auraLevelAvg_ +=
            (rawLevel - auraLevelAvg_) * std::min(1.f, static_cast<float>(dt_) * 0.45f);
        float beatTarget = 0.f;
        if (rawLevel > 0.001f) {
            // Baseline trigger lowered by 7% versus the original 0.06 RMS floor.
            const float base = std::clamp((rawLevel - 0.0558f) * 1.4f, 0.f, 0.42f);
            const float transient =
                std::clamp((rawLevel - auraLevelAvg_) * 9.f, 0.f, 0.58f);
            beatTarget = std::clamp(base + transient, 0.f, 1.f);
        }
        const float beatK =
            beatTarget > auraBeat_ ? std::min(1.f, static_cast<float>(dt_) * 18.f)
                                   : std::min(1.f, static_cast<float>(dt_) * 5.0f);
        auraBeat_ += (beatTarget - auraBeat_) * beatK;
        if (auraBeat_ < 0.002f) auraBeat_ = 0.f;
    }
    {
        std::vector<LikeOutcome> outcomes;
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            outcomes.swap(likeOutcomes_);
        }
        for (auto& outcome : outcomes) {
            if (outcome.waveOp == 100) {
                if (outcome.gen != updateGen_ || updatePhase_ != UPDATE_CHECKING) continue;
                const bool notify = updateCheckNotify_;
                updateCheckNotify_ = false;
                updatePhase_ = UPDATE_IDLE;
                const auto allowedUrl = [&](const std::string& url) {
                    return url.rfind("https://", 0) == 0 ||
                           (updateAllowHttp_ && url.rfind("http://", 0) == 0);
                };
                if (outcome.ok && compareVersions(outcome.updateTag, appVersion_) > 0 &&
                    allowedUrl(outcome.updateZipUrl) && allowedUrl(outcome.updateShaUrl)) {
                    updateTag_ = outcome.updateTag;
                    updateZipUrl_ = outcome.updateZipUrl;
                    updateShaUrl_ = outcome.updateShaUrl;
                    updatePhase_ = UPDATE_AVAILABLE;
                    if (notify) toast("Доступно обновление " + outcome.updateTag);
                } else if (notify) {
                    if (outcome.ok) {
                        updateStatus_ = "Установлена последняя версия";
                    } else {
                        updateStatus_ = "Не удалось проверить обновления";
                    }
                    toast(updateStatus_);
                }
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr,
                             "[update] check ok=%d tag='%s' current='%s' phase=%d err='%s'\n",
                             outcome.ok ? 1 : 0, outcome.updateTag.c_str(), appVersion_.c_str(),
                             static_cast<int>(updatePhase_), outcome.error.c_str());
#endif
                continue;
            }
            if (outcome.waveOp == 101) {
                if (outcome.gen != updateGen_ || updatePhase_ != UPDATE_DOWNLOADING) continue;
                if (!outcome.ok) {
                    updateError_ = outcome.error;
                    updatePhase_ = UPDATE_AVAILABLE;
                    toast("Не удалось скачать обновление");
#ifdef YMAUI_CONSOLE
                    std::fprintf(stderr, "[update] download failed: %s\n", outcome.error.c_str());
#endif
                    continue;
                }
                updatePhase_ = UPDATE_INSTALLING;
                if (!launchSelfUpdate()) {
                    updatePhase_ = UPDATE_AVAILABLE;
                    toast("Не удалось запустить обновление");
#ifdef YMAUI_CONSOLE
                    std::fprintf(stderr, "[update] launch failed: %s\n", updateError_.c_str());
#endif
                    continue;
                }
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[update] installer started for %s\n", updateTag_.c_str());
#endif
                PostQuitMessage(0);
                continue;
            }
            if (outcome.waveOp == 102) {
                if (outcome.gen != authDeviceGen_) continue;
                authBusy_ = false;
                if (outcome.ok) {
                    authDeviceCode_ = outcome.deviceCode;
                    authUserCode_ = outcome.userCode;
                    authVerifyUrl_ = outcome.verificationUrl;
                    authDeviceInterval_ = std::clamp(outcome.pollInterval, 2, 60);
                    authDeviceActive_ = true;
                    authDevicePolling_ = false;
                    authDeviceNextPollAt_ = now_ + authDeviceInterval_;
                    authDeviceExpiresAt_ = now_ + outcome.expiresIn;
                    authError_.clear();
                    if (!authVerifyUrl_.empty()) {
                        ShellExecuteW(nullptr, L"open", utf8ToWide(authVerifyUrl_).c_str(),
                                      nullptr, nullptr, SW_SHOWNORMAL);
                    }
                } else {
                    authDeviceActive_ = false;
                    authError_ = outcome.error.empty() ? "Не удалось получить код входа"
                                                       : outcome.error;
                }
                continue;
            }
            if (outcome.waveOp == 103) {
                if (outcome.gen != authDeviceGen_ || !authDeviceActive_) continue;
                authDevicePolling_ = false;
                if (outcome.ok && outcome.pending) {
                    authDeviceInterval_ = std::clamp(outcome.pollInterval, 2, 60);
                    authDeviceNextPollAt_ = now_ + authDeviceInterval_;
                } else if (outcome.ok && !outcome.loginToken.empty()) {
                    authDeviceActive_ = false;
                    authDeviceCode_.clear();
                    authUserCode_.clear();
                    authVerifyUrl_.clear();
                    std::string token = std::move(outcome.loginToken);
                    submitAuthToken(token);
                    SecureZeroMemory(token.data(), token.size());
                } else {
                    authDeviceActive_ = false;
                    authError_ = outcome.error.empty() ? "Не удалось войти по коду" : outcome.error;
                }
                continue;
            }
            if (outcome.waveOp == 4) {
                if (outcome.gen == authSeq_) completeLogin(outcome);
                continue;
            }
            if (outcome.waveOp == 5) {
                if (outcome.index < 0) {
                    const int pi = accountPlaylistIndexForKey(outcome.playlistKey);
                    if (pi >= 0 && pi < static_cast<int>(playlistCoverPaths_.size())) {
                        if (outcome.ok) {
                            const std::string owner =
                                accountPlaylists_[pi].ownerUid.empty()
                                    ? accountUid_
                                    : accountPlaylists_[pi].ownerUid;
                            playlistCoverPaths_[pi] = livePlaylistCoverPath(
                                baseDir_, owner, outcome.playlistKind);
                            playlistCoverTried_[pi] = 0;
                            playlistCoverLoaded_[pi] = 0;
                            if (pi < static_cast<int>(playlistCoverAttempts_.size())) {
                                playlistCoverAttempts_[pi] = 0;
                            }
                            if (pi < static_cast<int>(playlistCoverRetryAt_.size())) {
                                playlistCoverRetryAt_[pi] = 0.0;
                            }
                        } else {
                            schedulePlaylistCoverRetry(pi);
                        }
                        playlistCoverQueued_[pi] = 0;
                    }
#ifdef YMAUI_CONSOLE
                    if (!outcome.ok) {
                        std::fprintf(stderr, "[cover] playlist kind=%d failed: %s\n",
                                     outcome.playlistKind, outcome.error.c_str());
                    }
#endif
                } else if (outcome.index >= 0 && outcome.index < trackCount()) {
                    const int staticN = static_cast<int>(allTracks().size());
                    if (outcome.index < staticN) {
                        if (outcome.index < static_cast<int>(staticCoverPaths_.size())) {
                            if (outcome.ok) {
                                staticCoverPaths_[outcome.index] =
                                    liveTrackCoverPath(baseDir_, track(outcome.index).yandexId);
                                coverTried_[outcome.index] = 0;
                                if (outcome.index < static_cast<int>(coverAttempts_.size())) {
                                    coverAttempts_[outcome.index] = 0;
                                }
                                if (outcome.index < static_cast<int>(coverRetryAt_.size())) {
                                    coverRetryAt_[outcome.index] = 0.0;
                                }
                            } else {
                                scheduleTrackCoverRetry(outcome.index);
                            }
                            if (outcome.index < static_cast<int>(staticCoverQueued_.size())) {
                                staticCoverQueued_[outcome.index] = 0;
                            }
                        }
                    } else if (outcome.index < trackCount()) {
                        const size_t d = static_cast<size_t>(outcome.index - staticN);
                        if (d < dynamicCoverPaths_.size()) {
                            if (outcome.ok) {
                                dynamicCoverPaths_[d] =
                                    liveTrackCoverPath(baseDir_, track(outcome.index).yandexId);
                                coverTried_[outcome.index] = 0;
                                if (outcome.index < static_cast<int>(coverAttempts_.size())) {
                                    coverAttempts_[outcome.index] = 0;
                                }
                                if (outcome.index < static_cast<int>(coverRetryAt_.size())) {
                                    coverRetryAt_[outcome.index] = 0.0;
                                }
                            } else {
                                scheduleTrackCoverRetry(outcome.index);
                            }
                            if (d < dynamicCoverQueued_.size()) dynamicCoverQueued_[d] = 0;
                        }
                    }
#ifdef YMAUI_CONSOLE
                    if (outcome.ok) {
                        std::fprintf(stderr, "[cover] ok track=%s\n",
                                     track(outcome.index).yandexId.c_str());
                    } else {
                        std::fprintf(stderr, "[cover] track=%s failed: %s\n",
                                     track(outcome.index).yandexId.c_str(), outcome.error.c_str());
                    }
#endif
                }
                continue;
            }
            if (outcome.waveOp == 6) {
                applyAccountLibrary(outcome);
                continue;
            }
            if (outcome.waveOp == 7) {
                applyPlaylistTracks(outcome);
                continue;
            }
            if (outcome.waveOp == 8) {
                if (outcome.createdKind > 0) requestAccountLibrary();
                if (outcome.ok) {
                    toast(outcome.trackId.empty() ? "Плейлист создан"
                                                  : "Плейлист создан, трек добавлен");
                } else if (outcome.createdKind > 0) {
                    toast("Плейлист создан, но трек не добавился");
                } else {
                    toast("Не удалось создать плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 9) {
                if (outcome.ok) {
                    const int playlistIndex = accountPlaylistIndexForKey(outcome.playlistKey);
                    if (playlistIndex >= 0) {
                        Playlist& pl = accountPlaylists_[playlistIndex];
                        pl.revision = outcome.revision;
                        pl.trackCount += 1;
                    }
                    requestAccountLibrary();
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ >= 0) {
                        requestPlaylistTracks(selectedPlaylist_);
                    }
                    toast("Трек добавлен в плейлист");
                } else {
                    toast("Не удалось добавить трек в плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 10) {
                if (outcome.ok) {
                    const std::string id = track(outcome.index).yandexId;
                    if (outcome.target) dislikedYandexIds_.insert(id);
                    else dislikedYandexIds_.erase(id);
                    queueWaveFeedback(outcome.target ? "dislike" : "undislike", outcome.index);
                    if (trackMenuIndex_ == outcome.index) closeTrackMenu();
                    toast(outcome.target ? "Отмечено: не нравится" : "Оценка убрана");
                } else {
                    toast("Не удалось изменить оценку");
                }
                continue;
            }
            if (outcome.waveOp == 11) {
                if (outcome.gen != waveSearchGen_) continue;
                waveSearchLoading_ = false;
                waveSearchFor_ = outcome.query;
                waveSearchFailed_ = !outcome.ok;
                waveSearchApiResults_.clear();
                if (outcome.ok) {
                    for (const auto& wt : outcome.searchTracks) {
                        const int idx = ensureLiveTrack(wt);
                        if (idx >= 0 && !containsInt(waveSearchApiResults_, idx)) {
                            waveSearchApiResults_.push_back(idx);
                        }
                    }
                }
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[search] query='%s' ok=%d results=%zu err='%s'\n",
                             outcome.query.c_str(), outcome.ok ? 1 : 0,
                             outcome.searchTracks.size(), outcome.error.c_str());
#endif
                continue;
            }
            if (outcome.waveOp == 12) {
                const int playlistIndex = accountPlaylistIndexForKey(outcome.playlistKey);
                if (outcome.ok && playlistIndex >= 0) {
                    Playlist& pl = accountPlaylists_[playlistIndex];
                    if (outcome.revision > 0) pl.revision = outcome.revision;
                    const auto it = std::find_if(
                        pl.tracks.begin(), pl.tracks.end(), [&](int ti) {
                            return ti >= 0 && ti < trackCount() &&
                                   track(ti).yandexId == outcome.trackId;
                        });
                    if (it != pl.tracks.end()) {
                        pl.tracks.erase(it);
                        if (pl.trackCount > 0) pl.trackCount -= 1;
                    }
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ == playlistIndex) {
                        requestPlaylistTracks(playlistIndex);
                    }
                    requestAccountLibrary();
                    toast("Трек удалён из плейлиста");
                } else {
                    toast("Не удалось удалить трек из плейлиста");
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ == playlistIndex) {
                        requestPlaylistTracks(playlistIndex);
                    }
                }
                continue;
            }
            if (outcome.waveOp == 13) {
                if (outcome.ok) {
                    const int playlistIndex = accountPlaylistIndexForKey(outcome.playlistKey);
                    if (playlistIndex >= 0) {
                        accountPlaylists_[playlistIndex].title = outcome.playlistTitle;
                    }
                    requestAccountLibrary();
                    toast("Плейлист переименован");
                } else {
                    toast("Не удалось переименовать плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 14) {
                if (outcome.ok) {
                    closePlaylistMenu();
                    if (screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
                    beginPlaylistRemoval(outcome.playlistKey);
                    requestAccountLibrary();
                    toast("Плейлист удалён");
                } else {
                    toast("Не удалось удалить плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 15) {
                playlistReorderBusy_ = false;
                const int playlistIndex = accountPlaylistIndexForKey(outcome.playlistKey);
                if (outcome.ok) {
                    if (playlistIndex >= 0 && outcome.revision > 0) {
                        accountPlaylists_[playlistIndex].revision = outcome.revision;
                    }
                } else {
                    if (playlistIndex >= 0) {
                        auto& tracks = accountPlaylists_[playlistIndex].tracks;
                        if (outcome.toIndex >= 0 && outcome.toIndex < static_cast<int>(tracks.size())) {
                            const int moved = tracks[outcome.toIndex];
                            tracks.erase(tracks.begin() + outcome.toIndex);
                            const int restore =
                                std::clamp(outcome.fromIndex, 0, static_cast<int>(tracks.size()));
                            tracks.insert(tracks.begin() + restore, moved);
                        }
                    }
                    toast("Не удалось изменить порядок треков");
                }
                requestAccountLibrary();
                continue;
            }
            if (outcome.waveOp == 16) {
                if (outcome.ok) {
                    const int playlistIndex = accountPlaylistIndexForKey(outcome.playlistKey);
                    if (playlistIndex >= 0) removeAccountPlaylistLocal(playlistIndex);
                    requestAccountLibrary();
                    toast("Лайк убран");
                } else {
                    toast("Не удалось убрать лайк");
                }
                continue;
            }
            if (outcome.waveOp == 3) continue;
            if (outcome.waveOp == 1) {
                if (outcome.gen != waveNewGen_) continue;
                waveCreating_ = false;
                if (outcome.ok) {
                    applyWaveSession(outcome);
                } else if (waveRequestUser_) {
                    toast("Не удалось обновить Мою волну");
                }
                continue;
            }
            if (outcome.waveOp == 2) {
                if (outcome.gen != waveNextGen_) continue;
                waveFetching_ = false;
                if (!outcome.ok || !waveSessionActive_ ||
                    outcome.waveSessionId != waveSessionId_) {
                    waveNextAt_ = now_ + 2.0;
                    continue;
                }
                if (queueContext_ != 0) {
                    waveNextAt_ = -10.0;
                    continue;
                }
                appendWaveBatch(outcome.waveTracks);
                continue;
            }
            if (outcome.refresh) {
                if (!outcome.ok) continue;
                std::unordered_set<std::string> accountLikes(outcome.likedIds.begin(),
                                                              outcome.likedIds.end());
                for (int i = 0; i < trackCount() && i < static_cast<int>(liked_.size()); ++i) {
                    if (pendingLikes_.count(i)) continue;
                    liked_[i] = accountLikes.count(track(i).yandexId) ? 1 : 0;
                }
                continue;
            }
            auto gen = likeGen_.find(outcome.index);
            if (gen == likeGen_.end() || gen->second != outcome.gen) continue;
            pendingLikes_.erase(outcome.index);
            if (!outcome.ok && outcome.index >= 0 &&
                outcome.index < static_cast<int>(liked_.size())) {
                liked_[outcome.index] = outcome.target ? 0 : 1;
                if (accountLibraryLoaded_) {
                    accountLikedOrder_.erase(
                        std::remove(accountLikedOrder_.begin(), accountLikedOrder_.end(),
                                    outcome.index),
                        accountLikedOrder_.end());
                    if (!outcome.target) {
                        accountLikedOrder_.insert(accountLikedOrder_.begin(), outcome.index);
                    }
                }
                toast(outcome.target ? "Яндекс не добавил трек в лайки"
                                     : "Яндекс не убрал трек из лайков");
            }
        }
    }
    if (!waveQuery_.empty() && !likeToken_.empty() && likeWorker_.joinable() &&
        waveSearchFor_ != waveQuery_ && !waveSearchLoading_ &&
        now_ - waveSearchLastInputAt_ >= 0.30) {
        requestTrackSearch(waveQuery_);
    }
    if (queueContext_ == 0 && waveSessionActive_ && !waveCreating_ && !waveFetching_ &&
        !queue_.empty() && queueIndex_ + 2 >= static_cast<int>(queue_.size())) {
        requestWaveNext(false);
    }
    if (accountLibraryLoaded_ && screen_ == SCR_LIKED && now_ - libraryRefreshAt_ > 6.0) {
        requestAccountLibrary();
    }
    if (accountLibraryLoaded_ && !accountLibraryFetching_ && likedRefreshRetryAt_ > 0.0 &&
        now_ >= likedRefreshRetryAt_) {
        likedRefreshRetryAt_ = -10.0;
        requestAccountLibrary();
    }
    if (renderer_ && !renderer_->suspended()) prefetchCovers();
    updatePresence();
}

void App::updatePresence() {
    const bool haveTrack = current_ >= 0 && current_ < trackCount() &&
                           audioState_ != AUDIO_EMPTY;
    if (!haveTrack) {
        if (presenceEnabled_) {
            smtcUpdate("", "", "", false, false, false, 0.0, 0.0, "");
            smtcSetEnabled(false);
            presenceEnabled_ = false;
        }
        discord_.clear();
        return;
    }
    if (!presenceEnabled_) {
        smtcSetEnabled(true);
        presenceEnabled_ = true;
    }
    const Track& t = track(current_);
    const bool active = playing_ && audioState_ == AUDIO_READY;
    const double dur = audioState_ == AUDIO_READY ? currentDuration() : 0.0;
    const double pos =
        audioState_ == AUDIO_READY ? std::clamp(progress_, 0.0, std::max(0.0, dur)) : 0.0;
    smtcUpdate(fullTitle(t), t.artist, std::string(), active, true, true, pos, dur, "");
    discord_.update(fullTitle(t), t.artist, active, pos, dur);
}

void App::beginAudio(int index, bool /*playWhenReady*/) {
    if (index < 0 || index >= trackCount()) return;
    audioTrack_ = index;
    audioState_ = AUDIO_LOADING;
    audioError_.clear();
    audio_.load(track(index).yandexId, std::string());
}

void App::selectTrack(int index, bool newCover) {
    if (index < 0 || index >= trackCount()) return;
    current_ = index;
    progress_ = 0.0;
    if (newCover) {
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
    }
}

void App::togglePlay() {
    if (!hasAccount()) return;
    cancelPendingPinnedPlay();
    if (audioState_ == AUDIO_ERROR) {
        playing_ = true;
        progress_ = 0.0;
        beginAudio(current_, true);
        return;
    }
    if (playing_) {
        playing_ = false;
        audio_.stop();
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[media] paused\n");
#endif
        return;
    }
    playing_ = true;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[media] playing\n");
#endif
    if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
        if (progress_ >= currentDuration() - 0.05) progress_ = 0.0;
        audio_.startAt(progress_);
    } else if (audioState_ == AUDIO_LOADING && audioTrack_ == current_) {
        // The worker is still fetching; playback begins as soon as poll() installs it.
    } else {
        progress_ = 0.0;
        beginAudio(current_, true);
    }
}

void App::setPlaying(bool play) {
    if (playing_ != play) togglePlay();
}

bool App::isPlaying() const { return playing_; }

bool App::audioFadeActive() const { return audio_.fadeActive(); }

void App::startQueue(int context, const std::vector<int>& ids, int trackIndex) {
    if (ids.empty()) return;
    cancelPendingPinnedPlay();
    repeatTrack_ = false;
    if (context != 0) {
        if (waveCreating_) {
            ++waveNewGen_;
            waveCreating_ = false;
        }
        saveWaveForSource();
    }
    queueContext_ = context;
    if (context == 3) queuePlaylistIndex_ = selectedPlaylist_;
    queue_ = ids;
    auto it = std::find(queue_.begin(), queue_.end(), trackIndex);
    if (it == queue_.end()) {
        queue_.insert(queue_.begin(), trackIndex);
        queueIndex_ = 0;
    } else {
        queueIndex_ = static_cast<int>(it - queue_.begin());
    }
    current_ = trackIndex;
    progress_ = 0.0;
    playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, true);
}

bool App::hasWaveSource() const {
    return queueContext_ != 0 || waveByTrack_ || prefs_.act >= 0 || prefs_.chr >= 0 ||
           prefs_.mood >= 0 || prefs_.lang >= 0;
}

void App::clearWaveSource() {
    prefs_ = Prefs{};
    waveByTrack_ = false;
    waveByTrackSeed_ = -1;
    waveByTrackTitle_.clear();
    if (resumeSavedWave()) return;
    if (!likeToken_.empty() && likeWorker_.joinable()) {
        requestWaveSession(true, playing_);
        return;
    }
    applyWavePrefs();
}

void App::nextTrack(bool autoAdvance) {
    cancelPendingPinnedPlay();
    if (queueContext_ == 0 && waveSessionActive_) {
        if (queue_.empty()) return;
        if (queueIndex_ + 1 < static_cast<int>(queue_.size())) {
            if (waveStarted_.erase(current_)) {
                queueWaveFeedback("skip", current_, progress_, currentDuration());
            }
            ++queueIndex_;
            current_ = queue_[queueIndex_];
            progress_ = 0.0;
            if (autoAdvance) playing_ = true;
            coverSwapAt_ = now_;
            titlePulseAt_ = now_;
            auraPulseAt_ = now_;
            beginAudio(current_, playing_);
            return;
        }
        if (waveStarted_.erase(current_)) {
            queueWaveFeedback("skip", current_, progress_, currentDuration());
        }
        wavePendingAdvance_ = true;
        wavePendingAdvanceAuto_ = autoAdvance;
        if (autoAdvance) playing_ = true;
        requestWaveNext(true);
        return;
    }
    if (queue_.empty()) {
        queueContext_ = 0;
        queue_.clear();
        for (int i = 0; i < trackCount(); ++i) {
            if (i != current_) queue_.push_back(i);
        }
        queue_.insert(queue_.begin(), current_);
        queueIndex_ = 0;
    }
    if (queue_.empty()) return;
    int next = queueIndex_;
    if (shuffle_ && queue_.size() > 1) {
        do {
            next = static_cast<int>(rng_() % queue_.size());
        } while (next == queueIndex_);
    } else {
        next = (queueIndex_ + 1) % static_cast<int>(queue_.size());
    }
    queueIndex_ = next;
    current_ = queue_[next];
    progress_ = 0.0;
    if (autoAdvance) playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::prevTrack() {
    cancelPendingPinnedPlay();
    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && progress_ > 3.0) {
        progress_ = 0.0;
        if (playing_) audio_.startAt(0.0);
        return;
    }
    if (queue_.empty()) return;
    if (queueContext_ == 0 && waveSessionActive_) {
        if (queueIndex_ <= 0) {
            progress_ = 0.0;
            if (playing_) audio_.startAt(0.0);
            return;
        }
        if (waveStarted_.erase(current_)) {
            queueWaveFeedback("skip", current_, progress_, currentDuration());
        }
        --queueIndex_;
        current_ = queue_[queueIndex_];
        progress_ = 0.0;
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
        beginAudio(current_, playing_);
        return;
    }
    int prev = queueIndex_;
    if (shuffle_ && queue_.size() > 1) {
        do {
            prev = static_cast<int>(rng_() % queue_.size());
        } while (prev == queueIndex_);
    } else {
        prev = (queueIndex_ - 1 + static_cast<int>(queue_.size())) % static_cast<int>(queue_.size());
    }
    queueIndex_ = prev;
    current_ = queue_[prev];
    progress_ = 0.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::seekTo(double seconds) {
    if (audioState_ != AUDIO_READY || audioTrack_ != current_) return;
    const double dur = audio_.duration();
    if (dur <= 0.1) return;
    progress_ = std::clamp(seconds, 0.0, std::max(0.0, dur - 0.05));
    if (playing_) audio_.startAt(progress_);
}

void App::seekBy(double seconds) {
    if (audioState_ != AUDIO_READY || audioTrack_ != current_) return;
    seekTo(progress_ + seconds);
}

void App::applyWavePrefs() {
    waveByTrack_ = false;
    waveByTrackSeed_ = -1;
    waveByTrackTitle_.clear();
    waveSeedOverride_.clear();
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    requestWaveSession(true, playing_);
}

void App::refreshWave() {
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    if (waveByTrack_) {
        if (waveByTrackSeed_ >= 0 && waveByTrackSeed_ < trackCount()) {
            waveSeedOverride_ = {"track:" + track(waveByTrackSeed_).yandexId};
        } else {
            waveSeedOverride_.clear();
        }
    }
    refreshAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    requestWaveSession(true, playing_);
    toast("Обновляю Мою волну…");
}

void App::toggleLike(int index) {
    if (index < 0 || index >= trackCount()) return;
    const bool was = liked_[index] != 0;
    const bool target = !was;
    liked_[index] = target ? 1 : 0;
    if (accountLibraryLoaded_) {
        accountLikedOrder_.erase(
            std::remove(accountLikedOrder_.begin(), accountLikedOrder_.end(), index),
            accountLikedOrder_.end());
        if (target) accountLikedOrder_.insert(accountLikedOrder_.begin(), index);
    }
    queueWaveFeedback(target ? "like" : "unlike", index);
    likeAnimAt_[index] = now_;
    toast(was ? "Убрано из «Мне нравится»" : "Добавлено в «Мне нравится»");
    const unsigned long long gen = ++likeSeq_;
    likeGen_[index] = gen;
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    pendingLikes_.insert(index);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.index = index;
        job.target = target;
        job.gen = gen;
        job.trackId = track(index).yandexId;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::goScreen(Screen screen) {
    expandedOpen_ = false;
    expandedAnim_ = 0.f;
    expandedControlsAnim_ = 0.f;
    repeatTrack_ = false;
    cancelPendingPinnedPlay();
    if (screen_ == screen) {
        scrollTarget_ = 0.f;
        searchFocused_ = false;
        volumeOpen_ = false;
        likedMenuOpen_ = false;
        return;
    }
    playlistTrackGhost_ = TrackRemovalGhost{};
    playlistRowOffsets_.clear();
    screen_ = screen;
    screenChangedAt_ = now_;
    lastListTop_ = -1.f;
    scrollTarget_ = 0.f;
    scroll_ = 0.f;
    searchFocused_ = false;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    pressedId_ = 0;
    hoverId_ = 0;
    pinDragArmed_ = false;
    pinDragActive_ = false;
    pinDragReordered_ = false;
    pinDragKey_.clear();
    trackDragArmed_ = false;
    trackDragActive_ = false;
    trackDragFrom_ = -1;
    trackDragTarget_ = -1;
    trackDragPlaylist_ = -1;
    waveSearchFocused_ = false;
    waveQuery_.clear();
    searchAnim_ = 0.f;
    searchDismissQuery_.clear();
    searchDismissIds_.clear();
    waveSearchScroll_ = 0;
    trackMenuIndex_ = -1;
    newPlaylistOpen_ = false;
    trackMenuClosing_ = false;
    trackMenuAnim_ = 0.f;
    trackMenuPage_ = 0;
    playlistName_.clear();
    playlistMenuPage_ = -1;
    playlistMenuIndex_ = -1;
    playlistMenuKey_.clear();
    playlistMenuClosing_ = false;
    playlistMenuAnim_ = 0.f;
    addDialogMode_ = 0;
    addDialogClosing_ = false;
    addDialogAnim_ = 0.f;
    contextMenuOpen_ = false;
    contextMenuKind_ = 0;
    contextMenuIndex_ = -1;
    contextMenuPlaylistKey_.clear();
    contextMenuWaveId_ = 0;
    contextMenuAnim_ = 0.f;
    waveRenameOpen_ = false;
    waveRenameClosing_ = false;
    waveRenameId_ = 0;
    waveRenameAnim_ = 0.f;
    waveRenameText_.clear();
    pendingPinnedPlaylistPlay_ = false;
    pendingPinnedPlaylistKey_.clear();
    if (screen == SCR_WAVE) {
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
    }
    if (accountLibraryLoaded_ && (screen == SCR_COLLECTION || screen == SCR_LIKED) &&
        (screen == SCR_LIKED || now_ - libraryRefreshAt_ > 12.0)) {
        requestAccountLibrary();
    }
}

void App::playTrackFromVisible(int index) {
    const bool currentInProgress =
        playing_ || (audioState_ == AUDIO_READY && progress_ > 0.0 &&
                     progress_ < currentDuration() - 0.05);
    if (index == current_ && currentInProgress) return;
    if (!waveQuery_.empty()) {
        auto ids = waveSearchResults();
        startQueue(4, ids, index);
        waveSearchFocused_ = false;
    } else if (screen_ == SCR_LIKED) {
        auto ids = visibleLikedIds();
        startQueue(2, ids, index);
    } else if (screen_ == SCR_PLAYLIST) {
        const auto& playlists = playlistsNow();
        if (selectedPlaylist_ >= 0 && selectedPlaylist_ < static_cast<int>(playlists.size())) {
            startQueue(3, playlists[selectedPlaylist_].tracks, index);
        }
    }
}

void App::listenLiked() {
    if (playing_ && queueContext_ == 2) {
        togglePlay();
        return;
    }
    if (queueContext_ == 2 && !queue_.empty() && containsInt(queue_, current_)) {
        playing_ = true;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            audio_.startAt(progress_);
        } else if (audioState_ == AUDIO_ERROR || audioTrack_ != current_) {
            beginAudio(current_, true);
        }
        return;
    }
    auto ids = visibleLikedIds();
    if (ids.empty()) {
        toast("Под этот запрос нет треков");
        return;
    }
    startQueue(2, ids, ids[0]);
}

void App::shuffleLiked() {
    if (shuffle_) {
        shuffle_ = false;
        shuffleAt_ = now_;
        toast("Перемешивание выключено");
        return;
    }
    shuffle_ = true;
    shuffleAt_ = now_;
    toast("Перемешивание включено");
    auto ids = visibleLikedIds();
    if (ids.empty()) return;
    int pick = static_cast<int>(rng_() % ids.size());
    startQueue(2, ids, ids[pick]);
}

void App::listenPlaylist() {
    const auto& playlists = playlistsNow();
    if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
    const auto& ids = playlists[selectedPlaylist_].tracks;
    if (ids.empty()) {
        if (accountLibraryLoaded_) {
            if (!playlistLoading_) requestPlaylistTracks(selectedPlaylist_);
            toast("Загружаю плейлист…");
        } else {
            toast("Нет доступных треков");
        }
        return;
    }
    const bool sameQueue = queueContext_ == 3 && queue_ == ids;
    if (sameQueue && playing_) {
        togglePlay();
        return;
    }
    if (sameQueue && containsInt(queue_, current_)) {
        playing_ = true;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            audio_.startAt(progress_);
        } else if (audioState_ == AUDIO_ERROR || audioTrack_ != current_) {
            beginAudio(current_, true);
        }
        return;
    }
    startQueue(3, ids, ids[0]);
}

void App::shufflePlaylist() {
    const auto& playlists = playlistsNow();
    if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
    const auto& ids = playlists[selectedPlaylist_].tracks;
    if (shuffle_) {
        shuffle_ = false;
        shuffleAt_ = now_;
        toast("Перемешивание выключено");
        return;
    }
    shuffle_ = true;
    shuffleAt_ = now_;
    toast("Перемешивание включено");
    if (ids.empty()) {
        if (accountLibraryLoaded_) {
            if (!playlistLoading_) requestPlaylistTracks(selectedPlaylist_);
            toast("Загружаю плейлист…");
        } else {
            toast("Нет доступных треков");
        }
    } else {
        startQueue(3, ids, ids[rng_() % ids.size()]);
    }
}

void App::downloadLiked() {
    likedMenuOpen_ = false;
    auto ids = visibleLikedIds();
    if (ids.empty()) {
        toast("Список пуст");
        return;
    }
    const std::string path = baseDir_ + "mne-nravitsya.txt";
    std::ostringstream f;
    f << "\xEF\xBB\xBF";
    f << "МНЕ НРАВИТСЯ\n";
    f << "========================\n\n";
    int n = 1;
    for (int idx : ids) {
        const Track& t = track(idx);
        f << (n < 10 ? "0" : "") << n << ". " << fullTitle(t) << " — " << t.artist << " ["
          << formatTime(t.duration) << "]  (Яндекс Музыка, id " << t.yandexId << ")\n";
        ++n;
    }
    f << "\nИсточник метаданных и аудио: Яндекс Музыка (api.music.yandex.net)\n";
    if (!writeTextFileUtf8(path, f.str())) {
        toast("Не удалось сохранить список");
        return;
    }
    toast("Список сохранён");
}

void App::resetLikedFilters() {
    query_.clear();
    filter_ = 0;
    searchFocused_ = false;
    scrollTarget_ = 0.f;
    scroll_ = 0.f;
}

void App::toggleMute() {
    if (volume_ > 0.001f) {
        volumeBeforeMute_ = volume_;
        setVolume(0.f);
    } else {
        setVolume(volumeBeforeMute_ > 0.01f ? volumeBeforeMute_ : 0.7f);
    }
}

void App::openExpandedPlayer() {
    if (expandedOpen_) return;
    expandedCoverShownTrack_ = current_;
    expandedCoverFadeFrom_ = -1;
    expandedCoverSwapAt_ = -10.0;
    expandedOpen_ = true;
    expandedAnim_ = 0.f;
    expandedControlsAnim_ = 0.f;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    searchFocused_ = false;
    waveSearchFocused_ = false;
}

void App::closeExpandedPlayer() {
    if (expandedOpen_) expandedOpen_ = false;
    volumeOpen_ = false;
}

void App::setVolume(float value) {
    volume_ = clampf(value, 0.f, 1.f);
    if (volume_ > 0.001f) volumeBeforeMute_ = volume_;
    audio_.setVolume(volume_);
}

void App::updateSliderFromMouse(int id, float x) {
    const float fx = static_cast<float>(x);
        if (id == RID_SEEK_HERO || id == RID_MINI_SEEK || id == RID_EXPANDED_SEEK) {
            const Rect* r = nullptr;
            const Region* reg = findRegion(id);
            if (reg) r = &reg->rect;
            else if (id == RID_SEEK_HERO) r = &heroSeekRect_;
            else if (id == RID_MINI_SEEK) r = &miniSeekRect_;
            else r = &expandedSeekRect_;
        if (!r || r->w <= 1.f) return;
        const double frac = std::clamp((fx - r->x) / r->w, 0.f, 1.f);
        const double dur = (audioState_ == AUDIO_READY && audioTrack_ == current_ &&
                            audio_.duration() > 0.2)
                               ? audio_.duration()
                               : static_cast<double>(track(current_).duration);
        seekPreview_ = frac * dur;
    }
}

void App::updateVolumeFromMouse(float y) {
    const float h = volumeSliderRect_.h;
    if (h <= 1.f) return;
    setVolume(std::clamp(1.f - (y - volumeSliderRect_.y) / h, 0.f, 1.f));
}

void App::updateBrightnessFromMouse(float x) {
    const float w = settingsBrightnessRect_.w;
    if (w <= 1.f) return;
    const float frac = std::clamp((x - settingsBrightnessRect_.x) / w, 0.f, 1.f);
    appBrightness_ = static_cast<int>(std::lround(frac * 100.f));
}

void App::invoke(int id) {
    if (id <= 0) return;
    if (anyOverlayClosing()) return;
    if (id == RID_UPDATE_BUTTON) {
        if (updatePhase_ == UPDATE_AVAILABLE) startUpdateDownload();
        return;
    }
    if (id == RID_SETTINGS_CHECK_UPDATES) {
        if (updatePhase_ == UPDATE_IDLE) requestUpdateCheck(true);
        return;
    }
    if (id == RID_PINNED_UNPIN_LIKED) {
        toggleLikedPin();
        return;
    }
    if (id == RID_PINNED_LIKED) {
        playPinnedLiked();
        return;
    }
        auto contextPlaylistIndex = [&]() {
            if (contextMenuKind_ != 1 || contextMenuPlaylistKey_.empty()) return -1;
            return accountPlaylistIndexForKey(contextMenuPlaylistKey_);
    };
    auto contextWaveIndex = [&]() {
        if (contextMenuKind_ != 2 || contextMenuWaveId_ <= 0) return -1;
        for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
            if (wavePresets_[i].id == contextMenuWaveId_) return i;
        }
        return -1;
    };
    if (id >= RID_TRACK_MORE_BASE && id < RID_TRACK_MORE_BASE + trackCount()) {
        openTrackMenu(id - RID_TRACK_MORE_BASE);
        trackMenuPreferLeft_ = true;
        return;
    }
    if (id >= RID_TRACK_MENU_PLAYLIST_BASE && id < RID_TRACK_MENU_PLAYLIST_BASE + 50) {
        if (trackMenuIndex_ >= 0) {
            const int trackIndex = trackMenuIndex_;
            closeTrackMenu();
            requestAddToPlaylist(trackIndex, id - RID_TRACK_MENU_PLAYLIST_BASE);
        }
        return;
    }
    if (id >= RID_PLAY_TRACK_BASE && id < RID_PLAY_TRACK_BASE + trackCount()) {
        // A double click on a tile that opens a list can otherwise replay the
        // second click as a click on the first track of the newly opened list.
        if (now_ - screenChangedAt_ < 0.3) return;
        playTrackFromVisible(id - RID_PLAY_TRACK_BASE);
        return;
    }
    if (id >= RID_LIKE_TRACK_BASE && id < RID_LIKE_TRACK_BASE + trackCount()) {
        toggleLike(id - RID_LIKE_TRACK_BASE);
        return;
    }
    if (id >= RID_PINNED_UNPIN_PLAYLIST_BASE && id < RID_PINNED_UNPIN_PLAYLIST_BASE + 10000) {
        unpinPinnedPlaylist(id - RID_PINNED_UNPIN_PLAYLIST_BASE);
        return;
    }
    if (id >= RID_PINNED_UNPIN_TRACK_BASE && id < RID_PINNED_UNPIN_TRACK_BASE + 10000) {
        unpinPinnedTrack(id - RID_PINNED_UNPIN_TRACK_BASE);
        return;
    }
    if (id >= RID_PINNED_PLAYLIST_BASE && id < RID_PINNED_PLAYLIST_BASE + 10000) {
        openPinnedPlaylist(id - RID_PINNED_PLAYLIST_BASE);
        return;
    }
    if (id >= RID_PINNED_TRACK_BASE && id < RID_PINNED_TRACK_BASE + 10000) {
        playPinnedTrack(id - RID_PINNED_TRACK_BASE);
        return;
    }
    if (id >= RID_PINNED_UNPIN_WAVE_BASE && id < RID_PINNED_UNPIN_WAVE_BASE + 10000) {
        toggleWavePin(id - RID_PINNED_UNPIN_WAVE_BASE);
        return;
    }
    if (id >= RID_PINNED_WAVE_BASE && id < RID_PINNED_WAVE_BASE + 10000) {
        openWavePreset(id - RID_PINNED_WAVE_BASE);
        return;
    }
    if (id >= RID_OPEN_WAVE_PRESET_BASE && id < RID_OPEN_WAVE_PRESET_BASE + 500) {
        openWavePreset(id - RID_OPEN_WAVE_PRESET_BASE);
        return;
    }
    if (id >= RID_WAVE_OPTION_BASE && id < RID_WAVE_OPTION_BASE + 32) {
        const int k = id - RID_WAVE_OPTION_BASE;
        const int group = k / 8;
        const int value = k % 8;
        int* slot = nullptr;
        if (group == 0) slot = &waveDraft_.act;
        else if (group == 1) slot = &waveDraft_.chr;
        else if (group == 2) slot = &waveDraft_.mood;
        else if (group == 3) slot = &waveDraft_.lang;
        if (slot && value < static_cast<int>(waveGroups()[group].options.size())) {
            *slot = (*slot == value) ? -1 : value;
        }
        return;
    }
    if (id >= RID_SETTINGS_SWATCH_BASE && id < RID_SETTINGS_SWATCH_BASE + 9) {
        static const float hues[] = {52.f, 18.f, 330.f, 292.f, 258.f, 220.f, 188.f, 148.f};
        const int k = id - RID_SETTINGS_SWATCH_BASE;
        waveFixedHue_ = (k == 0) ? -1.f : hues[std::clamp(k - 1, 0, 7)];
        saveAppSettings();
        return;
    }
    if (id >= RID_PREF_BASE && id < RID_PREF_BASE + 32) {
        const int k = id - RID_PREF_BASE;
        const int group = k / 8;
        const int value = k % 8;
        int* slot = nullptr;
        if (group == 0) slot = &prefs_.act;
        else if (group == 1) slot = &prefs_.chr;
        else if (group == 2) slot = &prefs_.mood;
        else if (group == 3) slot = &prefs_.lang;
        if (!slot) return;
        if (value < static_cast<int>(waveGroups()[group].options.size())) {
            *slot = (*slot == value) ? -1 : value;
            applyWavePrefs();
        }
        return;
    }
    if (id >= RID_FILTER_BASE &&
        id < RID_FILTER_BASE + static_cast<int>(likedFilterNamesNow().size())) {
        filter_ = id - RID_FILTER_BASE;
        scrollTarget_ = 0.f;
        searchFocused_ = false;
        return;
    }
    if (id >= RID_OPEN_PLAYLIST_BASE && id < RID_OPEN_PLAYLIST_BASE + kMaxAccountPlaylists) {
        const int index = id - RID_OPEN_PLAYLIST_BASE;
        if (index >= 0 && index < static_cast<int>(playlistsNow().size())) {
            openPlaylist(index);
        }
        return;
    }
    switch (id) {
        case RID_NAV_WAVE: goScreen(SCR_WAVE); break;
        case RID_NAV_COLLECTION: goScreen(SCR_COLLECTION); break;
        case RID_LIKED_BACK: goScreen(SCR_COLLECTION); break;
        case RID_NAV_SETTINGS:
            if (settingsOpen_ && settingsMode_ == 1) {
                settingsOpen_ = false;
            } else {
                settingsOpen_ = true;
                settingsMode_ = 1;
                settingsOpenedAt_ = now_;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_OPEN_LIKED: goScreen(SCR_LIKED); break;
        case RID_PLAYLIST_BACK: goScreen(SCR_COLLECTION); break;
        case RID_COLLECTION_BACK: goScreen(SCR_WAVE); break;
        case RID_COLLECTION_VIEW_GRID:
        case RID_COLLECTION_VIEW_LIST: {
            const bool list = id == RID_COLLECTION_VIEW_LIST;
            if (collectionListView_ != list) {
                collectionViewPrevList_ = collectionListView_;
                collectionListView_ = list;
                collectionViewAnim_ = 0.f;
                scroll_ = 0.f;
                scrollTarget_ = 0.f;
                saveAppSettings();
            }
            break;
        }
        case RID_NEW_PLAYLIST:
            if (addDialogMode_ == 0) {
                addDialogMode_ = 1;
                addDialogClosing_ = false;
                addDialogAnim_ = 0.f;
                waveDraft_ = Prefs{};
                waveDraftColor_ = static_cast<int>(rng_() % 8u);
                settingsOpen_ = false;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
                searchFocused_ = false;
            }
            break;
        case RID_ADD_CLOSE:
        case RID_ADD_X:
            dismissAddDialog();
            break;
        case RID_ADD_BLOCK:
            break;
        case RID_ADD_PLAYLIST:
            if (likeToken_.empty() || accountUid_.empty()) {
                toast("Нужно войти в аккаунт Яндекс Музыки");
            } else if (!accountLibraryLoaded_) {
                toast("Библиотека ещё загружается — попробуйте через секунду");
                requestAccountLibrary();
            } else {
                dismissAddDialog();
                playlistName_.clear();
                newPlaylistOpen_ = true;
                trackMenuIndex_ = -1;
                trackMenuPage_ = 2;
                trackMenuAnim_ = 0.f;
                trackSubmenuAnim_ = 0.f;
                trackMenuClosing_ = false;
                settingsOpen_ = false;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
                searchFocused_ = false;
            }
            break;
        case RID_ADD_WAVE:
            addDialogMode_ = 2;
            addDialogClosing_ = false;
            addDialogAnim_ = 0.f;
            waveDraft_ = Prefs{};
            break;
        case RID_ADD_COLOR:
            if (addDialogMode_ != 0 && !addDialogClosing_) {
                waveDraftColor_ = (waveDraftColor_ + 1) % 8;
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[wave] draft color=%d\n", waveDraftColor_);
#endif
            }
            break;
        case RID_ADD_BACK:
            if (addDialogMode_ == 2) dismissAddDialog();
            break;
        case RID_ADD_DONE:
            if (addDialogMode_ == 2) createWaveDraft();
            break;
        case RID_AUTH_PASTE: pasteAuthFromClipboard(); break;
        case RID_AUTH_IMPORT: importInstalledAuth(); break;
        case RID_AUTH_CODE: requestDeviceLogin(); break;
        case RID_AUTH_COPY_CODE:
            if (copyAuthCode()) {
                authCopiedAt_ = now_;
                toast("Код скопирован");
            } else {
                toast("Не удалось скопировать код");
            }
            break;
        case RID_AUTH_CANCEL:
            if (hasAccount()) dismissAuthOverlay();
            break;
        case RID_WAVE_SEARCH:
            waveSearchFocused_ = true;
            searchFocused_ = false;
            break;
        case RID_WAVE_SEARCH_CLEAR:
            waveQuery_.clear();
            waveSearchScroll_ = 0;
            waveSearchFor_.clear();
            waveSearchApiResults_.clear();
            waveSearchFailed_ = false;
            waveSearchLastInputAt_ = now_;
            waveSearchFocused_ = true;
            break;
        case RID_PLAYLIST_MENU:
            if (screen_ == SCR_PLAYLIST && selectedPlaylist_ >= 0 &&
                selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
                accountPlaylists_[selectedPlaylist_].kind > 0) {
                playlistMenuIndex_ = selectedPlaylist_;
                playlistMenuKey_ = playlistKey(accountPlaylists_[selectedPlaylist_]);
                playlistMenuPage_ = 0;
                playlistMenuAnim_ = 0.f;
                playlistMenuClosing_ = false;
                trackMenuIndex_ = -1;
                newPlaylistOpen_ = false;
                trackMenuClosing_ = false;
                settingsOpen_ = false;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_PLAYLIST_MENU_CLOSE:
            closePlaylistMenu();
            break;
        case RID_PLAYLIST_MENU_RENAME:
            if (playlistMenuPage_ == 0 && playlistMenuIndex_ >= 0 &&
                playlistMenuIndex_ < static_cast<int>(accountPlaylists_.size()) &&
                !accountPlaylists_[playlistMenuIndex_].liked) {
                playlistRename_ = accountPlaylists_[playlistMenuIndex_].title;
                playlistMenuPage_ = 1;
            }
            break;
        case RID_PLAYLIST_MENU_DELETE:
            if (playlistMenuPage_ == 0) playlistMenuPage_ = 2;
            break;
        case RID_PLAYLIST_MENU_BACK:
            if (playlistMenuPage_ == 1) {
                playlistMenuPage_ = 0;
            } else {
                closePlaylistMenu();
            }
            break;
        case RID_PLAYLIST_MENU_NAME:
            break;
        case RID_PLAYLIST_MENU_SUBMIT:
            submitPlaylistRename();
            break;
        case RID_PLAYLIST_MENU_CONFIRM:
            if (playlistMenuPage_ == 2 && playlistMenuIndex_ >= 0 &&
                playlistMenuIndex_ < static_cast<int>(accountPlaylists_.size())) {
                const int index = playlistMenuIndex_;
                const bool unlike = accountPlaylists_[index].liked;
                closePlaylistMenu();
                if (unlike) requestRemovePlaylistLike(index);
                else requestDeletePlaylist(index);
            }
            break;
        case RID_CONTEXT_CLOSE:
            dismissContextMenu();
            break;
        case RID_CONTEXT_BLOCK:
            break;
        case RID_CONTEXT_PIN:
            if (contextMenuKind_ == 1) {
                const int index = contextPlaylistIndex();
                dismissContextMenu();
                if (index >= 0) togglePlaylistPin(index);
                else toast("Плейлист не найден");
            } else if (contextMenuKind_ == 2) {
                const int index = contextWaveIndex();
                dismissContextMenu();
                if (index >= 0) toggleWavePin(index);
                else toast("Волна не найдена");
            } else if (contextMenuKind_ == 3) {
                dismissContextMenu();
                toggleLikedPin();
            }
            break;
        case RID_CONTEXT_RENAME:
            if (contextMenuKind_ == 1) {
                const int index = contextPlaylistIndex();
                dismissContextMenu();
                if (index < 0) break;
                if (accountPlaylists_[index].liked) break;
                playlistRename_ = accountPlaylists_[index].title;
                playlistMenuIndex_ = index;
                playlistMenuKey_ = contextMenuPlaylistKey_;
                playlistMenuPage_ = 1;
                playlistMenuAnim_ = 0.f;
                playlistMenuClosing_ = false;
            } else if (contextMenuKind_ == 2) {
                const int index = contextWaveIndex();
                dismissContextMenu();
                if (index >= 0) openWaveRename(index);
                else toast("Волна не найдена");
            }
            break;
        case RID_CONTEXT_DELETE:
            if (contextMenuKind_ == 1) {
                const int index = contextPlaylistIndex();
                dismissContextMenu();
                if (index < 0) break;
                playlistMenuIndex_ = index;
                playlistMenuKey_ = contextMenuPlaylistKey_;
                playlistMenuPage_ = 2;
                playlistMenuAnim_ = 0.f;
                playlistMenuClosing_ = false;
            } else if (contextMenuKind_ == 2) {
                const int index = contextWaveIndex();
                dismissContextMenu();
                if (index >= 0) beginWaveRemoval(wavePresets_[index].id);
                else toast("Волна не найдена");
            }
            break;
        case RID_TRACK_MENU_ADD_PLAYLIST:
            if (trackMenuIndex_ >= 0) {
                if (trackMenuPage_ == 1) {
                    trackMenuPage_ = 0;
                } else if (likeToken_.empty()) {
                    toast("Нужно войти в аккаунт Яндекс Музыки");
                } else if (!accountLibraryLoaded_) {
                    toast("Библиотека ещё загружается — попробуйте через секунду");
                    requestAccountLibrary();
                } else {
                    trackMenuPage_ = 1;
                    trackMenuScroll_ = 0;
                }
            }
            break;
        case RID_TRACK_MENU_ADD_LIKED:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                if (idx >= 0 && idx < static_cast<int>(liked_.size()) && liked_[idx]) {
                    closeTrackMenu();
                    toast("Уже в «Мне нравится»");
                } else {
                    closeTrackMenu();
                    toggleLike(idx);
                }
            }
            break;
        case RID_TRACK_MENU_REPEAT:
            if (trackMenuIndex_ >= 0) {
                repeatTrack_ = !repeatTrack_;
                closeTrackMenu();
                toast(repeatTrack_ ? "Повтор трека включён" : "Повтор трека выключен");
            }
            break;
        case RID_TRACK_MENU_WAVE:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                closeTrackMenu();
                requestWaveByTrack(idx);
            }
            break;
        case RID_TRACK_MENU_PIN:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                closeTrackMenu();
                toggleTrackPin(idx);
            }
            break;
        case RID_TRACK_MENU_DISLIKE:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                requestToggleDislike(idx);
                if (likeToken_.empty()) closeTrackMenu();
            }
            break;
        case RID_TRACK_MENU_REMOVE_PLAYLIST:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                closeTrackMenu();
                requestRemoveTrackFromPlaylist(idx);
            }
            break;
        case RID_TRACK_MENU_CREATE:
            trackMenuPage_ = 2;
            trackSubmenuAnim_ = 0.f;
            trackMenuAnim_ = 0.f;
            playlistName_.clear();
            break;
        case RID_TRACK_MENU_SUBMIT: {
            const std::string name = playlistName_;
            if (newPlaylistOpen_) {
                if (name.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    closeTrackMenu();
                    requestCreatePlaylist(name);
                }
            } else if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                if (name.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    closeTrackMenu();
                    requestCreatePlaylist(name, idx);
                }
            }
            break;
        }
        case RID_TRACK_MENU_BACK:
            if (newPlaylistOpen_) {
                closeTrackMenu();
            } else if (trackMenuPage_ == 2) {
                trackMenuPage_ = 1;
                trackSubmenuAnim_ = 0.f;
                trackMenuAnim_ = 0.f;
            } else if (trackMenuPage_ == 1) {
                trackMenuPage_ = 0;
            } else {
                closeTrackMenu();
            }
            break;
        case RID_TRACK_MENU_CLOSE:
            closeTrackMenu();
            break;
        case RID_TRACK_MENU_NAME: break;
        case RID_WAVE_RENAME_BLOCK:
        case RID_WAVE_RENAME_NAME:
            break;
        case RID_WAVE_RENAME_CLOSE:
        case RID_WAVE_RENAME_BACK:
            closeWaveRename();
            break;
        case RID_WAVE_RENAME_SAVE:
            submitWaveRename();
            break;
        case RID_WAVE_FILTER_CLEAR: clearWaveSource(); break;
        case RID_PLAYLIST_LISTEN: listenPlaylist(); break;
        case RID_PLAYLIST_SHUFFLE: shufflePlaylist(); break;
        case RID_PLAY:
        case RID_MINI_PLAY: togglePlay(); break;
        case RID_PREV:
        case RID_MINI_PREV: prevTrack(); break;
        case RID_NEXT:
        case RID_MINI_NEXT: nextTrack(false); break;
        case RID_LIKE_CURRENT:
        case RID_MINI_LIKE: toggleLike(current_); break;
            case RID_SHUFFLE:
            case RID_MINI_SHUFFLE:
                shuffle_ = !shuffle_;
                shuffleAt_ = now_;
                toast(shuffle_ ? "Перемешивание включено" : "Перемешивание выключено");
                break;
            case RID_VOLUME_BTN:
                toggleMute();
                break;
        case RID_SETTINGS_OPEN:
            if (screen_ == SCR_WAVE) {
                settingsOpen_ = true;
                settingsMode_ = 0;
                settingsOpenedAt_ = now_;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_WAVE_COVER:
        case RID_MINI_COVER:
            openExpandedPlayer();
            break;
        case RID_MINI_MORE:
            openTrackMenu(current_);
            break;
        case RID_EXPANDED_BLOCK:
            break;
        case RID_EXPANDED_CLOSE:
            closeExpandedPlayer();
            break;
        case RID_EXPANDED_PLAY:
            togglePlay();
            break;
        case RID_EXPANDED_PREV:
            prevTrack();
            break;
        case RID_EXPANDED_NEXT:
            nextTrack(false);
            break;
            case RID_EXPANDED_REPEAT:
            case RID_MINI_REPEAT:
                repeatTrack_ = !repeatTrack_;
            toast(repeatTrack_ ? "Повтор трека включён" : "Повтор трека выключен");
            break;
        case RID_EXPANDED_MORE:
            openTrackMenu(current_);
            break;
        case RID_EXPANDED_LIKE:
            toggleLike(current_);
            break;
        case RID_SETTINGS_CLOSE:
        case RID_SETTINGS_BACKDROP: settingsOpen_ = false; break;
        case RID_SETTINGS_REFRESH: refreshWave(); break;
        case RID_SETTINGS_INTRO:
            disableIntroAnimation_ = !disableIntroAnimation_;
            if (disableIntroAnimation_) introActive_ = false;
            saveAppSettings();
            break;
        case RID_SETTINGS_COVER_ANIM:
            coverAnimationEnabled_ = !coverAnimationEnabled_;
            saveAppSettings();
            break;
        case RID_SETTINGS_VIBRATION:
            waveVibrationEnabled_ = !waveVibrationEnabled_;
            saveAppSettings();
            break;
        case RID_SETTINGS_CHANGE_TOKEN:
            showAuthOverlay();
            authBusy_ = false;
            authError_.clear();
            hasInstalledSession_ = !yandexInstalledMusicToken().empty();
            break;
        case RID_SETTINGS_REFRESH_LIBRARY:
            requestAccountLibrary();
            toast("Обновляю библиотеку…");
            break;
        case RID_SETTINGS_WAVE_OPTS: settingsMode_ = 0; break;
        case RID_LISTEN: listenLiked(); break;
        case RID_LIKED_SHUFFLE: shuffleLiked(); break;
        case RID_LIKED_MORE:
            likedMenuOpen_ = !likedMenuOpen_;
            likedMenuAt_ = now_;
            volumeOpen_ = false;
            break;
        case RID_LIKED_DOWNLOAD:
        case RID_MENU_DOWNLOAD: downloadLiked(); break;
        case RID_SEARCH: searchFocused_ = true; break;
        case RID_RESET_LIKED: resetLikedFilters(); break;
        case RID_MENU_DISMISS: likedMenuOpen_ = false; break;
        case RID_MENU_RESTART: {
            likedMenuOpen_ = false;
            auto ids = visibleLikedIds();
            if (ids.empty()) toast("Ничего не найдено");
            else startQueue(2, ids, ids[0]);
            break;
        }
        case RID_MENU_SHUFFLE: {
            likedMenuOpen_ = false;
            shuffle_ = true;
            shuffleAt_ = now_;
            auto ids = visibleLikedIds();
            if (ids.empty()) toast("Ничего не найдено");
            else startQueue(2, ids, ids[rng_() % ids.size()]);
            break;
        }
        case RID_VOL_DISMISS: volumeOpen_ = false; break;
        default: break;
    }
}

void App::contextMenuAt(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    if (authOverlay_) return;
    if (contextMenuOpen_) {
        dismissContextMenu();
        return;
    }
    if (anyOverlayClosing()) return;
    if (addDialogMode_ != 0 || trackMenuIndex_ >= 0 || newPlaylistOpen_ ||
        playlistMenuPage_ >= 0 || waveRenameOpen_ || settingsOpen_ || settingsAnim_ > 0.01f) {
        return;
    }
    const int idx = hitIndex(static_cast<float>(x), static_cast<float>(y));
    if (idx < 0) return;
        int kind = 0;
        int index = -1;
        const int id = regions_[idx].id;
        if (id == RID_WAVE_COVER) {
            if (screen_ == SCR_WAVE) openTrackMenu(current_);
            return;
        }
        if (id >= RID_OPEN_PLAYLIST_BASE &&
            id < RID_OPEN_PLAYLIST_BASE + kMaxAccountPlaylists) {
        const int i = id - RID_OPEN_PLAYLIST_BASE;
        if (accountLibraryLoaded_ && i >= 0 && i < static_cast<int>(accountPlaylists_.size()) &&
            accountPlaylists_[i].kind > 0) {
            kind = 1;
            index = i;
        }
    } else if (id >= RID_OPEN_WAVE_PRESET_BASE && id < RID_OPEN_WAVE_PRESET_BASE + 500) {
        const int i = id - RID_OPEN_WAVE_PRESET_BASE;
        if (i >= 0 && i < static_cast<int>(wavePresets_.size())) {
            kind = 2;
            index = i;
        }
    } else if (id == RID_OPEN_LIKED) {
        kind = 3;
        index = 0;
    }
    if (kind == 0 || index < 0) return;
    contextMenuKind_ = kind;
    contextMenuIndex_ = index;
    contextMenuPlaylistKey_ =
        kind == 1 ? playlistKey(accountPlaylists_[index]) : std::string();
    contextMenuWaveId_ = kind == 2 ? wavePresets_[index].id : 0;
    contextMenuX_ = static_cast<float>(x);
    contextMenuY_ = static_cast<float>(y);
    contextMenuAnim_ = 0.f;
    contextMenuOpen_ = true;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    searchFocused_ = false;
}

void App::cancelTrackDrag() {
    if ((trackDragActive_ || !trackDragOriginalOrder_.empty()) && trackDragPlaylist_ >= 0 &&
        trackDragPlaylist_ < static_cast<int>(accountPlaylists_.size())) {
        Playlist& playlist = accountPlaylists_[trackDragPlaylist_];
        if (playlist.tracks.size() == trackDragOriginalOrder_.size()) {
            playlist.tracks = trackDragOriginalOrder_;
        }
    }
    trackDragArmed_ = false;
    trackDragActive_ = false;
    trackDragStartY_ = 0;
    trackDragFrom_ = -1;
    trackDragTarget_ = -1;
    trackDragCurrent_ = -1;
    trackDragPlaylist_ = -1;
    trackDragOriginalOrder_.clear();
    trackDragRowKeys_.clear();
    trackDragRowY_.clear();
}

void App::mouseMove(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    if (trackDragArmed_) {
        if (!trackDragActive_ && std::abs(y - trackDragStartY_) > 6) {
            if (trackDragPlaylist_ >= 0 &&
                trackDragPlaylist_ < static_cast<int>(accountPlaylists_.size())) {
                Playlist& playlist = accountPlaylists_[trackDragPlaylist_];
                const int count = static_cast<int>(playlist.tracks.size());
                if (trackDragFrom_ >= 0 && trackDragFrom_ < count) {
                    trackDragOriginalOrder_ = playlist.tracks;
                    trackDragRowKeys_.resize(count);
                    for (int i = 0; i < count; ++i) trackDragRowKeys_[i] = i;
                    trackDragRowY_.clear();
                    const float rowsTop = lastListTop_ - scrollY();
                    for (int i = 0; i < count; ++i) {
                        trackDragRowY_[trackDragRowKeys_[i]] =
                            rowsTop + static_cast<float>(i) * 58.f;
                    }
                    trackDragCurrent_ = trackDragFrom_;
                    trackDragTarget_ = trackDragFrom_;
                    trackDragActive_ = true;
                    pressedId_ = 0;
                }
            }
        }
        if (trackDragActive_ && trackDragPlaylist_ >= 0 &&
            trackDragPlaylist_ < static_cast<int>(accountPlaylists_.size())) {
            Playlist& playlist = accountPlaylists_[trackDragPlaylist_];
            const int count = static_cast<int>(playlist.tracks.size());
            if (count > 0 && static_cast<int>(trackDragRowKeys_.size()) == count &&
                trackDragCurrent_ >= 0 && trackDragCurrent_ < count) {
                const float rowsTop = lastListTop_ - scrollY();
                const int target =
                    std::clamp(static_cast<int>(
                                   std::floor((static_cast<float>(y) - rowsTop) / 58.f)),
                               0, count - 1);
                if (target != trackDragCurrent_) {
                    const int from = trackDragCurrent_;
                    if (from < target) {
                        std::rotate(playlist.tracks.begin() + from,
                                    playlist.tracks.begin() + from + 1,
                                    playlist.tracks.begin() + target + 1);
                        std::rotate(trackDragRowKeys_.begin() + from,
                                    trackDragRowKeys_.begin() + from + 1,
                                    trackDragRowKeys_.begin() + target + 1);
                    } else {
                        std::rotate(playlist.tracks.begin() + target,
                                    playlist.tracks.begin() + from,
                                    playlist.tracks.begin() + from + 1);
                        std::rotate(trackDragRowKeys_.begin() + target,
                                    trackDragRowKeys_.begin() + from,
                                    trackDragRowKeys_.begin() + from + 1);
                    }
                    trackDragCurrent_ = target;
                }
                trackDragTarget_ = trackDragCurrent_;
            }
        }
    }
    if (pinDragArmed_) {
        if (pinDragActive_ || std::abs(y - pinDragStartY_) > 6) {
            if (!pinDragActive_) {
                pinDragActive_ = true;
                pinDragReordered_ = false;
                pressedId_ = 0;
            }
            updatePinnedDrag();
        }
    }
    updateHover();
    if (trackDragActive_) {
        hoverId_ = 0;
        cursor_ = CUR_HAND;
    }
    if (drag_ == DRAG_SEEK_HERO) updateSliderFromMouse(RID_SEEK_HERO, static_cast<float>(x));
    else if (drag_ == DRAG_SEEK_MINI) updateSliderFromMouse(RID_MINI_SEEK, static_cast<float>(x));
    else if (drag_ == DRAG_SEEK_EXPANDED) updateSliderFromMouse(RID_EXPANDED_SEEK, static_cast<float>(x));
    else if (drag_ == DRAG_VOLUME) updateVolumeFromMouse(static_cast<float>(y));
    else if (drag_ == DRAG_SETTINGS_BRIGHTNESS) updateBrightnessFromMouse(static_cast<float>(x));
}

void App::mouseDown(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    if (authClosing_) {
        pressedId_ = 0;
        return;
    }
    updateHover();
    pinDragArmed_ = false;
    pinDragActive_ = false;
    pinDragReordered_ = false;
    pinDragKey_.clear();
    cancelTrackDrag();
    if (anyOverlayClosing()) {
        pressedId_ = 0;
        return;
    }
    int idx = hitIndex(static_cast<float>(x), static_cast<float>(y));
    if (idx < 0) {
        pressedId_ = 0;
        return;
    }
    const int id = regions_[idx].id;
    if (id >= RID_TRACK_DRAG_BASE && id < RID_TRACK_DRAG_BASE + 10000) {
        if (!playlistReorderBusy_ &&
            !(playlistLoading_ && playlistLoadingIndex_ == selectedPlaylist_) &&
            screen_ == SCR_PLAYLIST && accountLibraryLoaded_ &&
            selectedPlaylist_ >= 0 &&
            selectedPlaylist_ < static_cast<int>(accountPlaylists_.size())) {
            const Playlist& playlist = accountPlaylists_[selectedPlaylist_];
            const int fromIndex = id - RID_TRACK_DRAG_BASE;
            if (playlist.kind > 0 && !playlist.liked && fromIndex >= 0 &&
                fromIndex < static_cast<int>(playlist.tracks.size())) {
                trackDragPlaylist_ = selectedPlaylist_;
                trackDragFrom_ = fromIndex;
                trackDragTarget_ = fromIndex;
                trackDragStartY_ = y;
                trackDragArmed_ = true;
            }
        }
        pressedId_ = 0;
        return;
    }
    if (id >= RID_PLAY_TRACK_BASE && id < RID_PLAY_TRACK_BASE + trackCount() &&
        !playlistReorderBusy_ &&
        !(playlistLoading_ && playlistLoadingIndex_ == selectedPlaylist_) &&
        screen_ == SCR_PLAYLIST && accountLibraryLoaded_ &&
        selectedPlaylist_ >= 0 &&
        selectedPlaylist_ < static_cast<int>(accountPlaylists_.size())) {
        const Playlist& playlist = accountPlaylists_[selectedPlaylist_];
        if (playlist.kind > 0 && !playlist.liked) {
            const float rowsTop = lastListTop_ - scrollY();
            const int pos = static_cast<int>(
                std::floor((static_cast<float>(y) - rowsTop) / 58.f));
            if (pos >= 0 && pos < static_cast<int>(playlist.tracks.size()) &&
                playlist.tracks[pos] == id - RID_PLAY_TRACK_BASE) {
                trackDragPlaylist_ = selectedPlaylist_;
                trackDragFrom_ = pos;
                trackDragTarget_ = pos;
                trackDragStartY_ = y;
                trackDragArmed_ = true;
            }
        }
    }
    {
        const auto dragIt = pinnedOpenRegionKeys_.find(id);
        if (dragIt != pinnedOpenRegionKeys_.end()) {
            pinDragKey_ = dragIt->second;
            pinDragArmed_ = true;
            pinDragStartX_ = x;
            pinDragStartY_ = y;
        }
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[input] down %d,%d -> id=%d\n", x, y, id);
#endif
    if (id != RID_SEARCH && id != 0) searchFocused_ = false;
    if (id != RID_WAVE_SEARCH && id != RID_WAVE_SEARCH_CLEAR) {
        waveSearchFocused_ = false;
    }
    if (id == RID_SEEK_HERO) {
        drag_ = DRAG_SEEK_HERO;
        pressedId_ = 0;
        updateSliderFromMouse(id, static_cast<float>(x));
        return;
    }
    if (id == RID_MINI_SEEK) {
        drag_ = DRAG_SEEK_MINI;
        pressedId_ = 0;
        updateSliderFromMouse(id, static_cast<float>(x));
        return;
    }
    if (id == RID_EXPANDED_SEEK) {
        drag_ = DRAG_SEEK_EXPANDED;
        pressedId_ = 0;
        updateSliderFromMouse(id, static_cast<float>(x));
        return;
    }
    if (id == RID_VOL_SLIDER) {
        drag_ = DRAG_VOLUME;
        pressedId_ = 0;
        updateVolumeFromMouse(static_cast<float>(y));
        return;
    }
    if (id == RID_SETTINGS_BRIGHTNESS) {
        drag_ = DRAG_SETTINGS_BRIGHTNESS;
        pressedId_ = 0;
        updateBrightnessFromMouse(static_cast<float>(x));
        return;
    }
    pressedId_ = id;
}

void App::mouseUp(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    if (authClosing_) {
        pressedId_ = 0;
        updateHover();
        return;
    }
    if (trackDragArmed_ || trackDragActive_) {
        const bool moved = trackDragActive_;
        const int playlistIndex = trackDragPlaylist_;
        const int from = trackDragFrom_;
        const int to = trackDragCurrent_;
        cancelTrackDrag();
        if (moved && playlistIndex == selectedPlaylist_ && from >= 0 && to >= 0 &&
            from != to) {
            requestPlaylistReorder(playlistIndex, from, to);
        }
        if (moved) pressedId_ = 0;
        if (moved || pressedId_ == 0) {
            updateHover();
            return;
        }
    }
    if (pinDragArmed_ || pinDragActive_) {
        if (pinDragActive_) {
            finishPinnedDrag(true);
            pressedId_ = 0;
            updateHover();
            return;
        }
        pinDragArmed_ = false;
        pinDragReordered_ = false;
        pinDragKey_.clear();
    }
    if (drag_ == DRAG_SEEK_HERO || drag_ == DRAG_SEEK_MINI || drag_ == DRAG_SEEK_EXPANDED) {
        const double target = seekPreview_ >= 0.0 ? seekPreview_ : progress_;
        drag_ = DRAG_NONE;
        pressedId_ = 0;
        seekPreview_ = -1.0;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            seekTo(target);
        } else if (audioState_ != AUDIO_LOADING) {
            progress_ = std::clamp(target, 0.0, currentDuration());
        }
        updateHover();
        return;
    }
    if (drag_ == DRAG_SETTINGS_BRIGHTNESS) {
        drag_ = DRAG_NONE;
        pressedId_ = 0;
        saveAppSettings();
        updateHover();
        return;
    }
    if (drag_ != DRAG_NONE) {
        drag_ = DRAG_NONE;
        pressedId_ = 0;
        updateHover();
        return;
    }
    const int id = pressedId_;
    pressedId_ = 0;
    if (id != 0) {
        int idx = hitIndex(static_cast<float>(x), static_cast<float>(y));
        if (idx >= 0 && regions_[idx].id == id) {
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[input] up %d,%d -> invoke %d\n", x, y, id);
#endif
            invoke(id);
        }
    }
    updateHover();
}

void App::mouseWheel(int delta) {
    if (authOverlay_ || anyOverlayClosing() || addDialogMode_ != 0 || contextMenuKind_ != 0 ||
        waveRenameOpen_ || expandedOpen_ || expandedAnim_ > 0.004f) return;
    if (newPlaylistOpen_) return;
    if (trackMenuIndex_ >= 0 && trackMenuPage_ == 1) {
        int ownCount = 0;
        while (ownCount < static_cast<int>(accountPlaylists_.size()) &&
               !accountPlaylists_[ownCount].liked) {
            ++ownCount;
        }
        const int maxScroll = std::max(0, ownCount - 8);
        int steps = delta / 120;
        if (steps == 0 && delta != 0) steps = delta > 0 ? 1 : -1;
        trackMenuScroll_ = std::clamp(trackMenuScroll_ - steps, 0, maxScroll);
        return;
    }
    if (trackMenuIndex_ >= 0) return;
    if (playlistMenuPage_ >= 0) return;
    if (!waveQuery_.empty()) {
        const int maxScroll = std::max(0, static_cast<int>(waveSearchResults().size()) - 8);
        waveSearchScroll_ = std::clamp(waveSearchScroll_ - (delta / 120), 0, maxScroll);
        return;
    }
    const bool overPins =
        pinnedListRect_.w > 0.f && pinnedListRect_.h > 0.f &&
        pinnedListRect_.has(static_cast<float>(mouseX_), static_cast<float>(mouseY_));
    if (overPins && !settingsOpen_ && settingsAnim_ <= 0.01f && !likedMenuOpen_ && !volumeOpen_ &&
        !authOverlay_) {
        if (pinnedMaxScroll_ > 0.f) {
            float steps = static_cast<float>(delta) / 120.f;
            if (steps == 0.f) steps = delta > 0 ? 1.f : (delta < 0 ? -1.f : 0.f);
            pinnedScroll_ =
                std::clamp(pinnedScroll_ - steps * 76.f, 0.f, pinnedMaxScroll_);
        }
        return;
    }
    if (screen_ == SCR_WAVE) return;
    if (settingsOpen_ || settingsAnim_ > 0.01f || likedMenuOpen_ || volumeOpen_) return;
    scrollTarget_ = clampf(scrollTarget_ - (static_cast<float>(delta) / 120.f) * 78.f, 0.f,
                           std::max(0.f, maxScroll_));
}

void App::pasteClipboard() {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            int added = 0;
            for (const wchar_t* p = w; *p && added < 64; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(query_) >= 72) break;
                appendUtf8(query_, static_cast<uint32_t>(ch));
                ++added;
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    scrollTarget_ = 0.f;
}

void App::keyDown(int vk) {
    if (vk == VK_MEDIA_NEXT_TRACK || vk == VK_MEDIA_PREV_TRACK || vk == VK_MEDIA_PLAY_PAUSE ||
        vk == VK_MEDIA_STOP || vk == VK_F8 || vk == VK_F7) {
        mediaKey(vk);
        return;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (authOverlay_) {
        if (authClosing_) return;
        if (ctrl && vk == 'V') {
            pasteAuthFromClipboard();
        } else if (ctrl && vk == 'C' && authDeviceActive_) {
            if (copyAuthCode()) {
                authCopiedAt_ = now_;
                toast("Код скопирован");
            }
        }
        return;
    }
    if (anyOverlayClosing()) {
        const bool otherActive =
            (addDialogMode_ != 0 && !addDialogClosing_) ||
            (playlistMenuPage_ >= 0 && !playlistMenuClosing_) ||
            (newPlaylistOpen_ && !trackMenuClosing_) ||
            (trackMenuIndex_ >= 0 && !trackMenuClosing_) ||
            (waveRenameOpen_ && !waveRenameClosing_) || contextMenuOpen_;
        if (!otherActive) return;
    }
    if (addDialogMode_ != 0 && !addDialogClosing_) {
        if (vk == VK_ESCAPE) {
            dismissAddDialog();
        }
        return;
    }
    if (contextMenuKind_ != 0 && contextMenuOpen_) {
        if (vk == VK_ESCAPE) dismissContextMenu();
        return;
    }
    if (waveRenameOpen_ && !waveRenameClosing_) {
        if (ctrl && vk == 'V') {
            pasteInto(waveRenameText_, 40);
        } else if (vk == VK_BACK) {
            popLastUtf8(waveRenameText_);
        } else if (vk == VK_RETURN) {
            submitWaveRename();
        } else if (vk == VK_ESCAPE) {
            closeWaveRename();
        }
        return;
    }
    if (playlistMenuPage_ >= 0 && !playlistMenuClosing_) {
        if (playlistMenuPage_ == 1) {
            if (ctrl && vk == 'V') {
                pasteInto(playlistRename_, 80);
            } else if (vk == VK_BACK) {
                popLastUtf8(playlistRename_);
            } else if (vk == VK_RETURN) {
                submitPlaylistRename();
            } else if (vk == VK_ESCAPE) {
                playlistMenuPage_ = 0;
            }
        } else if (vk == VK_ESCAPE) {
            closePlaylistMenu();
        }
        return;
    }
    if (newPlaylistOpen_ && !trackMenuClosing_) {
        if (ctrl && vk == 'V') {
            pastePlaylistName();
        } else if (vk == VK_BACK) {
            popLastUtf8(playlistName_);
        } else if (vk == VK_RETURN) {
            if (playlistName_.empty()) {
                toast("Введите название плейлиста");
            } else {
                const std::string name = playlistName_;
                closeTrackMenu();
                requestCreatePlaylist(name);
            }
        } else if (vk == VK_ESCAPE) {
            closeTrackMenu();
        }
        return;
    }
    if (trackMenuIndex_ >= 0 && !trackMenuClosing_) {
        if (trackMenuPage_ == 2) {
            if (ctrl && vk == 'V') {
                pastePlaylistName();
            } else if (vk == VK_BACK) {
                popLastUtf8(playlistName_);
            } else if (vk == VK_RETURN) {
                if (playlistName_.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    const int idx = trackMenuIndex_;
                    const std::string name = playlistName_;
                    closeTrackMenu();
                    requestCreatePlaylist(name, idx);
                }
            } else if (vk == VK_ESCAPE) {
                trackMenuPage_ = 1;
                trackSubmenuAnim_ = 0.f;
                trackMenuAnim_ = 0.f;
            }
            return;
        }
        if (vk == VK_ESCAPE) closeTrackMenu();
        return;
    }
    if (waveSearchFocused_) {
        if (ctrl && vk == 'V') {
            pasteWaveSearch();
        } else if (vk == VK_BACK) {
            popLastUtf8(waveQuery_);
            waveSearchScroll_ = 0;
            waveSearchLastInputAt_ = now_;
        } else if (vk == VK_ESCAPE || vk == VK_RETURN) {
            waveSearchFocused_ = false;
        }
        return;
    }
    if (vk == VK_ESCAPE) {
        if (settingsOpen_ || settingsAnim_ > 0.01f) settingsOpen_ = false;
        else if (likedMenuOpen_) likedMenuOpen_ = false;
        else if (volumeOpen_) {
            volumeOpen_ = false;
            volumeHoverSuppressed_ = true;
        }
        else if (expandedOpen_ || expandedAnim_ > 0.004f) closeExpandedPlayer();
        else if (searchFocused_) searchFocused_ = false;
        else if (!waveQuery_.empty()) {
            waveQuery_.clear();
            waveSearchScroll_ = 0;
        }
        else if (screen_ == SCR_LIKED || screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
        else if (screen_ == SCR_COLLECTION) goScreen(SCR_WAVE);
        return;
    }
    if (settingsOpen_ || settingsAnim_ > 0.01f) return;
    if (likedMenuOpen_) return;
    if (searchFocused_ && screen_ == SCR_LIKED) {
        if (ctrl && vk == 'V') {
            pasteClipboard();
        } else if (vk == VK_BACK) {
            popLastUtf8(query_);
            scrollTarget_ = 0.f;
        } else if (vk == VK_RETURN) {
            searchFocused_ = false;
        }
        return;
    }
    if (vk == VK_SPACE) {
        togglePlay();
    } else if (vk == VK_LEFT) {
        seekBy(-5.0);
    } else if (vk == VK_RIGHT) {
        seekBy(5.0);
    } else if (vk == VK_UP) {
        setVolume(volume_ + 0.05f);
    } else if (vk == VK_DOWN) {
        setVolume(volume_ - 0.05f);
    }
}

void App::mediaKey(int vk) {
    if (!hasAccount()) return;
    if (vk == VK_MEDIA_NEXT_TRACK || vk == VK_F8) {
        nextTrack(false);
    } else if (vk == VK_MEDIA_PREV_TRACK || vk == VK_F7) {
        prevTrack();
    } else if (vk == VK_MEDIA_PLAY_PAUSE) {
        togglePlay();
    } else if (vk == VK_MEDIA_STOP) {
        if (playing_) togglePlay();
    }
}

void App::charInput(wchar_t ch) {
    if (authOverlay_) return;
    if (anyOverlayClosing()) {
        const bool typingTarget =
            (newPlaylistOpen_ && !trackMenuClosing_) ||
            (trackMenuIndex_ >= 0 && trackMenuPage_ == 2 && !trackMenuClosing_) ||
            (playlistMenuPage_ == 1 && !playlistMenuClosing_) ||
            (waveRenameOpen_ && !waveRenameClosing_);
        if (!typingTarget) return;
    }
    if ((addDialogMode_ != 0 && !addDialogClosing_) || contextMenuOpen_) return;
    if (waveRenameOpen_ && !waveRenameClosing_) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(waveRenameText_) >= 40) return;
        appendUtf8(waveRenameText_, static_cast<uint32_t>(ch));
        return;
    }
    if (playlistMenuPage_ == 1) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistRename_) >= 80) return;
        appendUtf8(playlistRename_, static_cast<uint32_t>(ch));
        return;
    }
    if (trackMenuIndex_ >= 0 && trackMenuPage_ == 2) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistName_) >= 60) return;
        appendUtf8(playlistName_, static_cast<uint32_t>(ch));
        return;
    }
    if (newPlaylistOpen_) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistName_) >= 60) return;
        appendUtf8(playlistName_, static_cast<uint32_t>(ch));
        return;
    }
    if (waveSearchFocused_) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(waveQuery_) >= 72) return;
        if (waveQuery_.empty()) searchAnim_ = 0.f;
        appendUtf8(waveQuery_, static_cast<uint32_t>(ch));
        waveSearchScroll_ = 0;
        waveSearchLastInputAt_ = now_;
        return;
    }
    if (!searchFocused_ || screen_ != SCR_LIKED) return;
    if (settingsOpen_ || likedMenuOpen_ || volumeOpen_) return;
    if (ch < 32 || ch == 127) return;
    if (utf8Count(query_) >= 72) return;
    appendUtf8(query_, static_cast<uint32_t>(ch));
    scrollTarget_ = 0.f;
}

void App::focusLost() {
    searchFocused_ = false;
    pressedId_ = 0;
    drag_ = DRAG_NONE;
    if (pinDragActive_) {
        finishPinnedDrag(true);
    } else {
        pinDragArmed_ = false;
        pinDragReordered_ = false;
        pinDragKey_.clear();
    }
    cancelTrackDrag();
}

void App::selfTest(std::string& out) {
    int failures = 0;
    std::string lines;
    auto check = [&](bool ok, const std::string& name) {
        lines += std::string(ok ? "ok   " : "FAIL ") + name + "\n";
        if (!ok) ++failures;
    };
    const auto& tracks = allTracks();
    check(tracks.size() >= 12, "track catalog is populated");
    bool idsOk = true;
    for (const auto& t : tracks) {
        if (t.id.empty() || t.title.empty() || t.artist.empty() || t.duration <= 0 || t.yandexId.empty())
            idsOk = false;
        for (char c : t.yandexId) {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ||
                  c == '-')) idsOk = false;
        }
    }
    check(idsOk, "tracks carry real Yandex Music ids and metadata");
    check(std::all_of(liked_.begin(), liked_.end(), [](uint8_t value) { return value == 0; }),
          "no favorites before account login");
        check(accountPlaylists_.empty() && accountLikedOrder_.empty(),
              "account library starts empty");
        {
            Playlist own;
            own.kind = 7;
            Playlist liked;
            liked.kind = 2467;
            liked.ownerUid = "103372440";
            liked.liked = true;
            check(playlistKey(own) == "7" && playlistKey(liked) == "103372440:2467",
                  "playlist identity includes the owner for liked playlists");
            int kind = 0;
            check(parsePlaylistPinKey("1001", kind) && kind == 1001 &&
                      parsePlaylistPinKey("103372440:2467", kind) && kind == 2467,
                  "playlist pin keys keep legacy own pins and accept liked pins");
            check(!parsePlaylistPinKey("103372440:", kind) &&
                      !parsePlaylistPinKey(":2467", kind) &&
                      !parsePlaylistPinKey("103372440:2467:1", kind),
                  "malformed liked playlist pin keys are rejected");
        }
        check(formatTime(154) == "02:34" && formatTime(61) == "01:01", "time formatting");
        check(psQuoted("a'b") ==
                  "([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String('YSdi')))",
              "update script paths are encoded without quote injection");
        check(compareVersions("v0.3.1", "0.3.1-beta.1") > 0 &&
              compareVersions("v0.3", "0.3.1-beta.1") < 0 &&
              compareVersions("v0.3.1-beta.2", "0.3.1-beta.1") > 0 &&
              compareVersions("v0.3.1", "0.3.1") == 0,
          "version ordering with pre-release suffix");
    wchar_t tempPath[512]{};
    const DWORD tempLen =
        GetTempPathW(static_cast<DWORD>(std::size(tempPath)), tempPath);
    bool fileOk = tempLen > 0;
    std::wstring testDir;
    if (fileOk) {
        testDir.assign(tempPath, tempLen);
        if (!testDir.empty() && testDir.back() != L'\\' && testDir.back() != L'/') {
            testDir.push_back(L'\\');
        }
        testDir += L"ymaui-selftest-" + std::to_wstring(GetCurrentProcessId()) + L"-тест";
        if (!CreateDirectoryW(testDir.c_str(), nullptr) &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            fileOk = false;
        }
    }
    if (fileOk) {
        const std::string path = wideToUtf8(testDir) + "/настройка.txt";
        const std::string payload = "wave_hue=0.5\n";
        std::string readBack;
        const bool wrote = writeTextFileUtf8(path, payload);
        const bool read = readTextFileUtf8(path, readBack);
        fileOk = wrote && read && readBack == payload;
        DeleteFileW(utf8ToWide(path).c_str());
        RemoveDirectoryW(testDir.c_str());
    }
    check(fileOk, "UTF-8 file roundtrip in a Cyrillic directory");
    out = lines;
    if (failures == 0) out += "selftest: PASS\n";
    else out += "selftest: " + std::to_string(failures) + " failure(s)\n";
}

int App::preferredFps() const {
    if (introActive_) return 120;
    if (expandedOpen_ || expandedAnim_ > 0.004f) return 120;
    if (screen_ != SCR_WAVE) return 120;
    return (now_ - lastWaveFastAt_) < 0.30 ? 120 : 60;
}
