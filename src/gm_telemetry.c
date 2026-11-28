/* Gripline Motorsport - live telemetry panel (own code, same rows as Gripline's FH2 telemetry).

   gm_tele_sample() gets the own car's world velocity (m/s), body axes and turn rate from the game
   (once its place in FM5 is known), works out speed, grip (slip angle), side and length forces,
   turn rate, slope, 0-100 / 0-200 / quarter mile / braking distance and best values. A thread builds
   the rows 20 times a second and hands them to the overlay (gm_ui_tele). Switched in the F8 menu,
   saved in Gripline_Motorsport.ini [Telemetry]. */
#include "gm.h"
#include "gm_ui.h"

static SRWLOCK lock = SRWLOCK_INIT;
static struct {
    float speed, slip, side_g, long_g, last_long, last_side, yaw, slope;
    float sprint_time, sprint_last, sprint_best, top;
    float run_time, run_dist, quarter_last, quarter_best, quarter_speed, s200_last, s200_best;
    float brake_dist, brake_last, brake_best, last_speed, max_side, max_slip;
    float last_v[3];
    int have_last, sprint_armed, quarter_armed, s200_armed, braking, real_axes;
    ULONGLONG time;
} t;

static GmTeleSettings set = {0, GM_TELE_SHOW_DEFAULT, GM_TELE_LEFT_MIDDLE, 90, 100, 1};
static const wchar_t *ini;
static int german;

const GmTeleSettings *gm_tele_settings(void) {
    return &set;
}

static void save(const wchar_t *key, int value) {
    wchar_t text[16];
    int n = 0, r = 0;
    wchar_t rev[12];
    unsigned v = value < 0 ? 0u : (unsigned)value;
    do rev[r++] = (wchar_t)(L'0' + v % 10); while ((v /= 10));
    while (r) text[n++] = rev[--r];
    text[n] = 0;
    WritePrivateProfileStringW(L"Telemetry", key, text, ini);
}

void gm_tele_set(const GmTeleSettings *s) {
    set = *s;
    save(L"Panel", set.panel);
    save(L"Show", set.show);
    save(L"Position", set.position);
    save(L"Opacity", set.opacity);
    save(L"Size", set.size);
    save(L"Imperial", set.imperial);
}

static float absf(float x) {
    return x < 0 ? -x : x;
}
static float root(float x) {
    return x <= 0 ? 0 : __builtin_sqrtf(x);
}
static float atan_deg(float x) { /* x >= 0, about 0.3 degrees exact */
    int flip = x > 1.0f;
    if (flip) x = 1.0f / x;
    float a = x * 0.785398f + 0.273f * x * (1.0f - x);
    if (flip) a = 1.570796f - a;
    return a * 57.29578f;
}
static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void gm_tele_jump(void) {
    AcquireSRWLockExclusive(&lock);
    t.have_last = 0;
    t.sprint_armed = t.quarter_armed = t.s200_armed = t.braking = 0;
    t.sprint_time = t.run_time = t.run_dist = 0.0f;
    ReleaseSRWLockExclusive(&lock);
}

void gm_tele_sample(float dt, const float velocity[3], const float accel[3], const float right[3], const float forward[3],
                    const float up[3], float yaw_rate, int real_axes) {
    if (!(dt > 0.0005f) || dt > 0.25f) return;
    float along = dot(velocity, forward), side = dot(velocity, right);
    float speed = root(dot(velocity, velocity));
    AcquireSRWLockExclusive(&lock);
    float k = dt * 6.0f;
    if (k > 1.0f) k = 1.0f;
    if (t.have_last) {
        /* world acceleration onto the body axes (also right when the axes come from the driving direction) */
        float a[3] = {(velocity[0] - t.last_v[0]) / dt, (velocity[1] - t.last_v[1]) / dt, (velocity[2] - t.last_v[2]) / dt};
        if (accel) a[0] = accel[0], a[1] = accel[1], a[2] = accel[2];
        float a_long = dot(a, forward) / 9.81f, a_side = dot(a, right) / 9.81f;
        if (absf(a_long) > 5.0f || absf(a_side) > 5.0f) a_long = a_side = 0.0f; /* rewind, reset */
        t.long_g += (a_long - t.long_g) * k;
        t.side_g += (a_side - t.side_g) * k;
    }
    t.real_axes = real_axes;
    float slip = !real_axes ? 0.0f : absf(along) > 3.0f || absf(side) > 3.0f ? atan_deg(absf(side) / (absf(along) > 0.01f ? absf(along) : 0.01f)) : 0.0f;
    t.slip += (slip - t.slip) * k;
    t.speed = t.have_last ? t.speed + (speed - t.speed) * (k * 1.5f > 1.0f ? 1.0f : k * 1.5f) : speed;
    float yaw = absf(yaw_rate) * 57.29578f;
    if (yaw > 720.0f) yaw = 720.0f;
    t.yaw += (yaw - t.yaw) * k;
    /* slope: forward against the world's up (the car's up axis tells which way world up is not needed:
       FM5 world y is up, like FH2) */
    (void)up;
    float flat = root(forward[0] * forward[0] + forward[2] * forward[2]);
    float slope = flat > 0.1f ? forward[1] / flat * 100.0f : 0.0f;
    t.slope += (slope - t.slope) * k;
    if (t.speed > t.top && t.speed < 150.0f) t.top = t.speed;
    if (speed > 5.0f) {
        if (absf(t.side_g) > t.max_side && absf(t.side_g) < 2.5f) t.max_side = absf(t.side_g);
        if (t.slip > t.max_slip) t.max_slip = t.slip;
    }
    float goal = set.imperial ? 26.8224f : 27.7778f;
    if (speed < 0.3f) {
        t.sprint_armed = 1;
        t.sprint_time = 0.0f;
    } else if (t.sprint_armed) {
        t.sprint_time += dt;
        if (speed >= goal) {
            t.sprint_last = t.sprint_time;
            if (t.sprint_best <= 0.0f || t.sprint_time < t.sprint_best) t.sprint_best = t.sprint_time;
            t.sprint_armed = 0;
        } else if (t.sprint_time > 60.0f || along < -0.5f) {
            t.sprint_armed = 0;
        }
    }
    if (speed < 0.3f) {
        t.quarter_armed = t.s200_armed = 1;
        t.run_time = t.run_dist = 0.0f;
    } else if (t.quarter_armed || t.s200_armed) {
        t.run_time += dt;
        t.run_dist += speed * dt;
        if (along < -0.5f || t.run_time > 90.0f) t.quarter_armed = t.s200_armed = 0;
        if (t.quarter_armed && t.run_dist >= 402.336f) {
            t.quarter_last = t.run_time;
            t.quarter_speed = speed;
            if (t.quarter_best <= 0.0f || t.run_time < t.quarter_best) t.quarter_best = t.run_time;
            t.quarter_armed = 0;
        }
        if (t.s200_armed && speed >= (set.imperial ? 44.704f : 55.5556f)) {
            t.s200_last = t.run_time;
            if (t.s200_best <= 0.0f || t.run_time < t.s200_best) t.s200_best = t.run_time;
            t.s200_armed = 0;
        }
    }
    if (!t.braking && t.have_last && t.last_speed >= goal && speed < goal && t.long_g < -0.3f) {
        t.braking = 1;
        t.brake_dist = 0.0f;
    } else if (t.braking) {
        t.brake_dist += speed * dt;
        if (speed > t.last_speed + 0.5f || t.brake_dist > 400.0f) t.braking = 0;
        else if (speed < 0.3f) {
            t.brake_last = t.brake_dist;
            if (t.brake_best <= 0.0f || t.brake_dist < t.brake_best) t.brake_best = t.brake_dist;
            t.braking = 0;
        }
    }
    t.last_speed = speed;
    t.last_long = along, t.last_side = side;
    t.last_v[0] = velocity[0], t.last_v[1] = velocity[1], t.last_v[2] = velocity[2];
    t.have_last = 1;
    t.time = GetTickCount64();
    ReleaseSRWLockExclusive(&lock);
}

/* ------------------------------------------------------------------ rows */

static void wput(wchar_t *out, const wchar_t *text) {
    unsigned n = 0;
    while (out[n]) ++n;
    while (*text && n + 1 < 48) out[n++] = *text++;
    out[n] = 0;
}
static void wint(wchar_t *out, int value) {
    wchar_t d[12];
    unsigned k = 0, v = value < 0 ? (unsigned)-value : (unsigned)value;
    do d[k++] = (wchar_t)(L'0' + v % 10); while ((v /= 10) && k < 12);
    unsigned n = 0;
    while (out[n]) ++n;
    if (value < 0) out[n++] = L'-';
    while (k && n + 1 < 48) out[n++] = d[--k];
    out[n] = 0;
}
static void wfix2(wchar_t *out, float v, const wchar_t *unit) {
    int h = (int)(absf(v) * 100.0f + 0.5f);
    wint(out, h / 100);
    wput(out, h % 100 < 10 ? L".0" : L".");
    wint(out, h % 100);
    wput(out, unit);
}
static void wspeed(wchar_t *out, float mps) {
    float kmh = mps * 3.6f;
    wint(out, (int)((set.imperial ? kmh / 1.609344f : kmh) + 0.5f));
    wput(out, set.imperial ? L" mph" : L" km/h");
}

static GmTeleRow *row(GmTelePanel *p, const wchar_t *label, int kind) {
    GmTeleRow *r = &p->rows[p->count < GM_TELE_ROWS ? p->count++ : GM_TELE_ROWS - 1];
    r->label[0] = r->value[0] = 0;
    wput(r->label, label);
    r->kind = kind;
    r->tone = 0;
    r->bar = 0.0f;
    return r;
}

#define T(de, en) (german ? (de) : (en))

static void sprint_text(wchar_t *v, int armed, float running, float last, float best) {
    if (armed && running > 0.0f) wfix2(v, running, L" s");
    else if (last > 0.0f) {
        wfix2(v, last, L" s");
        if (best > 0.0f && best < last - 0.005f) {
            wput(v, T(L"  (Best ", L"  (best "));
            wfix2(v, best, L" s)");
        }
    } else wput(v, T(L"aus dem Stand", L"from standstill"));
}

static int build(GmTelePanel *p, ULONGLONG now) {
    AcquireSRWLockShared(&lock);
    typeof(t) c = t;
    ReleaseSRWLockShared(&lock);
    if (!c.time || now - c.time > 500) return 0; /* not driving */
    p->count = 0;
    int m = set.show;
    GmTeleRow *r;
    if (m & (1 << GM_TELE_SPEED)) wspeed(row(p, T(L"TEMPO", L"SPEED"), GM_TELE_ROW_HERO)->value, c.speed);
    if ((m & (1 << GM_TELE_GRIP)) && c.real_axes) { /* slip needs the car's own axes */
        r = row(p, L"Grip", GM_TELE_ROW_PILL);
        r->tone = c.slip < 4.0f ? GM_TONE_GOOD : c.slip < 12.0f ? GM_TONE_WARN : GM_TONE_ERROR;
        wput(r->value, c.slip < 4.0f ? T(L"haftet", L"gripping") : c.slip < 12.0f ? T(L"rutscht ", L"sliding ") : L"Drift ");
        if (c.slip >= 4.0f) {
            wint(r->value, (int)(c.slip + 0.5f));
            wput(r->value, L"\x00b0");
        }
    }
    if (m & (1 << GM_TELE_SIDE)) {
        r = row(p, T(L"Querkraft", L"Side force"), GM_TELE_ROW_BAR);
        r->bar = c.side_g / 1.5f;
        wfix2(r->value, c.side_g, L" g");
    }
    if (m & (1 << GM_TELE_LONG)) {
        r = row(p, c.long_g < -0.03f ? T(L"Bremsen", L"Braking") : T(L"Beschleunigen", L"Accelerating"), GM_TELE_ROW_BAR);
        r->bar = c.long_g / 1.5f;
        wfix2(r->value, c.long_g, L" g");
    }
    if (m & (1 << GM_TELE_YAW)) {
        r = row(p, T(L"Drehrate", L"Turn rate"), GM_TELE_ROW_BAR);
        r->bar = c.yaw / 90.0f;
        wint(r->value, (int)(c.yaw + 0.5f));
        wput(r->value, L"\x00b0/s");
    }
    if (m & (1 << GM_TELE_SLOPE)) {
        r = row(p, c.slope >= 0 ? T(L"Steigung", L"Uphill") : T(L"Gefälle", L"Downhill"), GM_TELE_ROW_TEXT);
        wint(r->value, (int)(absf(c.slope) + 0.5f));
        wput(r->value, L" %");
    }
    if (m & (1 << GM_TELE_SPRINT))
        sprint_text(row(p, set.imperial ? L"0-60 mph" : L"0-100 km/h", GM_TELE_ROW_TEXT)->value, c.sprint_armed,
                    c.sprint_time, c.sprint_last, c.sprint_best);
    if (m & (1 << GM_TELE_SPRINT200))
        sprint_text(row(p, set.imperial ? L"0-100 mph" : L"0-200 km/h", GM_TELE_ROW_TEXT)->value, c.s200_armed,
                    c.run_time, c.s200_last, c.s200_best);
    if (m & (1 << GM_TELE_QUARTER)) {
        r = row(p, T(L"Viertelmeile", L"Quarter mile"), GM_TELE_ROW_TEXT);
        if (c.quarter_armed && c.run_time > 0.0f) {
            wfix2(r->value, c.run_time, L" s  ");
            wint(r->value, (int)(c.run_dist + 0.5f));
            wput(r->value, L" m");
        } else if (c.quarter_last > 0.0f) {
            wfix2(r->value, c.quarter_last, L" s  ");
            wspeed(r->value, c.quarter_speed);
        } else wput(r->value, T(L"aus dem Stand", L"from standstill"));
    }
    if (m & (1 << GM_TELE_BRAKING)) {
        r = row(p, set.imperial ? T(L"Bremsweg 60-0", L"Braking 60-0") : T(L"Bremsweg 100-0", L"Braking 100-0"),
                GM_TELE_ROW_TEXT);
        float d = c.braking ? c.brake_dist : c.brake_last;
        if (c.braking || c.brake_last > 0.0f) {
            wint(r->value, (int)((set.imperial ? d * 3.28084f : d) + 0.5f));
            wput(r->value, set.imperial ? L" ft" : L" m");
            if (!c.braking && c.brake_best > 0.0f && c.brake_best < c.brake_last - 0.05f) {
                wput(r->value, T(L"  (Best ", L"  (best "));
                wint(r->value, (int)((set.imperial ? c.brake_best * 3.28084f : c.brake_best) + 0.5f));
                wput(r->value, set.imperial ? L" ft)" : L" m)");
            }
        } else wput(r->value, T(L"voll bremsen", L"brake hard"));
    }
    if (m & ((1 << GM_TELE_TOP) | (1 << GM_TELE_BEST))) row(p, T(L"BESTWERTE", L"BEST VALUES"), GM_TELE_ROW_SECTION);
    if (m & (1 << GM_TELE_TOP)) wspeed(row(p, T(L"Höchsttempo", L"Top speed"), GM_TELE_ROW_INFO)->value, c.top);
    if (m & (1 << GM_TELE_BEST)) {
        wfix2(row(p, T(L"Beste Querkraft", L"Best side force"), GM_TELE_ROW_INFO)->value, c.max_side, L" g");
        if (c.real_axes) {
            r = row(p, T(L"Bester Drift", L"Best drift"), GM_TELE_ROW_INFO);
            wint(r->value, (int)(c.max_slip + 0.5f));
            wput(r->value, L"\x00b0");
        }
    }
    return p->count > 0;
}

static DWORD WINAPI tele_thread(void *unused) {
    (void)unused;
    static GmTelePanel p;
    int shown = 0;
    for (;;) {
        Sleep(50);
        ULONGLONG now = GetTickCount64();
        if (set.panel && build(&p, now)) {
            for (unsigned i = 0; i < GM_TEXT && (i == 0 || p.title[i - 1]); ++i) p.title[i] = 0;
            const wchar_t *title = T(L"Live-Telemetrie", L"Live telemetry");
            for (unsigned i = 0; title[i]; ++i) p.title[i] = title[i];
            gm_ui_tele(&p);
            shown = 1;
        } else if (shown) {
            gm_ui_tele(NULL);
            shown = 0;
        }
    }
    return 0;
}

int gm_tele_has_data(void) {
    return t.time != 0;
}

void gm_tele_set_german(int on) {
    german = on;
}

void gm_tele_start(const wchar_t *ini_path, int is_german) {
    ini = ini_path;
    german = is_german;
    set.panel = (int)GetPrivateProfileIntW(L"Telemetry", L"Panel", 0, ini) != 0;
    set.show = (int)GetPrivateProfileIntW(L"Telemetry", L"Show", GM_TELE_SHOW_DEFAULT, ini) & ((1 << GM_TELE_COUNT) - 1);
    set.position = (int)GetPrivateProfileIntW(L"Telemetry", L"Position", GM_TELE_LEFT_MIDDLE, ini) % GM_TELE_POS_COUNT;
    set.opacity = (int)GetPrivateProfileIntW(L"Telemetry", L"Opacity", 90, ini);
    set.size = (int)GetPrivateProfileIntW(L"Telemetry", L"Size", 100, ini);
    set.imperial = (int)GetPrivateProfileIntW(L"Telemetry", L"Imperial", 1, ini) != 0;
    if (set.opacity < 20 || set.opacity > 100) set.opacity = 90;
    if (set.size < 50 || set.size > 200) set.size = 100;
    HANDLE th = CreateThread(NULL, 0, tele_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
}
