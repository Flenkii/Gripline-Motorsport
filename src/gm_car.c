/* Gripline Motorsport - the own car for the live telemetry.

   FM5's cockpit wheel getter (RVA 0x17e550, a virtual function of the car, rcx = car) gets a small
   entry hook that writes, for every call, the CPU time stamp, the car and the car's position into
   a ring of 64 entries. That finds the own car (the getter runs for the car in cockpit view) and
   gives exact frame times. The car's physics body (found like in FH2) then gives its velocity,
   axes and spin in every camera view. Only reads; the getter itself works as before. */
#include "gm.h"
#include "gm_ui.h"

#define GETTER_RVA 0x17e550u

/* per call: cpu time stamp, car, the car's position at that moment (one consistent frame each) */
typedef struct { uint64_t tsc, car; float pos[3]; uint32_t pad; } CallSample;
static volatile uint64_t *sample_count;
static volatile CallSample *samples; /* 64 */
static uint8_t *game_base;

static int install_hook(uint8_t *base) {
    static const uint8_t entry[] = {0xc5, 0xfa, 0x10, 0x81, 0x64, 0x4d, 0, 0, 0xc5, 0xfa, 0x58, 0x89, 0x5c, 0x4d, 0, 0};
    uint8_t *fn = base + GETTER_RVA;
    if (!memory_equal(fn, entry, sizeof entry)) {
        log_append("TELEMETRY: the wheel getter looks different - no live telemetry.\r\n");
        return 0;
    }
    uint8_t *page = gm_alloc_near((uint64_t)(uintptr_t)base);
    if (!page) return 0;
    sample_count = (volatile uint64_t *)(page + 0x108);
    samples = (volatile CallSample *)(page + 0x400);
    uint8_t *s = page; /* the stub */
    size_t n = 0;
#define REL(to, from_end) ((int32_t)((intptr_t)(to) - (intptr_t)(from_end)))
    /* push rdx; rdtsc; shl rdx, 32; or rax, rdx */
    s[n++] = 0x52, s[n++] = 0x0f, s[n++] = 0x31;
    s[n++] = 0x48, s[n++] = 0xc1, s[n++] = 0xe2, s[n++] = 0x20;
    s[n++] = 0x48, s[n++] = 0x09, s[n++] = 0xd0;
    /* mov rdx, [rip+sample_count]; and edx, 63; shl edx, 5 */
    s[n++] = 0x48, s[n++] = 0x8b, s[n++] = 0x15;
    *(int32_t *)(s + n) = REL(sample_count, s + n + 4), n += 4;
    s[n++] = 0x83, s[n++] = 0xe2, s[n++] = 0x3f;
    s[n++] = 0xc1, s[n++] = 0xe2, s[n++] = 0x05;
    /* lea r11, [rip+samples]; add r11, rdx; mov [r11], rax; mov [r11+8], rcx */
    s[n++] = 0x4c, s[n++] = 0x8d, s[n++] = 0x1d;
    *(int32_t *)(s + n) = REL(samples, s + n + 4), n += 4;
    s[n++] = 0x49, s[n++] = 0x01, s[n++] = 0xd3;
    s[n++] = 0x49, s[n++] = 0x89, s[n++] = 0x03;
    s[n++] = 0x49, s[n++] = 0x89, s[n++] = 0x4b, s[n++] = 0x08;
    /* mov eax, [rcx+0x4d90 + 4i]; mov [r11+16 + 4i], eax */
    for (int i = 0; i < 3; ++i) {
        s[n++] = 0x8b, s[n++] = 0x81;
        *(uint32_t *)(s + n) = 0x4d90u + 4u * (uint32_t)i, n += 4;
        s[n++] = 0x41, s[n++] = 0x89, s[n++] = 0x43, s[n++] = (uint8_t)(16 + 4 * i);
    }
    /* inc qword [rip+sample_count]; pop rdx */
    s[n++] = 0x48, s[n++] = 0xff, s[n++] = 0x05;
    *(int32_t *)(s + n) = REL(sample_count, s + n + 4), n += 4;
    s[n++] = 0x5a;
    /* the two original instructions (no rip-relative ones) */
    memory_copy(s + n, entry, sizeof entry), n += sizeof entry;
    /* jmp back to the vdivss */
    s[n++] = 0xe9;
    *(int32_t *)(s + n) = REL(fn + 16, s + n + 4), n += 4;
    DWORD old;
    if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) return 0;
    FlushInstructionCache(GetCurrentProcess(), page, n);
    /* entry: jmp stub (5 bytes) + 3 x int3, written as one aligned 8-byte store */
    uint8_t patch[8] = {0xe9, 0, 0, 0, 0, 0xcc, 0xcc, 0xcc};
    *(int32_t *)(patch + 1) = REL(page, fn + 5);
    if (!VirtualProtect(fn, 8, PAGE_EXECUTE_READWRITE, &old)) return 0;
    uint64_t value;
    memory_copy(&value, patch, 8);
    InterlockedExchange64((volatile LONG64 *)fn, (LONG64)value);
    VirtualProtect(fn, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 8);
    log_append("TELEMETRY: car finder ready.\r\n");
    return 1;
#undef REL
}

static int copy_safe(void *dst, const void *src, size_t n) {
    __try {
        memory_copy(dst, src, n);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

/* ------------------------------------------------------------------ telemetry feed
   From the recording of 28.11.: the car the getter is called for (the own car, in cockpit view)
   has its world position at +0x4d90 (x, y up, z; metres). Velocity and acceleration come from
   straight-line fits over the last fractions of a second (our clock only sees when a new game
   frame has moved the car, a few ms late, so frame-to-frame differences jump around). A jump
   (restart, rewind, teleport) clears everything. The car's own axes are not known yet. */
#define CAR_POSITION 0x4d90u
#define HISTORY 96
#define VEL_WINDOW 0.22  /* s of positions for the velocity */
#define ACC_WINDOW 0.40  /* s of velocities for the acceleration */
static float tele_root(float x) {
    return x <= 0 ? 0 : __builtin_sqrtf(x);
}
typedef struct { double t; float v[3]; } Timed3;
/* slope of v over t for the samples in [newest - window, newest] (ring of HISTORY, n written) */
static int fit_slope(const Timed3 *h, unsigned n, double window, float out[3]) {
    if (n < 3) return 0;
    double t0 = h[(n - 1) % HISTORY].t;
    double st = 0, sv[3] = {0, 0, 0}, stt = 0, stv[3] = {0, 0, 0};
    unsigned m = 0;
    for (unsigned i = 0; i < n && i < HISTORY; ++i) {
        const Timed3 *e = &h[(n - 1 - i) % HISTORY];
        double x = e->t - t0;
        if (x < -window) break;
        st += x, stt += x * x;
        for (int k = 0; k < 3; ++k) sv[k] += e->v[k], stv[k] += x * e->v[k];
        ++m;
    }
    if (m < 3) return 0;
    double d = m * stt - st * st;
    if (d < 1e-9 || -st / m < window * 0.25) return 0; /* the samples must span the window */
    for (int k = 0; k < 3; ++k) out[k] = (float)((m * stv[k] - st * sv[k]) / d);
    return 1;
}
/* one new position of the car at time t (s); runs the fits and hands the result on */
typedef struct {
    Timed3 ph[HISTORY], vh[HISTORY];
    unsigned pn, vn;
    float fwd[3], last_fwd[3], last_v[3];
    double last_call;
    int have_fwd, have_v;
} Feed;
static void feed_reset(Feed *f) {
    f->pn = f->vn = 0, f->have_fwd = f->have_v = 0, f->last_call = 0;
}
static void feed_position(Feed *f, double t, const float pos[3]) {
    for (int i = 0; i < 3; ++i)
        if (!(pos[i] > -1e5f && pos[i] < 1e5f)) {
            feed_reset(f);
            return;
        }
    if (f->pn) {
        const Timed3 *q = &f->ph[(f->pn - 1) % HISTORY];
        if (t <= q->t) return;
        float dx = pos[0] - q->v[0], dy = pos[1] - q->v[1], dz = pos[2] - q->v[2];
        if (tele_root(dx * dx + dy * dy + dz * dz) > 15.0f + 120.0f * (float)(t - q->t)) { /* restart, rewind */
            feed_reset(f);
            gm_tele_jump();
        }
    }
    Timed3 *e = &f->ph[f->pn % HISTORY];
    e->t = t, e->v[0] = pos[0], e->v[1] = pos[1], e->v[2] = pos[2];
    ++f->pn;
    float v[3], acc[3];
    if (!fit_slope(f->ph, f->pn, VEL_WINDOW, v)) return;
    float speed = tele_root(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (speed > 120.0f) return;
    if (f->have_v) {
        float d0 = v[0] - f->last_v[0], d1 = v[1] - f->last_v[1], d2 = v[2] - f->last_v[2];
        if (tele_root(d0 * d0 + d1 * d1 + d2 * d2) > 4.0f + 40.0f * (float)(t - f->last_call)) {
            feed_reset(f);
            gm_tele_jump();
            return;
        }
    }
    f->last_v[0] = v[0], f->last_v[1] = v[1], f->last_v[2] = v[2], f->have_v = 1;
    Timed3 *ve = &f->vh[f->vn % HISTORY];
    ve->t = t, ve->v[0] = v[0], ve->v[1] = v[1], ve->v[2] = v[2];
    ++f->vn;
    if (!fit_slope(f->vh, f->vn, ACC_WINDOW, acc)) acc[0] = acc[1] = acc[2] = 0;
    if (speed > 2.0f) {
        f->fwd[0] = v[0] / speed, f->fwd[1] = v[1] / speed, f->fwd[2] = v[2] / speed;
        f->have_fwd = 1;
    }
    float flat = tele_root(f->fwd[0] * f->fwd[0] + f->fwd[2] * f->fwd[2]);
    if (flat < 0.1f) flat = 0.1f;
    float right[3] = {f->fwd[2] / flat, 0, -f->fwd[0] / flat}, up[3] = {0, 1, 0};
    float dt = f->last_call > 0 ? (float)(t - f->last_call) : 0;
    float yaw = 0;
    if (f->have_fwd && dt > 0) yaw = (f->last_fwd[2] * f->fwd[0] - f->last_fwd[0] * f->fwd[2]) / dt;
    f->last_fwd[0] = f->fwd[0], f->last_fwd[1] = f->fwd[1], f->last_fwd[2] = f->fwd[2];
    f->last_call = t;
    if (dt > 0) gm_tele_sample(dt, v, acc, right, f->fwd, up, yaw, 0);
}

/* The car's physics body, found like in FH2: a pointer in the car object to an object whose
   vtable is one of the two below; its state getter (vtable slot 0x180, RVA 0x802080) copies six
   vectors from just before the pointer: position, velocity, spin, right, up, forward. Read here
   directly (the same reads the getter does), so velocity and axes are the game's own. */
#define BODY_VTABLE_A 0x22cb688u
#define BODY_VTABLE_B 0x22cc628u
#define BODY_POSITION (-0x5f0)
#define BODY_RIGHT (-0x5e0)
#define BODY_UP (-0x5d0)
#define BODY_FORWARD (-0x5c0)
#define BODY_VELOCITY (-0x5b0)
#define BODY_SPIN (-0x5a0)
static uint64_t find_body(uint64_t car, unsigned *where) {
    static uint64_t buf[0x8000 / 8];
    if (!copy_safe(buf, (const void *)(uintptr_t)car, sizeof buf)) return 0;
    uint64_t a = (uint64_t)(uintptr_t)(game_base + BODY_VTABLE_A), b = (uint64_t)(uintptr_t)(game_base + BODY_VTABLE_B);
    for (unsigned i = 1; i < 0x8000 / 8; ++i) {
        uint64_t p = buf[i], vt;
        if (p < 0x10000 || p > 0x7fffffffffffull || (p & 7)) continue;
        if (!copy_safe(&vt, (const void *)(uintptr_t)p, 8)) continue;
        if (vt == a || vt == b) {
            *where = i * 8;
            return p;
        }
    }
    return 0;
}
typedef struct { float position[4], right[4], up[4], forward[4], velocity[4], spin[4]; } BodyRead;
static int read_body(uint64_t body, BodyRead *r) {
    float raw[24];
    if (!copy_safe(raw, (const void *)(uintptr_t)(body + BODY_POSITION), sizeof raw)) return 0;
    for (int i = 0; i < 24; ++i)
        if (!(raw[i] > -1e6f && raw[i] < 1e6f)) return 0;
    memory_copy(r, raw, sizeof raw);
    return 1;
}
/* one new frame of the body at time t */
static void feed_body(Feed *f, double t, const BodyRead *b) {
    if (f->pn) {
        const Timed3 *q = &f->ph[(f->pn - 1) % HISTORY];
        if (t <= q->t) return;
        float dx = b->position[0] - q->v[0], dy = b->position[1] - q->v[1], dz = b->position[2] - q->v[2];
        if (tele_root(dx * dx + dy * dy + dz * dz) > 15.0f + 120.0f * (float)(t - q->t)) {
            feed_reset(f);
            gm_tele_jump();
        }
    }
    Timed3 *e = &f->ph[f->pn % HISTORY];
    e->t = t, e->v[0] = b->position[0], e->v[1] = b->position[1], e->v[2] = b->position[2];
    ++f->pn;
    const float *v = b->velocity;
    if (tele_root(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) > 150.0f) return;
    Timed3 *ve = &f->vh[f->vn % HISTORY];
    ve->t = t, ve->v[0] = v[0], ve->v[1] = v[1], ve->v[2] = v[2];
    ++f->vn;
    float acc[3];
    if (!fit_slope(f->vh, f->vn, 0.30, acc)) acc[0] = acc[1] = acc[2] = 0;
    float dt = f->last_call > 0 ? (float)(t - f->last_call) : 0;
    f->last_call = t;
    float yaw = b->spin[0] * b->up[0] + b->spin[1] * b->up[1] + b->spin[2] * b->up[2];
    if (dt > 0) gm_tele_sample(dt, v, acc, b->right, b->forward, b->up, yaw, 1);
}

static DWORD WINAPI feed_thread(void *unused) {
    (void)unused;
    static Feed f;
    f.fwd[2] = f.last_fwd[2] = 1;
    uint64_t car = 0, seen = 0, body = 0, body_car = 0;
    float last_pos[3] = {0, 0, 0}, body_last[3] = {0, 0, 0};
    double last_new = 0, last_frame = 0;
    LARGE_INTEGER freq, start, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    uint64_t tsc_start = __builtin_ia32_rdtsc();
    double tsc_hz = 0;
    for (;;) {
        Sleep(body ? 1 : 5);
        QueryPerformanceCounter(&now);
        double t_now = (double)(now.QuadPart - start.QuadPart) / (double)freq.QuadPart;
        uint64_t tsc_now = __builtin_ia32_rdtsc();
        if (t_now > 0.5) tsc_hz = (double)(tsc_now - tsc_start) / t_now; /* cpu clock against the system clock */
        /* frames the getter saw (cockpit view): exact time and position of each */
        uint64_t c = *sample_count;
        int got = 0;
        if (c != seen && tsc_hz > 0) {
            uint64_t from = c - seen > 60 ? c - 60 : seen;
            for (uint64_t i = from; i < c; ++i) {
                CallSample cs;
                cs.tsc = samples[i & 63].tsc, cs.car = samples[i & 63].car;
                cs.pos[0] = samples[i & 63].pos[0], cs.pos[1] = samples[i & 63].pos[1], cs.pos[2] = samples[i & 63].pos[2];
                if (*sample_count - i >= 60) continue; /* overwritten while reading */
                if (cs.car != car) car = cs.car, feed_reset(&f);
                if (cs.pos[0] == last_pos[0] && cs.pos[1] == last_pos[1] && cs.pos[2] == last_pos[2]) {
                    /* same frame, or standing still: a point every 50 ms keeps the fits going */
                    double ts = (double)(int64_t)(cs.tsc - tsc_start) / tsc_hz;
                    if (ts - last_new < 0.05) continue;
                }
                double ts = (double)(int64_t)(cs.tsc - tsc_start) / tsc_hz;
                last_pos[0] = cs.pos[0], last_pos[1] = cs.pos[1], last_pos[2] = cs.pos[2];
                if (body && cs.car == body_car) continue; /* the body gives better data */
                last_new = ts;
                feed_position(&f, ts, cs.pos);
                got = 1;
            }
            seen = c;
        }
        /* the car's body known: its own velocity and axes, in every camera view */
        if (car && car != body_car) {
            unsigned where = 0;
            body_car = car;
            body = find_body(car, &where);
            if (body) log_append_value("TELEMETRY: car body found at car offset ", (int)where);
            else log_append("TELEMETRY: car body not found, telemetry from the position only.\r\n");
            feed_reset(&f);
        }
        if (body) {
            BodyRead b;
            if (!read_body(body, &b)) {
                body = 0;
                continue;
            }
            int same = b.position[0] == body_last[0] && b.position[1] == body_last[1] && b.position[2] == body_last[2];
            if (same && t_now - last_new < 0.05) continue;
            body_last[0] = b.position[0], body_last[1] = b.position[1], body_last[2] = b.position[2];
            last_new = t_now;
            feed_body(&f, t_now, &b);
            continue;
        }
        if (got) {
            last_frame = t_now;
            continue;
        }
        /* other views: the getter is quiet, read the last car directly (less exact timing) */
        if (!car || t_now - last_frame < 0.2) continue;
        float pos[3];
        if (!copy_safe(pos, (const void *)(uintptr_t)(car + CAR_POSITION), sizeof pos)) {
            car = 0;
            continue;
        }
        if (pos[0] == last_pos[0] && pos[1] == last_pos[1] && pos[2] == last_pos[2] && t_now - last_new < 0.05) continue;
        last_pos[0] = pos[0], last_pos[1] = pos[1], last_pos[2] = pos[2];
        last_new = t_now;
        feed_position(&f, t_now, pos);
    }
    return 0;
}

void gm_car_start(uint8_t *base) {
    game_base = base;
    if (!install_hook(base)) return;
    HANDLE t = CreateThread(NULL, 0, feed_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}
