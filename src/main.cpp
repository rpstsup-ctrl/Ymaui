#include "app.h"

#include "common.h"
#include "renderer.h"

#include <dwmapi.h>
#include <mmsystem.h>
#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <string>

namespace {

struct Runtime {
    App app;
    Renderer renderer;
    HWND hwnd = nullptr;
    bool initOk = false;
    bool windowed = false;
    int windowW = 1440;
    int windowH = 900;
};

Runtime* g_rt = nullptr;

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr,
                                nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring exeDirectory() {
    wchar_t buf[2048]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : p.substr(0, slash);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Runtime* rt = reinterpret_cast<Runtime*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE:
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize.x = 980;
            mm->ptMinTrackSize.y = 700;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE: {
            if (!rt) return 0;
            const int w = LOWORD(lp), h = HIWORD(lp);
            if (wp == SIZE_MINIMIZED || w <= 0 || h <= 0) return 0;
            if (rt->initOk) {
                rt->renderer.resize(w, h);
                rt->app.resize(w, h);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!rt || !rt->initOk) return 0;
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            rt->app.mouseMove(x, y);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (!rt || !rt->initOk) return 0;
            SetFocus(hwnd);
            SetCapture(hwnd);
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            rt->app.mouseDown(x, y);
            return 0;
        }
        case WM_LBUTTONUP: {
            if (!rt || !rt->initOk) return 0;
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            rt->app.mouseUp(x, y);
            if (GetCapture() == hwnd) ReleaseCapture();
            return 0;
        }
        case WM_RBUTTONUP: {
            if (!rt || !rt->initOk) return 0;
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            rt->app.contextMenuAt(x, y);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (!rt || !rt->initOk) return 0;
            rt->app.mouseWheel(GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        }
        case WM_KEYDOWN: {
            if (!rt || !rt->initOk) return 0;
            rt->app.keyDown(static_cast<int>(wp));
            return 0;
        }
        case WM_HOTKEY: {
            if (rt && rt->initOk) rt->app.mediaKey(static_cast<int>(wp));
            return 0;
        }
        case WM_APPCOMMAND: {
            if (rt && rt->initOk) {
                const int cmd = GET_APPCOMMAND_LPARAM(lp);
                if (cmd == APPCOMMAND_MEDIA_NEXTTRACK) {
                    rt->app.mediaKey(VK_MEDIA_NEXT_TRACK);
                    return TRUE;
                }
                if (cmd == APPCOMMAND_MEDIA_PREVIOUSTRACK) {
                    rt->app.mediaKey(VK_MEDIA_PREV_TRACK);
                    return TRUE;
                }
                if (cmd == APPCOMMAND_MEDIA_PLAY_PAUSE) {
                    rt->app.mediaKey(VK_MEDIA_PLAY_PAUSE);
                    return TRUE;
                }
                if (cmd == APPCOMMAND_MEDIA_PLAY) {
                    rt->app.setPlaying(true);
                    return TRUE;
                }
                if (cmd == APPCOMMAND_MEDIA_PAUSE) {
                    rt->app.setPlaying(false);
                    return TRUE;
                }
                if (cmd == APPCOMMAND_MEDIA_STOP) {
                    rt->app.mediaKey(VK_MEDIA_STOP);
                    return TRUE;
                }
            }
            break;
        }
        case WM_CHAR: {
            if (!rt || !rt->initOk) return 0;
            rt->app.charInput(static_cast<wchar_t>(wp));
            return 0;
        }
        case WM_KILLFOCUS: {
            if (rt && rt->initOk) rt->app.focusLost();
            return 0;
        }
        case WM_SETCURSOR: {
            if (rt && rt->initOk && LOWORD(lp) == HTCLIENT) {
                LPCWSTR id = IDC_ARROW;
                if (rt->app.cursorKind() == 1) id = IDC_HAND;
                else if (rt->app.cursorKind() == 2) id = IDC_IBEAM;
                SetCursor(LoadCursorW(nullptr, id));
                return TRUE;
            }
            break;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ensureConsoleForOutput() {
#ifdef YMAUI_CONSOLE
    // stdout/stderr are already attached in the console build.
#else
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
#endif
}

int runApp(HINSTANCE instance) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool selfTest = false;
    int windowW = 1440, windowH = 900;
    bool windowed = false;
    for (int i = 1; argv && i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--selftest") == 0) {
            selfTest = true;
        } else if (_wcsicmp(argv[i], L"--windowed") == 0 && i + 1 < argc) {
            int w = 0, h = 0;
            if (swscanf_s(argv[++i], L"%dx%d", &w, &h) == 2 && w >= 980 && h >= 700) {
                windowW = w;
                windowH = h;
                windowed = true;
            }
        }
    }
    if (selfTest) {
        ensureConsoleForOutput();
        App app;
        std::string out;
        app.selfTest(out);
        std::fputs(out.c_str(), stdout);
        std::fflush(stdout);
        if (argv) LocalFree(argv);
        return out.find("FAIL") == std::string::npos ? 0 : 1;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"YmauiWindow";
    const HICON appIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIcon = appIcon ? appIcon : LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = appIcon ? appIcon : wc.hIcon;
    RegisterClassExW(&wc);

    RECT wr{0, 0, windowW, windowH};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    const int ww = wr.right - wr.left;
    const int wh = wr.bottom - wr.top;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Ymaui",
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 24, 24, ww, wh, nullptr, nullptr,
                                instance, nullptr);
    if (!hwnd) {
        if (argv) LocalFree(argv);
        return 1;
    }
    BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
    static Runtime rt;
    g_rt = &rt;
    rt.hwnd = hwnd;
    rt.windowed = windowed;
    rt.windowW = windowW;
    rt.windowH = windowH;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&rt));
    RECT cr{};
    GetClientRect(hwnd, &cr);
    const std::string baseDir = toUtf8(exeDirectory());
    if (!rt.renderer.init(hwnd, cr.right - cr.left, cr.bottom - cr.top, baseDir)) {
        ensureConsoleForOutput();
        std::fprintf(stderr, "Ymaui: init failed: %s\n", rt.renderer.error().c_str());
        std::string msg = "Не удалось запустить Direct3D 11.\n\n" + rt.renderer.error();
    MessageBoxA(hwnd, msg.c_str(), "Ymaui — ошибка", MB_ICONERROR | MB_OK);
        DestroyWindow(hwnd);
        if (argv) LocalFree(argv);
        return 2;
    }
    rt.app.init(rt.renderer, baseDir);
    rt.initOk = true;
    rt.app.resize(rt.renderer.width(), rt.renderer.height());
    static const UINT mediaKeys[] = {VK_MEDIA_NEXT_TRACK, VK_MEDIA_PREV_TRACK, VK_MEDIA_PLAY_PAUSE,
                                     VK_MEDIA_STOP};
    for (UINT key : mediaKeys) RegisterHotKey(hwnd, key, MOD_NOREPEAT, key);

    if (windowed) {
        ShowWindow(hwnd, SW_SHOWNORMAL);
        SetWindowPos(hwnd, nullptr, 24, 24, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    }
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    if (argv) LocalFree(argv);

    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto last = start;
    bool haveLast = false;
    // One-millisecond waits let the frame limiter sleep instead of spinning.
    timeBeginPeriod(1);
    bool running = true;
    while (running) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;
        if (IsIconic(hwnd)) {
            // No frames while minimized, not even a timer wake-up.
            WaitMessage();
            continue;
        }
        const auto now = Clock::now();
        const bool focused = GetForegroundWindow() == hwnd;
        const int preferredFps = rt.app.preferredFps();
        const double targetInterval = focused ? 1.0 / preferredFps : 1.0 / 10.0;
        const double since = std::chrono::duration<double>(now - last).count();
        if (haveLast && since < targetInterval) {
            const double remainMs = (targetInterval - since) * 1000.0;
            if (remainMs >= 1.5) {
                const DWORD waitMs =
                    static_cast<DWORD>(std::max(1.0, std::floor(remainMs - 0.5)));
                MsgWaitForMultipleObjectsEx(0, nullptr, waitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            } else {
                // Finish the last fraction of a millisecond on the CPU so a frame is not
                // retimed by the 1 ms timer after it has already missed its vblank.
                while (std::chrono::duration<double>(Clock::now() - last).count() < targetInterval) {
                    YieldProcessor();
                }
            }
            continue;
        }
        const double t = std::chrono::duration<double>(now - start).count();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        haveLast = true;
        dt = std::clamp(dt, 0.0001, 0.1);
        RECT client{};
        GetClientRect(hwnd, &client);
        const int cw = client.right - client.left;
        const int ch = client.bottom - client.top;
        if (cw <= 0 || ch <= 0) continue;
        if (cw != rt.renderer.width() || ch != rt.renderer.height()) {
            if (rt.renderer.resize(cw, ch)) rt.app.resize(cw, ch);
        }
        rt.app.tick(t, dt);
        rt.app.draw(rt.renderer);
#ifdef YMAUI_CONSOLE
        {
            static int frameCount = 0;
            static auto fpsStart = now;
            ++frameCount;
            const double span = std::chrono::duration<double>(now - fpsStart).count();
            if (span >= 1.0) {
                std::fprintf(stderr, "[fps] %.1f focused=%d target=%d\n", frameCount / span,
                             focused ? 1 : 0, preferredFps);
                frameCount = 0;
                fpsStart = now;
            }
        }
#endif
    }
    timeEndPeriod(1);
    for (UINT key : mediaKeys) UnregisterHotKey(hwnd, key);
    rt.app.shutdown();
    rt.initOk = false;
    rt.renderer.shutdown();
    return 0;
}

}  // namespace

#ifdef YMAUI_CONSOLE
int main() { return runApp(GetModuleHandleW(nullptr)); }
#else
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) { return runApp(instance); }
#endif
