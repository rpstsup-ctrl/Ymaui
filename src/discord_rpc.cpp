#include "discord_rpc.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600  // CancelSynchronousIo
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

constexpr int kPipeCount = 10;                    // discord-ipc-0 .. discord-ipc-9
constexpr DWORD kPollIntervalMs = 100;            // pipe drain / disconnect check period
constexpr long long kRetryWhenAbsentMs = 3000;    // Discord is not running: try again later
constexpr long long kHandshakeTimeoutMs = 10000;  // no READY event -> drop and retry
constexpr long long kReconnectMinMs = 5000;       // backoff after a connection is lost
constexpr long long kReconnectMaxMs = 60000;
constexpr long long kHealthyConnectionMs = 60000; // resets the reconnect backoff
constexpr long long kMinUpdateGapMs = 4500;       // SET_ACTIVITY: Discord allows 5 per 20 s
constexpr long long kSeekToleranceMs = 2000;      // larger timeline jump = seek, resend
constexpr size_t kMaxDetailsBytes = 128;          // Discord limit for details/state
constexpr size_t kMaxFrameBytes = 1u << 20;       // sanity bound for incoming frames
constexpr uint32_t kOpHandshake = 0;
constexpr uint32_t kOpFrame = 1;
constexpr uint32_t kOpClose = 2;
constexpr uint32_t kOpPing = 3;
constexpr uint32_t kOpPong = 4;
constexpr int kActivityTypeListening = 2;         // "Listening to ..." (RPC allows 0, 2, 3, 5)

long long steadyNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

long long unixNowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// Copies `in` with malformed UTF-8 bytes replaced by '?' so the result is always valid
// UTF-8 for Discord.
std::string sanitizeUtf8(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        int len = 0;
        uint32_t cp = 0;
        if (c < 0x80) {
            len = 1;
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
            cp = c & 0x1F;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
            cp = c & 0x07;
        }
        bool ok = len > 0 && i + static_cast<size_t>(len) <= in.size();
        if (ok) {
            for (int k = 1; k < len; ++k) {
                const unsigned char cc = static_cast<unsigned char>(in[i + k]);
                if ((cc & 0xC0) != 0x80) {
                    ok = false;
                    break;
                }
                cp = (cp << 6) | (cc & 0x3F);
            }
        }
        if (ok) {
            static constexpr uint32_t kMinCp[5] = {0, 0, 0x80, 0x800, 0x10000};
            if (cp < kMinCp[len] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) ok = false;
        }
        if (!ok) {
            out.push_back('?');
            ++i;
            continue;
        }
        out.append(in, i, static_cast<size_t>(len));
        i += static_cast<size_t>(len);
    }
    return out;
}

size_t utf8Count(const std::string& s) {
    size_t n = 0;
    for (const char ch : s) {
        if ((static_cast<unsigned char>(ch) & 0xC0) != 0x80) ++n;
    }
    return n;
}

// Validates UTF-8, cuts to at most maxBytes without splitting a code point (marking the cut
// with an ellipsis) and pads a lone character, because Discord wants 2..128 characters.
// `raw` must not be empty.
std::string fitField(const std::string& raw, size_t maxBytes) {
    const std::string s = sanitizeUtf8(raw);
    std::string out;
    out.reserve(std::min(s.size(), maxBytes) + 3);
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (out.size() + len > maxBytes) break;
        out.append(s, i, len);
        i += len;
    }
    if (i < s.size()) {
        while (!out.empty() && out.size() + 3 > maxBytes) {
            size_t j = out.size() - 1;
            while (j > 0 && (static_cast<unsigned char>(out[j]) & 0xC0) == 0x80) --j;
            out.resize(j);
        }
        if (out.size() + 3 <= maxBytes) out += "\xE2\x80\xA6";
    }
    if (utf8Count(out) == 1 && out.size() + 1 <= maxBytes) out.push_back(' ');
    return out;
}

std::string jsonEscape(const std::string& s) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() + 16);
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    return out;
}

// opcode + payload length (both little-endian uint32) + payload
std::string makeFrame(uint32_t opcode, std::string_view payload) {
    const uint32_t length = static_cast<uint32_t>(payload.size());
    std::string frame(8, '\0');
    for (int i = 0; i < 4; ++i) {
        frame[i] = static_cast<char>((opcode >> (8 * i)) & 0xFF);
        frame[4 + i] = static_cast<char>((length >> (8 * i)) & 0xFF);
    }
    frame.append(payload);
    return frame;
}

uint32_t readLe32(const char* p) {
    return static_cast<uint32_t>(static_cast<unsigned char>(p[0])) |
           static_cast<uint32_t>(static_cast<unsigned char>(p[1])) << 8 |
           static_cast<uint32_t>(static_cast<unsigned char>(p[2])) << 16 |
           static_cast<uint32_t>(static_cast<unsigned char>(p[3])) << 24;
}

bool writeAll(HANDLE pipe, const std::string& bytes) {
    size_t offset = 0;
    while (offset < bytes.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(bytes.size() - offset, 1u << 20));
        DWORD written = 0;
        if (!WriteFile(pipe, bytes.data() + offset, chunk, &written, nullptr) || written == 0) {
            return false;
        }
        offset += written;
    }
    return true;
}

// Consumes complete frames from rx. Returns false when Discord closed the connection or
// asked us to. Replies and events are drained, PING is answered with PONG; errors are
// only reported in console builds.
bool consumeFrames(HANDLE pipe, std::string& rx, bool& ready) {
    while (rx.size() >= 8) {
        const uint32_t opcode = readLe32(rx.data());
        const uint32_t length = readLe32(rx.data() + 4);
        if (length > kMaxFrameBytes) return false;
        if (rx.size() < 8 + static_cast<size_t>(length)) break;
        const std::string payload = rx.substr(8, length);
        rx.erase(0, 8 + static_cast<size_t>(length));
        switch (opcode) {
            case kOpPing:
                if (!writeAll(pipe, makeFrame(kOpPong, payload))) return false;
                break;
            case kOpClose:
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[discord] CLOSE %.200s\n", payload.c_str());
#endif
                return false;
            case kOpFrame:
                if (!ready && (payload.find("\"evt\":\"READY\"") != std::string::npos ||
                               payload.find("\"evt\": \"READY\"") != std::string::npos)) {
                    ready = true;
                }
#ifdef YMAUI_CONSOLE
                if (payload.find("\"evt\":\"ERROR\"") != std::string::npos ||
                    payload.find("\"evt\": \"ERROR\"") != std::string::npos) {
                    std::fprintf(stderr, "[discord] error frame %.300s\n", payload.c_str());
                }
#endif
                break;
            default:
                break;  // PONG and unknown opcodes carry nothing we act on
        }
    }
    return true;
}

// Non-blocking read: only touches the pipe when PeekNamedPipe reports data, so the worker
// can never get stuck in ReadFile while stopping.
bool pumpIncoming(HANDLE pipe, std::string& rx, bool& ready) {
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (available == 0) return true;
        if (available > kMaxFrameBytes) return false;
        std::string chunk(available, '\0');
        DWORD got = 0;
        if (!ReadFile(pipe, chunk.data(), available, &got, nullptr) || got == 0) return false;
        rx.append(chunk.data(), got);
        if (rx.size() > kMaxFrameBytes + 8) return false;
        if (!consumeFrames(pipe, rx, ready)) return false;
    }
}

}  // namespace

struct DiscordRpc::Impl {
    struct Desired {
        bool active = false;
        std::string details;
        std::string state;
        bool hasTimestamps = false;
        long long startMs = 0;
        long long endMs = 0;  // 0 = no end timestamp
    };

    std::mutex control;  // serialises start()/stop()
    std::mutex m;        // guards everything below
    std::condition_variable cv;
    bool quit = false;
    std::string clientId;
    Desired wanted;
    uint64_t revision = 0;  // bumped when wanted changes in a way that needs a resend
    // Inputs of the last update() call: lets repeated UI calls skip all string work.
    std::string inTitle;
    std::string inArtist;
    bool inPlaying = false;
    long long inDurationSec = 0;
    std::thread worker;

    bool quitRequested();
    bool sleepUnlessQuit(long long ms);
    bool serve(HANDLE pipe);
    void run();
    static std::string setActivityJson(const Desired& want, uint64_t nonce);
};

bool DiscordRpc::Impl::quitRequested() {
    std::lock_guard<std::mutex> lock(m);
    return quit;
}

bool DiscordRpc::Impl::sleepUnlessQuit(long long ms) {
    std::unique_lock<std::mutex> lock(m);
    return !cv.wait_for(lock, std::chrono::milliseconds(ms), [this] { return quit; });
}

std::string DiscordRpc::Impl::setActivityJson(const Desired& want, uint64_t nonce) {
    std::string out = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" +
                      std::to_string(GetCurrentProcessId()) + ",\"activity\":";
    if (!want.active) {
        out += "null";
    } else {
        out += "{\"type\":" + std::to_string(kActivityTypeListening) + ",\"details\":\"" +
               jsonEscape(want.details) + "\"";
        if (!want.state.empty()) out += ",\"state\":\"" + jsonEscape(want.state) + "\"";
        if (want.hasTimestamps) {
            out += ",\"timestamps\":{\"start\":" + std::to_string(want.startMs);
            if (want.endMs != 0) out += ",\"end\":" + std::to_string(want.endMs);
            out += "}";
        }
        out += "}";
    }
    out += "},\"nonce\":\"" + std::to_string(nonce) + "\"}";
    return out;
}

bool DiscordRpc::Impl::serve(HANDLE pipe) {
    std::string rx;
    bool ready = false;
    uint64_t lastSent = 0;
    uint64_t nonce = 0;
    long long nextSendAt = 0;
    const long long startedAt = steadyNowMs();
    for (;;) {
        // READY, error replies, PING and CLOSE arrive on the same pipe as command replies.
        if (!pumpIncoming(pipe, rx, ready)) return false;

        Desired want;
        uint64_t rev = 0;
        {
            std::lock_guard<std::mutex> lock(m);
            if (quit) return false;
            want = wanted;
            rev = revision;
        }
        const long long now = steadyNowMs();
        // A reconnect is a new Discord session, so the current activity is sent again.
        const bool pending = ready && rev != lastSent && (want.active || lastSent != 0);
        if (pending && now >= nextSendAt) {
            if (!writeAll(pipe, makeFrame(kOpFrame, setActivityJson(want, ++nonce)))) return false;
            lastSent = rev;
            nextSendAt = steadyNowMs() + kMinUpdateGapMs;
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[discord] SET_ACTIVITY (%s)\n",
                         want.active ? "activity" : "clear");
#endif
        }
        if (!ready && now - startedAt >= kHandshakeTimeoutMs) return false;

        long long deadline = now + kPollIntervalMs;
        if (!ready) deadline = std::min(deadline, startedAt + kHandshakeTimeoutMs);
        else if (pending) deadline = std::min(deadline, nextSendAt);
        // Wakes early on quit or a new request; otherwise re-checks the pipe when due.
        std::unique_lock<std::mutex> lock(m);
        cv.wait_for(lock, std::chrono::milliseconds(std::max<long long>(1, deadline - steadyNowMs())),
                    [&] { return quit || revision != rev; });
    }
}

void DiscordRpc::Impl::run() {
    long long reconnectDelayMs = kReconnectMinMs;
    for (;;) {
        std::string id;
        {
            std::lock_guard<std::mutex> lock(m);
            if (quit) return;
            id = clientId;
        }
        if (id.empty()) return;

        // Discord listens on the first free pipe in discord-ipc-0..9.
        HANDLE pipe = INVALID_HANDLE_VALUE;
        for (int i = 0; i < kPipeCount && pipe == INVALID_HANDLE_VALUE; ++i) {
            if (quitRequested()) return;
            const std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
            pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                               OPEN_EXISTING, 0, nullptr);
#ifdef YMAUI_CONSOLE
            if (pipe != INVALID_HANDLE_VALUE) {
                std::fprintf(stderr, "[discord] connected to discord-ipc-%d\n", i);
            }
#endif
        }
        if (pipe == INVALID_HANDLE_VALUE) {
            // Discord is not running (yet); keep trying, a late launch is picked up.
            if (!sleepUnlessQuit(kRetryWhenAbsentMs)) return;
            continue;
        }

        const long long connectedAt = steadyNowMs();
        const std::string handshake =
            "{\"v\":1,\"client_id\":\"" + jsonEscape(sanitizeUtf8(id)) + "\"}";
        if (writeAll(pipe, makeFrame(kOpHandshake, handshake))) serve(pipe);
        CloseHandle(pipe);
        if (quitRequested()) return;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[discord] connection ended\n");
#endif
        // Discord allows only a few RPC connections per minute per client: back off
        // exponentially after a lost connection and reset once one stayed up for a while.
        if (steadyNowMs() - connectedAt >= kHealthyConnectionMs) reconnectDelayMs = kReconnectMinMs;
        if (!sleepUnlessQuit(reconnectDelayMs)) return;
        reconnectDelayMs = std::min(reconnectDelayMs * 2, kReconnectMaxMs);
    }
}

DiscordRpc::DiscordRpc() : d_(new Impl()) {}

DiscordRpc::~DiscordRpc() {
    stop();
    delete d_;
    d_ = nullptr;
}

void DiscordRpc::start(const std::string& clientId) {
    if (!d_ || clientId.empty()) return;
    for (;;) {
        {
            std::lock_guard<std::mutex> controlLock(d_->control);
            bool same = false;
            {
                std::lock_guard<std::mutex> lock(d_->m);
                same = d_->worker.joinable() && d_->clientId == clientId;
            }
            if (same) return;
            if (!d_->worker.joinable()) {
                {
                    std::lock_guard<std::mutex> lock(d_->m);
                    d_->clientId = clientId;
                    d_->quit = false;
                }
                d_->worker = std::thread(&Impl::run, d_);
                return;
            }
        }
        stop();  // a different id is running: join it, then start the new one
    }
}

void DiscordRpc::stop() {
    if (!d_) return;
    std::lock_guard<std::mutex> controlLock(d_->control);
    {
        std::lock_guard<std::mutex> lock(d_->m);
        d_->quit = true;
    }
    d_->cv.notify_all();
    if (d_->worker.joinable()) {
        // Normal exit is immediate; only a pipe write blocked by a stuck server needs help.
        const HANDLE thread = static_cast<HANDLE>(d_->worker.native_handle());
        if (WaitForSingleObject(thread, 1500) == WAIT_TIMEOUT) CancelSynchronousIo(thread);
        d_->worker.join();
    }
}

void DiscordRpc::update(const std::string& title, const std::string& artist, bool playing,
                        double positionSeconds, double durationSeconds) {
    if (!d_) return;
    std::lock_guard<std::mutex> lock(d_->m);
    if (title.empty()) {
        if (d_->wanted.active) {
            d_->wanted.active = false;
            ++d_->revision;
            d_->cv.notify_all();
        }
        return;
    }

    const double duration =
        durationSeconds > 0.0 ? std::min(durationSeconds, 1e9) : 0.0;  // also rejects NaN
    double position = positionSeconds > 0.0 ? std::min(positionSeconds, 1e9) : 0.0;
    if (duration > 0.0) position = std::min(position, duration);
    const long long durationSec = static_cast<long long>(std::llround(duration));
    const long long startMs = unixNowMs() - static_cast<long long>(std::llround(position * 1000.0));

    if (d_->wanted.active && title == d_->inTitle && artist == d_->inArtist &&
        playing == d_->inPlaying && durationSec == d_->inDurationSec) {
        if (!playing) return;  // while paused the position is not shown
        const long long jump = startMs - d_->wanted.startMs;
        if (jump >= -kSeekToleranceMs && jump <= kSeekToleranceMs) return;  // just playing on
        d_->wanted.startMs = startMs;
        d_->wanted.endMs = durationSec > 0 ? startMs + durationSec * 1000 : 0;
        ++d_->revision;
        d_->cv.notify_all();
        return;
    }

    d_->inTitle = title;
    d_->inArtist = artist;
    d_->inPlaying = playing;
    d_->inDurationSec = durationSec;

    Impl::Desired next;
    next.active = true;
    next.details = fitField(title, kMaxDetailsBytes);
    if (playing) {
        if (!artist.empty()) next.state = fitField(artist, kMaxDetailsBytes);
        next.hasTimestamps = true;
        next.startMs = startMs;
        next.endMs = durationSec > 0 ? startMs + durationSec * 1000 : 0;
    } else {
        std::string paused = "На паузе";
        if (!artist.empty()) paused += " — " + artist;
        next.state = fitField(paused, kMaxDetailsBytes);
    }
    d_->wanted = std::move(next);
    ++d_->revision;
    d_->cv.notify_all();
}

void DiscordRpc::clear() {
    if (!d_) return;
    std::lock_guard<std::mutex> lock(d_->m);
    if (!d_->wanted.active) return;
    d_->wanted.active = false;
    ++d_->revision;
    d_->cv.notify_all();
}
