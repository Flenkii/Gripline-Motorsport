/* Gripline Motorsport - painting of cards and the menu into a premultiplied BGRA picture.
   Pure C: text comes through two callbacks (GDI in the game, a font library in the preview tool). */
#ifndef GRIPLINE_MOTORSPORT_PAINT_H
#define GRIPLINE_MOTORSPORT_PAINT_H
#include <stddef.h>
#include <wchar.h>
#include "gm_ui.h"

enum { GM_FONT_TAG, GM_FONT_TITLE, GM_FONT_LINE, GM_FONT_HEAD, GM_FONT_ROW, GM_FONT_ROW_BOLD, GM_FONT_SMALL, GM_FONT_KEY,
       /* telemetry panel: sized with its own size setting (GmCanvas.tele) */
       GM_FONT_T_TAG, GM_FONT_T_TITLE, GM_FONT_T_HERO, GM_FONT_T_ROW, GM_FONT_T_VALUE,
       GM_FONT_COUNT };
#define GM_FONT_FIRST_TELE GM_FONT_T_TAG
/* font sizes in px at 1080 lines (bold: GM_FONT_TAG, TITLE, HEAD, ROW_BOLD, KEY) */
extern const float gm_font_px[GM_FONT_COUNT];
extern const int gm_font_bold[GM_FONT_COUNT];

typedef struct GmCanvas GmCanvas;
struct GmCanvas {
    unsigned char *px;   /* premultiplied BGRA, top-down, w*h */
    unsigned char *mask; /* text mask, same size: render() writes white (any channel) on black */
    int w, h;
    float s; /* scale: h / 1080 */
    void *user;
    int (*measure)(GmCanvas *cv, int font, const wchar_t *text, int n);         /* width in px */
    void (*render)(GmCanvas *cv, int font, int x, int y, const wchar_t *text, int n); /* into mask, top left at x,y */
    float tele; /* extra scale of the telemetry fonts (size setting / 100) */
};
/* a font's size in px on this canvas */
float gm_font_size(const GmCanvas *cv, int font);

/* one card, its right edge at x_right and top at y; remain = 1..0 time left (the bar); returns its height */
int gm_paint_card(GmCanvas *cv, const wchar_t *title, const wchar_t *line, int tone, int x_right, int y, float alpha,
                  float slide, float remain, int accent, int german);
/* the menu at the right of the picture; returns the panel's left x (cards go left of it) */
int gm_paint_panel(GmCanvas *cv, const GmPanel *panel, float alpha, float slide, int accent);
int gm_panel_width(const GmCanvas *cv);
/* the telemetry panel; position GM_TELE_*, opacity 20..100, size 50..200 (percent) */
void gm_paint_tele(GmCanvas *cv, const GmTelePanel *panel, float alpha, int accent, int position, int opacity, int size);
const unsigned char *gm_accent_rgb(int accent);
void gm_paint_set_time(unsigned long long ms); /* the rainbow colour of this moment */

#endif
