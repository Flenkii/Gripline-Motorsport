#include "../src/gm.h"
#include <stdio.h>
void memory_copy(void *d, const void *s, size_t n) { memmove(d, s, n); }
int memory_equal(const void *a, const void *b, size_t n) { return memcmp(a, b, n) == 0; }
size_t text_length(const char *t) { return strlen(t); }
void log_append(const char *m) { fputs(m, stdout); }
void log_append_value(const char *l, int v) { printf("%s%d\n", l, v); }
static void widen(const char *a, wchar_t *w) { size_t i = 0; for (; a[i]; ++i) w[i] = (wchar_t)a[i]; w[i] = 0; }
int main(int argc, char **argv) {
    static wchar_t in[1024], out[1024];
    widen(argv[1], in); widen(argv[2], out);
    int cars = -1, rot = argc > 3 ? atoi(argv[3]) : 900;
    int r = gm_make_files(in, out, rot, 1, &cars);
    printf("result %d cars %d\n", r, cars);
    r = gm_make_files(in, out, rot, 1, &cars);
    printf("second %d cars %d\n", r, cars);
    gm_files_off(in, out, 1);
    printf("off done\n");
    r = gm_make_files(in, out, rot, 0, &cars);
    printf("again %d cars %d\n", r, cars);
    return 0;
}
