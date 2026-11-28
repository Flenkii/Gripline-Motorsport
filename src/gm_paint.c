/* Gripline Motorsport - the look of cards and menu (see gm_paint.h).

   Shapes are drawn with signed distances (rounded rectangles with soft edges, glows and shadows
   without a blur pass), text through the canvas callbacks into a mask and then blended in colour.
   Look: dark smoked glass, a colour wash from the left, a glowing edge, racing chevrons as the
   emblem, a thin time bar on cards; the menu has a header band, switches and pill highlights. */
#include "gm.h"
#include "gm_paint.h"

const float gm_font_px[GM_FONT_COUNT] = {11.5f, 22.0f, 15.5f, 31.0f, 18.0f, 18.0f, 13.0f, 12.5f,
                                         10.5f, 17.0f, 30.0f, 14.5f, 14.5f};
const int gm_font_bold[GM_FONT_COUNT] = {1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 1};

float gm_font_size(const GmCanvas *cv, int font) {
    float px = gm_font_px[font] * cv->s;
    return font >= GM_FONT_FIRST_TELE ? px * (cv->tele > 0 ? cv->tele : 1.0f) : px;
}

static const unsigned char accents[GM_ACCENT_COUNT][3] = {
    {235, 40, 40},   /* red */
    {255, 135, 20},  /* orange */
    {30, 145, 255},  /* blue */
    {35, 200, 105},  /* green */
    {235, 238, 245}, /* white */
    {150, 80, 240},  /* purple */
    {255, 205, 25},  /* yellow */
    {245, 70, 160},  /* pink */
    {58, 62, 72},    /* black (dark graphite; texts stay light) */
    {235, 40, 40},   /* rainbow: replaced by the colour of the moment */
};
static unsigned char rainbow[3] = {235, 40, 40};

/* rainbow: one round through all colours in 12 s */
void gm_paint_set_time(unsigned long long ms) {
    float h = (float)(ms % 12000ull) / 2000.0f; /* 0..6 */
    int i = (int)h;
    float f = h - i, v = 1.0f, s = 0.82f;
    float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    float r, g, b;
    switch (i) {
    case 0: r = v, g = t, b = p; break;
    case 1: r = q, g = v, b = p; break;
    case 2: r = p, g = v, b = t; break;
    case 3: r = p, g = q, b = v; break;
    case 4: r = t, g = p, b = v; break;
    default: r = v, g = p, b = q; break;
    }
    rainbow[0] = (unsigned char)(r * 245);
    rainbow[1] = (unsigned char)(g * 245);
    rainbow[2] = (unsigned char)(b * 245);
}
static const unsigned char tone_rgb[4][3] = {{0, 0, 0}, {255, 150, 20}, {235, 50, 45}, {50, 200, 110}};
static const unsigned char white[3] = {255, 255, 255}, text_main[3] = {244, 246, 250}, text_soft[3] = {178, 186, 200},
                           text_dim[3] = {118, 126, 140}, black[3] = {0, 0, 0}, glass_top[3] = {34, 38, 47},
                           glass_bottom[3] = {11, 12, 16};

const unsigned char *gm_accent_rgb(int accent) {
    if (accent == GM_ACCENT_RAINBOW) return rainbow;
    return accents[accent >= 0 && accent < GM_ACCENT_COUNT ? accent : 0];
}

/* ------------------------------------------------------------------ basics */

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
static float absf(float v) {
    return v < 0 ? -v : v;
}
static float maxf(float a, float b) {
    return a > b ? a : b;
}
static float minf(float a, float b) {
    return a < b ? a : b;
}
static float root(float v) {
    return v <= 0 ? 0 : __builtin_sqrtf(v); /* sqrtss (built with -fno-math-errno) */
}
static void mix(unsigned char out[3], const unsigned char a[3], const unsigned char b[3], float t) {
    for (int i = 0; i < 3; ++i) out[i] = (unsigned char)(a[i] + (b[i] - a[i]) * clampf(t, 0, 1) + 0.5f);
}

/* colour c with opacity a over the pixel (premultiplied destination) */
static void over(unsigned char *p, const unsigned char c[3], float a) {
    if (a <= 0.002f) return;
    if (a > 1) a = 1;
    unsigned ia = (unsigned)(a * 255.0f + 0.5f), keep = 255 - ia;
    p[0] = (unsigned char)((c[2] * ia + p[0] * keep + 127) / 255);
    p[1] = (unsigned char)((c[1] * ia + p[1] * keep + 127) / 255);
    p[2] = (unsigned char)((c[0] * ia + p[2] * keep + 127) / 255);
    p[3] = (unsigned char)(ia + (p[3] * keep + 127) / 255);
}

/* signed distance from (px,py) to a rounded rectangle (x,y,w,h, radius r): < 0 inside */
static float rrect_distance(float px, float py, float x, float y, float w, float h, float r) {
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float qx = absf(px - cx) - (w * 0.5f - r), qy = absf(py - cy) - (h * 0.5f - r);
    float ox = maxf(qx, 0), oy = maxf(qy, 0);
    return root(ox * ox + oy * oy) + minf(maxf(qx, qy), 0) - r;
}

typedef struct {
    float x, y, w, h, r;
} Box;

static void bounds(const GmCanvas *cv, Box b, float grow, int *x0, int *y0, int *x1, int *y1) {
    *x0 = clampi((int)(b.x - grow) - 1, 0, cv->w);
    *x1 = clampi((int)(b.x + b.w + grow) + 2, 0, cv->w);
    *y0 = clampi((int)(b.y - grow) - 1, 0, cv->h);
    *y1 = clampi((int)(b.y + b.h + grow) + 2, 0, cv->h);
}

/* soft shadow / glow outside a box: opacity op at the edge, gone at `spread` */
static void glow(GmCanvas *cv, Box b, float spread, float dy, const unsigned char c[3], float op) {
    Box s = b;
    s.y += dy;
    int x0, y0, x1, y1;
    bounds(cv, s, spread, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; ++y) {
        unsigned char *p = cv->px + ((size_t)y * cv->w + x0) * 4;
        for (int x = x0; x < x1; ++x, p += 4) {
            float d = rrect_distance(x + 0.5f, y + 0.5f, s.x, s.y, s.w, s.h, s.r);
            if (d >= spread) continue;
            float t = d <= 0 ? 0 : d / spread;
            float k = (1 - t) * (1 - t);
            over(p, c, op * k * (d < 0 ? 1.0f : 1.0f));
        }
    }
}

/* glass body: vertical gradient top->bottom at opacity op, plus a colour wash from the left */
static void body(GmCanvas *cv, Box b, float op, const unsigned char wash[3], float wash_op, float wash_w) {
    int x0, y0, x1, y1;
    bounds(cv, b, 0, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; ++y) {
        float ty = (y + 0.5f - b.y) / b.h;
        unsigned char g[3];
        mix(g, glass_top, glass_bottom, ty);
        unsigned char *p = cv->px + ((size_t)y * cv->w + x0) * 4;
        for (int x = x0; x < x1; ++x, p += 4) {
            float d = rrect_distance(x + 0.5f, y + 0.5f, b.x, b.y, b.w, b.h, b.r);
            float cov = clampf(0.5f - d, 0, 1);
            if (cov <= 0) continue;
            over(p, g, op * cov);
            float tx = (x + 0.5f - b.x) / wash_w;
            if (tx < 1) {
                float k = (1 - tx) * (1 - tx) * (0.75f + 0.25f * (1 - ty));
                over(p, wash, wash_op * k * cov * op);
            }
            /* glass sheen: the top third a little lighter */
            if (ty < 0.38f) over(p, white, 0.055f * (1 - ty / 0.38f) * cov * op);
        }
    }
}

/* 1 px rim just inside the edge: brighter at the top */
static void rim(GmCanvas *cv, Box b, float op_top, float op_bottom) {
    int x0, y0, x1, y1;
    bounds(cv, b, 1, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; ++y) {
        float ty = clampf((y + 0.5f - b.y) / b.h, 0, 1);
        float op = op_top + (op_bottom - op_top) * ty;
        unsigned char *p = cv->px + ((size_t)y * cv->w + x0) * 4;
        for (int x = x0; x < x1; ++x, p += 4) {
            float d = rrect_distance(x + 0.5f, y + 0.5f, b.x, b.y, b.w, b.h, b.r);
            float cov = clampf(1.0f - absf(d + 0.75f), 0, 1);
            if (cov > 0) over(p, white, op * cov);
        }
    }
}

/* a filled rounded box, colour a -> b from left to right */
static void pill(GmCanvas *cv, Box b, const unsigned char ca[3], const unsigned char cb[3], float op_a, float op_b) {
    int x0, y0, x1, y1;
    bounds(cv, b, 0, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; ++y) {
        unsigned char *p = cv->px + ((size_t)y * cv->w + x0) * 4;
        for (int x = x0; x < x1; ++x, p += 4) {
            float d = rrect_distance(x + 0.5f, y + 0.5f, b.x, b.y, b.w, b.h, b.r);
            float cov = clampf(0.5f - d, 0, 1);
            if (cov <= 0) continue;
            float t = clampf((x + 0.5f - b.x) / b.w, 0, 1);
            unsigned char c[3];
            mix(c, ca, cb, t);
            over(p, c, (op_a + (op_b - op_a) * t) * cov);
        }
    }
}

/* outline of a rounded box */
static void outline(GmCanvas *cv, Box b, float width, const unsigned char c[3], float op) {
    int x0, y0, x1, y1;
    bounds(cv, b, 1, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; ++y) {
        unsigned char *p = cv->px + ((size_t)y * cv->w + x0) * 4;
        for (int x = x0; x < x1; ++x, p += 4) {
            float d = rrect_distance(x + 0.5f, y + 0.5f, b.x, b.y, b.w, b.h, b.r);
            float cov = clampf(width * 0.5f + 0.5f - absf(d + width * 0.5f), 0, 1);
            if (cov > 0) over(p, c, op * cov);
        }
    }
}

static void disc(GmCanvas *cv, float cx, float cy, float r, const unsigned char c[3], float op) {
    Box b = {cx - r, cy - r, r * 2, r * 2, r};
    pill(cv, b, c, c, op, op);
}

/* horizontal line fading out to the right */
static void rule(GmCanvas *cv, int x, int y, int w, const unsigned char c[3], float op) {
    if (y < 0 || y >= cv->h) return;
    for (int i = 0; i < w; ++i) {
        int xx = x + i;
        if (xx < 0 || xx >= cv->w) continue;
        float t = (float)i / (float)(w > 1 ? w : 1);
        over(cv->px + ((size_t)y * cv->w + xx) * 4, c, op * (1 - t));
    }
}

/* parallelogram slanted to the right (a racing chevron bar), 4x4 samples per pixel */
static void slant(GmCanvas *cv, float x, float y, float w, float h, float lean, const unsigned char c[3], float op) {
    int x0 = clampi((int)x - 1, 0, cv->w), x1 = clampi((int)(x + w + lean) + 2, 0, cv->w);
    int y0 = clampi((int)y - 1, 0, cv->h), y1 = clampi((int)(y + h) + 2, 0, cv->h);
    for (int py = y0; py < y1; ++py) {
        unsigned char *p = cv->px + ((size_t)py * cv->w + x0) * 4;
        for (int px = x0; px < x1; ++px, p += 4) {
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx) {
                    float fx = px + (sx + 0.5f) / 4, fy = py + (sy + 0.5f) / 4;
                    if (fy < y || fy > y + h) continue;
                    float shift = lean * (1 - (fy - y) / h); /* top leans right */
                    if (fx >= x + shift && fx <= x + shift + w) ++hits;
                }
            if (hits) over(p, c, op * hits / 16.0f);
        }
    }
}

/* the emblem: three racing bars in a dark rounded tile with a glowing ring */
static void emblem(GmCanvas *cv, float x, float y, float size, const unsigned char ac[3], float a) {
    float s = size / 44.0f;
    Box tile = {x, y, size, size, 10 * s};
    glow(cv, tile, 10 * s, 0, ac, 0.30f * a);
    unsigned char deep[3];
    mix(deep, ac, black, 0.78f);
    pill(cv, tile, deep, glass_bottom, 0.95f * a, 0.95f * a);
    outline(cv, tile, 1.2f * s, ac, 0.75f * a);
    unsigned char light[3];
    mix(light, ac, white, 0.45f);
    for (int i = 0; i < 3; ++i) {
        float bw = 5.2f * s, gap = 3.4f * s;
        float bx = x + 9.5f * s + i * (bw + gap), bh = size - 20 * s;
        slant(cv, bx, y + 10 * s, bw, bh, 7 * s, i == 2 ? white : (i == 1 ? light : ac), a);
    }
}

/* text: colour c, opacity a; spacing = extra px after each letter; right = right-aligned at x */
static int text_w(GmCanvas *cv, int font, const wchar_t *t, float spacing) {
    int n = 0;
    while (t[n]) ++n;
    if (!n) return 0;
    if (spacing <= 0) return cv->measure(cv, font, t, n);
    int w = 0;
    for (int i = 0; i < n; ++i) w += cv->measure(cv, font, t + i, 1) + (int)(spacing + 0.5f);
    return w - (int)(spacing + 0.5f);
}

static void text_run(GmCanvas *cv, int font, int x, int y, const wchar_t *t, int n, const unsigned char c[3], float a) {
    int tw = cv->measure(cv, font, t, n);
    int th = (int)(gm_font_size(cv, font) * 1.6f) + 4;
    int x0 = clampi(x - 2, 0, cv->w), x1 = clampi(x + tw + 4, 0, cv->w);
    int y0 = clampi(y - 2, 0, cv->h), y1 = clampi(y + th, 0, cv->h);
    if (x1 <= x0 || y1 <= y0) return;
    for (int yy = y0; yy < y1; ++yy) {
        unsigned char *m = cv->mask + ((size_t)yy * cv->w + x0) * 4;
        for (int xx = x0; xx < x1; ++xx, m += 4) m[0] = m[1] = m[2] = m[3] = 0;
    }
    cv->render(cv, font, x, y, t, n);
    for (int yy = y0; yy < y1; ++yy) {
        unsigned char *m = cv->mask + ((size_t)yy * cv->w + x0) * 4;
        unsigned char *p = cv->px + ((size_t)yy * cv->w + x0) * 4;
        for (int xx = x0; xx < x1; ++xx, m += 4, p += 4) {
            unsigned cov = m[0] > m[1] ? m[0] : m[1];
            if (m[2] > cov) cov = m[2];
            if (cov) over(p, c, a * cov / 255.0f);
        }
    }
}

static void text(GmCanvas *cv, int font, int x, int y, const wchar_t *t, const unsigned char c[3], float a, int right,
                 float spacing, int shadow) {
    int n = 0;
    while (t[n]) ++n;
    if (!n) return;
    if (right) x -= text_w(cv, font, t, spacing);
    int off = (int)(cv->s * 1.2f + 0.5f);
    if (off < 1) off = 1;
    if (spacing <= 0) {
        if (shadow) text_run(cv, font, x, y + off, t, n, black, a * 0.55f);
        text_run(cv, font, x, y, t, n, c, a);
        return;
    }
    int at = x;
    for (int i = 0; i < n; ++i) {
        if (t[i] != L' ') {
            if (shadow) text_run(cv, font, at, y + off, t + i, 1, black, a * 0.55f);
            text_run(cv, font, at, y, t + i, 1, c, a);
        }
        at += cv->measure(cv, font, t + i, 1) + (int)(spacing + 0.5f);
    }
}

/* ------------------------------------------------------------------ card */

int gm_paint_card(GmCanvas *cv, const wchar_t *title, const wchar_t *line, int tone, int x_right, int y, float alpha,
                  float slide, float remain, int accent, int german) {
    float s = cv->s;
    const unsigned char *ac = tone ? tone_rgb[tone] : gm_accent_rgb(accent);
    unsigned char light[3];
    mix(light, ac, white, 0.40f);
    const wchar_t *badge = tone == GM_TONE_WARN ? (german ? L"HINWEIS" : L"NOTICE")
                         : tone == GM_TONE_ERROR ? (german ? L"FEHLER" : L"ERROR")
                         : tone == GM_TONE_GOOD ? L"OK" : NULL;
    float pad = 18 * s, em = 46 * s;
    int tw = text_w(cv, GM_FONT_TITLE, title, 0), lw = line && line[0] ? text_w(cv, GM_FONT_LINE, line, 0) : 0;
    float content = (float)(tw > lw ? tw : lw);
    float w = pad + em + 16 * s + content + pad * 1.4f;
    if (w < 360 * s) w = 360 * s;
    float h = (line && line[0] ? 92 : 70) * s;
    Box b = {x_right - w + slide * 70 * s, (float)y, w, h, 12 * s};
    glow(cv, b, 26 * s, 8 * s, black, 0.50f * alpha);
    glow(cv, b, 16 * s, 0, ac, 0.22f * alpha);
    body(cv, b, 0.95f * alpha, ac, 0.30f, w * 0.55f);
    rim(cv, b, 0.22f * alpha, 0.05f * alpha);
    /* glowing edge on the left */
    Box edge = {b.x + 1.5f * s, b.y + 10 * s, 3.5f * s, h - 20 * s, 1.75f * s};
    glow(cv, edge, 9 * s, 0, ac, 0.55f * alpha);
    pill(cv, edge, light, ac, alpha, alpha);
    float ey = b.y + (h - em) * 0.5f - (line && line[0] ? 4 * s : 0);
    emblem(cv, b.x + pad, ey, em, ac, alpha);
    int tx = (int)(b.x + pad + em + 16 * s);
    int ty = (int)(b.y + 12 * s);
    text(cv, GM_FONT_TAG, tx, ty, L"GRIPLINE MOTORSPORT", light, alpha, 0, 2.2f * s, 0);
    if (badge) {
        int bx = tx + text_w(cv, GM_FONT_TAG, L"GRIPLINE MOTORSPORT", 2.2f * s) + (int)(10 * s);
        int bwid = text_w(cv, GM_FONT_TAG, badge, 1.5f * s) + (int)(12 * s);
        Box bb = {(float)bx, ty - 1 * s, (float)bwid, 17 * s, 8.5f * s};
        pill(cv, bb, ac, ac, 0.9f * alpha, 0.9f * alpha);
        text(cv, GM_FONT_TAG, bx + (int)(6 * s), ty, badge, glass_bottom, alpha, 0, 1.5f * s, 0);
    }
    text(cv, GM_FONT_TITLE, tx, (int)(b.y + 29 * s), title, text_main, alpha, 0, 0, 1);
    if (line && line[0]) text(cv, GM_FONT_LINE, tx, (int)(b.y + 57 * s), line, text_soft, alpha, 0, 0, 1);
    /* time bar along the bottom */
    float bar_x = b.x + 14 * s, bar_w = w - 28 * s, bar_y = b.y + h - 6 * s;
    Box track = {bar_x, bar_y, bar_w, 2.5f * s, 1.25f * s};
    pill(cv, track, white, white, 0.07f * alpha, 0.07f * alpha);
    if (remain > 0) {
        Box fillb = {bar_x, bar_y, bar_w * clampf(remain, 0, 1), 2.5f * s, 1.25f * s};
        if (fillb.w > 3 * s) pill(cv, fillb, ac, light, 0.95f * alpha, 0.95f * alpha);
    }
    return (int)h;
}

/* ------------------------------------------------------------------ menu */

int gm_panel_width(const GmCanvas *cv) {
    return (int)(500 * cv->s);
}

static void key_cap(GmCanvas *cv, int x_right, int y, const wchar_t *t, float a) {
    float s = cv->s;
    int tw = text_w(cv, GM_FONT_KEY, t, 0);
    Box k = {x_right - tw - 16 * s, (float)y, tw + 16 * s, 24 * s, 6 * s};
    pill(cv, k, white, white, 0.08f * a, 0.08f * a);
    outline(cv, k, 1.0f * s, white, 0.28f * a);
    text(cv, GM_FONT_KEY, (int)(k.x + 8 * s), (int)(y + 4 * s), t, text_main, a, 0, 0, 0);
}

static void switch_at(GmCanvas *cv, int x_right, int y, int on, const unsigned char ac[3], float a) {
    float s = cv->s;
    Box track = {x_right - 46 * s, (float)y, 46 * s, 24 * s, 12 * s};
    if (on) {
        /* a dark colour (black) gets a light switch, so on and off stay apart */
        static const unsigned char silver[3] = {196, 202, 214};
        if (ac[0] * 3 + ac[1] * 6 + ac[2] < 900) ac = silver;
        unsigned char light[3];
        mix(light, ac, white, 0.30f);
        glow(cv, track, 8 * s, 0, ac, 0.35f * a);
        pill(cv, track, ac, light, a, a);
        disc(cv, track.x + track.w - 12 * s, y + 12 * s, 8.5f * s, white, a);
    } else {
        pill(cv, track, white, white, 0.12f * a, 0.12f * a);
        outline(cv, track, 1.0f * s, white, 0.18f * a);
        disc(cv, track.x + 12 * s, y + 12 * s, 8.5f * s, text_dim, a);
    }
}

int gm_paint_panel(GmCanvas *cv, const GmPanel *p, float alpha, float slide, int accent) {
    float s = cv->s;
    const unsigned char *ac = gm_accent_rgb(accent);
    unsigned char light[3], deep[3];
    mix(light, ac, white, 0.40f);
    mix(deep, ac, black, 0.55f);
    float pad = 22 * s, row_h = 40 * s, sec_h = 32 * s, head_h = 104 * s;
    float w = (float)gm_panel_width(cv);
    float h = head_h + 10 * s;
    for (unsigned i = 0; i < p->count; ++i) h += p->rows[i].kind == GM_ROW_SECTION ? sec_h : row_h;
    h += p->hint[0] ? 46 * s : pad;
    float x = cv->w - w - 36 * s + slide * 90 * s, y = (cv->h - h) * 0.5f;
    if (y < 24 * s) y = 24 * s;
    Box b = {x, y, w, h, 16 * s};
    glow(cv, b, 34 * s, 10 * s, black, 0.55f * alpha);
    glow(cv, b, 20 * s, 0, ac, 0.20f * alpha);
    body(cv, b, 0.95f * alpha, ac, 0.16f, w * 0.7f);
    /* header band: colour wash and racing stripes */
    {
        int x0 = clampi((int)b.x, 0, cv->w), x1 = clampi((int)(b.x + w) + 1, 0, cv->w);
        int y0 = clampi((int)b.y, 0, cv->h), y1 = clampi((int)(b.y + head_h), 0, cv->h);
        for (int yy = y0; yy < y1; ++yy) {
            float ty = (yy + 0.5f - b.y) / head_h;
            unsigned char *q = cv->px + ((size_t)yy * cv->w + x0) * 4;
            for (int xx = x0; xx < x1; ++xx, q += 4) {
                float d = rrect_distance(xx + 0.5f, yy + 0.5f, b.x, b.y, b.w, b.h, b.r);
                float cov = clampf(0.5f - d, 0, 1);
                if (cov <= 0) continue;
                float tx = (xx + 0.5f - b.x) / w;
                float k = (1 - tx) * 0.62f * (1 - ty * 0.55f);
                over(q, ac, k * cov * alpha);
            }
        }
        for (int i = 0; i < 4; ++i)
            slant(cv, b.x + w - 150 * s + i * 26 * s, b.y, 9 * s, head_h, 34 * s, white, (0.05f + 0.025f * i) * alpha);
        rule(cv, (int)b.x, (int)(b.y + head_h), (int)w, ac, 0.9f * alpha);
        rule(cv, (int)b.x, (int)(b.y + head_h) + 1, (int)w, black, 0.4f * alpha);
    }
    rim(cv, b, 0.24f * alpha, 0.06f * alpha);
    float em = 54 * s;
    emblem(cv, b.x + pad, b.y + (head_h - em) * 0.5f, em, ac, alpha);
    int tx = (int)(b.x + pad + em + 16 * s), rx = (int)(b.x + w - pad);
    text(cv, GM_FONT_TAG, tx, (int)(b.y + 26 * s), L"GRIPLINE MOTORSPORT", white, 0.92f * alpha, 0, 2.4f * s, 1);
    text(cv, GM_FONT_HEAD, tx, (int)(b.y + 42 * s), p->title, white, alpha, 0, 0, 1);
    {
        const wchar_t *v = L"v" GM_VERSION_W;
        int vw = text_w(cv, GM_FONT_KEY, v, 0);
        Box vb = {rx - vw - 14 * s, b.y + 16 * s, vw + 14 * s, 22 * s, 11 * s};
        pill(cv, vb, black, black, 0.45f * alpha, 0.45f * alpha);
        outline(cv, vb, 1.0f * s, white, 0.25f * alpha);
        text(cv, GM_FONT_KEY, (int)(vb.x + 7 * s), (int)(vb.y + 3 * s), v, text_main, alpha, 0, 0, 0);
    }
    float ry = b.y + head_h + 10 * s;
    int zebra = 0;
    for (unsigned i = 0; i < p->count; ++i) {
        const GmRow *r = &p->rows[i];
        if (r->kind == GM_ROW_SECTION) {
            int sy = (int)(ry + 12 * s);
            text(cv, GM_FONT_TAG, tx - (int)(em + 16 * s), sy, r->label, light, 0.85f * alpha, 0, 2.2f * s, 0);
            int lw = text_w(cv, GM_FONT_TAG, r->label, 2.2f * s);
            int lx = tx - (int)(em + 16 * s) + lw + (int)(12 * s);
            rule(cv, lx, sy + (int)(8 * s), (int)(rx - lx), white, 0.18f * alpha);
            ry += sec_h;
            zebra = 0;
            continue;
        }
        int sel = (int)i == p->selected;
        float lx = b.x + pad;
        Box rowb = {b.x + 10 * s, ry + 3 * s, w - 20 * s, row_h - 6 * s, 9 * s};
        if (sel) {
            glow(cv, rowb, 12 * s, 0, ac, 0.30f * alpha);
            pill(cv, rowb, ac, deep, 0.62f * alpha, 0.22f * alpha);
            outline(cv, rowb, 1.0f * s, light, 0.55f * alpha);
            Box mark = {rowb.x + 6 * s, rowb.y + 8 * s, 3.5f * s, rowb.h - 16 * s, 1.75f * s};
            pill(cv, mark, white, white, alpha, alpha);
        } else if (zebra & 1) {
            pill(cv, rowb, white, white, 0.025f * alpha, 0.0f);
        }
        ++zebra;
        int ty = (int)(ry + (row_h - gm_font_px[GM_FONT_ROW] * s * 1.33f) * 0.5f);
        int cy = (int)(ry + row_h * 0.5f);
        int info = r->kind == GM_ROW_INFO || r->kind == GM_ROW_WARN;
        text(cv, sel ? GM_FONT_ROW_BOLD : GM_FONT_ROW, (int)(lx + 10 * s), ty, r->label,
             info ? text_soft : text_main, alpha, 0, 0, 1);
        switch (r->kind) {
        case GM_ROW_SWITCH:
            switch_at(cv, rx, cy - (int)(12 * s), r->on, ac, alpha);
            break;
        case GM_ROW_CHOICE: {
            int vw = text_w(cv, GM_FONT_ROW_BOLD, r->value, 0);
            float dot = r->swatch >= 0 ? 16 * s : 0;
            float pw = vw + dot + 56 * s;
            Box vb = {rx - pw, cy - 13 * s, pw, 26 * s, 13 * s};
            pill(cv, vb, black, black, 0.35f * alpha, 0.35f * alpha);
            outline(cv, vb, 1.0f * s, sel ? white : light, (sel ? 0.5f : 0.25f) * alpha);
            int vx = (int)(vb.x + 26 * s);
            if (r->swatch >= 0) {
                disc(cv, vx + 5 * s, (float)cy, 5.5f * s, gm_accent_rgb(r->swatch), alpha);
                vx += (int)dot;
            }
            int vty = (int)(cy - gm_font_px[GM_FONT_ROW_BOLD] * s * 0.68f);
            text(cv, GM_FONT_ROW_BOLD, vx, vty, r->value, text_main, alpha, 0, 0, 0);
            text(cv, GM_FONT_ROW_BOLD, (int)(vb.x + 9 * s), vty, L"\x2039", sel ? white : text_dim, alpha, 0, 0, 0);
            text(cv, GM_FONT_ROW_BOLD, (int)(vb.x + vb.w - 9 * s), vty, L"\x203A", sel ? white : text_dim, alpha, 1, 0, 0);
            break;
        }
        case GM_ROW_ACTION:
            key_cap(cv, rx, cy - (int)(12 * s), r->value, alpha);
            break;
        case GM_ROW_WARN: {
            const unsigned char *o = tone_rgb[GM_TONE_WARN];
            int vw = text_w(cv, GM_FONT_KEY, r->value, 0);
            Box vb = {rx - vw - 18 * s, cy - 12 * s, vw + 18 * s, 24 * s, 12 * s};
            pill(cv, vb, o, o, 0.22f * alpha, 0.22f * alpha);
            outline(cv, vb, 1.0f * s, o, 0.7f * alpha);
            text(cv, GM_FONT_KEY, (int)(vb.x + 9 * s), (int)(vb.y + 4 * s), r->value, o, alpha, 0, 0, 0);
            break;
        }
        default:
            if (r->value[0]) text(cv, GM_FONT_ROW_BOLD, rx, ty, r->value, text_main, alpha, 1, 0, 1);
            break;
        }
        ry += row_h;
    }
    if (p->hint[0]) {
        rule(cv, (int)(b.x + pad), (int)(ry + 8 * s), (int)(w - pad * 2), white, 0.12f * alpha);
        text(cv, GM_FONT_SMALL, (int)(b.x + pad), (int)(ry + 18 * s), p->hint, text_dim, alpha, 0, 0, 0);
    }
    return (int)x;
}

/* ------------------------------------------------------------------ telemetry */

void gm_paint_tele(GmCanvas *cv, const GmTelePanel *p, float alpha, int accent, int position, int opacity, int size) {
    float s = cv->s * (size >= 50 && size <= 200 ? size / 100.0f : 1.0f);
    float op = clampf(opacity / 100.0f, 0.2f, 1.0f);
    const unsigned char *ac = gm_accent_rgb(accent);
    unsigned char light[3];
    mix(light, ac, white, 0.40f);
    float pad = 16 * s, head_h = 54 * s, w = 310 * s;
    float h = head_h + 8 * s + pad * 0.6f;
    for (unsigned i = 0; i < p->count; ++i) {
        int k = p->rows[i].kind;
        h += k == GM_TELE_ROW_HERO ? 50 * s : k == GM_TELE_ROW_SECTION ? 26 * s : 27 * s;
    }
    float margin = 30 * cv->s;
    int right = position >= GM_TELE_RIGHT_MIDDLE;
    int v = position % 3; /* 0 middle, 1 top, 2 bottom */
    float x = right ? cv->w - w - margin : margin;
    float y = v == 1 ? 90 * cv->s : v == 2 ? cv->h - h - 150 * cv->s : (cv->h - h) * 0.5f;
    if (y < margin) y = margin;
    Box b = {x, y, w, h, 13 * s};
    glow(cv, b, 24 * s, 8 * s, black, 0.45f * alpha * op);
    glow(cv, b, 14 * s, 0, ac, 0.18f * alpha * op);
    body(cv, b, 0.95f * alpha * op, ac, 0.22f, w * 0.6f);
    /* header */
    {
        int x0 = clampi((int)b.x, 0, cv->w), x1 = clampi((int)(b.x + w) + 1, 0, cv->w);
        int y0 = clampi((int)b.y, 0, cv->h), y1 = clampi((int)(b.y + head_h), 0, cv->h);
        for (int yy = y0; yy < y1; ++yy) {
            unsigned char *q = cv->px + ((size_t)yy * cv->w + x0) * 4;
            for (int xx = x0; xx < x1; ++xx, q += 4) {
                float d = rrect_distance(xx + 0.5f, yy + 0.5f, b.x, b.y, b.w, b.h, b.r);
                float cov = clampf(0.5f - d, 0, 1);
                if (cov <= 0) continue;
                float tx = (xx + 0.5f - b.x) / w;
                over(q, ac, (1 - tx) * 0.55f * cov * alpha * op);
            }
        }
        for (int i = 0; i < 3; ++i)
            slant(cv, b.x + w - 84 * s + i * 20 * s, b.y, 7 * s, head_h, 24 * s, white, (0.05f + 0.025f * i) * alpha);
        rule(cv, (int)b.x, (int)(b.y + head_h), (int)w, ac, 0.9f * alpha);
    }
    rim(cv, b, 0.22f * alpha, 0.05f * alpha);
    float em = 32 * s;
    emblem(cv, b.x + pad, b.y + (head_h - em) * 0.5f, em, ac, alpha);
    int tx = (int)(b.x + pad + em + 12 * s), rx = (int)(b.x + w - pad), lx = (int)(b.x + pad);
    text(cv, GM_FONT_T_TAG, tx, (int)(b.y + 11 * s), L"GRIPLINE", white, 0.9f * alpha, 0, 2.2f * s, 1);
    text(cv, GM_FONT_T_TITLE, tx, (int)(b.y + 24 * s), p->title, white, alpha, 0, 0, 1);
    float ry = b.y + head_h + 8 * s;
    for (unsigned i = 0; i < p->count; ++i) {
        const GmTeleRow *r = &p->rows[i];
        switch (r->kind) {
        case GM_TELE_ROW_HERO:
            text(cv, GM_FONT_T_TAG, lx, (int)(ry + 6 * s), r->label, light, 0.9f * alpha, 0, 2.2f * s, 0);
            text(cv, GM_FONT_T_HERO, rx, (int)(ry + 2 * s), r->value, white, alpha, 1, 0, 1);
            rule(cv, lx, (int)(ry + 46 * s), (int)(w - pad * 2), white, 0.10f * alpha);
            ry += 50 * s;
            break;
        case GM_TELE_ROW_SECTION: {
            int sy = (int)(ry + 9 * s);
            text(cv, GM_FONT_T_TAG, lx, sy, r->label, light, 0.85f * alpha, 0, 2.0f * s, 0);
            int lw = text_w(cv, GM_FONT_T_TAG, r->label, 2.0f * s);
            rule(cv, lx + lw + (int)(10 * s), sy + (int)(7 * s), rx - lx - lw - (int)(10 * s), white, 0.16f * alpha);
            ry += 26 * s;
            break;
        }
        default: {
            int ty = (int)(ry + 4 * s), cy = (int)(ry + 13.5f * s);
            int info = r->kind == GM_TELE_ROW_INFO;
            text(cv, GM_FONT_T_ROW, lx, ty, r->label, info ? text_soft : text_main, alpha, 0, 0, 1);
            if (r->kind == GM_TELE_ROW_PILL) {
                const unsigned char *o = tone_rgb[r->tone > 0 && r->tone < 4 ? r->tone : GM_TONE_GOOD];
                int vw = text_w(cv, GM_FONT_T_VALUE, r->value, 0);
                Box vb = {rx - vw - 18 * s, cy - 10.5f * s, vw + 18 * s, 21 * s, 10.5f * s};
                glow(cv, vb, 7 * s, 0, o, 0.30f * alpha);
                pill(cv, vb, o, o, 0.85f * alpha, 0.85f * alpha);
                text(cv, GM_FONT_T_VALUE, (int)(vb.x + 9 * s), (int)(vb.y + 1.5f * s), r->value, glass_bottom, alpha, 0, 0, 0);
            } else {
                text(cv, GM_FONT_T_VALUE, rx, ty, r->value, white, alpha, 1, 0, 1);
                if (r->kind == GM_TELE_ROW_BAR) {
                    /* a bar between label and value, from the middle when it can go both ways */
                    float bw = 74 * s, bx = rx - 64 * s - bw, by = cy - 2.5f * s;
                    Box track = {bx, by, bw, 5 * s, 2.5f * s};
                    pill(cv, track, white, white, 0.10f * alpha, 0.10f * alpha);
                    float f = clampf(r->bar, -1, 1), half = bw * 0.5f;
                    Box mid = {bx + half - 0.75f * s, by - 2 * s, 1.5f * s, 9 * s, 0.75f * s};
                    pill(cv, mid, white, white, 0.35f * alpha, 0.35f * alpha);
                    if (absf(f) > 0.02f) {
                        Box fb = {f > 0 ? bx + half : bx + half + half * f, by, half * absf(f), 5 * s, 2.5f * s};
                        glow(cv, fb, 6 * s, 0, ac, 0.35f * alpha);
                        pill(cv, fb, ac, light, alpha, alpha);
                    }
                }
            }
            ry += 27 * s;
            break;
        }
        }
    }
}
