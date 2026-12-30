#include "app.h"

#include "common.h"
#include "renderer.h"
#include "smtc.h"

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

std::wstring toWide(const std::string& s);
bool resumeRenderer(Runtime& rt, bool showError);

constexpr UINT kTrayIconId = 1;
constexpr UINT kTrayCallbackMsg = WM_APP + 21;
constexpr UINT kWmYmauiActivate = WM_APP + 22;
constexpr int kTrayWidth = 148;
constexpr int kTrayHeight = 104;

enum TrayButton {
    TRAY_PREV = 0,
    TRAY_PLAY_PAUSE = 1,
    TRAY_NEXT = 2,
    TRAY_OPEN = 3,
    TRAY_CLOSE = 4
};

HINSTANCE g_instance = nullptr;
HWND g_trayWnd = nullptr;
bool g_trayRegistered = false;
bool g_trayHidden = false;
bool g_trayIconAdded = false;
bool g_exitRequested = false;
bool g_trayMouseTracking = false;
bool g_trayLastPlaying = false;
int g_trayHover = -1;
UINT g_taskbarCreatedMsg = 0;

bool trayIsPlaying() {
    return g_rt && g_rt->initOk && g_rt->app.isPlaying();
}

void trayButtonRect(int id, RECT& r) {
    switch (id) {
        case TRAY_PREV: SetRect(&r, 22, 6, 54, 34); break;
        case TRAY_PLAY_PAUSE: SetRect(&r, 58, 6, 90, 34); break;
        case TRAY_NEXT: SetRect(&r, 94, 6, 126, 34); break;
        case TRAY_OPEN: SetRect(&r, 4, 42, 144, 70); break;
        case TRAY_CLOSE: SetRect(&r, 4, 70, 144, 98); break;
        default: SetRectEmpty(&r); break;
    }
}

int trayButtonAt(int x, int y) {
    RECT r{};
    for (int id = TRAY_PREV; id <= TRAY_CLOSE; ++id) {
        trayButtonRect(id, r);
        POINT pt{x, y};
        if (PtInRect(&r, pt)) return id;
    }
    return -1;
}

void trayApplyRegion(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    HRGN region = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, 16, 16);
    if (region) SetWindowRgn(hwnd, region, TRUE);
}

void trayHidePopup() {
    if (g_trayWnd && IsWindowVisible(g_trayWnd)) ShowWindow(g_trayWnd, SW_HIDE);
    if (g_trayWnd) KillTimer(g_trayWnd, 1);
    g_trayHover = -1;
    g_trayMouseTracking = false;
}

bool trayAddIcon(HWND owner) {
    if (!owner || g_trayIconAdded) return g_trayIconAdded;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayCallbackMsg;
    nid.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(1));
    if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wchar_t title[128]{};
    if (owner) GetWindowTextW(owner, title, static_cast<int>(std::size(title)));
    lstrcpynW(nid.szTip, title[0] ? title : L"Ymaui",
              static_cast<int>(std::size(nid.szTip)));
    for (int attempt = 0; attempt < 3 && !g_trayIconAdded; ++attempt) {
        g_trayIconAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        if (!g_trayIconAdded) Sleep(40);
    }
#ifdef YMAUI_CONSOLE
    if (!g_trayIconAdded) {
        std::fprintf(stderr, "[tray] NIM_ADD failed err=%lu icon=%p\n", GetLastError(),
                     static_cast<void*>(nid.hIcon));
    }
#endif
    return g_trayIconAdded;
}

void trayRemoveIcon(HWND owner) {
    if (!owner || !g_trayIconAdded) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayIconAdded = false;
}

void trayHideToTray(HWND hwnd) {
    if (!hwnd || g_trayHidden) return;
    if (!trayAddIcon(hwnd)) return;
    g_trayHidden = true;
    trayHidePopup();
    ShowWindow(hwnd, SW_HIDE);
    if (g_rt && g_rt->initOk) g_rt->renderer.suspend();
}

void trayRestoreWindow(HWND hwnd) {
    if (!hwnd) return;
    if (g_rt && g_rt->initOk && g_rt->renderer.suspended()) {
        if (!resumeRenderer(*g_rt, true)) return;
    }
    trayHidePopup();
    trayRemoveIcon(hwnd);
    g_trayHidden = false;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    else ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
}

LRESULT CALLBACK trayWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            trayApplyRegion(hwnd);
            g_trayLastPlaying = trayIsPlaying();
            return 0;
        case WM_SIZE:
            trayApplyRegion(hwnd);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            const int hit = trayButtonAt(x, y);
            if (hit != g_trayHover) {
                g_trayHover = hit;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (!g_trayMouseTracking) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                g_trayMouseTracking = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            g_trayMouseTracking = false;
            g_trayHover = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            const int x = static_cast<short>(LOWORD(lp));
            const int y = static_cast<short>(HIWORD(lp));
            const int hit = trayButtonAt(x, y);
            if (hit < 0) return 0;
            if (hit == TRAY_PREV) {
                if (g_rt && g_rt->initOk) g_rt->app.mediaKey(VK_MEDIA_PREV_TRACK);
            } else if (hit == TRAY_PLAY_PAUSE) {
                if (g_rt && g_rt->initOk) g_rt->app.mediaKey(VK_MEDIA_PLAY_PAUSE);
            } else if (hit == TRAY_NEXT) {
                if (g_rt && g_rt->initOk) g_rt->app.mediaKey(VK_MEDIA_NEXT_TRACK);
            } else if (hit == TRAY_OPEN) {
                trayRestoreWindow(g_rt ? g_rt->hwnd : nullptr);
                return 0;
            } else if (hit == TRAY_CLOSE) {
                HWND mainWnd = g_rt ? g_rt->hwnd : nullptr;
                g_exitRequested = true;
                trayHidePopup();
                trayRemoveIcon(mainWnd);
                if (mainWnd) PostMessageW(mainWnd, WM_CLOSE, 0, 0);
                return 0;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) trayHidePopup();
            return 0;
        case WM_TIMER: {
            const bool playing = trayIsPlaying();
            if (playing != g_trayLastPlaying) {
                g_trayLastPlaying = playing;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) trayHidePopup();
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                SetCursor(LoadCursorW(nullptr, trayButtonAt(pt.x, pt.y) >= 0 ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const int w = rc.right;
            const int h = rc.bottom;
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, w, h);
            HGDIOBJ oldBitmap = SelectObject(mem, bitmap);
            HBRUSH bg = CreateSolidBrush(RGB(44, 44, 46));
            FillRect(mem, &rc, bg);
            DeleteObject(bg);
            HPEN border = CreatePen(PS_SOLID, 1, RGB(76, 76, 80));
            HGDIOBJ oldPen = SelectObject(mem, border);
            HGDIOBJ oldBrush = SelectObject(mem, GetStockObject(NULL_BRUSH));
            RoundRect(mem, 0, 0, w, h, 16, 16);
            SelectObject(mem, GetStockObject(NULL_PEN));
            SelectObject(mem, oldBrush);
            auto fillRound = [&](const RECT& r, COLORREF color) {
                HBRUSH brush = CreateSolidBrush(color);
                HGDIOBJ old = SelectObject(mem, brush);
                RoundRect(mem, r.left, r.top, r.right, r.bottom, 12, 12);
                SelectObject(mem, old);
                DeleteObject(brush);
            };
            RECT r{};
            for (int id = TRAY_PREV; id <= TRAY_NEXT; ++id) {
                if (g_trayHover != id) continue;
                trayButtonRect(id, r);
                fillRound(r, RGB(64, 64, 68));
            }
            {
                HBRUSH separator = CreateSolidBrush(RGB(72, 72, 76));
                RECT line{8, 38, 140, 39};
                FillRect(mem, &line, separator);
                DeleteObject(separator);
            }
            HFONT iconFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                         L"Segoe MDL2 Assets");
            HGDIOBJ oldFont = SelectObject(mem, iconFont);
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, RGB(244, 244, 244));
            const wchar_t* icons[3] = {L"\uE892", g_trayLastPlaying ? L"\uE769" : L"\uE768",
                                       L"\uE893"};
            for (int id = TRAY_PREV; id <= TRAY_NEXT; ++id) {
                trayButtonRect(id, r);
                DrawTextW(mem, icons[id], -1, &r,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            SelectObject(mem, oldFont);
            DeleteObject(iconFont);
            HFONT font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            oldFont = SelectObject(mem, font);
            for (int id = TRAY_OPEN; id <= TRAY_CLOSE; ++id) {
                trayButtonRect(id, r);
                if (g_trayHover == id) fillRound(r, RGB(64, 64, 68));
                RECT textRect = r;
                textRect.left += 10;
                SetTextColor(mem, RGB(242, 242, 242));
                DrawTextW(mem, id == TRAY_OPEN ? L"Открыть" : L"Выйти", -1, &textRect,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            SelectObject(mem, oldFont);
            DeleteObject(font);
            SelectObject(mem, oldPen);
            DeleteObject(border);
            BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBitmap);
            DeleteObject(bitmap);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            g_trayWnd = nullptr;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void trayCreatePopup() {
    if (g_trayWnd) return;
    if (!g_trayRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = trayWindowProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"YmauiTrayPopup";
        if (RegisterClassExW(&wc)) g_trayRegistered = true;
        else if (GetLastError() == ERROR_CLASS_ALREADY_EXISTS) g_trayRegistered = true;
        else return;
    }
    g_trayWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"YmauiTrayPopup", L"",
                                WS_POPUP, 0, 0, kTrayWidth, kTrayHeight, nullptr, nullptr,
                                g_instance, nullptr);
}

void trayShowPopup() {
    trayCreatePopup();
    if (!g_trayWnd) return;
    POINT pt{};
    GetCursorPos(&pt);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = pt.x - kTrayWidth / 2;
    int y = pt.y - kTrayHeight - 12;
    if (x < work.left + 8) x = work.left + 8;
    if (x + kTrayWidth > work.right - 8) x = work.right - 8 - kTrayWidth;
    if (y < work.top + 8) y = work.top + 8;
    if (y + kTrayHeight > work.bottom - 8) y = work.bottom - 8 - kTrayHeight;
    g_trayLastPlaying = trayIsPlaying();
    g_trayHover = -1;
    SetTimer(g_trayWnd, 1, 200, nullptr);
    ShowWindow(g_trayWnd, SW_SHOWNORMAL);
    SetWindowPos(g_trayWnd, HWND_TOPMOST, x, y, kTrayWidth, kTrayHeight, SWP_SHOWWINDOW);
    SetForegroundWindow(g_trayWnd);
    InvalidateRect(g_trayWnd, nullptr, FALSE);
}

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr,
                                nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

bool resumeRenderer(Runtime& rt, bool showError) {
    if (!rt.renderer.suspended()) return true;
    if (rt.renderer.resume()) {
        rt.app.onRendererResumed();
        rt.app.resize(rt.renderer.width(), rt.renderer.height());
        return true;
    }
    if (showError) {
        std::string msg = "Не удалось восстановить Direct3D 11.\n\n" + rt.renderer.error() +
                          "\n\nПопробуйте открыть Ymaui из трея ещё раз.";
        MessageBoxW(rt.hwnd, toWide(msg).c_str(), L"Ymaui — ошибка", MB_ICONERROR | MB_OK);
    }
    return false;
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
    if (g_taskbarCreatedMsg && msg == g_taskbarCreatedMsg) {
        if (g_trayHidden) {
            g_trayIconAdded = false;
            trayAddIcon(hwnd);
        }
        return 0;
    }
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
            if (w <= 0 || h <= 0) return 0;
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
        case WM_YMAUI_SMTC_BUTTON: {
            if (rt && rt->initOk) {
                switch (wp) {
                    case SMTC_BUTTON_PLAY:
                        rt->app.setPlaying(true);
                        break;
                    case SMTC_BUTTON_PAUSE:
                        rt->app.setPlaying(false);
                        break;
                    case SMTC_BUTTON_TOGGLE_PLAY_PAUSE:
                        rt->app.mediaKey(VK_MEDIA_PLAY_PAUSE);
                        break;
                    case SMTC_BUTTON_NEXT:
                        rt->app.mediaKey(VK_MEDIA_NEXT_TRACK);
                        break;
                    case SMTC_BUTTON_PREVIOUS:
                        rt->app.mediaKey(VK_MEDIA_PREV_TRACK);
                        break;
                    case SMTC_BUTTON_STOP:
                        rt->app.mediaKey(VK_MEDIA_STOP);
                        break;
                    default:
                        break;
                }
            }
            return 0;
        }
        case kTrayCallbackMsg: {
            const UINT event = LOWORD(lp);
            if (event == WM_LBUTTONUP || event == WM_RBUTTONUP) {
                trayShowPopup();
            } else if (event == WM_LBUTTONDBLCLK) {
                trayRestoreWindow(g_rt ? g_rt->hwnd : nullptr);
            }
            return 0;
        }
        case kWmYmauiActivate: {
            if (!rt) return 0;
            if (g_trayHidden) {
                trayRestoreWindow(hwnd);
            } else {
                if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
                else ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
            }
            return 0;
        }
        case WM_CLOSE: {
            if (!g_exitRequested) {
                trayHideToTray(hwnd);
                if (g_trayHidden) return 0;
                const int choice = MessageBoxW(
                    hwnd,
                    L"Не удалось добавить значок Ymaui в область уведомлений.\n"
                    L"Закрыть приложение?",
                    L"Ymaui — трей", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
                if (choice != IDYES) return 0;
            }
            break;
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
            trayHidePopup();
            trayRemoveIcon(hwnd);
            if (g_trayWnd) {
                DestroyWindow(g_trayWnd);
                g_trayWnd = nullptr;
            }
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
    HANDLE singleInstanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\YmauiSingleInstance");
    if (singleInstanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        bool found = false;
        for (int attempt = 0; attempt < 40 && !found; ++attempt) {
            for (HWND existing = FindWindowExW(nullptr, nullptr, L"YmauiWindow", nullptr); existing;
                 existing = FindWindowExW(nullptr, existing, L"YmauiWindow", nullptr)) {
                found = true;
                DWORD pid = 0;
                GetWindowThreadProcessId(existing, &pid);
                if (pid) AllowSetForegroundWindow(pid);
                PostMessageW(existing, kWmYmauiActivate, 0, 0);
            }
            if (!found) Sleep(50);
        }
        CloseHandle(singleInstanceMutex);
        if (argv) LocalFree(argv);
        return 0;
    }
    g_instance = instance;
    g_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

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
        MessageBoxW(hwnd, toWide(msg).c_str(), L"Ymaui — ошибка", MB_ICONERROR | MB_OK);
        DestroyWindow(hwnd);
        if (argv) LocalFree(argv);
        return 2;
    }
    const HRESULT comInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    rt.app.init(rt.renderer, baseDir);
    if (!rt.app.version().empty()) {
        SetWindowTextW(hwnd, (std::wstring(L"Ymaui ") + toWide(rt.app.version())).c_str());
    }
    {
        const bool smtcOk = smtcInit(hwnd);
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[smtc] init=%d\n", smtcOk ? 1 : 0);
#endif
    }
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
    double nextResumeAt = 0.0;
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
        const auto now = Clock::now();
        const bool focused = GetForegroundWindow() == hwnd;
        const bool hidden = IsIconic(hwnd) || !IsWindowVisible(hwnd);
        const bool fading = rt.app.audioFadeActive();
        const bool authAnim = rt.app.authAnimating();
        const int preferredFps = rt.app.preferredFps();
        // Keep the wave fluid while another window has focus; only halve the
        // focused rate instead of dropping to a choppy 10 FPS.
        double targetInterval = focused ? 1.0 / preferredFps : 1.0 / 60.0;
        if (hidden) {
            targetInterval = (fading || authAnim)
                                 ? 1.0 / 60.0
                                 : (rt.app.isPlaying() ? 1.0 / 30.0 : 0.2);
        } else if (fading || authAnim) {
            targetInterval = 1.0 / preferredFps;
        }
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
        dt = std::clamp(dt, 0.0001, hidden ? 0.25 : 0.1);
        if (hidden) {
            rt.app.tick(t, dt);
            continue;
        }
        if (rt.renderer.suspended()) {
            if (t >= nextResumeAt && !resumeRenderer(rt, false)) nextResumeAt = t + 0.5;
            if (rt.renderer.suspended()) {
                rt.app.tick(t, dt);
                continue;
            }
        }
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
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    rt.app.shutdown();
    smtcShutdown();
    rt.initOk = false;
    rt.renderer.shutdown();
    if (SUCCEEDED(comInit)) CoUninitialize();
    if (singleInstanceMutex) CloseHandle(singleInstanceMutex);
    return 0;
}

}  // namespace

#ifdef YMAUI_CONSOLE
int main() { return runApp(GetModuleHandleW(nullptr)); }
#else
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) { return runApp(instance); }
#endif
