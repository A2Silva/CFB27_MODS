/* Intro Music for College Football 27 - plays the player's own song while the game starts up.
   No game code is hooked or changed, and nothing uses the network. Audio: miniaudio. Pictures: stb_image.
   Both are public domain / MIT-style. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <mmsystem.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_WINDOWS_UTF8
#include "stb_image.h"

#define VERSION "1.2.0"
#define SPLASH_CLASS L"FootballSplashWindow" /* the small picture window the game shows first */
#define MAX_SONGS 256

static wchar_t g_dir[MAX_PATH], g_log[MAX_PATH], g_ini[MAX_PATH];
static ULONGLONG g_t0;

static double secs(void) { return (double)(GetTickCount64() - g_t0) / 1000.0; }

static void logf_(const char *fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); b[sizeof b - 1] = 0;
    FILE *f = _wfopen(g_log, L"ab");
    if (f) { fprintf(f, "[%7.2fs] %s\r\n", secs(), b); fclose(f); }
}
static const char *u8(const wchar_t *w) {
    static __thread char b[MAX_PATH * 3];
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, NULL, NULL)) b[0] = 0;
    return b;
}
static BOOL put_file(const wchar_t *name, const char *text) { /* only creates; never overwrites the player's file */
    wchar_t p[MAX_PATH]; DWORD n;
    if (_snwprintf(p, MAX_PATH, L"%ls\\%ls", g_dir, name) < 0) return FALSE;
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_EXISTS;
    BOOL ok = WriteFile(h, text, (DWORD)strlen(text), &n, NULL); CloseHandle(h); return ok;
}
static BOOL try_dir(void) {
    CreateDirectoryW(g_dir, NULL);
    if (_snwprintf(g_log, MAX_PATH, L"%ls\\log.txt", g_dir) < 0 || _snwprintf(g_ini, MAX_PATH, L"%ls\\settings.ini", g_dir) < 0) return FALSE;
    FILE *f = _wfopen(g_log, L"wb"); if (!f) return FALSE; fclose(f); return TRUE;
}
static int setting(const wchar_t *k, int def, int lo, int hi) {
    int v = GetPrivateProfileIntW(L"IntroMusic", k, def, g_ini); return v < lo ? lo : v > hi ? hi : v;
}

/* ---- find the game's window ---- */
typedef struct { HWND h; long area; BOOL main_only; } Win;
static HWND g_cover;
static BOOL is_splash(HWND h) { wchar_t c[64] = L""; GetClassNameW(h, c, 64); return !wcscmp(c, SPLASH_CLASS); }
static BOOL CALLBACK on_win(HWND h, LPARAM l) {
    Win *w = (Win *)l; DWORD pid = 0; RECT r; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && h != g_cover && IsWindowVisible(h) && GetWindowRect(h, &r) && !(w->main_only && is_splash(h))) {
        long a = (r.right - r.left) * (r.bottom - r.top);
        if (a >= 320 * 180 && a > w->area) { w->h = h; w->area = a; }
    }
    return TRUE;
}
static HWND game_window(BOOL main_only) { Win w = {0}; w.main_only = main_only; EnumWindows(on_win, (LPARAM)&w); return w.h; }
static void log_window(HWND h) {
    wchar_t c[128] = L""; RECT r = {0}; GetClassNameW(h, c, 128); GetWindowRect(h, &r);
    logf_("window: %ldx%ld class=%s", r.right - r.left, r.bottom - r.top, u8(c));
}

/* ---- "start" button: Xbox-style pads, PlayStation pads, keyboard, mouse ---- */
typedef struct { WORD buttons; BYTE lt, rt; SHORT a, b, c, d; } PadState;
typedef struct { DWORD packet; PadState pad; } XState;
typedef DWORD(WINAPI *XGet)(DWORD, XState *);
static XGet x_get; static ULONGLONG x_next[4], j_next[4]; static BOOL j_sony[4];

static int pressed_now(const char **what) {
    ULONGLONG now = GetTickCount64(); DWORD fg = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &fg);
    if (fg != GetCurrentProcessId()) return 0;
    if ((GetAsyncKeyState(VK_RETURN) | GetAsyncKeyState(VK_SPACE)) & 0x8000) { *what = "keyboard"; return 1; }
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) { *what = "mouse"; return 1; }
    if (x_get) for (DWORD i = 0; i < 4; i++) {
        XState s; if (now < x_next[i]) continue;
        ZeroMemory(&s, sizeof s);
        if (x_get(i, &s)) { x_next[i] = now + 2000; continue; }
        if (s.pad.buttons & (0x1000 | 0x0010)) { *what = "controller (A/Start)"; return 1; }
    }
    for (UINT i = 0; i < 4; i++) {
        if (now >= j_next[i]) { JOYCAPSW c; j_next[i] = now + 2000; j_sony[i] = !joyGetDevCapsW(i, &c, sizeof c) && c.wMid == 0x054C; }
        if (j_sony[i]) {
            JOYINFOEX j; ZeroMemory(&j, sizeof j); j.dwSize = sizeof j; j.dwFlags = JOY_RETURNBUTTONS;
            if (!joyGetPosEx(i, &j) && (j.dwButtons & ((1u << 1) | (1u << 9)))) { *what = "PlayStation controller (Cross/Options)"; return 1; }
        }
    }
    return 0;
}

/* ---- the player's own picture over the first loading window ---- */
typedef struct { BITMAPINFO bi; unsigned char *px; int w, h; } Pic;
static Pic g_pic;
static LRESULT CALLBACK cover_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT p; RECT r; HDC d = BeginPaint(h, &p); GetClientRect(h, &r);
        int cw = r.right, ch = r.bottom, sw = g_pic.w, sh = g_pic.h; /* fill the window, trimming whatever doesn't fit */
        if ((LONGLONG)sw * ch > (LONGLONG)sh * cw) sw = MulDiv(sh, cw, ch ? ch : 1); else sh = MulDiv(sw, ch, cw ? cw : 1);
        SetStretchBltMode(d, HALFTONE); SetBrushOrgEx(d, 0, 0, NULL);
        StretchDIBits(d, 0, 0, cw, ch, (g_pic.w - sw) / 2, (g_pic.h - sh) / 2, sw, sh, g_pic.px, &g_pic.bi, DIB_RGB_COLORS, SRCCOPY);
        EndPaint(h, &p); return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}
static BOOL CALLBACK on_splash(HWND h, LPARAM l) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && is_splash(h)) { *(HWND *)l = h; return FALSE; }
    return TRUE;
}
static DWORD WINAPI cover_worker(LPVOID arg) {
    static const wchar_t *names[] = {L"loading-screen.png", L"loading-screen.jpg", L"loading-screen.jpeg"};
    HWND splash = NULL; int n = 0; ULONGLONG t0 = GetTickCount64(); (void)arg;
    for (int i = 0; i < 3 && !g_pic.px; i++) {
        wchar_t p[MAX_PATH]; if (_snwprintf(p, MAX_PATH, L"%ls\\%ls", g_dir, names[i]) < 0 || GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        FILE *f = _wfopen(p, L"rb"); if (!f) continue;
        g_pic.px = stbi_load_from_file(f, &g_pic.w, &g_pic.h, &n, 4); fclose(f);
        if (!g_pic.px) { logf_("ERROR: could not read %s: %s", u8(names[i]), stbi_failure_reason()); return 0; }
        logf_("picture: %s (%dx%d)", u8(names[i]), g_pic.w, g_pic.h);
    }
    if (!g_pic.px) return 0;
    for (size_t i = 0; i < (size_t)g_pic.w * g_pic.h * 4; i += 4) { unsigned char t = g_pic.px[i]; g_pic.px[i] = g_pic.px[i + 2]; g_pic.px[i + 2] = t; }
    g_pic.bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); g_pic.bi.bmiHeader.biWidth = g_pic.w; g_pic.bi.bmiHeader.biHeight = -g_pic.h;
    g_pic.bi.bmiHeader.biPlanes = 1; g_pic.bi.bmiHeader.biBitCount = 32;
    while (!splash) { EnumWindows(on_splash, (LPARAM)&splash); if (GetTickCount64() - t0 > 60000) { logf_("picture: the first loading window never appeared"); goto done; } Sleep(10); }
    WNDCLASSW wc; ZeroMemory(&wc, sizeof wc); wc.lpfnWndProc = cover_proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"IntroMusicCover"; RegisterClassW(&wc);
    RECT r, o = {0}; GetWindowRect(splash, &r);
    g_cover = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (GetWindowLongW(splash, GWL_EXSTYLE) & WS_EX_TOPMOST), wc.lpszClassName, L"", WS_POPUP,
        r.left, r.top, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (!g_cover) { logf_("ERROR: could not show the picture (%lu)", GetLastError()); goto done; }
    logf_("picture shown over the first loading window (%ldx%ld)", r.right - r.left, r.bottom - r.top);
    while (IsWindow(splash) && IsWindowVisible(splash)) {
        MSG m; while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        GetWindowRect(splash, &r); HWND above = GetWindow(splash, GW_HWNDPREV);
        if (above != g_cover || !EqualRect(&r, &o)) /* sit directly on top of the game's picture, not on top of other programs */
            SetWindowPos(g_cover, above == g_cover ? NULL : above ? above : HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                SWP_NOACTIVATE | SWP_SHOWWINDOW | (above == g_cover ? SWP_NOZORDER : 0));
        o = r; Sleep(15);
    }
    DestroyWindow(g_cover); g_cover = NULL; logf_("picture removed");
done:
    stbi_image_free(g_pic.px); g_pic.px = NULL; return 0;
}

/* ---- has the video started? A still picture with a loading circle barely changes; a video changes almost everywhere. ---- */
#define GW 64
#define GH 36
static int moved(const unsigned char *a, const unsigned char *b) { /* percent of the picture that differs */
    int n = 0;
    for (int i = 0; i < GW * GH; i++) { int d = 0; for (int c = 0; c < 3; c++) d += abs(a[i * 4 + c] - b[i * 4 + c]); if (d > 18) n++; }
    return n * 100 / (GW * GH);
}
static BOOL wait_for_video(int give_up) {
    HWND win; ULONGLONG shown, report = 0; static unsigned char prev[GW * GH * 4], still[GW * GH * 4]; BOOL have = FALSE, have_still = FALSE; unsigned hist = 0; int peak = 0, calm = 0, gone = 0, look = 0;
    while (!(win = game_window(TRUE))) { if (secs() > 180) return FALSE; Sleep(50); }
    log_window(win); shown = GetTickCount64();
    BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = GW; bi.bmiHeader.biHeight = -GH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = NULL; HDC mem = CreateCompatibleDC(NULL); HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0); BOOL found = FALSE;
    if (!mem || !bmp) { logf_("ERROR: could not watch for the video"); if (bmp) DeleteObject(bmp); if (mem) DeleteDC(mem); return FALSE; }
    HGDIOBJ old = SelectObject(mem, bmp); SetStretchBltMode(mem, HALFTONE); SetBrushOrgEx(mem, 0, 0, NULL);
    while (!found) {
        double t = (double)(GetTickCount64() - shown) / 1000.0; DWORD fg = 0; RECT r; POINT o = {0, 0};
        if (t > give_up) { logf_("no video noticed after %ds; starting the song anyway", give_up); break; }
        Sleep(20); if (!IsWindow(win)) { HWND w = game_window(TRUE); if (w) { win = w; have = FALSE; } continue; }
        GetWindowThreadProcessId(GetForegroundWindow(), &fg);
        if (fg != GetCurrentProcessId() || !GetClientRect(win, &r) || r.right < 16 || !ClientToScreen(win, &o)) { have = FALSE; hist = 0; calm = gone = 0; continue; }
        HDC scr = GetDC(NULL); BOOL ok = StretchBlt(mem, 0, 0, GW, GH, scr, o.x, o.y, r.right, r.bottom, SRCCOPY); ReleaseDC(NULL, scr); GdiFlush();
        if (!ok) { have = FALSE; continue; }
        unsigned char *p = bits; const char *why = "";
        /* fast check: the loading picture was still for a moment, and now most of it is different */
        if (have_still && moved(p, still) >= 50) { if (++gone >= 2) { found = TRUE; why = " -> loading picture gone, video started"; } } else gone = 0;
        if (look++ % 4 == 0 || found) { /* slower backup check, about 10 times a second */
            if (have && !found) {
                int changed = moved(p, prev); if (changed > peak) peak = changed;
                calm = changed < 5 ? calm + 1 : 0;
                if (calm >= 10 && !gone) { memcpy(still, p, sizeof still); have_still = TRUE; }
                hist = ((hist << 1) | (changed >= 15)) & 0x3FF; if (__builtin_popcount(hist) >= 8) { found = TRUE; why = " -> video started"; }
            }
            memcpy(prev, p, sizeof prev); have = TRUE;
        }
        if (GetTickCount64() > report || found) { report = GetTickCount64() + 1000; logf_("watching: %.1fs, up to %d%% of the picture moving%s", t, peak, why); peak = 0; }
    }
    SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); return found;
}

/* how much silence the song opens with, so it can be skipped (looks at the first 10 seconds) */
static ma_uint64 opening_silence(const wchar_t *song, ma_uint32 rate) {
    static float buf[4096]; ma_decoder d; ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 1, rate); ma_uint64 at = 0, n = 0, back = rate / 50;
    if (ma_decoder_init_file_w(song, &c, &d) != MA_SUCCESS) return 0;
    while (at < (ma_uint64)rate * 10 && (ma_decoder_read_pcm_frames(&d, buf, 4096, &n), n > 0)) {
        for (ma_uint64 i = 0; i < n; i++) if (buf[i] > 0.01f || buf[i] < -0.01f) { ma_decoder_uninit(&d); return at + i > back ? at + i - back : 0; }
        at += n;
    }
    ma_decoder_uninit(&d); return 0;
}

static BOOL is_song(const wchar_t *n) {
    const wchar_t *e = wcsrchr(n, L'.'); return e && (!_wcsicmp(e, L".mp3") || !_wcsicmp(e, L".wav") || !_wcsicmp(e, L".flac"));
}

static DWORD WINAPI worker(LPVOID arg) {
    static wchar_t songs[MAX_SONGS][MAX_PATH]; int count = 0; (void)arg;
    wchar_t exe[MAX_PATH], docs[MAX_PATH]; g_t0 = GetTickCount64();
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH); if (!n || n >= MAX_PATH) return 0;
    wchar_t *base = wcsrchr(exe, L'\\'); if (!base) return 0;
    if (_wcsnicmp(base + 1, L"CollegeFB", 9)) return 0; /* only ever runs inside the game */
    *base = 0;
    BOOL ok = _snwprintf(g_dir, MAX_PATH, L"%ls\\IntroMusic", exe) > 0 && try_dir();
    if (!ok) {
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs))) return 0;
        if (_snwprintf(g_dir, MAX_PATH, L"%ls\\CFB27 IntroMusic", docs) < 0 || !try_dir()) return 0;
    }
    put_file(L"README.txt",
        "INTRO MUSIC\r\n\r\nPut your song (.mp3) in this folder. That's it.\r\n\r\n"
        "- It starts from the beginning when the video plays, and stops when you press Start to enter the game.\r\n"
        "- More than one song? One is picked at random each launch.\r\n"
        "- Optional: add a picture named loading-screen.png (or .jpg) to replace the first loading picture.\r\n"
        "- Volume and timing are in settings.ini.\r\n- If something is wrong, log.txt says why.\r\n");
    put_file(L"settings.ini",
        "[IntroMusic]\r\n; 0 to 100\r\nVolume=60\r\n; 1 = start with the video, 0 = start as soon as the game opens\r\nWaitForVideo=1\r\n"
        "; if no video is noticed this long after the main window opens, start anyway\r\nStartAnywaySeconds=45\r\n"
        "; 1 = skip silence at the very start of the song file\r\nSkipOpeningSilence=1\r\n"
        "; extra seconds to wait before starting\r\nStartDelaySeconds=0\r\n"
        "; button presses are ignored for this long, so skipping the video doesn't stop the song\r\nIgnorePressesSeconds=45\r\n"
        "; how long the song takes to fade out\r\nFadeOutMilliseconds=2000\r\n; 1 = repeat the song if it ends\r\nLoop=1\r\n"
        "; stop no matter what after this many seconds\r\nMaxSeconds=900\r\n");
    logf_("Intro Music %s", VERSION); logf_("folder: %s", u8(g_dir));
    HANDLE ct = CreateThread(NULL, 0, cover_worker, NULL, 0, NULL); if (ct) CloseHandle(ct);

    wchar_t pat[MAX_PATH]; WIN32_FIND_DATAW fd; _snwprintf(pat, MAX_PATH, L"%ls\\*", g_dir); pat[MAX_PATH - 1] = 0;
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && is_song(fd.cFileName) && count < MAX_SONGS) {
            int k = _snwprintf(songs[count], MAX_PATH, L"%ls\\%ls", g_dir, fd.cFileName); if (k > 0 && k < MAX_PATH) count++;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (!count) { logf_("NO SONG FOUND. Put an .mp3 in this folder and restart the game."); return 0; }
    LARGE_INTEGER q; QueryPerformanceCounter(&q); wchar_t *song = songs[(unsigned long long)(q.QuadPart / 7) % count];
    logf_("songs found: %d", count); logf_("playing: %s", u8(wcsrchr(song, L'\\') + 1));

    int volume = setting(L"Volume", 60, 0, 100), delay = setting(L"StartDelaySeconds", 0, 0, 300), ignore = setting(L"IgnorePressesSeconds", 45, 0, 600),
        fade = setting(L"FadeOutMilliseconds", 2000, 0, 10000), loop = setting(L"Loop", 1, 0, 1), maxs = setting(L"MaxSeconds", 900, 5, 7200),
        video = setting(L"WaitForVideo", 1, 0, 1), anyway = setting(L"StartAnywaySeconds", 45, 1, 600), skip = setting(L"SkipOpeningSilence", 1, 0, 1);
    HWND win = NULL;
    while (!(win = game_window(FALSE))) { if (secs() > 180) { logf_("ERROR: the game window never appeared."); return 0; } Sleep(100); }
    log_window(win);

    static ma_engine eng; static ma_sound snd; static ma_context ctx; ma_engine_config ec = ma_engine_config_init(); ma_result r;
    if (GetEnvironmentVariableW(L"INTROMUSIC_NULL_AUDIO", NULL, 0)) { ma_backend b = ma_backend_null; if (!ma_context_init(&b, 1, NULL, &ctx)) ec.pContext = &ctx; }
    if ((r = ma_engine_init(&ec, &eng)) != MA_SUCCESS) { logf_("ERROR: could not open the speakers: %s", ma_result_description(r)); return 0; }
    if ((r = ma_sound_init_from_file_w(&eng, song, MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, NULL, &snd)) != MA_SUCCESS) {
        logf_("ERROR: could not open the song: %s", ma_result_description(r)); ma_engine_uninit(&eng); return 0; }
    ma_sound_set_volume(&snd, volume / 100.0f); ma_sound_set_looping(&snd, loop);
    if (skip) {
        ma_uint32 rate = 0; ma_uint64 q0 = 0; if (ma_sound_get_data_format(&snd, NULL, NULL, &rate, NULL, 0) == MA_SUCCESS && rate) q0 = opening_silence(song, rate);
        if (q0 && ma_sound_seek_to_pcm_frame(&snd, q0) == MA_SUCCESS) logf_("skipping %.2fs of silence at the start of the song", (double)q0 / rate);
    }
    logf_("song ready");
    if (video) wait_for_video(anyway);
    if (delay) Sleep(delay * 1000);
    if ((r = ma_sound_start(&snd)) != MA_SUCCESS) { logf_("ERROR: could not play the song: %s", ma_result_description(r)); ma_sound_uninit(&snd); ma_engine_uninit(&eng); return 0; }
    logf_("song started at volume %d", volume);

    const wchar_t *xi[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (int i = 0; i < 3 && !x_get; i++) { HMODULE m = LoadLibraryExW(xi[i], NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); if (m) x_get = (XGet)(void *)GetProcAddress(m, "XInputGetState"); }
    logf_("controller support: %s", x_get ? "yes" : "PlayStation/keyboard/mouse only");

    ULONGLONG start = GetTickCount64(), next_win = 0; int was = 1; const char *what = "";
    for (;;) {
        double t = (double)(GetTickCount64() - start) / 1000.0; int now = pressed_now(&what);
        if (now && !was) { logf_("press: %s, %.1fs into the song%s", what, t, t < ignore ? " (ignored)" : ""); if (t >= ignore) break; }
        was = now;
        if (t > maxs) { logf_("stopping: MaxSeconds reached"); break; }
        if (!loop && ma_sound_at_end(&snd)) { logf_("song ended"); break; }
        if (GetTickCount64() > next_win) { HWND w = game_window(FALSE); next_win = GetTickCount64() + 1000; if (w && w != win) { win = w; log_window(w); } }
        Sleep(15);
    }
    ma_sound_set_fade_in_milliseconds(&snd, -1, 0, (ma_uint64)fade); Sleep(fade + 50);
    ma_sound_stop(&snd); ma_sound_uninit(&snd); ma_engine_uninit(&eng); if (ec.pContext) ma_context_uninit(&ctx);
    logf_("song stopped");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID x) {
    (void)x;
    if (why == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL); if (t) CloseHandle(t); }
    return TRUE;
}
