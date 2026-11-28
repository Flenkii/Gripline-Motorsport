/* Gripline Motorsport - drive FM5 with the keyboard.

   Azimuth hands controllers to the game through Windows.Gaming.Input. Gripline adds one more
   gamepad to Azimuth's list (the same way Gripline does it for FH2 as a plugin): the real
   IGamepadStatics' get_Gamepads is pointed for a moment at a list holding the Gripline pad, and
   Azimuth's own "enumerate the gamepads" function is run once more, so Azimuth adds it next to its
   real pads and wheels. The pad's reading comes from the keyboard (game window in front, Gripline
   menu closed). Keys follow FM5's default controller layout (Layout 1 in the game's options).

   Settings: Gripline_Motorsport.ini [Keyboard] Enabled, SteerTime, ReturnTime, PedalTime and one
   line per key in [Keys] (e.g. Throttle=W,Up). */
#include "gm.h"
#include "gm_ui.h"

typedef HRESULT(WINAPI *GetFactoryFn)(void *, const GUID *, void **);
typedef HRESULT(WINAPI *CreateStringFn)(const wchar_t *, UINT32, void **);
typedef HRESULT(WINAPI *DeleteStringFn)(void *);
typedef ULONG(WINAPI *RefFn)(void *);
#define VT(object) (*(void ***)(object))

static const GUID IID_Unknown_ = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID IID_Inspectable_ = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID IID_Agile_ = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const GUID IID_GamepadStatics_ = {0x8bbce529, 0xd49c, 0x39e9, {0x95, 0x60, 0xe4, 0x7d, 0xde, 0x96, 0xb7, 0xc8}};
static const GUID IID_Gamepad_ = {0xbc7bb43c, 0x0a69, 0x3903, {0x9e, 0x9d, 0xa5, 0x0f, 0x86, 0xa4, 0x5d, 0xe5}};

typedef struct {
    UINT64 timestamp;
    UINT32 buttons, padding;
    double left_trigger, right_trigger, lx, ly, rx, ry;
} PadReading;
_Static_assert(sizeof(PadReading) == 64, "Windows.Gaming.Input.GamepadReading");
typedef struct {
    double left, right, left_trigger, right_trigger;
} PadVibration;
typedef HRESULT(WINAPI *GetPadsFn)(void *, void **);

/* Windows.Gaming.Input.GamepadButtons */
enum {
    PAD_MENU = 1, PAD_VIEW = 2, PAD_A = 4, PAD_B = 8, PAD_X = 16, PAD_Y = 32,
    PAD_UP = 64, PAD_DOWN = 128, PAD_LEFT = 256, PAD_RIGHT = 512,
    PAD_LB = 1024, PAD_RB = 2048, PAD_LS = 4096, PAD_RS = 8192
};
enum { OUT_BUTTON, OUT_LT, OUT_RT, OUT_STEER, OUT_RS_X, OUT_RS_Y };

typedef struct {
    const wchar_t *key, *defaults;
    unsigned char out;
    int value; /* button bit, or the stick direction -1/+1 */
    unsigned char vk[4];
} Binding;

/* FM5 controller layout 1 (the default): A handbrake, B shift up, X shift down, Y rewind,
   LB clutch, RB look back, LT brake, RT gas, View camera, Menu pause, D-pad telemetry */
static Binding bindings[] = {
    {L"Throttle", L"W", OUT_RT, 0, {0}},
    {L"Brake", L"S", OUT_LT, 0, {0}},
    {L"SteerLeft", L"A", OUT_STEER, -1, {0}},
    {L"SteerRight", L"D", OUT_STEER, 1, {0}},
    {L"Handbrake", L"Space", OUT_BUTTON, PAD_A, {0}},
    {L"ShiftUp", L"E", OUT_BUTTON, PAD_B, {0}},
    {L"ShiftDown", L"Q", OUT_BUTTON, PAD_X, {0}},
    {L"Rewind", L"R", OUT_BUTTON, PAD_Y, {0}},
    {L"Clutch", L"LShift", OUT_BUTTON, PAD_LB, {0}},
    {L"LookBack", L"C", OUT_BUTTON, PAD_RB, {0}},
    {L"LookLeft", L"Num4", OUT_RS_X, -1, {0}},
    {L"LookRight", L"Num6", OUT_RS_X, 1, {0}},
    {L"Camera", L"Tab", OUT_BUTTON, PAD_VIEW, {0}},
    {L"Telemetry", L"T", OUT_BUTTON, PAD_UP, {0}},
    {L"Pause", L"Esc", OUT_BUTTON, PAD_MENU, {0}},
    {L"Confirm", L"Enter", OUT_BUTTON, PAD_A, {0}},
    {L"Back", L"Backspace", OUT_BUTTON, PAD_B, {0}},
    {L"ButtonX", L"X", OUT_BUTTON, PAD_X, {0}},
    {L"ButtonY", L"Y", OUT_BUTTON, PAD_Y, {0}},
    {L"TabLeft", L"PageUp", OUT_BUTTON, PAD_LB, {0}},
    {L"TabRight", L"PageDown", OUT_BUTTON, PAD_RB, {0}},
    {L"MenuUp", L"Up", OUT_BUTTON, PAD_UP, {0}},
    {L"MenuDown", L"Down", OUT_BUTTON, PAD_DOWN, {0}},
    {L"MenuLeft", L"Left", OUT_BUTTON, PAD_LEFT, {0}},
    {L"MenuRight", L"Right", OUT_BUTTON, PAD_RIGHT, {0}},
};

static const wchar_t *ini;
static volatile LONG enabled = 1;
static int steer_ms = 150, return_ms = 90, pedal_ms = 60;

/* ------------------------------------------------------------------ keys */

static const struct {
    const char *name;
    unsigned char vk;
} key_names[] = {
    {"SPACE", 0x20},  {"LEERTASTE", 0x20}, {"ENTER", 0x0d},    {"ESC", 0x1b},      {"TAB", 0x09},
    {"SHIFT", 0x10},  {"LSHIFT", 0xa0},    {"RSHIFT", 0xa1},   {"CTRL", 0x11},     {"STRG", 0x11},
    {"LCTRL", 0xa2},  {"RCTRL", 0xa3},     {"ALT", 0x12},      {"BACKSPACE", 0x08}, {"UP", 0x26},
    {"DOWN", 0x28},   {"LEFT", 0x25},      {"RIGHT", 0x27},    {"PAGEUP", 0x21},   {"PAGEDOWN", 0x22},
    {"HOME", 0x24},   {"END", 0x23},       {"INSERT", 0x2d},   {"DELETE", 0x2e},   {"MINUS", 0xbd},
    {"PLUS", 0xbb},   {"COMMA", 0xbc},     {"PERIOD", 0xbe},   {"MOUSE1", 0x01},   {"MOUSE2", 0x02},
    {"MOUSE3", 0x04}, {"MOUSE4", 0x05},    {"MOUSE5", 0x06},
};

static unsigned char key_code(const wchar_t *name, size_t length) {
    char upper[16];
    if (!length || length >= sizeof upper) return 0;
    for (size_t i = 0; i < length; ++i) {
        wchar_t c = name[i];
        if (c >= L'a' && c <= L'z') c = (wchar_t)(c - 32);
        if (c > 127) return 0;
        upper[i] = (char)c;
    }
    upper[length] = 0;
    if (length == 1 && ((upper[0] >= 'A' && upper[0] <= 'Z') || (upper[0] >= '0' && upper[0] <= '9')))
        return (unsigned char)upper[0];
    if (upper[0] == 'F' && length >= 2 && length <= 3) {
        int n = 0;
        for (size_t i = 1; i < length; ++i) {
            if (upper[i] < '0' || upper[i] > '9') return 0;
            n = n * 10 + upper[i] - '0';
        }
        return n >= 1 && n <= 12 ? (unsigned char)(0x70 + n - 1) : 0;
    }
    if (length == 4 && upper[0] == 'N' && upper[1] == 'U' && upper[2] == 'M' && upper[3] >= '0' && upper[3] <= '9')
        return (unsigned char)(0x60 + upper[3] - '0');
    for (unsigned i = 0; i < ARRAY_COUNT(key_names); ++i) {
        const char *k = key_names[i].name;
        unsigned j = 0;
        while (k[j] && k[j] == upper[j]) ++j;
        if (!k[j] && !upper[j]) return key_names[i].vk;
    }
    return 0;
}

static void parse_keys(Binding *b, const wchar_t *text) {
    unsigned count = 0;
    for (unsigned k = 0; k < 4; ++k) b->vk[k] = 0;
    while (*text && count < 4) {
        while (*text == L' ' || *text == L',' || *text == L';') ++text;
        const wchar_t *start = text;
        while (*text && *text != L',' && *text != L' ' && *text != L';') ++text;
        unsigned char vk = key_code(start, (size_t)(text - start));
        if (vk) b->vk[count++] = vk;
    }
}

static void load_keys(void) {
    if (GetPrivateProfileIntW(L"Keyboard", L"Enabled", -1, ini) == (UINT)-1) {
        WritePrivateProfileStringW(L"Keyboard", L"Enabled", L"1", ini);
        WritePrivateProfileStringW(L"Keyboard", L"SteerTime", L"150", ini);
        WritePrivateProfileStringW(L"Keyboard", L"ReturnTime", L"90", ini);
        WritePrivateProfileStringW(L"Keyboard", L"PedalTime", L"60", ini);
    }
    enabled = GetPrivateProfileIntW(L"Keyboard", L"Enabled", 1, ini) != 0;
    steer_ms = (int)GetPrivateProfileIntW(L"Keyboard", L"SteerTime", 150, ini);
    return_ms = (int)GetPrivateProfileIntW(L"Keyboard", L"ReturnTime", 90, ini);
    pedal_ms = (int)GetPrivateProfileIntW(L"Keyboard", L"PedalTime", 60, ini);
    for (unsigned i = 0; i < ARRAY_COUNT(bindings); ++i) {
        wchar_t text[64];
        GetPrivateProfileStringW(L"Keys", bindings[i].key, L"", text, 64, ini);
        if (!text[0]) {
            WritePrivateProfileStringW(L"Keys", bindings[i].key, bindings[i].defaults, ini);
            parse_keys(&bindings[i], bindings[i].defaults);
        } else {
            parse_keys(&bindings[i], text);
        }
    }
}

int gm_keyboard_enabled(void) {
    return enabled;
}
void gm_keyboard_set_enabled(int on) {
    InterlockedExchange(&enabled, on ? 1 : 0);
}

static double approach(double current, double target, double dt, int attack_ms, int release_ms) {
    int toward_zero = target == 0.0 || (current > 0.0 && target < current) || (current < 0.0 && target > current);
    int ms = toward_zero ? release_ms : attack_ms;
    if (ms <= 0) return target;
    double step = dt * 1000.0 / ms;
    if (current < target) current = current + step > target ? target : current + step;
    else if (current > target) current = current - step < target ? target : current - step;
    return current;
}

static struct {
    LARGE_INTEGER last;
    double steer, gas, brake;
} kb;

static void keyboard_reading(PadReading *r) {
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    double dt = kb.last.QuadPart ? (double)(now.QuadPart - kb.last.QuadPart) / (double)freq.QuadPart : 0.0;
    if (dt < 0.0 || dt > 0.25) dt = 0.0;
    kb.last = now;
    HWND game = gm_ui_game_window();
    int focused = enabled && game && GetForegroundWindow() == game;
    double steer = 0.0, gas = 0.0, brake = 0.0;
    for (unsigned i = 0; i < ARRAY_COUNT(bindings); ++i) {
        const Binding *b = &bindings[i];
        int pressed = 0;
        for (unsigned k = 0; focused && k < 4 && b->vk[k] && !pressed; ++k) pressed = gm_menu_key_down(b->vk[k]);
        if (!pressed) continue;
        switch (b->out) {
        case OUT_BUTTON: r->buttons |= (UINT32)b->value; break;
        case OUT_LT: brake = 1.0; break;
        case OUT_RT: gas = 1.0; break;
        case OUT_STEER: steer += b->value; break;
        case OUT_RS_X: r->rx = b->value; break;
        case OUT_RS_Y: r->ry = b->value; break;
        }
    }
    kb.steer = approach(kb.steer, steer > 1 ? 1 : steer < -1 ? -1 : steer, dt, steer_ms, return_ms);
    kb.gas = approach(kb.gas, gas, dt, pedal_ms, pedal_ms / 2);
    kb.brake = approach(kb.brake, brake, dt, pedal_ms, pedal_ms / 2);
    r->lx = kb.steer;
    r->right_trigger = kb.gas;
    r->left_trigger = kb.brake;
}

/* ------------------------------------------------------------------ the Gripline gamepad (WinRT objects) */

static CreateStringFn create_string;
static int guid_eq(const GUID *a, const GUID *b) {
    return a && b && memory_equal(a, b, sizeof(GUID));
}
static ULONG WINAPI addref(void *self) {
    (void)self;
    return 2;
}
static ULONG WINAPI release(void *self) {
    (void)self;
    return 1;
}
static HRESULT WINAPI no_iids(void *self, ULONG *count, GUID **iids) {
    (void)self;
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI trust_level(void *self, int *level) {
    (void)self;
    if (level) *level = 0;
    return S_OK;
}
static HRESULT WINAPI pad_class_name(void *self, void **name) {
    (void)self;
    if (!name) return E_POINTER;
    *name = NULL;
    return create_string ? create_string(L"Windows.Gaming.Input.Gamepad", 28, name) : S_OK;
}

static struct {
    void **vtbl;
} pad;
static PadVibration vibration;

static HRESULT WINAPI pad_qi(void *self, const GUID *iid, void **out) {
    if (!out) return E_POINTER;
    if (guid_eq(iid, &IID_Unknown_) || guid_eq(iid, &IID_Inspectable_) || guid_eq(iid, &IID_Agile_) ||
        guid_eq(iid, &IID_Gamepad_)) {
        *out = self;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI pad_get_vibration(void *self, PadVibration *out) {
    (void)self;
    if (!out) return E_POINTER;
    *out = vibration;
    return S_OK;
}
static HRESULT WINAPI pad_put_vibration(void *self, const PadVibration *value) {
    (void)self;
    if (value) vibration = *value;
    return S_OK;
}
static SRWLOCK read_lock = SRWLOCK_INIT;
static HRESULT WINAPI pad_reading(void *self, PadReading *out) {
    (void)self;
    if (!out) return E_POINTER;
    static volatile LONG reported;
    if (!InterlockedExchange(&reported, 1)) log_append("KEYBOARD: Azimuth reads the Gripline keyboard pad.\r\n");
    PadReading r;
    for (unsigned i = 0; i < sizeof r; ++i) ((unsigned char *)&r)[i] = 0;
    AcquireSRWLockExclusive(&read_lock);
    keyboard_reading(&r);
    ReleaseSRWLockExclusive(&read_lock);
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    r.timestamp = (UINT64)((double)c.QuadPart * 1000000.0 / (double)f.QuadPart);
    *out = r;
    return S_OK;
}
static void *pad_vtbl[9] = {(void *)pad_qi,  (void *)addref,         (void *)release,
                            (void *)no_iids, (void *)pad_class_name, (void *)trust_level,
                            (void *)pad_get_vibration, (void *)pad_put_vibration, (void *)pad_reading};

/* IVectorView<Gamepad> with our one pad */
static HRESULT WINAPI view_qi(void *self, const GUID *iid, void **out) {
    if (!out) return E_POINTER;
    if (guid_eq(iid, &IID_Unknown_) || guid_eq(iid, &IID_Inspectable_) || guid_eq(iid, &IID_Agile_)) {
        *out = self;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI view_class_name(void *self, void **name) {
    (void)self;
    if (name) *name = NULL;
    return S_OK;
}
static HRESULT WINAPI view_get_at(void *self, UINT32 index, void **out) {
    (void)self;
    if (!out) return E_POINTER;
    if (index) {
        *out = NULL;
        return E_BOUNDS;
    }
    *out = &pad;
    return S_OK;
}
static HRESULT WINAPI view_size(void *self, UINT32 *out) {
    (void)self;
    if (!out) return E_POINTER;
    *out = 1;
    return S_OK;
}
static HRESULT WINAPI view_index_of(void *self, void *value, UINT32 *index, BOOLEAN *found) {
    (void)self;
    if (!index || !found) return E_POINTER;
    *found = value == (void *)&pad;
    *index = 0;
    return S_OK;
}
static HRESULT WINAPI view_get_many(void *self, UINT32 start, UINT32 capacity, void **items, UINT32 *actual) {
    (void)self;
    if (!actual) return E_POINTER;
    *actual = 0;
    if (start == 0 && capacity >= 1 && items) {
        items[0] = &pad;
        *actual = 1;
    }
    return S_OK;
}
static void *view_vtbl[10] = {(void *)view_qi,     (void *)addref,    (void *)release,       (void *)no_iids,
                              (void *)view_class_name, (void *)trust_level, (void *)view_get_at, (void *)view_size,
                              (void *)view_index_of, (void *)view_get_many};
static struct {
    void **vtbl;
} view = {view_vtbl};

static HRESULT WINAPI our_get_gamepads(void *self, void **out) {
    (void)self;
    if (!out) return E_POINTER;
    *out = &view;
    return S_OK;
}

/* ------------------------------------------------------------------ into Azimuth's list */

static int32_t rel32(const unsigned char *at) {
    return (int32_t)((uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24);
}

/* Azimuth's start-up: lea rcx,"Windows.Gaming.Input.Gamepad" ... mov [global],rax; call enumerate, where
   enumerate reads that global and calls get_Gamepads (vtable slot 10). Checked on Azimuth 1.0.4. */
typedef void (*EnumerateFn)(void);
static EnumerateFn find_enumerate(unsigned char *host) {
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)host;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(host + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;
    size_t size = nt->OptionalHeader.SizeOfImage;
    static const wchar_t wanted[] = L"Windows.Gaming.Input.Gamepad";
    const size_t bytes = sizeof(wanted) - sizeof(wchar_t);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        unsigned char *code = host + sec[i].VirtualAddress;
        size_t length = sec[i].Misc.VirtualSize;
        for (size_t at = 0; at + 7 < length; ++at) {
            if (code[at] != 0x48 || code[at + 1] != 0x8d || code[at + 2] != 0x0d) continue;
            unsigned char *target = code + at + 7 + rel32(code + at + 3);
            if (target < host || target + bytes > host + size) continue;
            if (!memory_equal(target, wanted, bytes)) continue;
            for (size_t m = at + 7; m + 12 < at + 0x180 && m + 12 < length; ++m) {
                if (code[m] != 0x48 || code[m + 1] != 0x89 || code[m + 2] != 0x05) continue;
                unsigned char *global = code + m + 7 + rel32(code + m + 3);
                for (size_t c = m + 7; c < m + 15 && c + 5 <= length; ++c) {
                    if (code[c] != 0xe8) continue;
                    unsigned char *fn = code + c + 5 + rel32(code + c + 1);
                    if (fn < code || fn + 0x40 > code + length) continue;
                    int reads = 0, calls = 0;
                    for (unsigned j = 0; j + 7 <= 0x40; ++j) {
                        if (fn[j] == 0x48 && fn[j + 1] == 0x8b && fn[j + 2] == 0x0d &&
                            fn + j + 7 + rel32(fn + j + 3) == global)
                            reads = 1;
                        if (reads && fn[j] == 0xff && fn[j + 1] == 0x50 && fn[j + 2] == 0x50) calls = 1;
                    }
                    if (reads && calls) return (EnumerateFn)(uintptr_t)fn;
                }
            }
        }
    }
    return NULL;
}

static int add_pad(void) {
    HMODULE combase = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!combase) return 0;
    GetFactoryFn get_factory = (GetFactoryFn)(uintptr_t)GetProcAddress(combase, "RoGetActivationFactory");
    create_string = (CreateStringFn)(uintptr_t)GetProcAddress(combase, "WindowsCreateString");
    DeleteStringFn delete_string = (DeleteStringFn)(uintptr_t)GetProcAddress(combase, "WindowsDeleteString");
    if (!get_factory || !create_string) return 0;
    EnumerateFn enumerate = find_enumerate((unsigned char *)GetModuleHandleW(NULL));
    if (!enumerate) {
        log_append("KEYBOARD: Azimuth's gamepad list not found (other Azimuth version?) - no keyboard.\r\n");
        return 0;
    }
    void *name = NULL, *real = NULL;
    if (create_string(L"Windows.Gaming.Input.Gamepad", 28, &name) < 0) return 0;
    HRESULT hr = get_factory(name, &IID_GamepadStatics_, &real);
    if (delete_string) delete_string(name);
    if (hr < 0 || !real) {
        log_append("KEYBOARD: Windows.Gaming.Input not available - no keyboard.\r\n");
        return 0;
    }
    void **slot = &VT(real)[10];
    DWORD protection, ignored;
    if (!VirtualProtect((void *)slot, sizeof(void *), PAGE_READWRITE, &protection)) return 0;
    GetPadsFn original = (GetPadsFn)*slot;
    pad.vtbl = pad_vtbl;
    InterlockedExchangePointer(slot, (void *)(uintptr_t)our_get_gamepads);
    int ok = 1;
    __try {
        enumerate(); /* Azimuth asks again and adds the Gripline pad next to its own */
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    InterlockedExchangePointer(slot, (void *)(uintptr_t)original); /* everyone else gets the real list again */
    VirtualProtect((void *)slot, sizeof(void *), protection, &ignored);
    ((RefFn)VT(real)[2])(real);
    log_append(ok ? "KEYBOARD: keyboard pad added to Azimuth's controllers.\r\n"
                  : "KEYBOARD: an exception while adding the keyboard pad.\r\n");
    return ok;
}

int gm_keyboard_start(const wchar_t *ini_path) {
    ini = ini_path;
    load_keys();
    return add_pad();
}
