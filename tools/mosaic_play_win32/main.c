/* SPDX-License-Identifier: Apache-2.0 */
/* Mosaic Play — native Windows cart emulator. The same core/PPU/synth code as
 * the device target; Win32 supplies only scanout, keyboard input and waveOut. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "mosaic/ms_core.h"
#include "mosaic/ms_cart.h"
#include "mosaic/ms_build.h"

#define VIEW_SCALE 2
#define AUDIO_BLOCKS 8
#define AUDIO_MAX_FRAMES 1152
#define CART_BUDGET (4u * 1024u * 1024u)

typedef struct {
    WAVEHDR hdr;
    int16_t samples[AUDIO_MAX_FRAMES * 2];
    uint8_t prepared;
} audio_block_t;

static ms_core_t g_core;
static ms_game_t g_game;
static ms_cart_t g_cart;
static uint8_t *g_cart_bytes;
static uint16_t g_framebuffer[MS_SCREEN_W * MS_SCREEN_H];
static uint8_t g_arena[8192];
static uint32_t g_pixels[MS_SCREEN_W * MS_SCREEN_H];
static BITMAPINFO g_bmi;
static HWND g_window;
static HWAVEOUT g_wave;
static audio_block_t g_audio[AUDIO_BLOCKS];
static unsigned g_audio_next;
static uint8_t g_paused, g_ready;
static char g_path[MAX_PATH];
static uint16_t g_previous_buttons;
static LARGE_INTEGER g_qpc_step, g_next_frame;

static void show_error(const char *title, const char *text)
{
    MessageBoxA(g_window, text, title, MB_OK | MB_ICONERROR);
}

static int choose_cart(char *path, size_t cap)
{
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof ofn);
    path[0] = 0;
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_window;
    ofn.lpstrFilter = "Mosaic cartridges (*.mcart)\0*.mcart\0All files (*.*)\0*.*\0\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = (DWORD)cap;
    ofn.lpstrTitle = "Open Mosaic cart ROM";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    return GetOpenFileNameA(&ofn) ? 0 : -1;
}

/* Copy the first command-line argument without assuming paths have no spaces. */
static int command_cart(char *path, size_t cap)
{
    const char *s = GetCommandLineA();
    size_t n = 0;
    if (!s || !*s) return -1;
    if (*s == '"') { s++; while (*s && *s != '"') s++; if (*s) s++; }
    else { while (*s && *s != ' ' && *s != '\t') s++; }
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return -1;
    if (*s == '"') {
        s++;
        while (*s && *s != '"' && n + 1 < cap) path[n++] = *s++;
    } else {
        while (*s && *s != ' ' && *s != '\t' && n + 1 < cap) path[n++] = *s++;
    }
    path[n] = 0;
    return n ? 0 : -1;
}

static void audio_sink(void *user, const int16_t *stereo, int frames)
{
    (void)user;
    if (!g_wave || !stereo || frames <= 0 || frames > AUDIO_MAX_FRAMES) return;
    for (unsigned k = 0; k < AUDIO_BLOCKS; k++) {
        unsigned i = (g_audio_next + k) % AUDIO_BLOCKS;
        audio_block_t *b = &g_audio[i];
        if (b->prepared && !(b->hdr.dwFlags & WHDR_DONE)) continue;
        if (b->prepared) {
            if (waveOutUnprepareHeader(g_wave, &b->hdr, sizeof b->hdr) != MMSYSERR_NOERROR) continue;
            b->prepared = 0;
        }
        memcpy(b->samples, stereo, (size_t)frames * 2u * sizeof(int16_t));
        memset(&b->hdr, 0, sizeof b->hdr);
        b->hdr.lpData = (LPSTR)b->samples;
        b->hdr.dwBufferLength = (DWORD)((size_t)frames * 2u * sizeof(int16_t));
        if (waveOutPrepareHeader(g_wave, &b->hdr, sizeof b->hdr) != MMSYSERR_NOERROR) continue;
        b->prepared = 1;
        if (waveOutWrite(g_wave, &b->hdr, sizeof b->hdr) == MMSYSERR_NOERROR) {
            g_audio_next = (i + 1u) % AUDIO_BLOCKS;
            return;
        }
        waveOutUnprepareHeader(g_wave, &b->hdr, sizeof b->hdr);
        b->prepared = 0;
    }
    /* Audio is non-blocking and droppable: display/input timing wins on a slow PC. */
}

static void open_audio(void)
{
    WAVEFORMATEX fmt;
    memset(&fmt, 0, sizeof fmt);
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = MS_AUDIO_HZ;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = (WORD)(fmt.nChannels * fmt.wBitsPerSample / 8);
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
    if (waveOutOpen(&g_wave, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
        g_wave = NULL;
}

static void close_audio(void)
{
    if (!g_wave) return;
    waveOutReset(g_wave);
    for (unsigned i = 0; i < AUDIO_BLOCKS; i++)
        if (g_audio[i].prepared) waveOutUnprepareHeader(g_wave, &g_audio[i].hdr, sizeof g_audio[i].hdr);
    waveOutClose(g_wave);
    g_wave = NULL;
}

static int load_cart(const char *path, char *err, size_t errcap)
{
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errcap, "Cannot open cart:\n%s", path); return -1; }
    if (_fseeki64(f, 0, SEEK_END) != 0) { fclose(f); snprintf(err, errcap, "Cannot seek cart"); return -1; }
    __int64 n = _ftelli64(f);
    if (n <= 0 || n > CART_BUDGET || _fseeki64(f, 0, SEEK_SET) != 0) {
        fclose(f); snprintf(err, errcap, "Cart is empty or exceeds the 4 MB budget"); return -1;
    }
    g_cart_bytes = (uint8_t *)malloc((size_t)n);
    if (!g_cart_bytes) { fclose(f); snprintf(err, errcap, "Out of memory loading cart"); return -1; }
    if (fread(g_cart_bytes, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(g_cart_bytes); g_cart_bytes = NULL; snprintf(err, errcap, "Cart read was truncated"); return -1;
    }
    fclose(f);
    if (ms_cart_mount_budget(&g_cart, g_cart_bytes, (size_t)n, CART_BUDGET) != 0) {
        free(g_cart_bytes); g_cart_bytes = NULL; snprintf(err, errcap, "Cart validation failed (CRC, asset, or budget)"); return -1;
    }
    ms_asset_t manifest;
    ms_manifest_t m;
    if (ms_cart_find_kind(&g_cart, MS_A_MANIFEST, &manifest) != 0 ||
        ms_manifest_parse(&m, (const char *)manifest.data, manifest.size) != 0) {
        ms_cart_unmount(&g_cart); free(g_cart_bytes); g_cart_bytes = NULL;
        snprintf(err, errcap, "Cart manifest is missing or invalid"); return -1;
    }
    ms_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.mode = m.mode; cfg.qfa = m.qfa; cfg.voices = m.voices;
    cfg.audio_hz = MS_AUDIO_HZ; cfg.music_voices = m.music_voices; cfg.sfx_voices = m.sfx_voices;
    if (ms_core_init(&g_core, &cfg, g_framebuffer, g_arena, sizeof g_arena) != 0) {
        ms_cart_unmount(&g_cart); free(g_cart_bytes); g_cart_bytes = NULL;
        snprintf(err, errcap, "Mosaic core initialization failed"); return -1;
    }
    if (ms_game_load(&g_game, &g_cart, &g_core.ppu, &g_core.synth) != 0) {
        ms_core_shutdown(&g_core); ms_cart_unmount(&g_cart); free(g_cart_bytes); g_cart_bytes = NULL;
        snprintf(err, errcap, "Game load failed: %s", ms_game_error(&g_game)); return -1;
    }
    return 0;
}

static uint16_t read_buttons(void)
{
    uint16_t held = 0;
#define KEY(k, b) do { if (GetAsyncKeyState(k) & 0x8000) held |= (b); } while (0)
    KEY(VK_LEFT, MS_BTN_LEFT); KEY(VK_RIGHT, MS_BTN_RIGHT);
    KEY(VK_UP, MS_BTN_UP); KEY(VK_DOWN, MS_BTN_DOWN);
    KEY('A', MS_BTN_A); KEY('Z', MS_BTN_A); KEY('B', MS_BTN_B); KEY('X', MS_BTN_B);
    KEY(VK_RETURN, MS_BTN_START); KEY(VK_SHIFT, MS_BTN_SELECT);
#undef KEY
    return held;
}

static void paint_frame(HDC dc, const RECT *r)
{
    const int w = r->right - r->left, h = r->bottom - r->top;
    for (int i = 0; i < MS_SCREEN_W * MS_SCREEN_H; i++) {
        uint16_t c = g_framebuffer[i];
        uint32_t red = (uint32_t)((c >> 11) & 31) * 255u / 31u;
        uint32_t green = (uint32_t)((c >> 5) & 63) * 255u / 63u;
        uint32_t blue = (uint32_t)(c & 31) * 255u / 31u;
        g_pixels[i] = (red << 16) | (green << 8) | blue;
    }
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, r->left, r->top, w, h, 0, 0, MS_SCREEN_W, MS_SCREEN_H,
                  g_pixels, &g_bmi, DIB_RGB_COLORS, SRCCOPY);
}

static void save_screenshot(void)
{
    char path[MAX_PATH] = "mosaic-play.png";
    OPENFILENAMEA ofn; memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn; ofn.hwndOwner = g_window; ofn.lpstrFilter = "PNG image\0*.png\0\0";
    ofn.lpstrFile = path; ofn.nMaxFile = sizeof path; ofn.lpstrDefExt = "png";
    ofn.lpstrTitle = "Save emulator screenshot"; ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameA(&ofn)) (void)ms_write_png(path, MS_SCREEN_W, MS_SCREEN_H, g_framebuffer);
}

static void run_one_frame(void)
{
    ms_input_t input; ms_input_clear(&input);
    uint16_t held = read_buttons();
    input.held = held;
    input.pressed = (uint16_t)(held & ~g_previous_buttons);
    input.released = (uint16_t)(g_previous_buttons & ~held);
    g_previous_buttons = held;
    (void)ms_core_run_frame(&g_core, &g_game, &input);
    if (g_window) InvalidateRect(g_window, NULL, FALSE);
}

static LRESULT CALLBACK wnd(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER: {
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        if (!g_paused && g_ready && now.QuadPart >= g_next_frame.QuadPart) {
            run_one_frame();
            g_next_frame.QuadPart += g_qpc_step.QuadPart;
            if (now.QuadPart - g_next_frame.QuadPart > g_qpc_step.QuadPart * 3)
                g_next_frame.QuadPart = now.QuadPart + g_qpc_step.QuadPart;
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
        if (wp == VK_F12) { save_screenshot(); return 0; }
        if (wp == VK_SPACE) { g_paused = !g_paused; return 0; }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r;
        GetClientRect(h, &r); paint_frame(dc, &r); EndPaint(h, &ps); return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    default: return DefWindowProcA(h, msg, wp, lp);
    }
}

static int selftest(const char *path)
{
    char err[256];
    if (load_cart(path, err, sizeof err) != 0) { fprintf(stderr, "mosaic-play: %s\n", err); return 2; }
    uint64_t energy = 0;
    const int samples_per_frame = (MS_AUDIO_HZ + MS_FPS - 1) / MS_FPS;
    for (int f = 0; f < 2401; f++) {
        ms_input_t in; ms_input_clear(&in);
        (void)ms_core_run_frame(&g_core, &g_game, &in);
        for (int i = 0; i < samples_per_frame * 2; i++) energy += (uint64_t)abs(g_core.abuf[i]);
    }
    const int vm_failed = g_game.vm.error != 0;
    printf("{\"cart_bytes\":%zu,\"frames\":2401,\"stage\":%u,\"audio_energy\":%llu,\"vm_error\":%d}\n",
           g_cart.blob_size, g_game.game_stage, (unsigned long long)energy, g_game.vm.error);
    ms_game_free(&g_game); ms_core_shutdown(&g_core); ms_cart_unmount(&g_cart); free(g_cart_bytes); g_cart_bytes = NULL;
    return vm_failed ? 3 : 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    (void)previous;
    char err[256]; WAVEFORMATEX fmt; WNDCLASSA wc; MSG msg;
    int self = 0;
    char cmd[MAX_PATH];
    const char *raw = command;
    while (raw && (*raw == ' ' || *raw == '\t')) raw++;
    if (raw && !strncmp(raw, "--selftest", 10) && (raw[10] == 0 || raw[10] == ' ' || raw[10] == '\t')) {
        self = 1; raw += 10; while (*raw == ' ' || *raw == '\t') raw++;
    }
    if (!raw || !*raw) {
        if (self) { fprintf(stderr, "usage: mosaic-play.exe --selftest game.mcart\n"); return 2; }
        if (choose_cart(g_path, sizeof g_path) != 0) return 0;
    } else {
        if (*raw == '"') {
            raw++; size_t n = 0; while (*raw && *raw != '"' && n + 1 < sizeof cmd) cmd[n++] = *raw++;
            cmd[n] = 0;
        } else snprintf(cmd, sizeof cmd, "%s", raw);
        snprintf(g_path, sizeof g_path, "%s", cmd);
    }
    if (self) return selftest(g_path);
    if (load_cart(g_path, err, sizeof err) != 0) { show_error("Mosaic Play", err); return 2; }
    open_audio(); ms_core_set_audio_sink(&g_core, audio_sink, NULL);
    g_ready = 1;
    memset(&g_bmi, 0, sizeof g_bmi);
    g_bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_bmi.bmiHeader.biWidth = MS_SCREEN_W; g_bmi.bmiHeader.biHeight = -MS_SCREEN_H;
    g_bmi.bmiHeader.biPlanes = 1; g_bmi.bmiHeader.biBitCount = 32; g_bmi.bmiHeader.biCompression = BI_RGB;
    memset(&wc, 0, sizeof wc); wc.lpfnWndProc = wnd; wc.hInstance = instance;
    wc.lpszClassName = "MosaicPlayWindow"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    if (!RegisterClassA(&wc)) { show_error("Mosaic Play", "Window registration failed."); return 3; }
    RECT rect = {0, 0, MS_SCREEN_W * VIEW_SCALE, MS_SCREEN_H * VIEW_SCALE};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    g_window = CreateWindowA(wc.lpszClassName, "Mosaic Play — Windows cart emulator",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, instance, NULL);
    if (!g_window) { show_error("Mosaic Play", "Window creation failed."); close_audio(); return 3; }
    ShowWindow(g_window, show);
    SetTimer(g_window, 1, 16, NULL);
    /* Paint the first frame before the timer tick so a valid cart never opens blank. */
    run_one_frame();
    while (GetMessageA(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    KillTimer(g_window, 1); close_audio();
    ms_game_free(&g_game); ms_core_shutdown(&g_core); ms_cart_unmount(&g_cart); free(g_cart_bytes);
    return (int)msg.wParam;
}
