/* Gripline Motorsport - overlay (gm_overlay.c) and menu (gm_menu.c). */
#ifndef GRIPLINE_MOTORSPORT_UI_H
#define GRIPLINE_MOTORSPORT_UI_H
#include <windows.h>

#define GM_TEXT 96
#define GM_ROWS 24
/* overall size of cards and menu (Marvin 28.11.: about as big as the FH2 Enhanced design) */
#define GM_SIZE 0.86f

enum { GM_TONE_ACCENT, GM_TONE_WARN, GM_TONE_ERROR, GM_TONE_GOOD };
/* colours (saved by number in [Display] Accent, so new ones only go at the end) */
enum { GM_ACCENT_RED, GM_ACCENT_ORANGE, GM_ACCENT_BLUE, GM_ACCENT_GREEN, GM_ACCENT_WHITE, GM_ACCENT_PURPLE,
       GM_ACCENT_YELLOW, GM_ACCENT_PINK, GM_ACCENT_BLACK, GM_ACCENT_RAINBOW, GM_ACCENT_COUNT };
enum {
    GM_ROW_CHOICE,  /* "Name   ‹ Wert ›" (left/right change it) */
    GM_ROW_ACTION,  /* Enter does something */
    GM_ROW_INFO,    /* dim label, value, not selectable */
    GM_ROW_WARN,    /* like INFO, value orange */
    GM_ROW_SECTION, /* small head with a rule */
    GM_ROW_SWITCH,  /* on/off switch (on), value = its text */
};

typedef struct {
    wchar_t label[48], value[48];
    int kind;
    int on;     /* GM_ROW_SWITCH */
    int swatch; /* GM_ROW_CHOICE: colour dot GM_ACCENT_*, -1 none */
} GmRow;

typedef struct {
    wchar_t title[GM_TEXT], hint[GM_TEXT];
    GmRow rows[GM_ROWS];
    unsigned count;
    int selected;
} GmPanel;

/* overlay: starts its thread, which waits for the game window */
void gm_ui_start(void);
void gm_ui_window_ready(void); /* called by the overlay thread once the window is up (gm_menu.c) */
HWND gm_ui_game_window(void);
/* a card at the top right; tone GM_TONE_*, hold 0 = 6 s. Any thread. */
void gm_ui_card(const wchar_t *title, const wchar_t *line, int tone, unsigned hold_ms);
/* the menu panel on the left; NULL hides it */
void gm_ui_panel(const GmPanel *panel);
void gm_ui_set_cards(int on);
void gm_ui_set_accent(int index);
void gm_ui_set_german(int on); /* card badges HINWEIS/FEHLER */

/* menu: state from gm_main.c */
typedef struct {
    const wchar_t *ini;     /* Gripline_Motorsport.ini */
    int steering_active;    /* the 1:1 patch is in this start */
    int steering_setting;   /* [Cockpit] SteeringAnimation as read at the start */
    int hands_setting;      /* [Cockpit] HideHands as read at the start */
    int rotation;           /* degrees from the Azimuth launcher */
    int cars;               /* cars with a 1:1 wheel animation */
    int files_new;          /* the animation files were made in this start */
    const char *steering_why; /* why the wheel is not 1:1 (log text), NULL when it is */
} GmState;
void gm_menu_start(const GmState *state);
/* 1 while key vk is held, the Gripline menu is closed and the key was not held when it closed */
int gm_menu_key_down(int vk);

/* live telemetry (gm_telemetry.c) */
enum { GM_TELE_SPEED, GM_TELE_GRIP, GM_TELE_SIDE, GM_TELE_LONG, GM_TELE_YAW, GM_TELE_SLOPE, GM_TELE_SPRINT, GM_TELE_TOP,
       GM_TELE_BEST, GM_TELE_QUARTER, GM_TELE_SPRINT200, GM_TELE_BRAKING, GM_TELE_COUNT };
#define GM_TELE_SHOW_DEFAULT                                                                                     \
    ((1 << GM_TELE_SPEED) | (1 << GM_TELE_GRIP) | (1 << GM_TELE_SIDE) | (1 << GM_TELE_LONG) | (1 << GM_TELE_YAW) | \
     (1 << GM_TELE_SLOPE) | (1 << GM_TELE_SPRINT) | (1 << GM_TELE_TOP) | (1 << GM_TELE_BEST) |                     \
     (1 << GM_TELE_QUARTER) | (1 << GM_TELE_BRAKING))
enum { GM_TELE_LEFT_MIDDLE, GM_TELE_LEFT_TOP, GM_TELE_LEFT_BOTTOM, GM_TELE_RIGHT_MIDDLE, GM_TELE_RIGHT_TOP,
       GM_TELE_RIGHT_BOTTOM, GM_TELE_POS_COUNT };
enum { GM_TELE_ROW_HERO, GM_TELE_ROW_PILL, GM_TELE_ROW_BAR, GM_TELE_ROW_TEXT, GM_TELE_ROW_SECTION, GM_TELE_ROW_INFO };
#define GM_TELE_ROWS 18
typedef struct {
    wchar_t label[48], value[48];
    int kind, tone;
    float bar; /* -1..1 */
} GmTeleRow;
typedef struct {
    wchar_t title[GM_TEXT];
    GmTeleRow rows[GM_TELE_ROWS];
    unsigned count;
} GmTelePanel;
typedef struct {
    int panel, show, position, opacity, size, imperial;
} GmTeleSettings;
void gm_tele_start(const wchar_t *ini_path, int german);
void gm_tele_set_german(int on);
const GmTeleSettings *gm_tele_settings(void);
void gm_tele_set(const GmTeleSettings *settings);
int gm_tele_has_data(void);
/* own car, from the game: world velocity m/s, body axes (unit), turn rate rad/s;
   real_axes 0 = axes from the driving direction (no slip angle then);
   accel: world acceleration m/s^2 when known (else NULL: worked out from velocity) */
void gm_tele_sample(float dt, const float velocity[3], const float accel[3], const float right[3], const float forward[3],
                    const float up[3], float yaw_rate, int real_axes);
void gm_tele_jump(void); /* the car jumped (restart, rewind): no forces from it, timed runs stop */
void gm_ui_tele(const GmTelePanel *panel); /* overlay: NULL hides it */

/* keyboard driving (gm_keyboard.c) */
int gm_keyboard_start(const wchar_t *ini_path);
int gm_keyboard_enabled(void);
void gm_keyboard_set_enabled(int on);

#endif
