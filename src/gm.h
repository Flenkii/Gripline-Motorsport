/* Gripline Motorsport - Forza Motorsport 5 (Xbox One 1.0.0.20) on Azimuth, as an Extra Options plugin. */
#ifndef GRIPLINE_MOTORSPORT_H
#define GRIPLINE_MOTORSPORT_H
#include <windows.h>
#include <stdint.h>
#include <stddef.h>

#define GM_VERSION "0.6.0"
#define GM_VERSION_W L"0.6.0"
#define PATH_CAPACITY 1024
#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

void memory_copy(void *destination, const void *source, size_t size);
int memory_equal(const void *left, const void *right, size_t size);
size_t text_length(const char *text);

void log_append(const char *message);
void log_append_value(const char *label, int value);

/* gm_cockpit.c */
unsigned char *gm_steering_gr2(const unsigned char *src, size_t length, double maxdeg, size_t *out_length,
                               const char **why);
int gm_hide_hands(unsigned char *data, size_t length);
unsigned char *gripline_zip_extract(const wchar_t *zip_path, const char *entry, uint32_t *size);
void gripline_zip_free(void *data);

/* gm_files.c: makes media\cars\<car>\...\leftRightTurn.gr2 (+ hands) if the rotation or the game changed */
/* returns 0 = failed, 1 = up to date, 2 = made now; *cars = cars with a 1:1 wheel animation */
int gm_make_files(const wchar_t *game_media, const wchar_t *out_media, int rotation, int hide_hands, int *cars);

void gm_files_off(const wchar_t *game_media, const wchar_t *out_media, int hide_hands);

/* gm_main.c: a page (RW) within 2 GB of the game image */
void *gm_alloc_near(uint64_t base);
/* gm_car.c: finds the own car and feeds the live telemetry */
void gm_car_start(uint8_t *game_base);

#endif
