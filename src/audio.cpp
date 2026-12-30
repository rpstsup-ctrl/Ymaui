#include "audio.h"

#include "common.h"

#include <initguid.h>
#include <bcrypt.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <xaudio2.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool validTrackId(const std::string& id) {
    if (id.empty() || id.size() > 128) return false;
    for (const unsigned char c : id) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                        (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == ':';
        if (!ok) return false;
    }
    return true;
}

std::wstring cacheSafeId(const std::string& id) {
    std::wstring out;
    for (const unsigned char c : id) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                        (c >= 'a' && c <= 'z') || c == '-' || c == '_';
        out.push_back(ok ? static_cast<wchar_t>(c) : L'_');
        if (out.size() >= 120) break;
    }
    return out.empty() ? std::wstring(L"track") : out;
}

bool writeBinaryFileW(const std::wstring& path, const std::string& data);

std::string extractJsonString(const std::string& body, const std::string& key) {
    const std::string pat = "\"" + key + "\"";
    size_t p = body.find(pat);
    if (p == std::string::npos) return {};
    p = body.find(':', p + pat.size());
    if (p == std::string::npos) return {};
    p = body.find('"', p + 1);
    if (p == std::string::npos) return {};
    ++p;
    std::string out;
    for (; p < body.size(); ++p) {
        char c = body[p];
        if (c == '"') break;
        if (c == '\\' && p + 1 < body.size()) {
            char n = body[++p];
            if (n == '/') out.push_back('/');
            else if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == 't') out.push_back('\t');
            else out.push_back(n);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string extractTag(const std::string& xml, const std::string& tag) {
    const std::string open = "<" + tag + ">";
    const std::string close = "</" + tag + ">";
    size_t a = xml.find(open);
    if (a == std::string::npos) return {};
    a += open.size();
    size_t b = xml.find(close, a);
    if (b == std::string::npos) return {};
    return xml.substr(a, b - a);
}

std::string md5Hex(const std::string& s) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string out;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) != 0) return out;
    const DWORD hashLen = 16;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(s.data())),
                           static_cast<ULONG>(s.size()), 0) == 0) {
            UCHAR digest[16]{};
            if (BCryptFinishHash(hash, digest, hashLen, 0) == 0) {
                static const char* hex = "0123456789abcdef";
                out.resize(32);
                for (int i = 0; i < 16; ++i) {
                    out[i * 2] = hex[digest[i] >> 4];
                    out[i * 2 + 1] = hex[digest[i] & 15];
                }
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

std::string tokenFromInstalledYandexMusic() {
    wchar_t appData[2048]{};
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, static_cast<DWORD>(std::size(appData)));
    if (!n) return {};
    std::wstring dir(appData, n);
    dir += L"\\YandexMusic\\Local Storage\\leveldb\\";
    WIN32_FIND_DATAW fd{};
    HANDLE find = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) return {};
    std::string best;
    auto allowed = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-';
    };
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring name = fd.cFileName;
        if (name.size() < 4) continue;
        const std::wstring ext = name.substr(name.size() - 4);
        if (ext != L".ldb" && ext != L".log") continue;
        HANDLE file = CreateFileW((dir + name).c_str(), GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) continue;
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart > 32 * 1024 * 1024) {
            CloseHandle(file);
            continue;
        }
        std::string data(static_cast<size_t>(size.QuadPart), '\0');
        DWORD got = 0;
        const bool read = size.QuadPart == 0 ||
                          (ReadFile(file, data.data(), static_cast<DWORD>(size.QuadPart), &got, nullptr) &&
                           got > 0);
        CloseHandle(file);
        if (!read) continue;
        data.resize(got);
        for (size_t i = 0; i + 3 < data.size(); ++i) {
            if (data.compare(i, 3, "y0_") != 0) continue;
            size_t j = i + 3;
            while (j < data.size() && allowed(data[j])) ++j;
            if (j - i >= 45 && j - i <= 200 && j - i > best.size()) best = data.substr(i, j - i);
            i = j;
        }
    } while (FindNextFileW(find, &fd));
    FindClose(find);
    return best;
}

std::string pickMp3InfoUrl(const std::string& body) {
    size_t pos = 0;
    while ((pos = body.find("\"downloadInfoUrl\"", pos)) != std::string::npos) {
        const size_t open = body.rfind('{', pos);
        const size_t close = body.find('}', pos);
        if (open != std::string::npos && close != std::string::npos) {
            const std::string obj = body.substr(open, close - open + 1);
            if (obj.find("\"codec\":\"mp3\"") != std::string::npos &&
                obj.find("\"preview\":true") == std::string::npos) {
                const std::string url = extractJsonString(obj, "downloadInfoUrl");
                if (!url.empty()) return url;
            }
            pos = close + 1;
        } else {
            ++pos;
        }
    }
    return extractJsonString(body, "downloadInfoUrl");
}

bool httpGet(const std::string& urlUtf8, const std::string& token, std::string& out, long& status,
             std::string& err, const wchar_t* method = L"GET", const std::string& requestBody = {},
             const wchar_t* contentType = nullptr) {
    out.clear();
    status = 0;
    std::wstring wurl = widen(urlUtf8);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[8192]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        err = "Не удалось разобрать адрес";
        return false;
    }
    const bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET session = WinHttpOpen(L"Ymaui/1.0 (Windows; DirectX ASCII player)",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        err = "WinHTTP: нет сессии";
        return false;
    }
    WinHttpSetTimeouts(session, 7000, 7000, 15000, 15000);
    // Authenticated requests must never follow a redirect with the bearer token attached.
    // Value 0 means WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW (not exposed by the headers used here).
    DWORD redirect = token.empty() ? WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP : 0;
    if (!WinHttpSetOption(session, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect))) {
        err = "WinHTTP: не удалось настроить редиректы";
        WinHttpCloseHandle(session);
        return false;
    }
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    HINTERNET req = connect ? WinHttpOpenRequest(connect, method, path, nullptr, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                 secure ? WINHTTP_FLAG_SECURE : 0)
                            : nullptr;
    bool ok = false;
    if (req) {
        std::wstring headers = L"User-Agent: Ymaui/1.0\r\nAccept: */*\r\n";
        if (!token.empty()) headers += L"Authorization: OAuth " + widen(token) + L"\r\n";
        if (!requestBody.empty() && contentType) {
            headers += L"Content-Type: " + std::wstring(contentType) + L"\r\n";
        }
        WinHttpAddRequestHeaders(req, headers.c_str(), static_cast<DWORD>(-1),
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
        void* bodyPtr = requestBody.empty() ? nullptr : const_cast<char*>(requestBody.data());
        const DWORD bodyLen = static_cast<DWORD>(requestBody.size());
        if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, bodyPtr, bodyLen, bodyLen, 0) &&
            WinHttpReceiveResponse(req, nullptr)) {
            DWORD statusSize = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                                WINHTTP_NO_HEADER_INDEX);
            std::vector<char> buf;
            ok = true;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail)) {
                    err = "WinHTTP: обрыв соединения";
                    ok = false;
                    break;
                }
                if (!avail) break;
                buf.resize(avail);
                DWORD got = 0;
                if (!WinHttpReadData(req, buf.data(), avail, &got)) {
                    err = "WinHTTP: ошибка чтения";
                    ok = false;
                    break;
                }
                out.append(buf.data(), got);
                if (out.size() > 64u * 1024u * 1024u) {
                    err = "Ответ слишком большой";
                    ok = false;
                    break;
                }
            }
            if (ok && (status < 200 || status >= 300)) ok = false;
        } else {
            err = "WinHTTP: запрос не отправлен";
        }
    } else {
        err = "WinHTTP: нет соединения";
    }
    if (req) WinHttpCloseHandle(req);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

bool fileExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool downloadPreview(const std::string& id, const std::string& token, const std::wstring& cacheDir,
                     const std::wstring& file, std::string& err) {
    if (!validTrackId(id)) {
        err = "Некорректный идентификатор трека";
        return false;
    }
    if (fileExists(file)) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &fad) &&
            (static_cast<uint64_t>(fad.nFileSizeHigh) << 32 | fad.nFileSizeLow) > 20000) {
            return true;
        }
    }
    std::string body;
    long status = 0;
    std::string url = "https://api.music.yandex.net/tracks/" + id + "/download-info";
    if (!httpGet(url, token, body, status, err)) {
        if (err.empty()) err = "Яндекс Музыка не отдала ссылку на трек (HTTP " + std::to_string(status) + ")";
        return false;
    }
    std::string infoUrl = pickMp3InfoUrl(body);
    if (infoUrl.empty()) {
        err = "В ответе Яндекс Музыки нет ссылки на аудио";
        return false;
    }
    std::string xml;
    if (!httpGet(infoUrl, token, xml, status, err)) {
        if (err.empty()) err = "Не удалось получить параметры аудио";
        return false;
    }
    const std::string host = extractTag(xml, "host");
    const std::string path = extractTag(xml, "path");
    const std::string ts = extractTag(xml, "ts");
    const std::string s = extractTag(xml, "s");
    if (host.empty() || path.empty() || ts.empty() || s.empty()) {
        err = "Некорректный ответ сервера аудио";
        return false;
    }
    const std::string sign = md5Hex("XGRlBW9FXlekgbPrRHuSiA" + path.substr(1) + s);
    std::string audioUrl = "https://" + host + "/get-mp3/" + sign + "/" + ts + path;
    std::string audio;
    if (!httpGet(audioUrl, "", audio, status, err) || audio.size() < 10000) {
        if (err.empty()) err = "Аудиофайл недоступен";
        return false;
    }
    const std::wstring tmp = file + L".part";
    if (!writeBinaryFileW(tmp, audio)) {
        err = "Не удалось записать кэш аудио";
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        err = "Не удалось сохранить аудио в кэш";
        return false;
    }
    return true;
}


struct PcmMapping {
    HANDLE file = INVALID_HANDLE_VALUE;
    HANDLE mapping = nullptr;
    unsigned char* data = nullptr;
    size_t bytes = 0;

    ~PcmMapping() {
        if (data) UnmapViewOfFile(data);
        if (mapping) CloseHandle(mapping);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
};

struct DecodedClip {
    std::shared_ptr<PcmMapping> pcm;
    WAVEFORMATEX fmt{};
    double duration = 0.0;
    float gain = 1.f;
};

bool decodeFile(const std::wstring& file, const std::wstring& pcmDir, DecodedClip& out,
                std::string& err) {
    std::wstring url = L"file:///";
    for (wchar_t ch : file) {
        if (ch == L'\\') url.push_back(L'/');
        else url.push_back(ch);
    }
    IMFSourceReader* reader = nullptr;
    HRESULT hr = MFCreateSourceReaderFromURL(url.c_str(), nullptr, &reader);
    if (FAILED(hr) || !reader) {
        err = "Media Foundation не открыл аудиофайл";
        return false;
    }
    IMFMediaType* want = nullptr;
    MFCreateMediaType(&want);
    want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    want->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
    want->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
    want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    want->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    want->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 176400);
    hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, want);
    want->Release();
    if (FAILED(hr)) {
        err = "Не удалось перекодировать аудио в PCM";
        reader->Release();
        return false;
    }
    IMFMediaType* actual = nullptr;
    hr = reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), &actual);
    if (FAILED(hr) || !actual) {
        err = "Не удалось прочитать формат аудио";
        reader->Release();
        return false;
    }
    UINT32 channels = 0, rate = 0, bits = 0, block = 0, avg = 0;
    actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
    actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    actual->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, &block);
    actual->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &avg);
    actual->Release();
    if (!channels || !rate || !bits || !block) {
        err = "Некорректный PCM-формат";
        reader->Release();
        return false;
    }
    out.fmt.wFormatTag = WAVE_FORMAT_PCM;
    out.fmt.nChannels = static_cast<WORD>(channels);
    out.fmt.nSamplesPerSec = rate;
    out.fmt.wBitsPerSample = static_cast<WORD>(bits);
    out.fmt.nBlockAlign = static_cast<WORD>(block);
    out.fmt.nAvgBytesPerSec = avg ? avg : rate * block;
    out.fmt.cbSize = 0;
    static std::atomic<unsigned> tempId{0};
    const std::wstring pcmPath = pcmDir + L"\\decode_" +
                                 std::to_wstring(GetCurrentProcessId()) + L"_" +
                                 std::to_wstring(++tempId) + L".pcm";
    HANDLE pcmFile = CreateFileW(
        pcmPath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (pcmFile == INVALID_HANDLE_VALUE) {
        err = "Не удалось создать временный аудиофайл";
        reader->Release();
        return false;
    }
    unsigned long long totalBytes = 0;
    double sumSquares = 0.0;
    double peak = 0.0;
    const bool normalize = out.fmt.wBitsPerSample == 16;
    bool done = false;
    bool ok = true;
    while (!done) {
        DWORD flags = 0;
        LONGLONG ts = 0;
        IMFSample* sample = nullptr;
        hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags,
                                &ts, &sample);
        if (FAILED(hr)) {
            err = "Ошибка чтения аудиопотока";
            ok = false;
            break;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) done = true;
        if (sample) {
            IMFMediaBuffer* buffer = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer) {
                BYTE* data = nullptr;
                DWORD len = 0;
                if (SUCCEEDED(buffer->Lock(&data, nullptr, &len)) && data) {
                    if (totalBytes + len > 300ull * 1024ull * 1024ull) {
                        err = "Аудиофайл слишком большой";
                        ok = false;
                    } else if (len) {
                        DWORD written = 0;
                        if (!WriteFile(pcmFile, data, len, &written, nullptr) || written != len) {
                            err = "Не удалось сохранить аудио в кэш";
                            ok = false;
                        } else {
                            totalBytes += len;
                            if (normalize) {
                                const size_t count = len / sizeof(int16_t);
                                const int16_t* samples =
                                    reinterpret_cast<const int16_t*>(data);
                                for (size_t i = 0; i < count; ++i) {
                                    const double value =
                                        static_cast<double>(samples[i]) / 32768.0;
                                    sumSquares += value * value;
                                    peak = std::max(peak, std::fabs(value));
                                }
                            }
                        }
                    }
                    buffer->Unlock();
                }
                buffer->Release();
            }
            sample->Release();
        }
        if (!ok) break;
    }
    reader->Release();
    if (!ok) {
        CloseHandle(pcmFile);
        return false;
    }
    totalBytes -= totalBytes % out.fmt.nBlockAlign;
    if (totalBytes == 0) {
        CloseHandle(pcmFile);
        err = "В аудиофайле нет звука";
        return false;
    }
    HANDLE mapping = CreateFileMappingW(pcmFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    void* view = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : nullptr;
    if (!mapping || !view) {
        if (view) UnmapViewOfFile(view);
        if (mapping) CloseHandle(mapping);
        CloseHandle(pcmFile);
        err = "Не удалось подготовить аудио к воспроизведению";
        return false;
    }
    auto pcm = std::make_shared<PcmMapping>();
    pcm->file = pcmFile;
    pcm->mapping = mapping;
    pcm->data = static_cast<unsigned char*>(view);
    pcm->bytes = static_cast<size_t>(totalBytes);
    out.pcm = std::move(pcm);
    out.duration =
        static_cast<double>(totalBytes / out.fmt.nBlockAlign) / out.fmt.nSamplesPerSec;
    // Level-match tracks using RMS, capped by peak headroom so normalization never clips.
    if (normalize) {
        const size_t count = static_cast<size_t>(totalBytes) / sizeof(int16_t);
        if (count && peak > 0.0005) {
            const double rms = std::sqrt(sumSquares / static_cast<double>(count));
            if (rms > 0.0005) {
                double gain = 0.25 / rms;
                gain = std::min(gain, 0.985 / peak);
                gain = std::clamp(gain, 0.15, 2.5);
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[audio] norm rms=%.3f peak=%.3f gain=%.2f\n", rms, peak,
                             gain);
#endif
                out.gain = static_cast<float>(gain);
            }
        }
    }
    return true;
}

}  // namespace

struct AudioEngine::Impl {
    struct Req {
        int gen = 0;
        std::string id;
        std::string token;
    };
    std::mutex m;
    std::condition_variable cv;
    bool quit = false;
    bool pending = false;
    Req req;
    int doneGen = 0;
    std::string doneId;
    bool doneReady = false;
    std::string doneError;
    DecodedClip doneClip;
    bool resultTaken = true;
    std::thread worker;

    struct VoiceSlot {
        IXAudio2SourceVoice* voice = nullptr;
        std::shared_ptr<PcmMapping> pcm;
        float baseGain = 1.f;
        float gain = 0.f;
        float fadeFrom = 0.f;
        float fadeTo = 0.f;
        float fadeElapsed = 0.f;
        float fadeDuration = 0.f;
        bool stopWhenFaded = false;
    };

    int activeGen = 0;
    std::wstring cacheDir;
    std::wstring tokenFromEnv;
    std::shared_ptr<PcmMapping> pcm;
    WAVEFORMATEX fmt{};
    double clipDuration = 0.0;
    std::string clipId;
    float clipGain = 1.f;
    bool readyFlag = false;

    IXAudio2* xaudio = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    VoiceSlot current;
    VoiceSlot outgoing;
    bool xaudioTried = false;
    ULONGLONG xaudioRetryAt = 0;
    bool xaudioOk = false;
    float volume = 0.7f;

    void destroySlot(VoiceSlot& slot) {
        if (slot.voice) {
            slot.voice->Stop(0, 0);
            slot.voice->FlushSourceBuffers();
            slot.voice->DestroyVoice();
        }
        slot = VoiceSlot{};
    }

    void stopAll() {
        if (current.voice) {
            current.voice->Stop(0, 0);
            current.voice->FlushSourceBuffers();
        }
        current.fadeDuration = 0.f;
        destroySlot(outgoing);
    }

    bool ensureXAudio() {
        if (xaudioOk) return true;
        const ULONGLONG now = GetTickCount64();
        if (xaudioTried && now < xaudioRetryAt) return false;
        xaudioTried = true;
        xaudioRetryAt = now + 2000;
        HRESULT hr = XAudio2Create(&xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
        if (FAILED(hr) || !xaudio) return false;
        hr = xaudio->CreateMasteringVoice(&master);
        if (FAILED(hr) || !master) {
            xaudio->Release();
            xaudio = nullptr;
            master = nullptr;
            return false;
        }
        master->SetVolume(volume);
        xaudioOk = true;
        return true;
    }

    bool installClip(DecodedClip& clip, const std::string& id) {
        const bool hasXAudio = ensureXAudio();
        if (current.voice) {
            XAUDIO2_VOICE_STATE state{};
            current.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            const bool keep = state.BuffersQueued > 0 && current.fadeTo <= 0.001f &&
                              current.gain > 0.001f;
            if (keep) {
                destroySlot(outgoing);
                outgoing = std::move(current);
                outgoing.stopWhenFaded = true;
                current = VoiceSlot{};
            } else {
                destroySlot(current);
            }
        }
        auto newPcm = std::move(clip.pcm);
        pcm = newPcm;
        fmt = clip.fmt;
        clipDuration = clip.duration;
        clipId = id;
        clipGain = clip.gain;
        readyFlag = true;
        current.pcm = newPcm;
        current.baseGain = clipGain;
        current.gain = 0.f;
        current.fadeFrom = 0.f;
        current.fadeTo = 0.f;
        current.fadeElapsed = 0.f;
        current.fadeDuration = 0.f;
        current.stopWhenFaded = false;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[audio] clip gain=%.2f dur=%.2f\n", clip.gain, clip.duration);
#endif
        if (!hasXAudio || !xaudio) return false;
        HRESULT hr = xaudio->CreateSourceVoice(&current.voice, &fmt);
        if (FAILED(hr) || !current.voice) {
            current.voice = nullptr;
            return false;
        }
        current.voice->SetVolume(0.f);
        return true;
    }
};

namespace {

void workerMain(AudioEngine::Impl* d) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);
    for (;;) {
        AudioEngine::Impl::Req r;
        {
            std::unique_lock<std::mutex> lock(d->m);
            d->cv.wait(lock, [&] { return d->quit || d->pending; });
            if (d->quit) break;
            d->pending = false;
            r = d->req;
        }
        DecodedClip clip;
        std::string err;
        std::wstring file =
            d->cacheDir + L"\\" + cacheSafeId(r.id) + (r.token.empty() ? L".mp3" : L".full.mp3");
        bool ok = downloadPreview(r.id, r.token, d->cacheDir, file, err);
        if (ok) ok = decodeFile(file, d->cacheDir, clip, err);
        {
            std::lock_guard<std::mutex> lock(d->m);
            if (r.gen == d->req.gen) {
                d->doneGen = r.gen;
                d->doneId = r.id;
                d->doneError = ok ? std::string() : (err.empty() ? "Ошибка загрузки трека" : err);
                d->doneReady = ok;
                if (ok) d->doneClip = std::move(clip);
                d->resultTaken = false;
            }
        }
        d->cv.notify_all();
    }
    MFShutdown();
    CoUninitialize();
}

}  // namespace

AudioEngine::AudioEngine() : d_(new Impl()) {}

AudioEngine::~AudioEngine() {
    shutdown();
    delete d_;
    d_ = nullptr;
}

void AudioEngine::init(const std::string& fallbackDir) {
    wchar_t base[1024]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, static_cast<DWORD>(std::size(base)));
    std::wstring root = n ? std::wstring(base, n) : L".";
    auto ensureDir = [](const std::wstring& dir) {
        if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) {
            CreateDirectoryW(dir.c_str(), nullptr);
        }
        const DWORD attr = GetFileAttributesW(dir.c_str());
        return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    };
    auto writableDir = [&](const std::wstring& dir) {
        if (!ensureDir(dir)) return false;
        const std::wstring probe = dir + L"\\.write-test";
        const HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
    };
    const std::wstring primaryBase = root + L"\\Ymaui";
    const std::wstring primary = primaryBase + L"\\cache";
    CreateDirectoryW(primaryBase.c_str(), nullptr);
    std::wstring fallbackBase = widen(fallbackDir);
    if (!fallbackBase.empty() && fallbackBase.back() != L'/' && fallbackBase.back() != L'\\') {
        fallbackBase.push_back(L'\\');
    }
    fallbackBase += L".ymaui-cache";
    if (writableDir(primary)) {
        d_->cacheDir = primary;
    } else if (writableDir(fallbackBase)) {
        d_->cacheDir = fallbackBase;
    } else {
        d_->cacheDir = primary;
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[audio] cache root='%s'\n", narrow(d_->cacheDir).c_str());
#endif
    wchar_t tok[2048]{};
    DWORD tn = GetEnvironmentVariableW(L"YANDEX_MUSIC_TOKEN", tok, static_cast<DWORD>(std::size(tok)));
    if (tn) {
        // Copy through UTF-8 because the environment may contain only ASCII tokens.
        const std::string envToken = narrow(std::wstring(tok, tn));
        d_->tokenFromEnv = widen(envToken);
        std::string saveErr;
        authSaveToken(envToken, fallbackDir, saveErr);
    }
    if (d_->tokenFromEnv.empty()) {
        const std::string saved = authLoadToken(fallbackDir);
        if (!saved.empty()) d_->tokenFromEnv = widen(saved);
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[audio] auth=%s\n", d_->tokenFromEnv.empty() ? "none" : "account");
#endif
}

void AudioEngine::shutdown() {
    if (!d_) return;
    {
        std::lock_guard<std::mutex> lock(d_->m);
        d_->quit = true;
    }
    d_->cv.notify_all();
    if (d_->worker.joinable()) d_->worker.join();
    d_->destroySlot(d_->current);
    d_->destroySlot(d_->outgoing);
    if (d_->master) {
        d_->master->DestroyVoice();
        d_->master = nullptr;
    }
    if (d_->xaudio) {
        d_->xaudio->Release();
        d_->xaudio = nullptr;
    }
}

void AudioEngine::load(const std::string& yandexId, const std::string& token) {
    if (!d_) return;
    {
        std::lock_guard<std::mutex> lock(d_->m);
        d_->req.gen += 1;
        d_->req.id = yandexId;
        d_->req.token = token.empty() ? narrow(d_->tokenFromEnv) : token;
        d_->activeGen = d_->req.gen;
        d_->pending = true;
        d_->doneGen = 0;
        d_->doneReady = false;
        d_->doneError.clear();
        d_->doneClip = {};
        d_->resultTaken = true;
    }
    d_->readyFlag = false;
    d_->clipDuration = 0.0;
    d_->clipId = yandexId;
    if (d_->current.voice) {
        XAUDIO2_VOICE_STATE state{};
        d_->current.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (state.BuffersQueued > 0 && d_->current.gain > 0.0001f) {
            d_->current.fadeFrom = d_->current.gain;
            d_->current.fadeTo = 0.f;
            d_->current.fadeElapsed = 0.f;
            d_->current.fadeDuration = 0.22f;
            d_->current.stopWhenFaded = true;
        }
    }
    d_->cv.notify_all();
    if (!d_->worker.joinable()) d_->worker = std::thread(workerMain, d_);
}

int AudioEngine::poll(std::string& error) {
    if (!d_) return 0;
    DecodedClip clip;
    std::string id;
    bool failed = false;
    {
        std::unique_lock<std::mutex> lock(d_->m);
        if (d_->doneGen != d_->activeGen || d_->resultTaken) return 0;
        d_->resultTaken = true;
        if (!d_->doneReady) {
            error = d_->doneError;
            failed = true;
        } else {
            clip = std::move(d_->doneClip);
            id = d_->doneId;
        }
    }
    if (failed) {
        d_->readyFlag = false;
        d_->pcm.reset();
        d_->destroySlot(d_->current);
        d_->destroySlot(d_->outgoing);
        return -1;
    }
    d_->installClip(clip, id);
    return 1;
}

bool AudioEngine::ready() const { return d_ && d_->readyFlag; }
double AudioEngine::duration() const { return d_ ? d_->clipDuration : 0.0; }
bool AudioEngine::audioAvailable() const { return d_ && (d_->xaudioOk || d_->ensureXAudio()); }

bool AudioEngine::startAt(double seconds) {
    if (!d_ || !d_->readyFlag || !d_->ensureXAudio() || !d_->current.voice) return false;
    if (!d_->pcm || !d_->pcm->data || d_->pcm->bytes == 0 || d_->fmt.nBlockAlign == 0 ||
        d_->fmt.nSamplesPerSec == 0) {
        return false;
    }
    const double dur = d_->clipDuration;
    seconds = std::clamp(seconds, 0.0, std::max(0.0, dur - 0.02));
    const size_t frames = d_->pcm->bytes / d_->fmt.nBlockAlign;
    size_t startFrame = static_cast<size_t>(seconds * d_->fmt.nSamplesPerSec);
    if (startFrame >= frames) startFrame = frames > 0 ? frames - 1 : 0;
    const size_t offBytes = startFrame * d_->fmt.nBlockAlign;
    XAUDIO2_BUFFER buf{};
    buf.Flags = XAUDIO2_END_OF_STREAM;
    buf.AudioBytes = static_cast<UINT32>(d_->pcm->bytes - offBytes);
    buf.pAudioData = d_->pcm->data + offBytes;
    buf.LoopCount = 0;
    IXAudio2SourceVoice* voice = d_->current.voice;
    voice->Stop(0, 0);
    voice->FlushSourceBuffers();
    voice->SetVolume(0.f);
    HRESULT hr = voice->SubmitSourceBuffer(&buf);
    if (FAILED(hr)) return false;
    hr = voice->Start(0, 0);
    if (FAILED(hr)) return false;
    d_->current.baseGain = d_->clipGain;
    d_->current.gain = 0.f;
    d_->current.fadeFrom = 0.f;
    d_->current.fadeTo = 1.f;
    d_->current.fadeElapsed = 0.f;
    d_->current.fadeDuration = 0.18f;
    d_->current.stopWhenFaded = false;
    voice->SetVolume(0.f);
    return true;
}

void AudioEngine::tickFade(float dt) {
    if (!d_ || dt <= 0.f) return;
    auto step = [&](Impl::VoiceSlot& slot) {
        if (!slot.voice || slot.fadeDuration <= 0.f) return;
        slot.fadeElapsed += dt;
        const float t = std::clamp(slot.fadeElapsed / slot.fadeDuration, 0.f, 1.f);
        const float eased = t * t * (3.f - 2.f * t);
        slot.gain = slot.fadeFrom + (slot.fadeTo - slot.fadeFrom) * eased;
        slot.voice->SetVolume(slot.baseGain * slot.gain);
        if (t >= 1.f) {
            slot.fadeDuration = 0.f;
            slot.gain = slot.fadeTo;
            if (slot.stopWhenFaded && slot.gain <= 0.001f) {
                slot.voice->Stop(0, 0);
                slot.voice->FlushSourceBuffers();
            }
        }
    };
    step(d_->current);
    step(d_->outgoing);
    if (d_->outgoing.voice && d_->outgoing.fadeDuration <= 0.f) {
        d_->destroySlot(d_->outgoing);
    }
}

bool AudioEngine::fadeActive() const {
    if (!d_) return false;
    return (d_->current.voice && d_->current.fadeDuration > 0.f) ||
           (d_->outgoing.voice && d_->outgoing.fadeDuration > 0.f);
}

void AudioEngine::stop() {
    if (d_) d_->stopAll();
}

void AudioEngine::setVolume(float v) {
    if (!d_) return;
    d_->volume = clampf(v, 0.f, 1.f);
    if (d_->master) d_->master->SetVolume(d_->volume);
}

std::string AudioEngine::token() const {
    if (!d_) return {};
    std::lock_guard<std::mutex> lock(d_->m);
    return narrow(d_->tokenFromEnv);
}

void AudioEngine::setToken(const std::string& token) {
    if (!d_) return;
    std::lock_guard<std::mutex> lock(d_->m);
    d_->tokenFromEnv = widen(token);
}

float AudioEngine::levelAt(double seconds) const {
    if (!d_ || !d_->pcm || !d_->pcm->data || d_->pcm->bytes == 0 ||
        d_->fmt.nBlockAlign == 0 ||
        d_->fmt.nSamplesPerSec == 0 ||
        d_->fmt.wBitsPerSample != 16) {
        return 0.f;
    }
    const int channels = std::max(1, static_cast<int>(d_->fmt.nChannels));
    const size_t frames = d_->pcm->bytes / d_->fmt.nBlockAlign;
    if (frames == 0) return 0.f;
    size_t start = static_cast<size_t>(std::max(0.0, seconds) * d_->fmt.nSamplesPerSec);
    const size_t window = std::max<size_t>(512, d_->fmt.nSamplesPerSec / 25);
    if (start >= frames) start = frames > window ? frames - window : 0;
    const size_t end = std::min(frames, start + window);
    const int16_t* samples = reinterpret_cast<const int16_t*>(d_->pcm->data);
    double sum = 0.0;
    size_t count = 0;
    for (size_t f = start; f < end; ++f) {
        for (int c = 0; c < channels; ++c) {
            const double v = samples[f * channels + c] / 32768.0;
            sum += v * v;
            ++count;
        }
    }
    if (count == 0) return 0.f;
    const float rms = static_cast<float>(std::sqrt(sum / count));
    // Raw RMS: the wave compares it with its own running average so that
    // constant loudness does not pin the effect at maximum.
    return std::clamp(rms, 0.f, 1.f);
}

namespace {

bool yandexAccountUid(const std::string& token, std::string& uid, std::string& err) {
    std::string body;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/account/status", token, body, status, err)) {
        if (err.empty()) err = "Аккаунт недоступен (HTTP " + std::to_string(status) + ")";
        return false;
    }
    const size_t account = body.find("\"account\"");
    if (account == std::string::npos) {
        err = "Аккаунт не найден";
        return false;
    }
    size_t p = body.find("\"uid\"", account);
    if (p == std::string::npos) {
        err = "Аккаунт не найден";
        return false;
    }
    p = body.find(':', p);
    if (p == std::string::npos) {
        err = "Аккаунт не найден";
        return false;
    }
    ++p;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n')) ++p;
    const bool quoted = p < body.size() && body[p] == '"';
    if (quoted) ++p;
    const size_t start = p;
    while (p < body.size() && body[p] >= '0' && body[p] <= '9') ++p;
    uid = body.substr(start, p - start);
    if (uid.empty()) {
        err = "Аккаунт не найден";
        return false;
    }
    return true;
}

size_t jsonSkipWs(const std::string& s, size_t p, size_t end) {
    while (p < end && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) ++p;
    return p;
}

size_t jsonStringEnd(const std::string& s, size_t p, size_t end) {
    if (p >= end || s[p] != '"') return p;
    ++p;
    while (p < end) {
        if (s[p] == '\\') {
            p += 2;
            continue;
        }
        if (s[p] == '"') return p + 1;
        ++p;
    }
    return end;
}

size_t jsonCompositeEnd(const std::string& s, size_t p, size_t end) {
    const char open = s[p];
    const char close = open == '{' ? '}' : ']';
    int depth = 0;
    while (p < end) {
        if (s[p] == '"') {
            p = jsonStringEnd(s, p, end);
            continue;
        }
        if (s[p] == open) ++depth;
        else if (s[p] == close) {
            --depth;
            if (depth == 0) return p + 1;
        }
        ++p;
    }
    return end;
}

bool jsonValueRange(const std::string& obj, const std::string& key, size_t& valueBegin,
                    size_t& valueEnd) {
    const std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    p = jsonSkipWs(obj, p + 1, obj.size());
    if (p >= obj.size()) return false;
    valueBegin = p;
    if (obj[p] == '"') valueEnd = jsonStringEnd(obj, p, obj.size());
    else if (obj[p] == '{' || obj[p] == '[') valueEnd = jsonCompositeEnd(obj, p, obj.size());
    else {
        size_t e = p;
        while (e < obj.size() && obj[e] != ',' && obj[e] != '}' && obj[e] != ']') ++e;
        valueEnd = e;
    }
    return valueEnd > valueBegin;
}

void jsonAppendUtf8(std::string& out, unsigned long cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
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

std::string jsonDecodeQuoted(const std::string& s, size_t begin, size_t end) {
    std::string out;
    if (begin >= end || s[begin] != '"') return out;
    size_t p = begin + 1;
    const size_t stop = end > begin && s[end - 1] == '"' ? end - 1 : end;
    while (p < stop) {
        if (s[p] != '\\' || p + 1 >= stop) {
            out.push_back(s[p++]);
            continue;
        }
        const char esc = s[++p];
        ++p;
        if (esc == 'u' && p + 4 <= stop) {
            unsigned long cp = std::strtoul(s.substr(p, 4).c_str(), nullptr, 16);
            p += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= stop && s[p] == '\\' && s[p + 1] == 'u') {
                const unsigned long low = std::strtoul(s.substr(p + 2, 4).c_str(), nullptr, 16);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    p += 6;
                }
            }
            jsonAppendUtf8(out, cp);
        } else if (esc == 'n') out.push_back('\n');
        else if (esc == 'r') out.push_back('\r');
        else if (esc == 't') out.push_back('\t');
        else if (esc == 'b') out.push_back('\b');
        else if (esc == 'f') out.push_back('\f');
        else out.push_back(esc);
    }
    return out;
}

std::string jsonToken(const std::string& obj, const std::string& key, bool& found) {
    found = false;
    size_t b = 0, e = 0;
    if (!jsonValueRange(obj, key, b, e)) return {};
    found = true;
    if (obj[b] == '"') return jsonDecodeQuoted(obj, b, e);
    return obj.substr(b, e - b);
}

std::string jsonText(const std::string& obj, const std::string& key) {
    bool found = false;
    return jsonToken(obj, key, found);
}

double jsonNumber(const std::string& obj, const std::string& key, double fallback) {
    bool found = false;
    const std::string v = jsonToken(obj, key, found);
    if (!found || v.empty()) return fallback;
    char* end = nullptr;
    const double d = std::strtod(v.c_str(), &end);
    return end == v.c_str() ? fallback : d;
}

bool jsonTrue(const std::string& obj, const std::string& key) {
    return jsonText(obj, key) == "true";
}

std::vector<std::string> jsonObjectArray(const std::string& obj, const std::string& key) {
    std::vector<std::string> out;
    size_t b = 0, e = 0;
    if (!jsonValueRange(obj, key, b, e) || obj[b] != '[') return out;
    size_t p = b + 1;
    while (p < e) {
        p = jsonSkipWs(obj, p, e);
        if (p >= e || obj[p] == ']') break;
        if (obj[p] == ',') {
            ++p;
            continue;
        }
        if (obj[p] == '{') {
            const size_t q = jsonCompositeEnd(obj, p, e);
            out.push_back(obj.substr(p, q - p));
            p = q;
        } else if (obj[p] == '"') p = jsonStringEnd(obj, p, e);
        else ++p;
    }
    return out;
}

std::vector<std::string> jsonStringArray(const std::string& obj, const std::string& key) {
    std::vector<std::string> out;
    size_t b = 0, e = 0;
    if (!jsonValueRange(obj, key, b, e) || obj[b] != '[') return out;
    size_t p = b + 1;
    while (p < e) {
        p = jsonSkipWs(obj, p, e);
        if (p >= e || obj[p] == ']') break;
        if (obj[p] == ',') {
            ++p;
            continue;
        }
        if (obj[p] == '"') {
            const size_t q = jsonStringEnd(obj, p, e);
            out.push_back(jsonDecodeQuoted(obj, p, q));
            p = q;
        } else {
            ++p;
        }
    }
    return out;
}

std::string waveCoverUrl(const std::string& uri) {
    if (uri.empty()) return {};
    std::string s = uri;
    const size_t at = s.find("%%");
    if (at != std::string::npos) s.replace(at, 2, "400x400");
    if (s.rfind("//", 0) == 0) s = "https:" + s;
    else if (s.rfind("http://", 0) != 0 && s.rfind("https://", 0) != 0) s = "https://" + s;
    return s;
}

}  // namespace

bool yandexSetTrackLike(const std::string& token, const std::string& trackId, bool liked,
                        std::string& err) {
    if (token.empty()) {
        err = "Аккаунт не подключён";
        return false;
    }
    std::string uid;
    if (!yandexAccountUid(token, uid, err)) return false;
    const std::string base = "https://api.music.yandex.net/users/" + uid + "/likes/tracks/";
    const std::string url = liked ? base + "add?track-id=" + trackId : base + trackId + "/remove";
    std::string body;
    long status = 0;
    if (!httpGet(url, token, body, status, err, L"POST", std::string(), nullptr)) {
        if (err.empty()) err = "Яндекс Музыка не приняла лайк (HTTP " + std::to_string(status) + ")";
        return false;
    }
    return true;
}

bool yandexFetchLikedTrackIds(const std::string& token, std::vector<std::string>& ids,
                              std::string& err) {
    ids.clear();
    if (token.empty()) {
        err = "Аккаунт не подключён";
        return false;
    }
    std::string uid;
    if (!yandexAccountUid(token, uid, err)) return false;
    std::string body;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/likes/tracks", token, body, status,
                 err)) {
        if (err.empty()) err = "Не удалось обновить лайки (HTTP " + std::to_string(status) + ")";
        return false;
    }
    size_t libraryBegin = 0, libraryEnd = 0;
    if (!jsonValueRange(body, "library", libraryBegin, libraryEnd) ||
        body[libraryBegin] != '{') {
        err = "В ответе нет списка лайков";
        return false;
    }
    const std::string library = body.substr(libraryBegin, libraryEnd - libraryBegin);
    size_t tracksBegin = 0, tracksEnd = 0;
    if (!jsonValueRange(library, "tracks", tracksBegin, tracksEnd) ||
        library[tracksBegin] != '[') {
        err = "В ответе нет списка лайков";
        return false;
    }
    std::unordered_set<std::string> seen;
    for (const std::string& item : jsonObjectArray(library, "tracks")) {
        const std::string id = jsonText(item, "id");
        if (validTrackId(id) && seen.insert(id).second) ids.push_back(id);
    }
    return true;
}

namespace {

std::string wjQuote(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(c);
        } else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

std::string wjUtcNow() {
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) %
                    1000;
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    const std::tm* g = std::gmtime(&tt);
    if (!g) return "1970-01-01T00:00:00.000Z";
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", g->tm_year + 1900,
                  g->tm_mon + 1, g->tm_mday, g->tm_hour, g->tm_min, g->tm_sec,
                  static_cast<int>(ms.count()));
    return buf;
}

std::string wjArray(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) out += ",";
        out += wjQuote(items[i]);
    }
    out += "]";
    return out;
}

std::vector<std::string> wjStringArray(const std::string& obj, const std::string& key) {
    std::vector<std::string> out;
    size_t b = 0, e = 0;
    if (!jsonValueRange(obj, key, b, e) || obj[b] != '[') return out;
    size_t p = b + 1;
    while (p < e) {
        p = jsonSkipWs(obj, p, e);
        if (p >= e || obj[p] == ']') break;
        if (obj[p] == '"') {
            const size_t q = jsonStringEnd(obj, p, e);
            out.push_back(jsonDecodeQuoted(obj, p, q));
            p = q;
        } else {
            ++p;
        }
    }
    return out;
}

bool wjWavePost(const std::string& path, const std::string& token, const std::string& request,
                std::string& response, std::string& err) {
    long status = 0;
    const bool ok = httpGet("https://api.music.yandex.net" + path, token, response, status, err,
                            L"POST", request, L"application/json");
    if (!ok && err.empty()) err = "Яндекс Музыка вернула HTTP " + std::to_string(status);
    return ok;
}

bool wjParseWaveResponse(const std::string& response, const std::string& coverDir,
                         YandexWaveResult& out, std::string& err) {
    out.batchId = jsonText(response, "batchId");
    size_t wb = 0, we = 0;
    if (jsonValueRange(response, "wave", wb, we) && response[wb] == '{') {
        const std::string wave = response.substr(wb, we - wb);
        out.name = jsonText(wave, "name");
        out.seeds = wjStringArray(wave, "seeds");
    }
    const std::vector<std::string> items = jsonObjectArray(response, "sequence");
    if (items.empty()) {
        err = "Яндекс Музыка не вернула рекомендации";
        return false;
    }
    (void)coverDir;
    for (const std::string& item : items) {
        if (out.tracks.size() >= 8) break;
        size_t tb = 0, te = 0;
        if (!jsonValueRange(item, "track", tb, te) || item[tb] != '{') continue;
        const std::string track = item.substr(tb, te - tb);
        YandexWaveTrack w;
        w.id = jsonText(track, "id");
        if (!validTrackId(w.id) || jsonText(track, "available") == "false") continue;
        w.title = jsonText(track, "title");
        const auto artists = jsonObjectArray(track, "artists");
        if (!artists.empty()) w.artist = jsonText(artists.front(), "name");
        if (w.artist.empty()) w.artist = jsonText(track, "ugcArtistName");
        w.durationMs = static_cast<int>(jsonNumber(track, "durationMs", 0.0));
        size_t pb = 0, pe = 0;
        if (jsonValueRange(item, "trackParameters", pb, pe) && item[pb] == '{') {
            const std::string params = item.substr(pb, pe - pb);
            w.hue = static_cast<float>(jsonNumber(params, "hue", -1.0));
            w.energy = static_cast<float>(jsonNumber(params, "energy", 0.7));
        }
        w.liked = jsonTrue(item, "liked");
        w.batchId = out.batchId;
        w.coverUrl = waveCoverUrl(jsonText(track, "coverUri"));
        out.tracks.push_back(std::move(w));
    }
    if (out.tracks.empty()) {
        err = "В ответе Моей волны нет треков";
        return false;
    }
    return true;
}

}  // namespace

bool yandexWaveNewSession(const std::string& token, const std::vector<std::string>& seeds,
                          YandexWaveResult& out, std::string& err) {
    out = YandexWaveResult{};
    if (token.empty()) {
        err = "Аккаунт не подключён";
        return false;
    }
    const std::string request =
        "{\"seeds\":" + wjArray(seeds) +
        ",\"includeTracksInResponse\":true,\"allowExplicit\":true,\"includeWaveModel\":true,"
        "\"interactive\":true}";
    std::string response;
    if (!wjWavePost("/rotor/session/new", token, request, response, err)) return false;
    out.sessionId = jsonText(response, "radioSessionId");
    if (out.sessionId.empty()) {
        err = "Яндекс Музыка не создала сессию Моей волны";
        return false;
    }
    if (!wjParseWaveResponse(response, {}, out, err)) return false;
    return true;
}

bool yandexWaveNextTracks(const std::string& token, const std::string& sessionId,
                          YandexWaveResult& out, std::string& err) {
    out = YandexWaveResult{};
    out.sessionId = sessionId;
    if (token.empty() || sessionId.empty()) {
        err = "Нет активной сессии Моей волны";
        return false;
    }
    std::string response;
    if (!wjWavePost("/rotor/session/" + sessionId + "/tracks", token, "{}", response, err)) {
        return false;
    }
    return wjParseWaveResponse(response, {}, out, err);
}

bool yandexWaveSendFeedback(const std::string& token, const std::string& sessionId,
                            const YandexWaveFeedback& feedback, std::string& err) {
    if (token.empty() || sessionId.empty()) return false;
    std::string event = "{\"type\":" + wjQuote(feedback.type) + ",\"timestamp\":" + wjQuote(wjUtcNow());
    if (!feedback.trackId.empty()) event += ",\"trackId\":" + wjQuote(feedback.trackId);
    if (feedback.playedSeconds > 0.0) {
        event += ",\"totalPlayedSeconds\":" + std::to_string(feedback.playedSeconds);
    }
    if (feedback.totalSeconds > 0.0) {
        event += ",\"trackLengthSeconds\":" + std::to_string(feedback.totalSeconds);
    }
    event += "}";
    std::string item = "{\"event\":" + event;
    if (!feedback.batchId.empty()) item += ",\"batchId\":" + wjQuote(feedback.batchId);
    if (!feedback.from.empty()) item += ",\"from\":" + wjQuote(feedback.from);
    item += "}";
    const std::string request = "{\"feedbacks\":[" + item + "]}";
    std::string response;
    return wjWavePost("/rotor/session/" + sessionId + "/feedbacks/", token, request, response, err);
}

namespace {

std::string trimToken(std::string s) {
    const auto ws = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

bool writeBinaryFileW(const std::wstring& path, const std::string& data) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = data.empty() ||
                    (WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                     written == data.size());
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

bool readBinaryFileW(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0 || size.QuadPart > 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    const bool ok = ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) &&
                    got == out.size();
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

bool ensureDirW(const std::wstring& dir) {
    if (dir.empty()) return false;
    std::wstring cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if ((dir[i] == L'\\' || dir[i] == L'/') && cur.size() > 3) {
            CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    CreateDirectoryW(cur.c_str(), nullptr);
    const DWORD attr = GetFileAttributesW(cur.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::wstring sessionStorageDir() {
    wchar_t local[1024]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    if (!n) return {};
    std::wstring dir(local, n);
    dir += L"\\Ymaui";
    return dir;
}

std::wstring fallbackSessionPath(const std::string& fallbackDir) {
    std::wstring dir = widen(fallbackDir);
    if (dir.empty()) return {};
    if (dir.back() != L'\\' && dir.back() != L'/') dir.push_back(L'\\');
    dir += L".ymaui-cache";
    return dir + L"\\session.dat";
}

std::wstring legacyAppSessionPath() {
    wchar_t local[1024]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    if (!n) return {};
    return std::wstring(local, n) + L"\\ytmui\\session.dat";
}

std::wstring legacyFallbackSessionPath(const std::string& fallbackDir) {
    std::wstring dir = widen(fallbackDir);
    if (dir.empty()) return {};
    if (dir.back() != L'\\' && dir.back() != L'/') dir.push_back(L'\\');
    return dir + L".volna-cache\\session.dat";
}

bool encryptTokenBlob(const std::string& token, std::string& blob, std::string& err) {
    DATA_BLOB in{};
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(token.data()));
    in.cbData = static_cast<DWORD>(token.size());
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Ymaui session", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        err = "Windows не смогла зашифровать сессию";
        return false;
    }
    blob.assign(reinterpret_cast<const char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return true;
}

bool decryptTokenBlob(const std::string& blob, std::string& token) {
    DATA_BLOB in{};
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(blob.data()));
    in.cbData = static_cast<DWORD>(blob.size());
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                            &out)) {
        return false;
    }
    token.assign(reinterpret_cast<const char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

YandexWaveTrack wjTrackFromObject(const std::string& track, const std::string& params = {}) {
    YandexWaveTrack w;
    w.id = jsonText(track, "id");
    if (!validTrackId(w.id)) {
        w.id.clear();
        return w;
    }
    if (jsonText(track, "available") == "false") {
        w.id.clear();
        return w;
    }
    w.title = jsonText(track, "title");
    const auto artists = jsonObjectArray(track, "artists");
    if (!artists.empty()) w.artist = jsonText(artists.front(), "name");
    if (w.artist.empty()) w.artist = jsonText(track, "ugcArtistName");
    w.durationMs = static_cast<int>(jsonNumber(track, "durationMs", 0.0));
    w.coverUrl = waveCoverUrl(jsonText(track, "coverUri"));
    if (!params.empty()) {
        w.hue = static_cast<float>(jsonNumber(params, "hue", -1.0));
        w.energy = static_cast<float>(jsonNumber(params, "energy", 0.7));
    }
    return w;
}

bool wjGet(const std::string& path, const std::string& token, std::string& body,
           std::string& err) {
    long status = 0;
    const bool ok = httpGet("https://api.music.yandex.net" + path, token, body, status, err);
    if (!ok && err.empty()) err = "Яндекс Музыка вернула HTTP " + std::to_string(status);
    return ok;
}

}  // namespace

std::string yandexInstalledMusicToken() { return tokenFromInstalledYandexMusic(); }

bool yandexValidateToken(const std::string& token, std::string& uid, std::string& name,
                         std::string& err) {
    uid.clear();
    name.clear();
    const std::string t = trimToken(token);
    if (t.empty()) {
        err = "Токен пуст";
        return false;
    }
    std::string body;
    if (!wjGet("/account/status", t, body, err)) return false;
    size_t ab = 0, ae = 0;
    std::string account;
    if (jsonValueRange(body, "account", ab, ae) && body[ab] == '{') {
        account = body.substr(ab, ae - ab);
    }
    uid = jsonText(account.empty() ? body : account, "uid");
    if (uid.empty()) {
        err = "Токен не подошёл или аккаунт недоступен";
        return false;
    }
    name = jsonText(account, "login");
    if (name.empty()) name = jsonText(account, "displayName");
    if (name.empty()) name = "Аккаунт Яндекс Музыки";
    return true;
}

bool yandexDownloadCover(const std::string& url, const std::string& path, std::string& err) {
    if (url.empty() || path.empty()) {
        err = "Нет адреса обложки";
        return false;
    }
    std::wstring wpCheck = widen(path);
    for (wchar_t& c : wpCheck) {
        if (c == L'/') c = L'\\';
    }
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (GetFileAttributesExW(wpCheck.c_str(), GetFileExInfoStandard, &fad) &&
        (static_cast<uint64_t>(fad.nFileSizeHigh) << 32 | fad.nFileSizeLow) > 250) {
        return true;
    }
    std::string data;
    long status = 0;
    if (!httpGet(url, "", data, status, err) || data.size() < 250) {
        if (err.empty()) err = "Обложка не загрузилась (HTTP " + std::to_string(status) + ")";
        return false;
    }
    std::wstring wp = wpCheck;
    for (wchar_t& c : wp) {
        if (c == L'/') c = L'\\';
    }
    const size_t slash = wp.find_last_of(L'\\');
    if (slash != std::wstring::npos) ensureDirW(wp.substr(0, slash));
    if (!writeBinaryFileW(wp, data)) {
        err = "Не удалось сохранить обложку";
        return false;
    }
    return true;
}

namespace {
std::vector<std::string> wjParseTrackIds(const std::string& body);
}

bool yandexFetchAccountLibrary(const std::string& token, YandexAccountLibrary& out,
                               std::string& err) {
    out = YandexAccountLibrary{};
    std::string uid, name;
    if (!yandexValidateToken(token, uid, name, err)) return false;
    out.uid = uid;
    out.name = name;
    std::vector<std::string> ids;
    if (!yandexFetchLikedTrackIds(token, ids, err)) return false;
    std::unordered_map<std::string, YandexWaveTrack> found;
    for (size_t start = 0; start < ids.size(); start += 70) {
        std::string query;
        for (size_t i = start; i < ids.size() && i < start + 70; ++i) {
            if (!query.empty()) query += ",";
            query += ids[i];
        }
        std::string body;
        if (!wjGet("/tracks?track-ids=" + query, token, body, err)) return false;
        for (const std::string& item : jsonObjectArray(body, "result")) {
            YandexWaveTrack w = wjTrackFromObject(item);
            if (!w.id.empty()) {
                w.liked = true;
                found[w.id] = std::move(w);
            }
        }
    }
    for (const std::string& id : ids) {
        auto it = found.find(id);
        if (it != found.end()) out.likedTracks.push_back(std::move(it->second));
    }
    {
        std::string dislikeBody, dislikeErr;
        if (wjGet("/users/" + uid + "/dislikes/tracks", token, dislikeBody, dislikeErr)) {
            out.dislikedIds = wjParseTrackIds(dislikeBody);
        }
    }
    std::string body;
    if (!wjGet("/users/" + uid + "/playlists/list", token, body, err)) return false;
    for (const std::string& pl : jsonObjectArray(body, "result")) {
        YandexAccountPlaylist p;
        p.kind = static_cast<int>(jsonNumber(pl, "kind", 0.0));
        p.title = jsonText(pl, "title");
        p.trackCount = static_cast<int>(jsonNumber(pl, "trackCount", 0.0));
        p.revision = static_cast<long long>(jsonNumber(pl, "revision", 0.0));
        size_t cb = 0, ce = 0;
        if (jsonValueRange(pl, "cover", cb, ce) && pl[cb] == '{') {
            const std::string cover = pl.substr(cb, ce - cb);
            p.coverUrl = waveCoverUrl(jsonText(cover, "uri"));
            if (p.coverUrl.empty()) {
                const auto items = jsonStringArray(cover, "itemsUri");
                if (!items.empty()) p.coverUrl = waveCoverUrl(items.front());
            }
        }
        if (p.coverUrl.empty()) {
            const std::string og = jsonText(pl, "ogImage");
            if (!og.empty()) p.coverUrl = waveCoverUrl(og);
        }
        if (p.kind <= 0 || p.title.empty()) continue;
        out.playlists.push_back(std::move(p));
    }
    return true;
}

bool yandexFetchPlaylistTracks(const std::string& token, const std::string& uid, int kind,
                               std::vector<YandexWaveTrack>& out, long long* revisionOut,
                               std::string& err) {
    out.clear();
    std::string body;
    if (!wjGet("/users/" + uid + "/playlists/" + std::to_string(kind), token, body, err)) {
        return false;
    }
    size_t rb = 0, re = 0;
    if (!jsonValueRange(body, "result", rb, re) || body[rb] != '{') {
        err = "Плейлист не найден";
        return false;
    }
    const std::string result = body.substr(rb, re - rb);
    if (revisionOut) {
        *revisionOut = static_cast<long long>(jsonNumber(result, "revision", 0.0));
    }
    for (const std::string& item : jsonObjectArray(result, "tracks")) {
        size_t tb = 0, te = 0;
        if (!jsonValueRange(item, "track", tb, te) || item[tb] != '{') continue;
        YandexWaveTrack w = wjTrackFromObject(item.substr(tb, te - tb));
        if (!w.id.empty()) out.push_back(std::move(w));
    }
    return true;
}

std::string authLoadToken(const std::string& fallbackDir) {
    std::vector<std::wstring> paths;
    const std::wstring dir = sessionStorageDir();
    if (!dir.empty()) paths.push_back(dir + L"\\session.dat");
    const std::wstring fb = fallbackSessionPath(fallbackDir);
    if (!fb.empty()) paths.push_back(fb);
    for (const std::wstring& path : paths) {
        std::string blob, token;
        if (readBinaryFileW(path, blob) && decryptTokenBlob(blob, token) && !token.empty()) {
            return token;
        }
    }
    // Move an existing DPAPI session from the previous product name once, so users
    // keep their login after the rename.
    std::vector<std::wstring> legacyPaths;
    const std::wstring legacy = legacyAppSessionPath();
    if (!legacy.empty()) legacyPaths.push_back(legacy);
    const std::wstring legacyFb = legacyFallbackSessionPath(fallbackDir);
    if (!legacyFb.empty()) legacyPaths.push_back(legacyFb);
    for (const std::wstring& path : legacyPaths) {
        std::string blob, token;
        if (!readBinaryFileW(path, blob) || !decryptTokenBlob(blob, token) || token.empty()) {
            continue;
        }
        bool migrated = false;
        if (!dir.empty() && ensureDirW(dir) && writeBinaryFileW(dir + L"\\session.dat", blob)) {
            migrated = true;
        } else if (!fb.empty()) {
            const size_t slash = fb.find_last_of(L'\\');
            if (slash != std::wstring::npos && ensureDirW(fb.substr(0, slash)) &&
                writeBinaryFileW(fb, blob)) {
                migrated = true;
            }
        }
        if (migrated) DeleteFileW(path.c_str());
        return token;
    }
    return {};
}

bool authSaveToken(const std::string& token, const std::string& fallbackDir, std::string& err) {
    const std::string clean = trimToken(token);
    if (clean.empty()) {
        err = "Токен пуст";
        return false;
    }
    std::string blob;
    if (!encryptTokenBlob(clean, blob, err)) return false;
    const std::wstring primaryDir = sessionStorageDir();
    if (!primaryDir.empty() && ensureDirW(primaryDir) &&
        writeBinaryFileW(primaryDir + L"\\session.dat", blob)) {
        return true;
    }
    const std::wstring fb = fallbackSessionPath(fallbackDir);
    if (!fb.empty()) {
        const size_t slash = fb.find_last_of(L'\\');
        if (slash != std::wstring::npos && ensureDirW(fb.substr(0, slash)) &&
            writeBinaryFileW(fb, blob)) {
            return true;
        }
    }
    err = "Не удалось сохранить вход на диск";
    return false;
}

bool authClearToken(const std::string& fallbackDir, std::string& err) {
    bool ok = true;
    const std::wstring dir = sessionStorageDir();
    if (!dir.empty()) {
        const std::wstring path = dir + L"\\session.dat";
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES &&
            !DeleteFileW(path.c_str())) {
            ok = false;
        }
    }
    const std::wstring fb = fallbackSessionPath(fallbackDir);
    if (!fb.empty() && GetFileAttributesW(fb.c_str()) != INVALID_FILE_ATTRIBUTES &&
        !DeleteFileW(fb.c_str())) {
        ok = false;
    }
    const std::vector<std::wstring> legacy = {legacyAppSessionPath(),
                                              legacyFallbackSessionPath(fallbackDir)};
    for (const std::wstring& path : legacy) {
        if (!path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES &&
            !DeleteFileW(path.c_str())) {
            ok = false;
        }
    }
    if (!ok) err = "Не удалось удалить сохранённый вход";
    return ok;
}

namespace {

std::string wjUrlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : s) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::vector<std::string> wjParseTrackIds(const std::string& body) {
    std::vector<std::string> ids;
    size_t rb = 0, re = 0;
    if (!jsonValueRange(body, "library", rb, re) || body[rb] != '{') return ids;
    const std::string lib = body.substr(rb, re - rb);
    size_t tb = 0, te = 0;
    if (!jsonValueRange(lib, "tracks", tb, te) || lib[tb] != '[') return ids;
    for (const std::string& item : jsonObjectArray(lib, "tracks")) {
        const std::string id = jsonText(item, "id");
        if (!id.empty()) ids.push_back(id);
    }
    return ids;
}

}  // namespace

bool yandexSetTrackDislike(const std::string& token, const std::string& trackId, bool disliked,
                           std::string& err) {
    if (token.empty()) {
        err = "Аккаунт не подключён";
        return false;
    }
    std::string uid;
    if (!yandexAccountUid(token, uid, err)) return false;
    const std::string base = "https://api.music.yandex.net/users/" + uid + "/dislikes/tracks/";
    const std::string url = disliked ? base + "add?track-id=" + trackId : base + trackId + "/remove";
    std::string body;
    long status = 0;
    if (!httpGet(url, token, body, status, err, L"POST", std::string(), nullptr)) {
        if (err.empty()) err = "Яндекс Музыка не приняла оценку (HTTP " + std::to_string(status) + ")";
        return false;
    }
    return true;
}

bool yandexCreatePlaylist(const std::string& token, const std::string& uid,
                          const std::string& title, int& kindOut, long long& revisionOut,
                          std::string& err) {
    kindOut = 0;
    revisionOut = 0;
    if (token.empty() || uid.empty()) {
        err = "Нужен вход в аккаунт";
        return false;
    }
    const std::string url = "https://api.music.yandex.net/users/" + uid +
                            "/playlists/create?visibility=public&title=" + wjUrlEncode(title) +
                            "&description=";
    std::string response;
    long status = 0;
    if (!httpGet(url, token, response, status, err, L"POST")) {
        if (err.empty()) err = "Не удалось создать плейлист (HTTP " + std::to_string(status) + ")";
        return false;
    }
    size_t rb = 0, re = 0;
    if (!jsonValueRange(response, "result", rb, re) || response[rb] != '{') {
        err = "Яндекс не вернул созданный плейлист";
        return false;
    }
    const std::string result = response.substr(rb, re - rb);
    kindOut = static_cast<int>(jsonNumber(result, "kind", 0.0));
    revisionOut = static_cast<long long>(jsonNumber(result, "revision", 0.0));
    if (kindOut <= 0) {
        err = "Яндекс не вернул номер нового плейлиста";
        return false;
    }
    return true;
}

bool yandexAddTrackToPlaylist(const std::string& token, const std::string& uid, int kind,
                              long long revision, const std::string& trackId,
                              long long& newRevision, std::string& err) {
    newRevision = revision;
    if (token.empty() || uid.empty() || kind <= 0 || trackId.empty()) {
        err = "Недостаточно данных для изменения плейлиста";
        return false;
    }
    const std::string diff =
        "[{\"op\":\"insert\",\"at\":0,\"tracks\":[{\"id\":" + wjQuote(trackId) + "}]}]";
    const std::string form =
        "revision=" + std::to_string(revision) + "&diff=" + wjUrlEncode(diff);
    std::string response;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/playlists/" +
                     std::to_string(kind) + "/change-relative",
                 token, response, status, err, L"POST", form,
                 L"application/x-www-form-urlencoded")) {
        if (err.empty()) {
            err = "Не удалось добавить трек в плейлист (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    const long long rev = static_cast<long long>(jsonNumber(response, "revision", 0.0));
    if (rev > 0) newRevision = rev;
    return true;
}

bool yandexRemoveTrackFromPlaylist(const std::string& token, const std::string& uid, int kind,
                                   const std::string& trackId, long long& newRevision,
                                   std::string& err) {
    newRevision = 0;
    if (token.empty() || uid.empty() || kind <= 0 || trackId.empty()) {
        err = "Недостаточно данных для изменения плейлиста";
        return false;
    }
    std::string body;
    if (!wjGet("/users/" + uid + "/playlists/" + std::to_string(kind), token, body, err)) {
        return false;
    }
    size_t rb = 0, re = 0;
    if (!jsonValueRange(body, "result", rb, re) || body[rb] != '{') {
        err = "Плейлист не найден";
        return false;
    }
    const std::string result = body.substr(rb, re - rb);
    const long long revision = static_cast<long long>(jsonNumber(result, "revision", 0.0));
    int position = -1;
    int index = 0;
    for (const std::string& row : jsonObjectArray(result, "tracks")) {
        size_t tb = 0, te = 0;
        std::string id;
        if (jsonValueRange(row, "track", tb, te) && row[tb] == '{') {
            id = jsonText(row.substr(tb, te - tb), "id");
        }
        if (id == trackId) {
            position = index;
            break;
        }
        ++index;
    }
    if (position < 0) {
        err = "Этого трека нет в плейлисте";
        return false;
    }
    const std::string diff = "[{\"op\":\"delete\",\"from\":" + std::to_string(position) +
                             ",\"to\":" + std::to_string(position + 1) + "}]";
    const std::string form =
        "revision=" + std::to_string(revision) + "&diff=" + wjUrlEncode(diff);
    std::string response;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/playlists/" +
                     std::to_string(kind) + "/change-relative",
                 token, response, status, err, L"POST", form,
                 L"application/x-www-form-urlencoded")) {
        if (err.empty()) {
            err = "Не удалось удалить трек из плейлиста (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    const long long rev = static_cast<long long>(jsonNumber(response, "revision", 0.0));
    newRevision = rev > 0 ? rev : revision;
    return true;
}

bool yandexMoveTrackInPlaylist(const std::string& token, const std::string& uid, int kind,
                               long long revision, int fromIndex, int toIndex,
                               const std::string& trackId, long long& newRevision,
                               std::string& err) {
    newRevision = revision;
    if (token.empty() || uid.empty() || kind <= 0 || trackId.empty() || fromIndex < 0 ||
        toIndex < 0 || fromIndex == toIndex) {
        err = "Недостаточно данных для изменения порядка треков";
        return false;
    }
    const std::string diff =
        "[{\"op\":\"delete\",\"from\":" + std::to_string(fromIndex) +
        ",\"to\":" + std::to_string(fromIndex + 1) +
        "},{\"op\":\"insert\",\"at\":" + std::to_string(toIndex) +
        ",\"tracks\":[{\"id\":" + wjQuote(trackId) + "}]}]";
    const std::string form =
        "revision=" + std::to_string(revision) + "&diff=" + wjUrlEncode(diff);
    std::string response;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/playlists/" +
                     std::to_string(kind) + "/change-relative",
                 token, response, status, err, L"POST", form,
                 L"application/x-www-form-urlencoded")) {
        if (err.empty()) {
            err = "Не удалось изменить порядок треков (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    long long rev = static_cast<long long>(jsonNumber(response, "revision", 0.0));
    if (rev <= 0) {
        // change-relative does not always return the new revision; read it back for the
        // next edit so consecutive reorders do not fail with 412.
        std::string body;
        std::string readErr;
        if (wjGet("/users/" + uid + "/playlists/" + std::to_string(kind), token, body, readErr)) {
            size_t rb = 0, re = 0;
            if (jsonValueRange(body, "result", rb, re) && body[rb] == '{') {
                rev = static_cast<long long>(
                    jsonNumber(body.substr(rb, re - rb), "revision", 0.0));
            }
        }
    }
    if (rev > 0) newRevision = rev;
    return true;
}

bool yandexRenamePlaylist(const std::string& token, const std::string& uid, int kind,
                          const std::string& title, std::string& err) {
    if (token.empty() || uid.empty() || kind <= 0 || title.empty()) {
        err = "Недостаточно данных для переименования";
        return false;
    }
    const std::string form = "value=" + wjUrlEncode(title);
    std::string response;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/playlists/" +
                     std::to_string(kind) + "/name",
                 token, response, status, err, L"POST", form,
                 L"application/x-www-form-urlencoded")) {
        if (err.empty()) {
            err = "Не удалось переименовать плейлист (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    return true;
}

bool yandexDeletePlaylist(const std::string& token, const std::string& uid, int kind,
                          std::string& err) {
    if (token.empty() || uid.empty() || kind <= 0) {
        err = "Недостаточно данных для удаления плейлиста";
        return false;
    }
    std::string response;
    long status = 0;
    if (!httpGet("https://api.music.yandex.net/users/" + uid + "/playlists/" +
                     std::to_string(kind) + "/delete",
                 token, response, status, err, L"POST")) {
        if (err.empty()) {
            err = "Не удалось удалить плейлист (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    return true;
}

namespace {

bool curlGetSearch(const std::string& token, const std::string& query, std::string& body,
                   std::string& err) {
    body.clear();
    if (token.empty()) {
        err = "Нужен вход в аккаунт Яндекс Музыки";
        return false;
    }
    for (const unsigned char c : token) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (!plain) {
            err = "Токен содержит недопустимые символы";
            return false;
        }
    }
    wchar_t sys[MAX_PATH]{};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n == 0 || n + 12 >= MAX_PATH) {
        err = "Не найден системный каталог Windows";
        return false;
    }
    std::wstring exe(sys, n);
    exe += L"\\curl.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        err = "Поиск недоступен: в Windows нет curl.exe";
        return false;
    }
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE inR = nullptr, inW = nullptr, outR = nullptr, outW = nullptr;
    auto cleanup = [&] {
        for (HANDLE* h : {&inR, &inW, &outR, &outW}) {
            if (*h) {
                CloseHandle(*h);
                *h = nullptr;
            }
        }
    };
    if (!CreatePipe(&inR, &inW, &sa, 0) || !CreatePipe(&outR, &outW, &sa, 0)) {
        cleanup();
        err = "Не удалось подготовить запрос поиска";
        return false;
    }
    SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inR;
    si.hStdOutput = outW;
    si.hStdError = outW;
    PROCESS_INFORMATION pi{};
    // WinHTTP/Schannel gets a 403 block page from Yandex's /search WAF; the built-in curl
    // negotiates TLS differently and returns JSON. --ssl-no-revoke avoids CRL hangs.
    std::wstring cmd = L"\"" + exe +
                       L"\" --ssl-no-revoke --silent --show-error --fail --connect-timeout 6 "
                       L"--max-time 15 --config -";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    if (!CreateProcessW(exe.c_str(), cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        cleanup();
        err = "Не удалось запустить поиск";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(inR);
    inR = nullptr;
    CloseHandle(outW);
    outW = nullptr;

    std::string cfg;
    cfg += "url = \"https://api.music.yandex.net/search?text=" + wjUrlEncode(query) +
           "&type=track&page=0&nocorrect=false\"\n";
    cfg += "user-agent = \"Yandex-Music-API\"\n";
    cfg += "header = \"Accept: application/json\"\n";
    cfg += "header = \"Accept-Language: ru\"\n";
    cfg += "header = \"X-Yandex-Music-Client: YandexMusicAndroid/24023621\"\n";
    cfg += "header = \"Authorization: OAuth " + token + "\"\n";
    size_t written = 0;
    while (written < cfg.size()) {
        DWORD w = 0;
        if (!WriteFile(inW, cfg.data() + written, static_cast<DWORD>(cfg.size() - written), &w,
                       nullptr) ||
            w == 0) {
            break;
        }
        written += w;
    }
    CloseHandle(inW);
    inW = nullptr;
    char buf[8192];
    DWORD got = 0;
    while (ReadFile(outR, buf, sizeof(buf), &got, nullptr) && got > 0) body.append(buf, got);
    CloseHandle(outR);
    outR = nullptr;
    const DWORD wait = WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0;
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 3000);
        err = "Поиск Яндекс Музыки не ответил";
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
        if (code != 0) {
            err = "Поиск Яндекс Музыки недоступен (curl " + std::to_string(code) + ")";
        }
    }
    CloseHandle(pi.hProcess);
    cleanup();
    if (!err.empty()) {
        body.clear();
        return false;
    }
    return true;
}

}  // namespace

bool yandexSearchTracks(const std::string& token, const std::string& query,
                        std::vector<YandexWaveTrack>& out, std::string& err) {
    out.clear();
    if (query.empty()) return true;
    std::string body;
    if (!curlGetSearch(token, query, body, err)) return false;
    size_t rb = 0, re = 0;
    if (!jsonValueRange(body, "result", rb, re) || body[rb] != '{') {
        err = "Яндекс Музыка вернула неожиданный ответ поиска";
        return false;
    }
    const std::string result = body.substr(rb, re - rb);
    size_t tb = 0, te = 0;
    if (!jsonValueRange(result, "tracks", tb, te) || result[tb] != '{') {
        err = "В ответе поиска нет треков";
        return false;
    }
    const std::string tracks = result.substr(tb, te - tb);
    for (const std::string& item : jsonObjectArray(tracks, "results")) {
        YandexWaveTrack w = wjTrackFromObject(item);
        if (!w.id.empty()) out.push_back(std::move(w));
    }
    return true;
}

bool yandexDeviceCode(const std::string& clientId, std::string& deviceCode,
                      std::string& userCode, std::string& verificationUrl,
                      int& interval, int& expiresIn, std::string& err) {
    deviceCode.clear();
    userCode.clear();
    verificationUrl.clear();
    interval = 5;
    expiresIn = 600;
    err.clear();
    if (clientId.empty()) {
        err = "Не настроен вход по коду";
        return false;
    }
    const std::string form = "client_id=" + wjUrlEncode(clientId) + "&device_name=Ymaui";
    std::string response;
    long status = 0;
    if (!httpGet("https://oauth.yandex.ru/device/code", "", response, status, err, L"POST",
                 form, L"application/x-www-form-urlencoded")) {
        if (err.empty()) {
            err = "Не удалось запросить код входа (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    deviceCode = jsonText(response, "device_code");
    userCode = jsonText(response, "user_code");
    verificationUrl = jsonText(response, "verification_url");
    if (verificationUrl.empty()) verificationUrl = jsonText(response, "verification_uri");
    if (verificationUrl.empty()) verificationUrl = "https://ya.ru/activate";
    interval = std::clamp(static_cast<int>(jsonNumber(response, "interval", 5.0)), 2, 60);
    expiresIn = std::clamp(static_cast<int>(jsonNumber(response, "expires_in", 600.0)), 60, 3600);
    if (deviceCode.empty() || userCode.empty()) {
        err = "Яндекс не вернул код входа";
        return false;
    }
    return true;
}

bool yandexDeviceToken(const std::string& clientId, const std::string& clientSecret,
                       const std::string& deviceCode, std::string& token, bool& pending,
                       int& interval, std::string& err) {
    token.clear();
    pending = false;
    err.clear();
    if (clientId.empty() || clientSecret.empty() || deviceCode.empty()) {
        err = "Недостаточно данных для входа по коду";
        return false;
    }
    const std::string form = "grant_type=device_code&code=" + wjUrlEncode(deviceCode) +
                             "&client_id=" + wjUrlEncode(clientId) +
                             "&client_secret=" + wjUrlEncode(clientSecret);
    std::string response;
    long status = 0;
    const bool ok = httpGet("https://oauth.yandex.ru/token", "", response, status, err,
                            L"POST", form, L"application/x-www-form-urlencoded");
    if (ok) {
        token = jsonText(response, "access_token");
        if (!token.empty()) return true;
        err = "Яндекс не вернул токен";
        return false;
    }
    const std::string code = jsonText(response, "error");
    if (code == "authorization_pending") {
        pending = true;
        err.clear();
        return true;
    }
    if (code == "slow_down") {
        pending = true;
        interval = std::min(interval + 2, 60);
        err.clear();
        return true;
    }
    if (!code.empty()) {
        const std::string desc = jsonText(response, "error_description");
        err = desc.empty() ? "Не удалось войти по коду: " + code : desc;
    } else if (err.empty()) {
        err = "Не удалось войти по коду (HTTP " + std::to_string(status) + ")";
    }
    return false;
}

namespace {

std::string lowerAscii(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

bool endsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string sha256Hex(const std::string& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string out;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return out;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                           static_cast<ULONG>(data.size()), 0) == 0) {
            UCHAR digest[32]{};
            if (BCryptFinishHash(hash, digest, static_cast<ULONG>(std::size(digest)), 0) == 0) {
                static const char* hex = "0123456789abcdef";
                out.resize(64);
                for (int i = 0; i < 32; ++i) {
                    out[i * 2] = hex[digest[i] >> 4];
                    out[i * 2 + 1] = hex[digest[i] & 15];
                }
            }
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

}  // namespace

bool ymauiFetchLatestRelease(const std::string& apiUrl, std::string& tag, std::string& zipUrl,
                             std::string& shaUrl, std::string& err) {
    tag.clear();
    zipUrl.clear();
    shaUrl.clear();
    err.clear();
    std::string body;
    long status = 0;
    if (!httpGet(apiUrl, {}, body, status, err)) {
        if (err.empty()) {
            err = "Не удалось проверить обновления (HTTP " + std::to_string(status) + ")";
        }
        return false;
    }
    tag = jsonText(body, "tag_name");
    if (tag.empty()) {
        err = "В ответе нет тега релиза";
        return false;
    }
    std::string zipName;
    const std::vector<std::string> assets = jsonObjectArray(body, "assets");
    for (const std::string& asset : assets) {
        const std::string name = lowerAscii(jsonText(asset, "name"));
        const std::string url = jsonText(asset, "browser_download_url");
        if (url.empty()) continue;
        if (name.rfind("ymaui-", 0) == 0 && endsWith(name, "-win64.zip")) {
            zipName = name;
            zipUrl = url;
            break;
        }
    }
    if (zipName.empty()) {
        err = "В релизе нет архива Ymaui для Windows";
        return false;
    }
    for (const std::string& asset : assets) {
        const std::string name = lowerAscii(jsonText(asset, "name"));
        const std::string url = jsonText(asset, "browser_download_url");
        if (url.empty()) continue;
        if (name == zipName + ".sha256" ||
            name == zipName.substr(0, zipName.size() - 4) + ".sha256") {
            shaUrl = url;
            break;
        }
    }
    if (shaUrl.empty()) {
        err = "В релизе нет файла SHA-256";
        return false;
    }
    return true;
}

bool ymauiDownloadUpdate(const std::string& zipUrl, const std::string& shaUrl,
                         const std::string& zipPath, std::string& err) {
    err.clear();
    std::string sums;
    long status = 0;
    if (!httpGet(shaUrl, {}, sums, status, err)) {
        if (err.empty()) err = "Не удалось скачать SHA-256 (HTTP " + std::to_string(status) + ")";
        return false;
    }
    std::string expected;
    for (const char c : sums) {
        char hex = 0;
        if (c >= '0' && c <= '9') hex = c;
        else if (c >= 'a' && c <= 'f') hex = c;
        else if (c >= 'A' && c <= 'F') hex = static_cast<char>(c - 'A' + 'a');
        if (!hex) break;
        expected.push_back(hex);
        if (expected.size() == 64) break;
    }
    if (expected.size() != 64) {
        err = "Некорректный файл SHA-256";
        return false;
    }
    std::string archive;
    if (!httpGet(zipUrl, {}, archive, status, err)) {
        if (err.empty()) err = "Не удалось скачать обновление (HTTP " + std::to_string(status) + ")";
        return false;
    }
    if (archive.size() < 4 || archive[0] != 'P' || archive[1] != 'K') {
        err = "Скачанный файл обновления повреждён";
        return false;
    }
    if (sha256Hex(archive) != expected) {
        err = "Контрольная сумма обновления не совпадает";
        return false;
    }
    const std::wstring wideZip = widen(zipPath);
    HANDLE file = CreateFileW(wideZip.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[update] cannot create '%s' (error %lu)\n", zipPath.c_str(),
                     GetLastError());
#endif
        err = "Не удалось сохранить обновление";
        return false;
    }
    DWORD written = 0;
    const bool saved = WriteFile(file, archive.data(), static_cast<DWORD>(archive.size()), &written,
                                 nullptr) && written == static_cast<DWORD>(archive.size());
    CloseHandle(file);
    if (!saved) {
        DeleteFileW(wideZip.c_str());
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[update] cannot write '%s'\n", zipPath.c_str());
#endif
        err = "Не удалось сохранить обновление";
        return false;
    }
    return true;
}
