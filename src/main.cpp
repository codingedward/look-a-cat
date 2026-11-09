// LookACat - a tiny pixel-art cat that lives on top of the Windows taskbar.
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <cstring>
#include <ctime>
#include "pet.h"

namespace {

constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT_PTR TIMER_FRAME = 1;
constexpr UINT_PTR TIMER_RELAYOUT = 2;
constexpr UINT FAST_TICK_MS = 30;
constexpr UINT SLOW_TICK_MS = 90;
constexpr UINT HIDDEN_TICK_MS = 1000;
constexpr const wchar_t* kRegKey = L"Software\\LookACat";
constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kAppName = L"LookACat";

enum MenuId : UINT {
    ID_YARN = 100, ID_TOYMOUSE, ID_CLEAR, ID_NAP, ID_WAKE, ID_AUTOSTART, ID_EXIT,
    ID_COLOR0 = 200, ID_SIZE0 = 300, ID_ACTIVITY0 = 400, ID_GARDEN0 = 500, ID_REPLANT = 510, ID_KITTENS0 = 600,
};

constexpr const wchar_t* kGardenPartNames[] = { L"Grass", L"Flowers", L"Tree" }; // bit i of GardenParts

constexpr const wchar_t* kActivityNames[] = { L"Lazy", L"Calm", L"Normal", L"Playful" };
constexpr float kActivityLevels[] = { 0.3f, 0.55f, 1.0f, 1.6f };
constexpr int kActivityCount = 4;

HINSTANCE g_inst;
HWND g_hwnd;
UINT g_wmTaskbarCreated;
NOTIFYICONDATAW g_nid{};
HICON g_icon;

int g_scale = 3, g_sizeSetting = 1, g_activitySetting = 1;
unsigned g_gardenParts = GardenAll;
DWORD g_gardenSeed = 1;
int g_winX = 0, g_winY = 0, g_winW = 0, g_winH = 0, g_lw = 0, g_lh = 0;

World g_world;
bool g_hidden = false;
UINT g_tickMs = 0;
LARGE_INTEGER g_freq, g_last;
float g_housekeep = 0;

enum class Press { None, Cat, Toy } g_press = Press::None;
int g_pressToy = -1, g_pressCat = -1;
POINT g_pressPt{};
bool g_dragging = false;

DWORD RegGetDword(const wchar_t* name, DWORD def) {
    DWORD v = 0, sz = sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER, kRegKey, name, RRF_RT_REG_DWORD, nullptr, &v, &sz) == ERROR_SUCCESS ? v : def;
}

// Optional profiling (build with -DLOOKACAT_PERF): every 10 s appends per-tick averages to
// %TEMP%\lookacat-perf.txt so frame costs can be compared across changes.
#ifdef LOOKACAT_PERF
struct PerfStats {
    double update = 0, renderCat = 0, renderGarden = 0, upload = 0, uploadPx = 0;
    int ticks = 0, pushes = 0;
    LARGE_INTEGER start{};
} g_perf;
struct PerfScope {
    double& acc;
    LARGE_INTEGER t0;
    explicit PerfScope(double& a) : acc(a) { QueryPerformanceCounter(&t0); }
    ~PerfScope() {
        LARGE_INTEGER t1, f;
        QueryPerformanceCounter(&t1);
        QueryPerformanceFrequency(&f);
        acc += double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    }
};
#define PERF_SCOPE(field) PerfScope perfScope_##field(g_perf.field)
#define PERF_COUNT(field, n) (g_perf.field += (n))
void PerfTick() {
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    if (!g_perf.start.QuadPart) g_perf.start = now;
    ++g_perf.ticks;
    if (double(now.QuadPart - g_perf.start.QuadPart) / double(f.QuadPart) < 10) return;
    wchar_t path[MAX_PATH];
    GetTempPathW(MAX_PATH, path);
    lstrcatW(path, L"lookacat-perf.txt");
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, path, L"a") == 0 && fp) {
        const double n = g_perf.ticks;
        fprintf(fp, "ticks %d  update %.3f ms  renderCat %.3f ms  renderGarden %.3f ms  upload %.3f ms (%.1f pushes, %.0f kpx)\n",
                g_perf.ticks, g_perf.update / n, g_perf.renderCat / n, g_perf.renderGarden / n, g_perf.upload / n,
                g_perf.pushes / n, g_perf.uploadPx / n / 1000);
        fclose(fp);
    }
    g_perf = PerfStats{};
    g_perf.start = now;
}
#else
#define PERF_SCOPE(field)
#define PERF_COUNT(field, n)
void PerfTick() {}
#endif
void RegSetDword(const wchar_t* name, DWORD v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, name, REG_DWORD, &v, sizeof(v));
}

bool AutostartEnabled() {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kAppName, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}
void SetAutostart(bool on) {
    if (on) {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        wchar_t cmd[MAX_PATH + 2];
        wsprintfW(cmd, L"\"%s\"", path);
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kAppName, REG_SZ, cmd, DWORD((lstrlenW(cmd) + 1) * sizeof(wchar_t)));
    } else {
        HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            RegDeleteValueW(k, kAppName);
            RegCloseKey(k);
        }
    }
}

// ------------------------------------------------------------------ presentation

// One full-width layered window plus its low-res palette canvas and BGRA surface.
struct Layer {
    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HBITMAP dib = nullptr, oldBmp = nullptr;
    uint32_t* bits = nullptr;
    Sprite canvas, prev;
    std::vector<IRect> prevRects;

    void free() {
        if (!dc) return;
        SelectObject(dc, oldBmp);
        DeleteObject(dib);
        DeleteDC(dc);
        dc = nullptr;
    }

    void allocate() {
        free();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = g_winW;
        bi.bmiHeader.biHeight = -g_winH;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        dc = CreateCompatibleDC(nullptr);
        dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
        oldBmp = HBITMAP(SelectObject(dc, dib));
        canvas.resize(g_lw, g_lh);
        prev.resize(g_lw, g_lh);
        prevRects.clear();
    }

    void push(const RECT* dirty) {
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        POINT src{ 0, 0 }, dst{ g_winX, g_winY };
        SIZE sz{ g_winW, g_winH };
        UPDATELAYEREDWINDOWINFO info{ sizeof(info) };
        info.pptDst = dirty ? nullptr : &dst;
        info.psize = &sz;
        info.hdcSrc = dc;
        info.pptSrc = &src;
        info.pblend = &bf;
        info.dwFlags = ULW_ALPHA;
        info.prcDirty = dirty;
        UpdateLayeredWindowIndirect(hwnd, &info);
    }

    void upscale(const IRect& r) {
        const int s = g_scale;
        const int span = (r.x1 - r.x0) * s;
        for (int y = r.y0; y < r.y1; ++y) {
            const uint8_t* src = &canvas.px[size_t(y) * g_lw + r.x0];
            uint32_t* row0 = bits + size_t(y * s) * g_winW + size_t(r.x0) * s;
            uint32_t* d = row0;
            for (int x = r.x0; x < r.x1; ++x) {
                uint32_t c = g_palette[*src++];
                for (int k = 0; k < s; ++k) *d++ = c;
            }
            for (int k = 1; k < s; ++k) std::memcpy(row0 + size_t(k) * g_winW, row0, span * sizeof(uint32_t));
        }
    }

    bool changed(const IRect& r) const {
        for (int y = r.y0; y < r.y1; ++y) {
            size_t off = size_t(y) * g_lw + r.x0;
            if (std::memcmp(&canvas.px[off], &prev.px[off], size_t(r.x1 - r.x0)) != 0) return true;
        }
        return false;
    }

    // Uploads the regions that changed. With trackPrev, last frame's rects are included so
    // that whatever moved away gets erased.
    void present(const std::vector<IRect>& rects, bool full, bool trackPrev) {
        if (full) {
            upscale(IRect{ 0, 0, g_lw, g_lh });
            GdiFlush();
            push(nullptr);
        } else {
            std::vector<IRect> dirty;
            auto addAll = [&](const std::vector<IRect>& list) {
                for (IRect r : list) {
                    r = IRect{ r.x0 - 1, r.y0 - 1, r.x1 + 1, r.y1 + 1 }.clip(g_lw, g_lh);
                    if (!r.empty()) dirty.push_back(r);
                }
            };
            addAll(rects);
            if (trackPrev) addAll(prevRects);
            for (bool merged = true; merged;) {
                merged = false;
                for (size_t i = 0; i < dirty.size() && !merged; ++i)
                    for (size_t j = i + 1; j < dirty.size(); ++j)
                        if (dirty[i].touches(dirty[j], 6)) {
                            dirty[i] = dirty[i].unite(dirty[j]);
                            dirty.erase(dirty.begin() + j);
                            merged = true;
                            break;
                        }
            }
            for (const IRect& r : dirty) {
                if (!changed(r)) continue;
                PERF_SCOPE(upload);
                PERF_COUNT(pushes, 1);
                PERF_COUNT(uploadPx, double(r.x1 - r.x0) * (r.y1 - r.y0) * g_scale * g_scale);
                upscale(r);
                GdiFlush();
                RECT rc{ r.x0 * g_scale, r.y0 * g_scale, r.x1 * g_scale, r.y1 * g_scale };
                push(&rc);
            }
        }
        if (trackPrev) prevRects = rects;
        prev.px = canvas.px;
    }
};

Layer g_catLayer, g_gardenLayer;

void PresentCat(bool full) {
    std::vector<IRect> rects;
    {
        PERF_SCOPE(renderCat);
        g_catLayer.canvas.clear();
        g_world.render(g_catLayer.canvas, rects);
    }
    g_catLayer.present(rects, full, true);
}

void PresentGarden(bool full) {
    std::vector<IRect> rects;
    bool changed;
    {
        PERF_SCOPE(renderGarden);
        changed = g_world.garden().render(g_gardenLayer.canvas, rects, full);
    }
    if (changed) g_gardenLayer.present(rects, full, false);
}

void Present(bool full) {
    PresentGarden(full);
    PresentCat(full);
}

// The sim lives at desktop level: just above the window that hosts the desktop icons and below every
// normal window, so open windows always cover it. The cat window is owned by the garden window, which
// keeps it directly above the garden.

// The top-level window hosting the desktop icons (Progman, or a WorkerW on some setups).
HWND DesktopHost() {
    HWND host = nullptr;
    EnumWindows([](HWND w, LPARAM lp) -> BOOL {
        if (FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr)) { *reinterpret_cast<HWND*>(lp) = w; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&host));
    return host ? host : FindWindowW(L"Progman", nullptr);
}

bool IsOurs(HWND w) { return w && (w == g_hwnd || w == g_gardenLayer.hwnd); }

// hwndInsertAfter value that puts a window directly above the desktop (i.e. below the window above it).
HWND DesktopLevel() {
    HWND above = GetWindow(DesktopHost(), GW_HWNDPREV);
    while (IsOurs(above)) above = GetWindow(above, GW_HWNDPREV);
    return above ? above : HWND_TOP;
}

// True if our garden window has slipped underneath the desktop (e.g. after Explorer rebuilt it).
bool BehindDesktop() {
    HWND host = DesktopHost();
    for (HWND w = GetWindow(g_gardenLayer.hwnd, GW_HWNDNEXT); w; w = GetWindow(w, GW_HWNDNEXT))
        if (w == host) return false;
    return host != nullptr;
}

// True if the cat window is still above the garden (shell reshuffles can slide the garden over it).
bool CatAboveGarden() {
    for (HWND w = GetWindow(g_gardenLayer.hwnd, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV))
        if (w == g_hwnd) return true;
    return false;
}

// Puts the cat window directly above the garden (the request is redirected there by KeepAtDesktopLevel).
void RaiseCatOverGarden() {
    SetWindowPos(g_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// Redirects any attempt to raise our windows (activation for the menu, shell reshuffles) back to desktop level.
void KeepAtDesktopLevel(HWND hwnd, LPARAM lp) {
    auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
    if (pos->flags & SWP_NOZORDER) return;
    if (hwnd == g_gardenLayer.hwnd) {
        pos->hwndInsertAfter = DesktopLevel();
    } else {
        HWND above = GetWindow(g_gardenLayer.hwnd, GW_HWNDPREV);
        while (IsOurs(above)) above = GetWindow(above, GW_HWNDPREV);
        pos->hwndInsertAfter = above ? above : HWND_TOP;
    }
}

void PlaceLayers() {
    SetWindowPos(g_gardenLayer.hwnd, DesktopLevel(), g_winX, g_winY, g_winW, g_winH, SWP_NOACTIVATE);
    SetWindowPos(g_hwnd, HWND_TOP, g_winX, g_winY, g_winW, g_winH, SWP_NOACTIVATE); // redirected to just above the garden
}

void ShowLayers(bool show) {
    ShowWindow(g_hwnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
    bool garden = show && g_world.garden().parts() != 0;
    ShowWindow(g_gardenLayer.hwnd, garden ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void Replant() {
    g_world.garden().generate(g_lw, g_lh - 1, g_gardenParts, g_gardenSeed);
    PresentGarden(true);
    if (!g_hidden) ShowLayers(true);
}

void Layout() {
    APPBARDATA abd{ sizeof(abd) };
    bool haveTb = SHAppBarMessage(ABM_GETTASKBARPOS, &abd) != 0;
    RECT tb = abd.rc;
    UINT edge = abd.uEdge;
    bool autoHide = (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;

    HMONITOR mon = haveTb ? MonitorFromRect(&tb, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    UINT dpiX = 96, dpiY = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);

    const int base[3] = { 2, 3, 4 };
    g_scale = std::max(1, int((base[g_sizeSetting] * dpiX + 48) / 96));

    int left, right, ground, tbh;
    if (haveTb && edge == ABE_BOTTOM && !autoHide) {
        left = tb.left; right = tb.right; ground = tb.top; tbh = tb.bottom - tb.top;
    } else {
        left = mi.rcWork.left; right = mi.rcWork.right; ground = mi.rcWork.bottom;
        tbh = mi.rcMonitor.bottom - mi.rcWork.bottom;
    }

    g_lw = std::max(64, (right - left) / g_scale);
    g_lh = World::kStripH;
    g_winW = g_lw * g_scale;
    g_winH = g_lh * g_scale;
    g_winX = left + ((right - left) - g_winW) / 2;
    g_winY = ground - g_winH;

    g_catLayer.allocate();
    g_gardenLayer.allocate();
    g_world.resize(g_lw, float(tbh) / g_scale);
    g_world.garden().generate(g_lw, g_lh - 1, g_gardenParts, g_gardenSeed);

    PlaceLayers();
    Present(true);
    if (!g_hidden) ShowLayers(true);
}
// ------------------------------------------------------------------ tray & menu

void UpdateTrayIcon(bool add) {
    uint32_t px[32 * 32];
    RenderCatIcon(CatColor(g_world.color), px);
    SetCatPalette(g_world.color);

    BITMAPV5HEADER bh{};
    bh.bV5Size = sizeof(bh);
    bh.bV5Width = 32;
    bh.bV5Height = -32;
    bh.bV5Planes = 1;
    bh.bV5BitCount = 32;
    bh.bV5Compression = BI_BITFIELDS;
    bh.bV5RedMask = 0x00FF0000; bh.bV5GreenMask = 0x0000FF00; bh.bV5BlueMask = 0x000000FF; bh.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bh), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);
    if (bits) std::memcpy(bits, px, sizeof(px));
    HBITMAP mask = CreateBitmap(32, 32, 1, 1, nullptr);
    ICONINFO ii{ TRUE, 0, 0, mask, color };
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);

    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = icon;
    lstrcpynW(g_nid.szTip, L"LookACat", ARRAYSIZE(g_nid.szTip));
    if (!add || !Shell_NotifyIconW(NIM_ADD, &g_nid)) Shell_NotifyIconW(NIM_MODIFY, &g_nid);
    if (g_icon) DestroyIcon(g_icon);
    g_icon = icon;
    SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, LPARAM(icon));
}

void ShowMenu() {
    HMENU m = CreatePopupMenu();
    HMENU colors = CreatePopupMenu();
    HMENU sizes = CreatePopupMenu();
    HMENU activity = CreatePopupMenu();
    for (int i = 0; i < kActivityCount; ++i)
        AppendMenuW(activity, MF_STRING | (g_activitySetting == i ? MF_CHECKED : 0), ID_ACTIVITY0 + i, kActivityNames[i]);
    const wchar_t* colorNames[] = { L"Ginger", L"Gray", L"Black", L"White" };
    for (int i = 0; i < int(CatColor::Count); ++i)
        AppendMenuW(colors, MF_STRING | (int(g_world.color) == i ? MF_CHECKED : 0), ID_COLOR0 + i, colorNames[i]);
    const wchar_t* sizeNames[] = { L"Small", L"Medium", L"Large" };
    for (int i = 0; i < 3; ++i)
        AppendMenuW(sizes, MF_STRING | (g_sizeSetting == i ? MF_CHECKED : 0), ID_SIZE0 + i, sizeNames[i]);
    HMENU kittens = CreatePopupMenu();
    const wchar_t* kittenNames[] = { L"None", L"One", L"Two" };
    for (int i = 0; i < 3; ++i)
        AppendMenuW(kittens, MF_STRING | (g_world.kittenCount() == i ? MF_CHECKED : 0), ID_KITTENS0 + i, kittenNames[i]);
    HMENU garden = CreatePopupMenu();
    for (int i = 0; i < 3; ++i)
        AppendMenuW(garden, MF_STRING | ((g_gardenParts >> i) & 1 ? MF_CHECKED : 0), ID_GARDEN0 + i, kGardenPartNames[i]);
    AppendMenuW(garden, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(garden, MF_STRING | (g_gardenParts ? 0 : MF_GRAYED), ID_REPLANT, L"Replant");

    AppendMenuW(m, MF_STRING, ID_YARN, L"Toss a yarn ball");
    AppendMenuW(m, MF_STRING, ID_TOYMOUSE, L"Toss a toy mouse");
    AppendMenuW(m, MF_STRING | (g_world.hasToys() ? 0 : MF_GRAYED), ID_CLEAR, L"Put toys away");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (g_world.sleeping()) AppendMenuW(m, MF_STRING, ID_WAKE, L"Wake up");
    else AppendMenuW(m, MF_STRING, ID_NAP, L"Nap time");
    AppendMenuW(m, MF_POPUP, UINT_PTR(activity), L"Activity");
    AppendMenuW(m, MF_POPUP, UINT_PTR(kittens), L"Kittens");
    AppendMenuW(m, MF_POPUP, UINT_PTR(garden), L"Garden");
    AppendMenuW(m, MF_POPUP, UINT_PTR(colors), L"Color");
    AppendMenuW(m, MF_POPUP, UINT_PTR(sizes), L"Size");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (AutostartEnabled() ? MF_CHECKED : 0), ID_AUTOSTART, L"Start with Windows");
    AppendMenuW(m, MF_STRING, ID_EXIT, L"Exit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_hwnd, nullptr);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

void OnCommand(UINT id) {
    if (id >= ID_COLOR0 && id < ID_COLOR0 + UINT(CatColor::Count)) {
        g_world.color = CatColor(id - ID_COLOR0);
        RegSetDword(L"Color", id - ID_COLOR0);
        UpdateTrayIcon(false);
        Present(true);
        return;
    }
    if (id >= ID_ACTIVITY0 && id < ID_ACTIVITY0 + UINT(kActivityCount)) {
        g_activitySetting = int(id - ID_ACTIVITY0);
        g_world.activity = kActivityLevels[g_activitySetting];
        RegSetDword(L"Activity", g_activitySetting);
        return;
    }
    if (id >= ID_KITTENS0 && id < ID_KITTENS0 + 3) {
        g_world.setKittens(int(id - ID_KITTENS0));
        RegSetDword(L"Kittens", id - ID_KITTENS0);
        return;
    }
    if (id >= ID_GARDEN0 && id < ID_GARDEN0 + 3) {
        g_gardenParts ^= 1u << (id - ID_GARDEN0);
        RegSetDword(L"GardenParts", g_gardenParts);
        Replant();
        return;
    }
    if (id == ID_REPLANT) {
        g_gardenSeed = GetTickCount() * 2654435761u + 1;
        RegSetDword(L"GardenSeed", g_gardenSeed);
        Replant();
        return;
    }
    if (id >= ID_SIZE0 && id < ID_SIZE0 + 3) {
        g_sizeSetting = int(id - ID_SIZE0);
        RegSetDword(L"Size", g_sizeSetting);
        Layout();
        return;
    }
    switch (id) {
    case ID_YARN: g_world.addToy(ToyKind::Yarn); break;
    case ID_TOYMOUSE: g_world.addToy(ToyKind::Mouse); break;
    case ID_CLEAR: g_world.clearToys(); break;
    case ID_NAP: g_world.napNow(); break;
    case ID_WAKE: g_world.wakeUp(); break;
    case ID_AUTOSTART: SetAutostart(!AutostartEnabled()); break;
    case ID_EXIT: DestroyWindow(g_hwnd); break;
    }
}

// ------------------------------------------------------------------ frame loop

void SetTick(UINT ms) {
    if (ms != g_tickMs) {
        g_tickMs = ms;
        SetTimer(g_hwnd, TIMER_FRAME, ms, nullptr);
    }
}

bool FullscreenAppActive() {
    QUERY_USER_NOTIFICATION_STATE st;
    if (FAILED(SHQueryUserNotificationState(&st))) return false;
    return st == QUNS_BUSY || st == QUNS_RUNNING_D3D_FULL_SCREEN || st == QUNS_PRESENTATION_MODE;
}

void Tick() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = float(double(now.QuadPart - g_last.QuadPart) / double(g_freq.QuadPart));
    g_last = now;
    dt = std::clamp(dt, 0.f, 0.1f);

    g_housekeep += dt;
    if (g_housekeep >= 1.0f || g_hidden) {
        g_housekeep = 0;
        bool hide = FullscreenAppActive();
        if (hide != g_hidden) {
            g_hidden = hide;
            ShowLayers(!hide);
        }
        if (!g_hidden && (BehindDesktop() || !CatAboveGarden())) PlaceLayers();
    }
    if (g_hidden) { SetTick(HIDDEN_TICK_MS); return; }

    POINT pt;
    bool valid = GetCursorPos(&pt) != 0;
    g_world.feedMouse(valid, float(pt.x - g_winX) / g_scale, float(pt.y - g_winY) / g_scale, dt);
    {
        PERF_SCOPE(update);
        g_world.update(dt);
    }
    Present(false);
    PerfTick();
    SetTick(g_world.busy() ? FAST_TICK_MS : SLOW_TICK_MS);
}

// ------------------------------------------------------------------ window proc

LRESULT CALLBACK GardenProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_WINDOWPOSCHANGING) KeepAtDesktopLevel(hwnd, lp);
    // Whenever the garden is re-stacked, it can land on top of the cat: lift the cat back over it.
    if (msg == WM_WINDOWPOSCHANGED && !(reinterpret_cast<WINDOWPOS*>(lp)->flags & SWP_NOZORDER) && g_hwnd && !CatAboveGarden())
        RaiseCatOverGarden();
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_wmTaskbarCreated && g_wmTaskbarCreated) {
        UpdateTrayIcon(true);
        SetTimer(hwnd, TIMER_RELAYOUT, 500, nullptr);
        return 0;
    }
    switch (msg) {
    case WM_WINDOWPOSCHANGING:
        KeepAtDesktopLevel(hwnd, lp);
        break;
    case WM_TIMER:
        if (wp == TIMER_FRAME) Tick();
        else if (wp == TIMER_RELAYOUT) { KillTimer(hwnd, TIMER_RELAYOUT); Layout(); }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
    case WM_SETTINGCHANGE:
        SetTimer(hwnd, TIMER_RELAYOUT, 300, nullptr);
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    case WM_LBUTTONDOWN: {
        int lx = GET_X_LPARAM(lp) / g_scale, ly = GET_Y_LPARAM(lp) / g_scale;
        g_pressPt = POINT{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        g_dragging = false;
        if ((g_pressCat = g_world.hitCat(lx, ly)) >= 0) g_press = Press::Cat;
        else if ((g_pressToy = g_world.hitToy(lx, ly)) >= 0) g_press = Press::Toy;
        else g_press = Press::None;
        if (g_press != Press::None) SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_press != Press::None && !g_dragging) {
            int dx = GET_X_LPARAM(lp) - g_pressPt.x, dy = GET_Y_LPARAM(lp) - g_pressPt.y;
            int th = 2 * g_scale;
            if (dx * dx + dy * dy > th * th) {
                g_dragging = true;
                if (g_press == Press::Cat) g_world.beginDragCat(g_pressCat);
                else g_world.beginDragToy(g_pressToy);
                SetTick(FAST_TICK_MS);
            }
        }
        return 0;
    case WM_LBUTTONUP: {
        Press p = g_press;
        bool dragged = g_dragging;
        g_press = Press::None;
        g_dragging = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        if (dragged) g_world.endDrag();
        else if (p == Press::Cat) g_world.onCatClicked(g_pressCat);
        else if (p == Press::Toy) g_world.pokeToy(g_pressToy);
        SetTick(FAST_TICK_MS);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (g_dragging) { g_dragging = false; g_press = Press::None; g_world.endDrag(); }
        return 0;
    case WM_RBUTTONUP:
        ShowMenu();
        return 0;
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) ShowMenu();
        return 0;
    case WM_COMMAND:
        OnCommand(LOWORD(wp));
        SetTick(FAST_TICK_MS);
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        KillTimer(hwnd, TIMER_FRAME);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\LookACat.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_inst = inst;
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    g_world.color = CatColor(std::min<DWORD>(RegGetDword(L"Color", 0), DWORD(CatColor::Count) - 1));
    g_sizeSetting = int(std::min<DWORD>(RegGetDword(L"Size", 1), 2));
    g_activitySetting = int(std::min<DWORD>(RegGetDword(L"Activity", 1), kActivityCount - 1));
    g_world.activity = kActivityLevels[g_activitySetting];
    // "Garden" was the earlier Off / Grass & flowers / Full setting; carry it over once.
    const DWORD legacyParts[] = { 0, GardenGrass | GardenFlowers, GardenAll };
    g_gardenParts = RegGetDword(L"GardenParts", legacyParts[std::min<DWORD>(RegGetDword(L"Garden", 2), 2)]) & GardenAll;
    g_gardenSeed = RegGetDword(L"GardenSeed", 0);
    if (!g_gardenSeed) {
        g_gardenSeed = DWORD(GetTickCount64() * 2654435761ull) | 1;
        RegSetDword(L"GardenSeed", g_gardenSeed);
    }
    SetCatPalette(g_world.color);

    WNDCLASSEXW gc{ sizeof(gc) };
    gc.lpfnWndProc = GardenProc;
    gc.hInstance = inst;
    gc.lpszClassName = L"LookACatGarden";
    RegisterClassExW(&gc);
    // Scenery lives in its own fully click-through window; it owns the cat window, which keeps the cat above it.
    g_gardenLayer.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                         gc.lpszClassName, L"LookACat garden", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = L"LookACatWindow";
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                             wc.lpszClassName, kAppName, WS_POPUP, 0, 0, 1, 1, g_gardenLayer.hwnd, nullptr, inst, nullptr);
    if (!g_hwnd || !g_gardenLayer.hwnd) return 1;
    g_catLayer.hwnd = g_hwnd;

    Layout();
    g_world.reset(g_lw, 16, uint32_t(GetTickCount64() ^ uint64_t(time(nullptr))));
    g_world.setKittens(int(std::min<DWORD>(RegGetDword(L"Kittens", 2), 2)));
    Layout();
    UpdateTrayIcon(true);

    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_last);
    SetTick(FAST_TICK_MS);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_catLayer.free();
    g_gardenLayer.free();
    if (g_icon) DestroyIcon(g_icon);
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}
