/* Gripline Motorsport - cards and the menu panel over the game picture.

   A layered, click-through, topmost window lies over Azimuth's game window (the same way Gripline
   draws over FH2). Its picture is painted with GDI into a 32-bit bitmap (premultiplied alpha) and
   handed to UpdateLayeredWindow, only when something changed or fades. Nothing is shown while the
   game window is not in front. The look is Gripline Motorsport's own: graphite panels with a
   coloured edge stripe, cards at the top right, the menu on the left side. */
#include "gm.h"
#include "gm_ui.h"
#include "gm_paint.h"

#define MAX_CARDS 4
#define FADE_IN_MS 220u
#define FADE_OUT_MS 450u

typedef struct {
    wchar_t title[GM_TEXT], line[GM_TEXT];
    ULONGLONG shown, hold;
    int tone; /* GM_TONE_* */
} Card;

static SRWLOCK lock = SRWLOCK_INIT;
static Card cards[MAX_CARDS]; /* [0] = newest */
static unsigned card_count;
static volatile LONG cards_on = 1, accent = 0, dirty = 1;
static GmPanel panel; /* under lock */
static int panel_visible;
static ULONGLONG panel_opened;
static int panel_changed; /* under lock */
static GmTelePanel tele; /* under lock */
static int tele_visible;
void gm_ui_tele(const GmTelePanel *p) {
    AcquireSRWLockExclusive(&lock);
    if (p) tele = *p;
    tele_visible = p != NULL;
    ReleaseSRWLockExclusive(&lock);
    InterlockedExchange(&dirty, 1);
}
static int german_cards;
void gm_ui_set_german(int on) {
    german_cards = on;
}
static HWND game_window;


void gm_ui_set_cards(int on) {
    InterlockedExchange(&cards_on, on ? 1 : 0);
    InterlockedExchange(&dirty, 1);
}
void gm_ui_set_accent(int index) {
    InterlockedExchange(&accent, index >= 0 && index < GM_ACCENT_COUNT ? index : 0);
    AcquireSRWLockExclusive(&lock);
    panel_changed = 1;
    ReleaseSRWLockExclusive(&lock);
    InterlockedExchange(&dirty, 1);
}

static void wcopy(wchar_t *out, const wchar_t *in, unsigned cap) {
    unsigned n = 0;
    if (in)
        for (; in[n] && n + 1 < cap; ++n) out[n] = in[n];
    out[n] = 0;
}

void gm_ui_card(const wchar_t *title, const wchar_t *line, int tone, unsigned hold_ms) {
    AcquireSRWLockExclusive(&lock);
    if (card_count == MAX_CARDS) --card_count;
    memory_copy(&cards[1], &cards[0], sizeof(Card) * card_count);
    wcopy(cards[0].title, title, GM_TEXT);
    wcopy(cards[0].line, line, GM_TEXT);
    cards[0].shown = 0;
    cards[0].hold = hold_ms ? hold_ms : 6000;
    cards[0].tone = tone;
    ++card_count;
    ReleaseSRWLockExclusive(&lock);
    InterlockedExchange(&dirty, 1);
    /* the log gets every card */
    char text[GM_TEXT * 2 + 16];
    unsigned n = 0;
    const char head[] = "CARD: ";
    for (unsigned i = 0; head[i]; ++i) text[n++] = head[i];
    for (unsigned i = 0; title && title[i] && n < GM_TEXT; ++i) text[n++] = title[i] < 128 ? (char)title[i] : '?';
    text[n++] = ' ';
    text[n++] = '|';
    text[n++] = ' ';
    for (unsigned i = 0; line && line[i] && n < GM_TEXT * 2; ++i) text[n++] = line[i] < 128 ? (char)line[i] : '?';
    text[n++] = '\r';
    text[n++] = '\n';
    text[n] = 0;
    log_append(text);
}

void gm_ui_panel(const GmPanel *p) {
    AcquireSRWLockExclusive(&lock);
    if (p) {
        if (!panel_visible) panel_opened = GetTickCount64();
        panel = *p;
        panel_visible = 1;
        panel_changed = 1;
    } else {
        panel_visible = 0;
    }
    ReleaseSRWLockExclusive(&lock);
    InterlockedExchange(&dirty, 1);
}

HWND gm_ui_game_window(void) {
    return game_window;
}

/* ------------------------------------------------------------------ text through GDI */

typedef struct {
    GmCanvas cv;
    HDC mask_dc;
    HFONT fonts[GM_FONT_COUNT];
    int fonts_for;
} GdiCanvas;

static int gdi_measure(GmCanvas *cv, int font, const wchar_t *t, int n) {
    GdiCanvas *g = (GdiCanvas *)cv;
    SIZE s = {0, 0};
    HGDIOBJ old = SelectObject(g->mask_dc, g->fonts[font]);
    GetTextExtentPoint32W(g->mask_dc, t, n, &s);
    SelectObject(g->mask_dc, old);
    return s.cx;
}

static void gdi_render(GmCanvas *cv, int font, int x, int y, const wchar_t *t, int n) {
    GdiCanvas *g = (GdiCanvas *)cv;
    GdiFlush();
    HGDIOBJ old = SelectObject(g->mask_dc, g->fonts[font]);
    SetBkMode(g->mask_dc, TRANSPARENT);
    SetTextColor(g->mask_dc, RGB(255, 255, 255));
    ExtTextOutW(g->mask_dc, x, y, 0, NULL, t, (UINT)n, NULL);
    GdiFlush();
    SelectObject(g->mask_dc, old);
}

static void make_fonts(GdiCanvas *g, int h, int tele_size) {
    int key = h * 1000 + tele_size;
    if (g->fonts_for == key) return;
    for (int i = 0; i < GM_FONT_COUNT; ++i) {
        if (g->fonts[i]) DeleteObject(g->fonts[i]);
        float px_f = gm_font_px[i] * h / 1080.0f * GM_SIZE;
        if (i >= GM_FONT_FIRST_TELE) px_f *= tele_size / 100.0f;
        int px = (int)(px_f + 0.5f);
        g->fonts[i] = CreateFontW(-px, 0, 0, 0, gm_font_bold[i] ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                  OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                                  gm_font_bold[i] ? L"Segoe UI Semibold" : L"Segoe UI");
    }
    g->fonts_for = key;
    g->cv.tele = tele_size / 100.0f;
}

static float ease(float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

/* ------------------------------------------------------------------ window */

static BOOL CALLBACK find_game(HWND w, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
    wchar_t cls[64];
    if (GetClassNameW(w, cls, 64) && cls[0] == L'G' && cls[1] == L'M' && cls[2] == L'O') return TRUE; /* ours */
    RECT r;
    if (!GetClientRect(w, &r)) return TRUE;
    long area = (long)(r.right - r.left) * (r.bottom - r.top);
    HWND *best = (HWND *)out;
    RECT br = {0, 0, 0, 0};
    if (*best) GetClientRect(*best, &br);
    if (area >= 640L * 360 && area > (long)(br.right - br.left) * (br.bottom - br.top)) *best = w;
    return TRUE;
}

static LRESULT CALLBACK overlay_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI overlay_thread(void *unused) {
    (void)unused;
    HWND found = NULL;
    for (int tries = 0; !found; ++tries) {
        EnumWindows(find_game, (LPARAM)&found);
        if (!found) Sleep(500);
        if (tries > 1200) {
            log_append("OVERLAY: game window not found - no cards.\r\n");
            return 0;
        }
    }
    game_window = found;
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    for (unsigned i = 0; i < sizeof wc; ++i) ((unsigned char *)&wc)[i] = 0;
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = overlay_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"GMOverlay";
    RegisterClassExW(&wc);
    HWND win = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                               L"GMOverlay", L"Gripline Motorsport", WS_POPUP, 0, 0, 1, 1, NULL, NULL, inst, NULL);
    if (!win) {
        log_append("OVERLAY: could not create the card window - no cards.\r\n");
        return 0;
    }
    log_append("OVERLAY: cards ready (window over the game picture).\r\n");
    gm_ui_window_ready();
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen), mask_dc = CreateCompatibleDC(screen);
    ReleaseDC(NULL, screen);
    HBITMAP bmp = NULL, mask_bmp = NULL;
    static GdiCanvas g;
    GmCanvas *cv = &g.cv;
    g.mask_dc = mask_dc;
    cv->measure = gdi_measure;
    cv->render = gdi_render;
    unsigned char *panel_px = NULL; /* the menu, painted once per change (it is the slow part) */
    int panel_painted = 0, panel_left = 0;
    int visible = 0;
    POINT placed = {-99999, -99999};
    ULONGLONG last_paint = 0;
    static Card list[MAX_CARDS];
    static GmPanel pan;
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        Sleep(16);
        if (!IsWindow(game_window)) break;
        ULONGLONG now = GetTickCount64();
        AcquireSRWLockExclusive(&lock);
        for (unsigned i = 0; i < card_count; ++i)
            if (!cards[i].shown) cards[i].shown = now;
        while (card_count && now - cards[card_count - 1].shown >= cards[card_count - 1].hold + FADE_OUT_MS) {
            --card_count;
            InterlockedExchange(&dirty, 1);
        }
        unsigned count = cards_on ? card_count : 0;
        memory_copy(list, cards, sizeof(Card) * count);
        int show_panel = panel_visible;
        if (show_panel && (panel_changed || !panel_painted)) {
            pan = panel;
            panel_painted = 0;
        }
        panel_changed = 0;
        ULONGLONG opened = panel_opened;
        static GmTelePanel tel;
        int show_tele = tele_visible;
        if (show_tele) tel = tele;
        ReleaseSRWLockExclusive(&lock);
        const GmTeleSettings *ts = gm_tele_settings();
        /* the menu on the right side wins over telemetry placed there */
        if (show_panel && ts->position >= GM_TELE_RIGHT_MIDDLE) show_tele = 0;
        HWND top = GetForegroundWindow();
        int focused = top == game_window;
        if ((!count && !show_panel && !show_tele) || !focused || IsIconic(game_window)) {
            if (visible) ShowWindow(win, SW_HIDE);
            visible = 0;
            continue;
        }
        RECT client;
        POINT origin = {0, 0};
        if (!GetClientRect(game_window, &client) || !ClientToScreen(game_window, &origin)) continue;
        int w = client.right, h = client.bottom;
        if (w < 320 || h < 240) continue;
        /* fades: every frame; only the time bars running: 12 pictures a second */
        int animating = 0, ticking = count > 0;
        for (unsigned i = 0; i < count; ++i) {
            ULONGLONG age = now - list[i].shown;
            if (age < FADE_IN_MS || age > list[i].hold) animating = 1;
        }
        int panel_moving = show_panel && now - opened < 260;
        int rainbow = accent == GM_ACCENT_RAINBOW;
        if (rainbow) ticking = ticking || show_panel; /* the colour moves: about 12 pictures a second */
        if (panel_moving) animating = 1;
        if (w != cv->w || h != cv->h) {
            if (bmp) DeleteObject(bmp);
            if (mask_bmp) DeleteObject(mask_bmp);
            BITMAPINFO bi;
            for (unsigned i = 0; i < sizeof bi; ++i) ((unsigned char *)&bi)[i] = 0;
            bi.bmiHeader.biSize = sizeof bi.bmiHeader;
            bi.bmiHeader.biWidth = w;
            bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            void *bits = NULL, *mbits = NULL;
            bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
            mask_bmp = CreateDIBSection(mask_dc, &bi, DIB_RGB_COLORS, &mbits, NULL, 0);
            if (!bmp || !mask_bmp) {
                log_append("OVERLAY: out of memory for the picture - no cards.\r\n");
                break;
            }
            SelectObject(dc, bmp);
            SelectObject(mask_dc, mask_bmp);
            if (panel_px) HeapFree(GetProcessHeap(), 0, panel_px);
            panel_px = HeapAlloc(GetProcessHeap(), 0, (size_t)w * h * 4);
            if (!panel_px) {
                log_append("OVERLAY: out of memory for the menu - no cards.\r\n");
                break;
            }
            cv->px = bits;
            cv->mask = mbits;
            cv->w = w;
            cv->h = h;
            cv->s = (float)h / 1080.0f * GM_SIZE;
            panel_painted = 0;
            InterlockedExchange(&dirty, 1);
        }
        make_fonts(&g, h, ts->size);
        int due = ticking && now - last_paint >= 80;
        if (!InterlockedExchange(&dirty, 0) && !animating && !due && visible) {
            /* nothing new: only follow the game window if it moved */
            if (origin.x != placed.x || origin.y != placed.y) {
                SetWindowPos(win, HWND_TOPMOST, origin.x, origin.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
                placed = origin;
            }
            continue;
        }
        if (rainbow && now - last_paint >= 80) panel_painted = 0;
        last_paint = now;
        gm_paint_set_time(now);
        size_t bytes = (size_t)w * h * 4;
        unsigned char *p = cv->px;
        float s = cv->s;
        if (show_panel) {
            float t = ease((float)(now - opened) / 240.0f);
            if (panel_moving || !panel_painted) {
                for (size_t i = 0; i < bytes; ++i) p[i] = 0;
                panel_left = gm_paint_panel(cv, &pan, t, 1.0f - t, (int)accent);
                if (!panel_moving) {
                    memory_copy(panel_px, p, bytes);
                    panel_painted = 1;
                }
            } else {
                memory_copy(p, panel_px, bytes);
            }
        } else {
            for (size_t i = 0; i < bytes; ++i) p[i] = 0;
            panel_painted = 0;
        }
        if (show_tele) gm_paint_tele(cv, &tel, 1.0f, (int)accent, ts->position, ts->opacity, ts->size);
        int x_right = show_panel ? panel_left - (int)(24 * s) : w - (int)(28 * s);
        int y = (int)(28 * s);
        for (unsigned i = 0; i < count; ++i) {
            ULONGLONG age = now - list[i].shown;
            float a = 1.0f, slide = 0.0f;
            if (age < FADE_IN_MS) {
                float t = ease((float)age / FADE_IN_MS);
                a = t;
                slide = 1.0f - t;
            } else if (age > list[i].hold) {
                float t = (float)(age - list[i].hold) / FADE_OUT_MS;
                a = 1.0f - (t > 1 ? 1 : t);
            }
            float remain = age >= list[i].hold ? 0.0f : 1.0f - (float)age / (float)list[i].hold;
            int ch = gm_paint_card(cv, list[i].title, list[i].line, list[i].tone, x_right, y, a, slide, remain, (int)accent,
                                   german_cards);
            y += ch + (int)(12 * s);
        }
        GdiFlush();
        POINT src = {0, 0};
        SIZE size = {w, h};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(win, NULL, &origin, &size, dc, &src, 0, &blend, ULW_ALPHA);
        placed = origin;
        if (!visible) {
            SetWindowPos(win, HWND_TOPMOST, origin.x, origin.y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            visible = 1;
        }
    }
    log_append("OVERLAY: game window closed.\r\n");
    return 0;
}

void gm_ui_start(void) {
    HANDLE t = CreateThread(NULL, 0, overlay_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else log_append("OVERLAY: could not start - no cards.\r\n");
}
