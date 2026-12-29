#include "smtc.h"

#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// MinGW ships only the interop header here, not windows.media.h. These two entry points come
// from api-ms-win-core-winrt-string-l1-1-0; Ro* comes from api-ms-win-core-winrt-l1-1-0.
extern "C" __declspec(dllimport) HRESULT WINAPI WindowsCreateString(PCNZWCH sourceString,
                                                                   UINT32 length, HSTRING* string);
extern "C" __declspec(dllimport) HRESULT WINAPI WindowsDeleteString(HSTRING string);

namespace {

// Minimal Windows.Media.SystemMediaTransportControls ABI. Method order and IIDs match the
// Windows SDK metadata (Windows.Media / Windows.Foundation); only the WinRT types actually
// called by this module are declared.
enum class PlaybackStatus : int32_t {
    Closed = 0,
    Changing = 1,
    Stopped = 2,
    Playing = 3,
    Paused = 4,
};
enum class PlaybackType : int32_t { Unknown = 0, Music = 1, Video = 2, Image = 3 };
enum class NativeButton : int32_t { Play = 0, Pause = 1, Stop = 2, Next = 6, Previous = 7 };

constexpr GUID kIidUnknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIidAgileObject = {0x94ea2b94, 0xe9cc, 0x49e0,
                                  {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
constexpr GUID kIidInterop = {0xddb0472d, 0xc911, 0x4a1f,
                              {0x86, 0xd9, 0xdc, 0x3d, 0x71, 0xa9, 0x5f, 0x5a}};
constexpr GUID kIidSmtc = {0x99fa3ff4, 0x1742, 0x42a6,
                           {0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec}};
constexpr GUID kIidSmtc2 = {0xea98d2f6, 0x7f3c, 0x4af2,
                            {0xa5, 0x86, 0x72, 0x88, 0x98, 0x08, 0xef, 0xb1}};
constexpr GUID kIidMusic2 = {0x00368462, 0x97d3, 0x44b9,
                             {0xb0, 0x0f, 0x00, 0x8a, 0xfc, 0xef, 0xaf, 0x18}};
constexpr GUID kIidButtonArgs = {0xb7f47116, 0xa56f, 0x4dc8,
                                 {0x9e, 0x11, 0x92, 0x03, 0x1f, 0x4a, 0x87, 0xc2}};
constexpr GUID kIidTimeline = {0x5125316a, 0xc3a2, 0x475b,
                               {0x85, 0x07, 0x93, 0x53, 0x4d, 0xc8, 0x8f, 0x15}};
// WinRT parameterized-interface IID for
// TypedEventHandler<SystemMediaTransportControls, SystemMediaTransportControlsButtonPressedEventArgs>
// (SHA-1 of the WinRT type signature; verified by subscribing on Windows 10/11).
constexpr GUID kIidButtonHandler = {0x0557e996, 0x7b23, 0x5bae,
                                    {0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4}};

struct AbiMusicProps2;
struct AbiMusicProps;
struct AbiSmtc2;
struct AbiTimelineProps;

// IUnknown + Invoke, exactly the ABI of a WinRT two-argument delegate (not IInspectable).
struct AbiButtonHandler : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable* sender, IInspectable* args) = 0;
};

struct AbiButtonPressedArgs : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Button(NativeButton* value) = 0;
};

struct AbiMusicProps : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Title(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Title(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumArtist(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AlbumArtist(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Artist(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Artist(HSTRING value) = 0;
};

struct AbiMusicProps2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AlbumTitle(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AlbumTitle(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TrackNumber(uint32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TrackNumber(uint32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Genres(IUnknown** value) = 0;
};

struct AbiDisplayUpdater : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Type(PlaybackType* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Type(PlaybackType value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AppMediaId(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AppMediaId(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Thumbnail(IUnknown** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Thumbnail(IUnknown* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MusicProperties(AbiMusicProps** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VideoProperties(IUnknown** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ImageProperties(IUnknown** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE CopyFromFileAsync(PlaybackType type, IUnknown* source,
                                                        IUnknown** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearAll() = 0;
    virtual HRESULT STDMETHODCALLTYPE Update() = 0;
};

struct AbiTimelineProps : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_StartTime(int64_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_StartTime(int64_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_EndTime(int64_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_EndTime(int64_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinSeekTime(int64_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinSeekTime(int64_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxSeekTime(int64_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxSeekTime(int64_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Position(int64_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Position(int64_t value) = 0;
};

struct AbiSmtc2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AutoRepeatMode(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AutoRepeatMode(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ShuffleEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ShuffleEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackRate(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_PlaybackRate(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE UpdateTimelineProperties(AbiTimelineProps* value) = 0;
};

struct AbiSmtc : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackStatus(PlaybackStatus* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_PlaybackStatus(PlaybackStatus value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DisplayUpdater(AbiDisplayUpdater** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SoundLevel(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPlayEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPlayEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsStopEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsStopEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPauseEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPauseEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRecordEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRecordEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsFastForwardEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsFastForwardEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRewindEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsRewindEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPreviousEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsPreviousEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsNextEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsNextEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelUpEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsChannelUpEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelDownEnabled(uint8_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsChannelDownEnabled(uint8_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ButtonPressed(AbiButtonHandler* handler, int64_t* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ButtonPressed(int64_t token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PropertyChanged(IUnknown* handler, int64_t* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PropertyChanged(int64_t token) = 0;
};

// Event handler for ButtonPressed. It is agile (it only forwards to PostMessageW), so the
// system may invoke it from any thread without COM marshaling.
class ButtonHandler final : public AbiButtonHandler {
public:
    explicit ButtonHandler(HWND hwnd) : hwnd_(hwnd) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == kIidUnknown || riid == kIidButtonHandler || riid == kIidAgileObject) {
            *ppv = static_cast<AbiButtonHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(InterlockedIncrement(&refs_));
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const LONG refs = InterlockedDecrement(&refs_);
        if (refs == 0) delete this;
        return static_cast<ULONG>(refs);
    }

    HRESULT STDMETHODCALLTYPE Invoke(IInspectable* /*sender*/, IInspectable* args) override {
        if (!args) return S_OK;
        AbiButtonPressedArgs* typed = nullptr;
        if (FAILED(args->QueryInterface(kIidButtonArgs, reinterpret_cast<void**>(&typed))) || !typed) {
            return S_OK;
        }
        NativeButton native{};
        const HRESULT hr = typed->get_Button(&native);
        typed->Release();
        if (FAILED(hr)) return S_OK;
        WPARAM command = 0;
        switch (native) {
            case NativeButton::Play: command = SMTC_BUTTON_PLAY; break;
            case NativeButton::Pause: command = SMTC_BUTTON_PAUSE; break;
            case NativeButton::Stop: command = SMTC_BUTTON_STOP; break;
            case NativeButton::Next: command = SMTC_BUTTON_NEXT; break;
            case NativeButton::Previous: command = SMTC_BUTTON_PREVIOUS; break;
        }
        if (command && hwnd_) PostMessageW(hwnd_, WM_YMAUI_SMTC_BUTTON, command, 0);
        return S_OK;
    }

private:
    ~ButtonHandler() = default;

    LONG refs_ = 1;
    HWND hwnd_ = nullptr;
};

constexpr wchar_t kSmtcClassName[] = L"Windows.Media.SystemMediaTransportControls";
constexpr wchar_t kTimelineClassName[] = L"Windows.Media.SystemMediaTransportControlsTimelineProperties";
constexpr double kTicksPerSecond = 10000000.0;

struct State {
    AbiSmtc* smtc = nullptr;
    AbiSmtc2* smtc2 = nullptr;
    AbiDisplayUpdater* updater = nullptr;
    AbiMusicProps* music = nullptr;
    AbiMusicProps2* music2 = nullptr;
    AbiTimelineProps* timeline = nullptr;
    ButtonHandler* handler = nullptr;
    int64_t buttonToken = 0;
    bool subscribed = false;
    bool comInitialized = false;
    bool enabled = false;  // requested state; survives shutdown/re-init

    bool haveMetadata = false;
    std::string title, artist, album;
    bool havePlayback = false;
    bool playing = false;
    bool haveNav = false;
    bool canPrev = false, canNext = false;

    bool haveTimeline = false;
    double lastDuration = -1.0, lastPosition = -1.0;
    uint64_t lastTimelineTick = 0;
};

State g;

template <size_t N>
HSTRING makeLiteralHString(const wchar_t (&text)[N]) {
    HSTRING value = nullptr;
    return SUCCEEDED(WindowsCreateString(text, static_cast<UINT32>(N - 1), &value)) ? value : nullptr;
}

bool makeHString(const std::string& utf8, HSTRING& out) {
    out = nullptr;
    // A null HSTRING is the canonical empty WinRT string.
    if (utf8.empty()) return true;
    std::wstring wide;
    const int count =
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (count <= 0) return false;
    wide.resize(static_cast<size_t>(count));
    if (MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(),
                            count) <= 0) {
        return false;
    }
    return SUCCEEDED(WindowsCreateString(wide.data(), static_cast<UINT32>(wide.size()), &out));
}

bool applyMetadata(const std::string& title, const std::string& artist, const std::string& album) {
    HSTRING titleValue = nullptr, artistValue = nullptr, albumValue = nullptr;
    bool ok = makeHString(title, titleValue) && makeHString(artist, artistValue) &&
              makeHString(album, albumValue);
    if (ok) ok = SUCCEEDED(g.updater->put_Type(PlaybackType::Music));
    if (ok) ok = SUCCEEDED(g.music->put_Title(titleValue));
    if (ok) ok = SUCCEEDED(g.music->put_Artist(artistValue));
    if (ok && g.music2) ok = SUCCEEDED(g.music2->put_AlbumTitle(albumValue));
    if (ok) ok = SUCCEEDED(g.updater->Update());
    if (titleValue) WindowsDeleteString(titleValue);
    if (artistValue) WindowsDeleteString(artistValue);
    if (albumValue) WindowsDeleteString(albumValue);
    return ok;
}

bool applyPlayback(bool playing) {
    bool ok =
        SUCCEEDED(g.smtc->put_PlaybackStatus(playing ? PlaybackStatus::Playing : PlaybackStatus::Paused));
    ok = SUCCEEDED(g.smtc->put_IsPlayEnabled(playing ? 0 : 1)) && ok;
    ok = SUCCEEDED(g.smtc->put_IsPauseEnabled(playing ? 1 : 0)) && ok;
    return ok;
}

bool applyNavigation(bool canPrev, bool canNext) {
    bool ok = SUCCEEDED(g.smtc->put_IsPreviousEnabled(canPrev ? 1 : 0));
    ok = SUCCEEDED(g.smtc->put_IsNextEnabled(canNext ? 1 : 0)) && ok;
    return ok;
}

void clampTimeline(double positionSeconds, double durationSeconds, double& position, double& duration) {
    duration = std::isfinite(durationSeconds) && durationSeconds > 0.0
                   ? std::min(durationSeconds, 1.0e9)
                   : 0.0;
    position = duration > 0.0 && std::isfinite(positionSeconds)
                   ? std::clamp(positionSeconds, 0.0, duration)
                   : 0.0;
}

bool applyTimeline(double position, double duration) {
    if (!g.timeline || !g.smtc2) return false;
    const auto endTicks = static_cast<int64_t>(duration * kTicksPerSecond + 0.5);
    const auto positionTicks = static_cast<int64_t>(position * kTicksPerSecond + 0.5);
    HRESULT hr = g.timeline->put_StartTime(0);
    if (SUCCEEDED(hr)) hr = g.timeline->put_EndTime(endTicks);
    if (SUCCEEDED(hr)) hr = g.timeline->put_MinSeekTime(0);
    if (SUCCEEDED(hr)) hr = g.timeline->put_MaxSeekTime(endTicks);
    if (SUCCEEDED(hr)) hr = g.timeline->put_Position(positionTicks);
    if (SUCCEEDED(hr)) hr = g.smtc2->UpdateTimelineProperties(g.timeline);
    return SUCCEEDED(hr);
}

}  // namespace

bool smtcInit(HWND hwnd) {
    if (!hwnd) return false;
    if (g.smtc) return true;

    const HRESULT initHr = RoInitialize(RO_INIT_SINGLETHREADED);
    if (SUCCEEDED(initHr)) {
        // Balanced by RoUninitialize() in smtcShutdown(), including when S_FALSE was returned.
        g.comInitialized = true;
    } else if (initHr != RPC_E_CHANGED_MODE) {
        return false;
    }

    HSTRING className = makeLiteralHString(kSmtcClassName);
    ISystemMediaTransportControlsInterop* interop = nullptr;
    HRESULT hr = className ? RoGetActivationFactory(className, kIidInterop,
                                                    reinterpret_cast<void**>(&interop))
                           : E_OUTOFMEMORY;
    if (className) WindowsDeleteString(className);
    if (SUCCEEDED(hr) && interop) {
        hr = interop->GetForWindow(hwnd, kIidSmtc, reinterpret_cast<void**>(&g.smtc));
    }
    if (interop) interop->Release();
    if (FAILED(hr) || !g.smtc) {
        smtcShutdown();
        return false;
    }

    // Timeline is optional: it needs ISystemMediaTransportControls2 and a timeline object.
    if (SUCCEEDED(g.smtc->QueryInterface(kIidSmtc2, reinterpret_cast<void**>(&g.smtc2))) && g.smtc2) {
        HSTRING timelineClass = makeLiteralHString(kTimelineClassName);
        IInspectable* instance = nullptr;
        if (timelineClass && SUCCEEDED(RoActivateInstance(timelineClass, &instance)) && instance) {
            instance->QueryInterface(kIidTimeline, reinterpret_cast<void**>(&g.timeline));
            instance->Release();
        }
        if (timelineClass) WindowsDeleteString(timelineClass);
        if (!g.timeline) {
            g.smtc2->Release();
            g.smtc2 = nullptr;
        }
    }

    hr = g.smtc->get_DisplayUpdater(&g.updater);
    // The getter only succeeds after Type is set to Music (observed on Windows 10 19045).
    if (SUCCEEDED(hr) && g.updater) hr = g.updater->put_Type(PlaybackType::Music);
    if (SUCCEEDED(hr) && g.updater) hr = g.updater->get_MusicProperties(&g.music);
    if (FAILED(hr) || !g.updater || !g.music) {
        smtcShutdown();
        return false;
    }
    if (FAILED(g.music->QueryInterface(kIidMusic2, reinterpret_cast<void**>(&g.music2)))) {
        g.music2 = nullptr;  // older systems: album title stays unavailable, the rest works
    }

    // Only Stop is offered until smtcUpdate() supplies Play/Pause/Previous/Next state.
    g.smtc->put_IsPlayEnabled(0);
    g.smtc->put_IsPauseEnabled(0);
    g.smtc->put_IsPreviousEnabled(0);
    g.smtc->put_IsNextEnabled(0);
    g.smtc->put_IsStopEnabled(1);
    g.smtc->put_IsRecordEnabled(0);
    g.smtc->put_IsFastForwardEnabled(0);
    g.smtc->put_IsRewindEnabled(0);
    g.smtc->put_IsChannelUpEnabled(0);
    g.smtc->put_IsChannelDownEnabled(0);
    g.smtc->put_IsEnabled(g.enabled ? 1 : 0);

    g.handler = new ButtonHandler(hwnd);
    if (FAILED(g.smtc->add_ButtonPressed(g.handler, &g.buttonToken))) {
        smtcShutdown();
        return false;
    }
    g.subscribed = true;
    return true;
}

void smtcShutdown() {
    if (g.smtc) {
        if (g.subscribed) {
            g.smtc->remove_ButtonPressed(g.buttonToken);
            g.subscribed = false;
            g.buttonToken = 0;
        }
        if (g.handler) {
            g.handler->Release();
            g.handler = nullptr;
        }
        if (g.music2) {
            g.music2->Release();
            g.music2 = nullptr;
        }
        if (g.music) {
            g.music->Release();
            g.music = nullptr;
        }
        if (g.updater) {
            g.updater->Release();
            g.updater = nullptr;
        }
        if (g.timeline) {
            g.timeline->Release();
            g.timeline = nullptr;
        }
        if (g.smtc2) {
            g.smtc2->Release();
            g.smtc2 = nullptr;
        }
        g.smtc->Release();
        g.smtc = nullptr;
    }
    g.haveMetadata = false;
    g.havePlayback = false;
    g.haveNav = false;
    g.haveTimeline = false;
    g.title.clear();
    g.artist.clear();
    g.album.clear();
    g.lastDuration = -1.0;
    g.lastPosition = -1.0;
    g.lastTimelineTick = 0;
    if (g.comInitialized) {
        RoUninitialize();
        g.comInitialized = false;
    }
}

void smtcSetEnabled(bool enabled) {
    g.enabled = enabled;
    if (g.smtc) g.smtc->put_IsEnabled(enabled ? 1 : 0);
}

void smtcUpdate(const std::string& title, const std::string& artist, const std::string& album,
                bool playing, bool canPrev, bool canNext, double positionSeconds,
                double durationSeconds, const std::string& coverPath) {
    (void)coverPath;  // thumbnail: not implemented (needs an async StorageFile/stream pipeline)
    if (!g.smtc) return;

    if (!g.haveMetadata || g.title != title || g.artist != artist || g.album != album) {
        if (applyMetadata(title, artist, album)) {
            g.title = title;
            g.artist = artist;
            g.album = album;
            g.haveMetadata = true;
        }
    }

    if (!g.havePlayback || g.playing != playing) {
        if (applyPlayback(playing)) {
            g.playing = playing;
            g.havePlayback = true;
        }
    }

    if (!g.haveNav || g.canPrev != canPrev || g.canNext != canNext) {
        if (applyNavigation(canPrev, canNext)) {
            g.canPrev = canPrev;
            g.canNext = canNext;
            g.haveNav = true;
        }
    }

    if (g.timeline && g.smtc2) {
        double position = 0.0, duration = 0.0;
        clampTimeline(positionSeconds, durationSeconds, position, duration);
        const uint64_t now = GetTickCount64();
        const bool durationChanged = !g.haveTimeline || std::fabs(duration - g.lastDuration) > 0.05;
        const bool seekedBack = g.haveTimeline && position + 0.25 < g.lastPosition;
        const bool movedEnough = !g.haveTimeline || std::fabs(position - g.lastPosition) >= 0.9;
        // Publish immediately when duration/seek-back changes, otherwise at most once per second.
        if (durationChanged || seekedBack || (movedEnough && now - g.lastTimelineTick >= 900)) {
            if (applyTimeline(position, duration)) {
                g.lastDuration = duration;
                g.lastPosition = position;
                g.lastTimelineTick = now;
                g.haveTimeline = true;
            }
        }
    }
}
