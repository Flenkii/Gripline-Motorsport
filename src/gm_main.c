/* Gripline Motorsport - Forza Motorsport 5 (Xbox One 1.0.0.20) on Azimuth.
   An Extra Options plugin: mods\Forza Motorsport 5\Gripline Motorsport\plugins\GriplineMotorsport.dll.

   Cockpit steering wheel 1:1 with the real wheel. FM5 keeps the cockpit wheel angle in radians at
   car+0x4d5c (wheel input * rotation/2, rotation from the device), clamped to +-pi/2, and the driver
   animation reads (car+0x4d64 + car+0x4d5c) / (pi/2). The clamp and the divisor are pointed at our own
   constant rotation/2, and every car's leftRightTurn.gr2 gets a wheel curve up to +-rotation/2
   (gm_cockpit.c, made once into this mod's media folder, which Extra Options mounts over game:\media). */
#include "gm.h"
#include "gm_ui.h"

#define FM5_IMAGE_SIZE 0x279d000u
#define GETTER_RVA 0x17e550u /* vmovss xmm0,[rcx+4d64]; vaddss xmm1,xmm0,[rcx+4d5c]; vdivss xmm0,xmm1,[rip+d] */
#define CLAMP_RVA 0x17885au  /* wheel (input types 1/2): vmovss xmm7,[rip+d] = pi/2, clamp to +-xmm7 */
#define CLAMP3_RVA 0x1786b6u /* input type 3: target = input * xmm7, same clamp */

static wchar_t mod_dir[PATH_CAPACITY], log_path[PATH_CAPACITY], ini_path[PATH_CAPACITY];

/* ------------------------------------------------------------------ small helpers */

void memory_copy(void *destination, const void *source, size_t size) {
    unsigned char *d = destination;
    const unsigned char *s = source;
    if (d < s) {
        for (size_t i = 0; i < size; ++i) d[i] = s[i];
    } else {
        for (size_t i = size; i; --i) d[i - 1] = s[i - 1];
    }
}

int memory_equal(const void *left, const void *right, size_t size) {
    const unsigned char *a = left, *b = right;
    for (size_t i = 0; i < size; ++i)
        if (a[i] != b[i]) return 0;
    return 1;
}

size_t text_length(const char *text) {
    size_t n = 0;
    while (text[n]) ++n;
    return n;
}

static size_t wtext_length(const wchar_t *s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

static int wappend(wchar_t *out, const wchar_t *tail) {
    size_t n = wtext_length(out), t = wtext_length(tail);
    if (n + t + 1 >= PATH_CAPACITY) return 0;
    memory_copy(out + n, tail, (t + 1) * 2);
    return 1;
}

/* folder of a file path, with the trailing backslash */
static void cut_to_folder(wchar_t *path) {
    size_t n = wtext_length(path);
    while (n && path[n - 1] != L'\\') --n;
    path[n] = 0;
}

void log_append(const char *message) {
    if (!log_path[0]) return;
    HANDLE h = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written;
    WriteFile(h, message, (DWORD)text_length(message), &written, NULL);
    CloseHandle(h);
}

void log_append_value(const char *label, int value) {
    char line[160];
    size_t n = 0;
    for (; label[n] && n < 120; ++n) line[n] = label[n];
    unsigned v = value < 0 ? (unsigned)-value : (unsigned)value;
    if (value < 0) line[n++] = '-';
    char rev[12];
    int i = 0;
    do {
        rev[i++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (i) line[n++] = rev[--i];
    line[n++] = '\r';
    line[n++] = '\n';
    line[n] = 0;
    log_append(line);
}

/* ------------------------------------------------------------------ settings */

typedef struct {
    int steering;   /* [Cockpit] SteeringAnimation: wheel turns 1:1 */
    int hide_hands; /* [Cockpit] HideHands */
    int rotation;   /* Azimuth launcher wheel_rotation (data\azimuth.ini) */
} Settings;

static void read_settings(Settings *s, wchar_t *game_folder) {
    static wchar_t az[PATH_CAPACITY];
    wchar_t *ini = ini_path;
    ini[0] = 0;
    wappend(ini, mod_dir);
    wappend(ini, L"Gripline_Motorsport.ini");
    if (GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) {
        static const char text[] =
            "; Gripline Motorsport settings - also in the game: F8\r\n"
            "[Cockpit]\r\n"
            "; 1 = the in-game steering wheel turns 1:1 with your real wheel (rotation from the Azimuth launcher)\r\n"
            "SteeringAnimation=1\r\n"
            "; 1 = hide the driver's hands and arms in the cockpit\r\n"
            "HideHands=1\r\n"
            "[Display]\r\n"
            "; 1 = Gripline cards at the top right of the picture\r\n"
            "Cards=1\r\n"
            "; colour of cards and menu: 0 red, 1 orange, 2 blue, 3 green, 4 white, 5 purple, 6 yellow,\r\n"
            ";   7 pink, 8 black, 9 rainbow\r\n"
            "Accent=0\r\n"
            "; 1 = menu, cards and telemetry in German (default English)\r\n"
            "German=0\r\n";
        HANDLE f = CreateFileW(ini, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w;
            WriteFile(f, text, sizeof(text) - 1, &w, NULL);
            CloseHandle(f);
        }
    }
    s->steering = (int)GetPrivateProfileIntW(L"Cockpit", L"SteeringAnimation", 1, ini) != 0;
    s->hide_hands = (int)GetPrivateProfileIntW(L"Cockpit", L"HideHands", 1, ini) != 0;
    /* Azimuth's own settings: next to azimuth.exe in data\azimuth.ini */
    GetModuleFileNameW(NULL, az, PATH_CAPACITY - 32);
    cut_to_folder(az);
    wappend(az, L"data\\azimuth.ini");
    int rotation = (int)GetPrivateProfileIntW(L"launcher", L"wheel_rotation", 900, az);
    s->rotation = rotation < 180 ? 180 : (rotation > 2520 ? 2520 : rotation);
    game_folder[0] = 0;
    GetPrivateProfileStringW(L"title-7b35d917", L"folder", L"", game_folder, PATH_CAPACITY - 32, az);
}

/* ------------------------------------------------------------------ game patch */

void *gm_alloc_near(uint64_t base) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uint64_t g = si.dwAllocationGranularity;
    for (uint64_t d = g; d < 0x70000000ull; d += g) {
        void *p = VirtualAlloc((void *)(uintptr_t)((base - d) & ~(g - 1)), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (p) return p;
        p = VirtualAlloc((void *)(uintptr_t)((base + FM5_IMAGE_SIZE + d) & ~(g - 1)), 0x1000, MEM_COMMIT | MEM_RESERVE,
                         PAGE_READWRITE);
        if (p) return p;
    }
    return NULL;
}

static int redirect(uint8_t *ins, int len, void *target) {
    int64_t d = (int64_t)(uintptr_t)target - (int64_t)(uintptr_t)(ins + len);
    if (d > 0x7fffffffll || d < -0x80000000ll) return 0;
    DWORD old;
    if (!VirtualProtect(ins + len - 4, 4, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(volatile int32_t *)(ins + len - 4) = (int32_t)d;
    VirtualProtect(ins + len - 4, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), ins, len);
    return 1;
}

static int is_half_pi(const uint8_t *ins, int len) {
    const float *f = (const float *)(ins + len + *(const int32_t *)(ins + len - 4));
    return *f > 1.5707f && *f < 1.5709f;
}

static int patch_steering(uint8_t *base, int rotation) {
    static const uint8_t getter[] = {0xc5, 0xfa, 0x10, 0x81, 0x64, 0x4d, 0, 0, 0xc5, 0xfa,
                                     0x58, 0x89, 0x5c, 0x4d, 0,    0,    0xc5, 0xf2, 0x5e, 0x05};
    static const uint8_t clamp[] = {0xc5, 0xfa, 0x10, 0x3d};
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(base + GETTER_RVA, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT ||
        !memory_equal(base + GETTER_RVA, getter, sizeof getter) || !memory_equal(base + CLAMP_RVA, clamp, 4) ||
        !memory_equal(base + CLAMP3_RVA, clamp, 4)) {
        log_append("REFUSED: FM5 code bytes differ - steering not changed.\r\n");
        return 0;
    }
    if (!is_half_pi(base + GETTER_RVA + 16, 8) || !is_half_pi(base + CLAMP_RVA, 8) || !is_half_pi(base + CLAMP3_RVA, 8)) {
        log_append("REFUSED: steering already changed (another copy of Gripline in the mods folder?).\r\n");
        return 0;
    }
    float *half = gm_alloc_near((uint64_t)(uintptr_t)base);
    if (!half) {
        log_append("REFUSED: no memory near the game.\r\n");
        return 0;
    }
    half[0] = (float)(rotation * 0.5 * 3.14159265358979 / 180.0);
    DWORD old;
    VirtualProtect(half, 0x1000, PAGE_READONLY, &old);
    if (!redirect(base + CLAMP_RVA, 8, half) || !redirect(base + CLAMP3_RVA, 8, half) ||
        !redirect(base + GETTER_RVA + 16, 8, half)) {
        log_append("FAILED: could not change the steering code.\r\n");
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ Extra Options entry */

static const char *steering_up(uint8_t *base, const Settings *s, const wchar_t *game_folder, GmState *gs) {
    static wchar_t game_media[PATH_CAPACITY], out_media[PATH_CAPACITY];
    if (!game_folder[0]) return "FM5 folder not found in data\\azimuth.ini";
    game_media[0] = 0;
    wappend(game_media, game_folder);
    wappend(game_media, L"\\Mount\\media");
    out_media[0] = 0;
    wappend(out_media, mod_dir);
    wappend(out_media, L"media");
    if (!s->steering) {
        gm_files_off(game_media, out_media, s->hide_hands);
        return "steering animation off (F8 menu / Gripline_Motorsport.ini)";
    }
    int made = gm_make_files(game_media, out_media, s->rotation, s->hide_hands, &gs->cars);
    if (!made) return "steering animation files could not be made";
    gs->files_new = made == 2;
    if (!patch_steering(base, s->rotation)) return "FM5 code could not be changed";
    gs->steering_active = 1;
    return NULL;
}

__declspec(dllexport) int FM5PluginInitialize(const uint8_t *ctx) {
    log_append("Gripline Motorsport " GM_VERSION " - Forza Motorsport 5\r\n");
    if (!ctx || *(const uint32_t *)(ctx + 0xc) != FM5_IMAGE_SIZE || !*(const uint64_t *)(ctx + 0x10)) {
        log_append("REFUSED: not Forza Motorsport 5 1.0.0.20.\r\n");
        return 1;
    }
    uint8_t *base = (uint8_t *)(uintptr_t) * (const uint64_t *)(ctx + 0x10);
    static wchar_t game_folder[PATH_CAPACITY];
    Settings s;
    read_settings(&s, game_folder);
    log_append_value("SETTINGS: steering animation ", s.steering);
    log_append_value("SETTINGS: hide hands ", s.hide_hands);
    log_append_value("SETTINGS: wheel rotation (Azimuth launcher) ", s.rotation);
    static GmState gs;
    gs.ini = ini_path;
    gs.steering_setting = s.steering;
    gs.hands_setting = s.hide_hands;
    gs.rotation = s.rotation;
    gs.steering_why = steering_up(base, &s, game_folder, &gs);
    if (gs.steering_why) {
        log_append("NOT ACTIVE: cockpit wheel 1:1 - ");
        log_append(gs.steering_why);
        log_append("\r\n");
    } else {
        log_append_value("OK: cockpit wheel 1:1, degrees: ", s.rotation);
    }
    gm_menu_start(&gs);
    gm_car_start(base);
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        /* ...\Gripline Motorsport\plugins\GriplineMotorsport.dll -> mod_dir = ...\Gripline Motorsport\ */
        GetModuleFileNameW(instance, mod_dir, PATH_CAPACITY - 64);
        cut_to_folder(mod_dir);
        size_t n = wtext_length(mod_dir);
        if (n) mod_dir[n - 1] = 0;
        cut_to_folder(mod_dir);
        log_path[0] = 0;
        wappend(log_path, mod_dir);
        wappend(log_path, L"Gripline_Motorsport.log");
        DeleteFileW(log_path); /* one log per start */
    }
    return TRUE;
}
