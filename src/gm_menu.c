/* Gripline Motorsport - F8 menu and start cards.

   F8 opens the menu on the left of the picture. Up/Down choose a row, Left/Right (or Enter) change
   the value, Esc, Backspace or F8 close it. While it is open, Azimuth gets no key from the
   keyboard: azimuth.exe's imports of GetAsyncKeyState/GetKeyState are pointed at ours, which answer
   "not pressed" (keys still held when the menu closes stay away from the game until released).
   Settings are saved into Gripline_Motorsport.ini at once. */
#include "gm.h"
#include "gm_ui.h"

typedef SHORT(WINAPI *KeyFn)(int);
static KeyFn real_async, real_key;
static volatile LONG menu_open;
static volatile LONG swallowed[256];
static GmState st;
static int german;

/* ------------------------------------------------------------------ keyboard block */

static SHORT WINAPI hook_async(int vk) {
    if (menu_open) return 0;
    SHORT r = real_async(vk);
    if ((unsigned)vk < 256 && swallowed[vk]) {
        if (r & 0x8000) return 0;
        InterlockedExchange(&swallowed[vk], 0);
    }
    return r;
}

static SHORT WINAPI hook_key(int vk) {
    if (menu_open) return 0;
    SHORT r = real_key(vk);
    if ((unsigned)vk < 256 && swallowed[vk]) {
        if (r & 0x8000) return 0;
    }
    return r;
}

static void **import_slot(unsigned char *image, const char *dll, const char *name) {
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)image;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(image + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return NULL;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(image + dir.VirtualAddress); d->Name; ++d) {
        const char *n = (const char *)(image + d->Name);
        int same = 1;
        for (unsigned i = 0; same && (dll[i] || n[i]); ++i) {
            char a = dll[i], b = n[i];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            same = a == b;
        }
        if (!same || !d->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA64 *names = (IMAGE_THUNK_DATA64 *)(image + d->OriginalFirstThunk);
        void **slots = (void **)(image + d->FirstThunk);
        for (unsigned i = 0; names[i].u1.AddressOfData; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) continue;
            const char *fn = (const char *)((IMAGE_IMPORT_BY_NAME *)(image + names[i].u1.AddressOfData))->Name;
            unsigned k = 0;
            while (name[k] && fn[k] == name[k]) ++k;
            if (!name[k] && !fn[k]) return &slots[i];
        }
    }
    return NULL;
}

static int swap_slot(void **slot, void *mine) {
    DWORD old;
    if (!slot || !VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) return 0;
    InterlockedExchangePointer(slot, mine);
    VirtualProtect(slot, sizeof(void *), old, &old);
    return 1;
}

static int block_ready;
static void hook_keyboard(void) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    real_async = (KeyFn)(uintptr_t)GetProcAddress(user32, "GetAsyncKeyState");
    real_key = (KeyFn)(uintptr_t)GetProcAddress(user32, "GetKeyState");
    unsigned char *host = (unsigned char *)GetModuleHandleW(NULL);
    void **a = import_slot(host, "user32.dll", "GetAsyncKeyState");
    void **k = import_slot(host, "user32.dll", "GetKeyState");
    block_ready = real_async && real_key && swap_slot(a, (void *)hook_async);
    if (block_ready) swap_slot(k, (void *)hook_key);
    log_append(block_ready ? "MENU: keyboard kept away from Azimuth while the menu is open.\r\n"
                           : "MENU: could not hook Azimuth's keyboard - keys also reach the game in the menu.\r\n");
}

int gm_menu_key_down(int vk) {
    if (menu_open || (unsigned)vk >= 256 || !real_async) return 0;
    int held = (real_async(vk) & 0x8000) != 0;
    if (swallowed[vk]) {
        if (held) return 0;
        InterlockedExchange(&swallowed[vk], 0);
    }
    return held;
}

static int down(int vk) {
    return (real_async ? real_async(vk) : GetAsyncKeyState(vk)) & 0x8000 ? 1 : 0;
}

/* ------------------------------------------------------------------ settings */

static const wchar_t *const accent_de[] = {L"Rot", L"Orange", L"Blau", L"Grün", L"Weiß",
                                           L"Lila", L"Gelb", L"Pink", L"Schwarz", L"Regenbogen"};
static const wchar_t *const accent_en[] = {L"Red", L"Orange", L"Blue", L"Green", L"White",
                                           L"Purple", L"Yellow", L"Pink", L"Black", L"Rainbow"};
/* order in the menu (left/right) */
static const int accent_order[GM_ACCENT_COUNT] = {GM_ACCENT_RED, GM_ACCENT_ORANGE, GM_ACCENT_YELLOW, GM_ACCENT_GREEN,
                                                  GM_ACCENT_BLUE, GM_ACCENT_PURPLE, GM_ACCENT_PINK, GM_ACCENT_WHITE,
                                                  GM_ACCENT_BLACK, GM_ACCENT_RAINBOW};

static int setting_steering, setting_hands, setting_cards, setting_accent;

static void save_int(const wchar_t *section, const wchar_t *key, int value) {
    wchar_t text[16];
    int n = 0;
    unsigned v = value < 0 ? 0u : (unsigned)value;
    wchar_t rev[12];
    int r = 0;
    do {
        rev[r++] = (wchar_t)(L'0' + v % 10);
        v /= 10;
    } while (v);
    while (r) text[n++] = rev[--r];
    text[n] = 0;
    if (!WritePrivateProfileStringW(section, key, text, st.ini)) log_append("MENU: could not save the setting.\r\n");
}

static void load_settings(void) {
    setting_steering = st.steering_setting;
    setting_hands = st.hands_setting;
    setting_cards = (int)GetPrivateProfileIntW(L"Display", L"Cards", 1, st.ini) != 0;
    setting_accent = (int)GetPrivateProfileIntW(L"Display", L"Accent", 0, st.ini);
    if (setting_accent < 0 || setting_accent >= GM_ACCENT_COUNT) setting_accent = 0;
    gm_ui_set_cards(setting_cards);
    gm_ui_set_accent(setting_accent);
}

/* ------------------------------------------------------------------ menu page */

enum { ROW_TELE_PAGE = 100, ROW_TELE_PANEL, ROW_TELE_UNITS, ROW_TELE_POS, ROW_TELE_OPACITY, ROW_TELE_SIZE, ROW_BACK,
       ROW_TELE_ITEM /* + GM_TELE_* */ };
static int page; /* 0 main, 1 telemetry */
static int main_selected;
enum { ROW_STEERING, ROW_HANDS, ROW_KEYBOARD, ROW_LANGUAGE, ROW_CARDS, ROW_ACCENT, ROW_TEST, ROW_CLOSE, ROW_NONE = -1 };

static int rows_for[GM_ROWS]; /* menu row -> ROW_* */
static int selected = 0;

#define T(de, en) (german ? (de) : (en))

static void wcopy(wchar_t *out, const wchar_t *in, unsigned cap) {
    unsigned n = 0;
    for (; in[n] && n + 1 < cap; ++n) out[n] = in[n];
    out[n] = 0;
}

static void wnum(wchar_t *out, int v, const wchar_t *tail) {
    wchar_t rev[12];
    int r = 0, n = 0;
    unsigned u = v < 0 ? 0u : (unsigned)v;
    do {
        rev[r++] = (wchar_t)(L'0' + u % 10);
        u /= 10;
    } while (u);
    while (r) out[n++] = rev[--r];
    for (unsigned i = 0; tail && tail[i] && n < 40; ++i) out[n++] = tail[i];
    out[n] = 0;
}

static GmRow *add(GmPanel *p, int what, int kind, const wchar_t *label, const wchar_t *value) {
    static GmRow spare;
    if (p->count >= GM_ROWS) return &spare;
    GmRow *r = &p->rows[p->count];
    wcopy(r->label, label, 48);
    wcopy(r->value, value ? value : L"", 48);
    r->kind = kind;
    r->on = 0;
    r->swatch = -1;
    rows_for[p->count++] = what;
    return r;
}

static void add_switch(GmPanel *p, int what, const wchar_t *label, int on) {
    add(p, what, GM_ROW_SWITCH, label, on ? (german ? L"An" : L"On") : (german ? L"Aus" : L"Off"))->on = on;
}

static const wchar_t *const tele_de[GM_TELE_COUNT] = {
    L"Tempo", L"Grip / Rutschwinkel", L"Querkraft", L"Bremsen / Gas", L"Drehrate", L"Steigung",
    L"0-100-Zeit", L"Höchsttempo", L"Bestwerte", L"Viertelmeile", L"0-200-Zeit", L"Bremsweg"};
static const wchar_t *const tele_en[GM_TELE_COUNT] = {
    L"Speed", L"Grip / slip angle", L"Side force", L"Brake / throttle", L"Turn rate", L"Slope",
    L"0-60 time", L"Top speed", L"Best values", L"Quarter mile", L"0-100 mph time", L"Braking distance"};
static const wchar_t *const pos_de[GM_TELE_POS_COUNT] = {L"Links Mitte", L"Links oben", L"Links unten",
                                                         L"Rechts Mitte", L"Rechts oben", L"Rechts unten"};
static const wchar_t *const pos_en[GM_TELE_POS_COUNT] = {L"Left middle", L"Left top", L"Left bottom",
                                                         L"Right middle", L"Right top", L"Right bottom"};

static void finish(GmPanel *p, const wchar_t *esc_de, const wchar_t *esc_en);

static void build_tele(GmPanel *p) {
    const GmTeleSettings *t = gm_tele_settings();
    wchar_t v[48];
    wcopy(p->title, T(L"Live-Telemetrie", L"Live telemetry"), GM_TEXT);
    add_switch(p, ROW_TELE_PANEL, T(L"Telemetrie-Panel", L"Telemetry panel"), t->panel);
    if (!gm_tele_has_data())
        add(p, ROW_NONE, GM_ROW_WARN, T(L"Fahrdaten", L"Driving data"), T(L"erst in Cockpit-Ansicht fahren", L"drive in cockpit view first"));
    add(p, ROW_TELE_UNITS, GM_ROW_CHOICE, T(L"Einheit", L"Units"), t->imperial ? L"mph" : L"km/h");
    add(p, ROW_NONE, GM_ROW_SECTION, T(L"ANGEZEIGT", L"SHOWN"), NULL);
    for (int i = 0; i < GM_TELE_COUNT; ++i) {
        const wchar_t *name = german ? tele_de[i] : tele_en[i];
        if (t->imperial && i == GM_TELE_SPRINT) name = german ? L"0-60-mph-Zeit" : L"0-60 mph time";
        if (!t->imperial && i == GM_TELE_SPRINT200) name = german ? L"0-200-Zeit" : L"0-200 km/h time";
        else if (t->imperial && i == GM_TELE_SPRINT200) name = german ? L"0-100-mph-Zeit" : L"0-100 mph time";
        add_switch(p, ROW_TELE_ITEM + i, name, (t->show >> i) & 1);
    }
    add(p, ROW_NONE, GM_ROW_SECTION, T(L"AUSSEHEN", L"LOOK"), NULL);
    add(p, ROW_TELE_POS, GM_ROW_CHOICE, T(L"Position", L"Position"), (german ? pos_de : pos_en)[t->position]);
    wnum(v, t->opacity, L" %");
    add(p, ROW_TELE_OPACITY, GM_ROW_CHOICE, T(L"Deckkraft", L"Opacity"), v);
    wnum(v, t->size, L" %");
    add(p, ROW_TELE_SIZE, GM_ROW_CHOICE, T(L"Größe", L"Size"), v);
    add(p, ROW_BACK, GM_ROW_ACTION, T(L"Zurück", L"Back"), L"Esc");
    finish(p, L"zurück", L"back");
}

static void build(GmPanel *p) {
    for (unsigned i = 0; i < sizeof *p; ++i) ((unsigned char *)p)[i] = 0;
    if (page == 1) {
        build_tele(p);
        return;
    }
    wcopy(p->title, L"Menü", GM_TEXT);
    if (!german) wcopy(p->title, L"Menu", GM_TEXT);
    wchar_t v[48];
    add(p, ROW_NONE, GM_ROW_SECTION, L"COCKPIT", NULL);
    add_switch(p, ROW_STEERING, T(L"Lenkrad 1:1", L"Wheel 1:1"), setting_steering);
    add_switch(p, ROW_HANDS, T(L"Hände ausblenden", L"Hide hands"), setting_hands);
    add(p, ROW_NONE, GM_ROW_SECTION, T(L"STEUERUNG", L"CONTROLS"), NULL);
    add_switch(p, ROW_KEYBOARD, T(L"Tastatur fahren (WASD)", L"Keyboard driving (WASD)"), gm_keyboard_enabled());
    add(p, ROW_NONE, GM_ROW_SECTION, T(L"ANZEIGE", L"DISPLAY"), NULL);
    add(p, ROW_LANGUAGE, GM_ROW_CHOICE, T(L"Sprache", L"Language"), german ? L"Deutsch" : L"English");
    add_switch(p, ROW_CARDS, T(L"Karten", L"Cards"), setting_cards);
    add(p, ROW_ACCENT, GM_ROW_CHOICE, T(L"Farbe", L"Colour"), (german ? accent_de : accent_en)[setting_accent])->swatch =
        setting_accent;
    add(p, ROW_TEST, GM_ROW_ACTION, T(L"Testkarte zeigen", L"Show a test card"), L"Enter");
    add(p, ROW_NONE, GM_ROW_SECTION, T(L"DATEN", L"DATA"), NULL);
    add(p, ROW_TELE_PAGE, GM_ROW_ACTION, T(L"Live-Telemetrie", L"Live telemetry"), L"\x203A");
    add(p, ROW_NONE, GM_ROW_SECTION, L"STATUS", NULL);
    if (st.steering_active) {
        wnum(v, st.rotation, L"°");
        add(p, ROW_NONE, GM_ROW_INFO, T(L"Lenkrad 1:1 aktiv", L"Wheel 1:1 active"), v);
    } else {
        add(p, ROW_NONE, GM_ROW_WARN, T(L"Lenkrad 1:1", L"Wheel 1:1"), T(L"nicht aktiv", L"not active"));
    }
    wnum(v, st.cars, NULL);
    add(p, ROW_NONE, GM_ROW_INFO, T(L"Autos mit 1:1-Rad", L"Cars with 1:1 wheel"), v);
    if (setting_steering != st.steering_setting || setting_hands != st.hands_setting)
        add(p, ROW_NONE, GM_ROW_WARN, T(L"Änderung gilt", L"Change applies"), T(L"nach FM5-Neustart", L"after restarting FM5"));
    add(p, ROW_CLOSE, GM_ROW_ACTION, T(L"Schließen", L"Close"), L"F8");
    finish(p, L"schließen", L"close");
}

static void finish(GmPanel *p, const wchar_t *esc_de, const wchar_t *esc_en) {
    wcopy(p->hint, T(L"\x2191\x2193  wählen      \x2190\x2192  ändern      Esc  ", L"\x2191\x2193  select      \x2190\x2192  change      Esc  "),
          GM_TEXT);
    unsigned n0 = 0;
    while (p->hint[n0]) ++n0;
    wcopy(p->hint + n0, T(esc_de, esc_en), GM_TEXT - n0);
    /* selection on a selectable row */
    int n = (int)p->count;
    if (selected >= n) selected = n - 1;
    while (selected > 0 && rows_for[selected] == ROW_NONE) --selected;
    while (selected < n && rows_for[selected] == ROW_NONE) ++selected;
    p->selected = selected;
}

static void show(void) {
    static GmPanel p;
    build(&p);
    gm_ui_panel(&p);
}

static void move(int delta) {
    static GmPanel p;
    build(&p);
    int n = (int)p.count, s = selected;
    for (int i = 0; i < n; ++i) {
        s = (s + delta + n) % n;
        if (rows_for[s] != ROW_NONE) break;
    }
    selected = s;
    show();
}

static void change(int delta) {
    static GmPanel p;
    build(&p);
    int what = rows_for[selected];
    switch (what) {
    case ROW_STEERING:
        setting_steering = !setting_steering;
        save_int(L"Cockpit", L"SteeringAnimation", setting_steering);
        break;
    case ROW_HANDS:
        setting_hands = !setting_hands;
        save_int(L"Cockpit", L"HideHands", setting_hands);
        break;
    case ROW_KEYBOARD:
        gm_keyboard_set_enabled(!gm_keyboard_enabled());
        save_int(L"Keyboard", L"Enabled", gm_keyboard_enabled());
        break;
    case ROW_LANGUAGE:
        german = !german;
        save_int(L"Display", L"German", german);
        gm_ui_set_german(german);
        gm_tele_set_german(german);
        break;
    case ROW_CARDS:
        setting_cards = !setting_cards;
        save_int(L"Display", L"Cards", setting_cards);
        gm_ui_set_cards(setting_cards);
        break;
    case ROW_ACCENT:
    {
        int at = 0;
        while (at < GM_ACCENT_COUNT && accent_order[at] != setting_accent) ++at;
        at = (at + (delta < 0 ? GM_ACCENT_COUNT - 1 : 1)) % GM_ACCENT_COUNT;
        setting_accent = accent_order[at];
    }
        save_int(L"Display", L"Accent", setting_accent);
        gm_ui_set_accent(setting_accent);
        break;
    case ROW_TELE_PAGE:
        if (delta < 0) return;
        main_selected = selected;
        page = 1;
        selected = 0;
        break;
    case ROW_BACK:
        page = 0;
        selected = main_selected;
        break;
    case ROW_TELE_PANEL:
    case ROW_TELE_UNITS:
    case ROW_TELE_POS:
    case ROW_TELE_OPACITY:
    case ROW_TELE_SIZE: {
        GmTeleSettings t = *gm_tele_settings();
        int step = delta < 0 ? -1 : 1;
        if (what == ROW_TELE_PANEL) t.panel = !t.panel;
        if (what == ROW_TELE_UNITS) t.imperial = !t.imperial;
        if (what == ROW_TELE_POS) t.position = (t.position + step + GM_TELE_POS_COUNT) % GM_TELE_POS_COUNT;
        if (what == ROW_TELE_OPACITY) t.opacity = t.opacity + step * 10 > 100 ? 20 : t.opacity + step * 10 < 20 ? 100 : t.opacity + step * 10;
        if (what == ROW_TELE_SIZE) t.size = t.size + step * 10 > 200 ? 50 : t.size + step * 10 < 50 ? 200 : t.size + step * 10;
        gm_tele_set(&t);
        break;
    }
    case ROW_TEST:
        if (delta) return;
        gm_ui_card(T(L"Testkarte", L"Test card"), T(L"So sehen Gripline-Karten aus.", L"This is how Gripline cards look."),
                   GM_TONE_ACCENT, 4000);
        break;
    default:
        if (what >= ROW_TELE_ITEM && what < ROW_TELE_ITEM + GM_TELE_COUNT) {
            GmTeleSettings t = *gm_tele_settings();
            t.show ^= 1 << (what - ROW_TELE_ITEM);
            gm_tele_set(&t);
            break;
        }
        return;
    }
    show();
}

static void set_open(int open) {
    if (!open) {
        /* keys held now (Esc, Enter, F8) do nothing in the game until released */
        for (int vk = 1; vk < 256; ++vk)
            if (down(vk)) InterlockedExchange(&swallowed[vk], 1);
    }
    InterlockedExchange(&menu_open, open);
    if (open) show();
    else gm_ui_panel(NULL);
    log_append(open ? "MENU: open\r\n" : "MENU: closed\r\n");
}

/* ------------------------------------------------------------------ start cards + key thread */

static volatile LONG window_ready;
void gm_ui_window_ready(void) {
    InterlockedExchange(&window_ready, 1);
}

static void start_cards(void) {
    wchar_t line[GM_TEXT];
    if (st.steering_active) {
        wchar_t deg[16];
        wnum(deg, st.rotation, L"°");
        wcopy(line, T(L"Lenkrad 1:1 (", L"Wheel 1:1 ("), GM_TEXT);
        unsigned n = 0;
        while (line[n]) ++n;
        for (unsigned i = 0; deg[i] && n + 1 < GM_TEXT; ++i) line[n++] = deg[i];
        const wchar_t *tail = T(L")  \x00B7  F8 = Menü", L")  \x00B7  F8 = menu");
        for (unsigned i = 0; tail[i] && n + 1 < GM_TEXT; ++i) line[n++] = tail[i];
        line[n] = 0;
    } else {
        wcopy(line, T(L"F8 = Menü", L"F8 = menu"), GM_TEXT);
    }
    gm_ui_card(T(L"Gripline Motorsport ist aktiv", L"Gripline Motorsport is active"), line, GM_TONE_ACCENT, 10000);
    if (!st.steering_active && st.steering_setting)
        gm_ui_card(T(L"Lenkrad 1:1 nicht aktiv", L"Wheel 1:1 not active"),
                   T(L"Grund steht in Gripline_Motorsport.log", L"The reason is in Gripline_Motorsport.log"), GM_TONE_WARN,
                   14000);
    if (st.files_new)
        gm_ui_card(T(L"Lenkrad-Dateien neu erstellt", L"Wheel files were just made"),
                   T(L"Dreht das Rad noch nicht 1:1? FM5 einmal neu starten.",
                     L"Wheel not 1:1 yet? Restart FM5 once."),
                   GM_TONE_WARN, 16000);
}

static DWORD WINAPI key_thread(void *unused) {
    (void)unused;
    while (!window_ready) Sleep(200);
    Sleep(6000); /* the game's first pictures */
    start_cards();
    int was[256] = {0};
    ULONGLONG repeat_at = 0;
    int repeat_vk = 0;
    for (;;) {
        Sleep(15);
        HWND game = gm_ui_game_window();
        if (!game || !IsWindow(game)) break;
        int focused = GetForegroundWindow() == game;
        if (!focused) {
            if (menu_open) set_open(0);
            for (int i = 0; i < 256; ++i) was[i] = 0;
            continue;
        }
        static const int keys[] = {VK_F8, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_BACK};
        ULONGLONG now = GetTickCount64();
        for (unsigned k = 0; k < ARRAY_COUNT(keys); ++k) {
            int vk = keys[k], d = down(vk);
            int pressed = d && !was[vk];
            if (!d && repeat_vk == vk) repeat_vk = 0;
            if (d && was[vk] && repeat_vk == vk && now >= repeat_at) {
                pressed = 1;
                repeat_at = now + 90;
            }
            was[vk] = d;
            if (!pressed) continue;
            if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) {
                if (repeat_vk != vk) {
                    repeat_vk = vk;
                    repeat_at = now + 380;
                }
            }
            if (vk == VK_F8) {
                set_open(!menu_open);
                continue;
            }
            if (!menu_open) continue;
            switch (vk) {
            case VK_UP: move(-1); break;
            case VK_DOWN: move(1); break;
            case VK_LEFT: change(-1); break;
            case VK_RIGHT: change(1); break;
            case VK_RETURN:
                if (rows_for[selected] == ROW_CLOSE) set_open(0);
                else change(0);
                break;
            case VK_ESCAPE:
            case VK_BACK:
                if (page) {
                    page = 0;
                    selected = main_selected;
                    show();
                } else {
                    set_open(0);
                }
                break;
            }
        }
    }
    return 0;
}

void gm_menu_start(const GmState *state) {
    st = *state;
    /* English unless German is chosen in the menu ([Display] German=1) */
    german = (int)GetPrivateProfileIntW(L"Display", L"German", 0, st.ini) != 0;
    gm_ui_set_german(german);
    gm_tele_start(st.ini, german);
    load_settings();
    hook_keyboard();
    if (!gm_keyboard_start(st.ini)) log_append("KEYBOARD: keyboard driving not available.\r\n");
    gm_ui_start();
    HANDLE t = CreateThread(NULL, 0, key_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else log_append("MENU: could not start the key thread.\r\n");
}
