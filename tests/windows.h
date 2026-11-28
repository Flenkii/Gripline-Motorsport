/* Linux shim of the few Win32 calls gm_cockpit.c uses - only for tests (build with -fshort-wchar). */
#define _GNU_SOURCE
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <time.h>
typedef void *HANDLE; typedef uint32_t DWORD; typedef int BOOL; typedef int64_t LONGLONG; typedef uint64_t ULONGLONG;
typedef union { struct { uint32_t LowPart; int32_t HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct { uint32_t dwLowDateTime, dwHighDateTime; } FILETIME;
typedef struct { DWORD dwFileAttributes; FILETIME ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; wchar_t cFileName[260]; } WIN32_FIND_DATAW;
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define MAX_PATH 260
#define GENERIC_READ 1
#define GENERIC_WRITE 2
#define FILE_SHARE_READ 1
#define OPEN_EXISTING 3
#define CREATE_ALWAYS 2
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_BEGIN 0
#define HEAP_ZERO_MEMORY 8
static inline void to_utf8(const wchar_t *w, char *o) { size_t i = 0; for (; w[i]; ++i) o[i] = w[i] == L'\\' ? '/' : (char)w[i]; o[i] = 0; }
static inline HANDLE CreateFileW(const wchar_t *p, DWORD acc, DWORD sh, void *sa, DWORD disp, DWORD fl, HANDLE t) {
    (void)sh; (void)sa; (void)fl; (void)t; (void)disp; char b[4096]; to_utf8(p, b);
    FILE *f = fopen(b, acc & GENERIC_WRITE ? "wb" : "rb"); return f ? (HANDLE)f : INVALID_HANDLE_VALUE; }
static inline BOOL ReadFile(HANDLE h, void *buf, DWORD n, DWORD *got, void *o) { (void)o; *got = (DWORD)fread(buf, 1, n, (FILE *)h); return 1; }
static inline BOOL WriteFile(HANDLE h, const void *buf, DWORD n, DWORD *w, void *o) { (void)o; *w = (DWORD)fwrite(buf, 1, n, (FILE *)h); return 1; }
static inline BOOL CloseHandle(HANDLE h) { fclose((FILE *)h); return 1; }
static inline BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER d, LARGE_INTEGER *n, DWORD m) { (void)n; (void)m; return fseeko((FILE *)h, d.QuadPart, SEEK_SET) == 0; }
static inline BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER *s) { long c = ftello((FILE *)h); fseeko((FILE *)h, 0, SEEK_END); s->QuadPart = ftello((FILE *)h); fseeko((FILE *)h, c, SEEK_SET); return 1; }
static inline BOOL DeleteFileW(const wchar_t *p) { char b[4096]; to_utf8(p, b); return remove(b) == 0; }
static inline BOOL CreateDirectoryW(const wchar_t *p, void *s) { (void)s; char b[4096]; to_utf8(p, b); return mkdir(b, 0755) == 0; }
static inline HANDLE GetProcessHeap(void) { return (HANDLE)1; }
static inline void *HeapAlloc(HANDLE h, DWORD f, size_t n) { (void)h; (void)f; return calloc(1, n); }
static inline BOOL HeapFree(HANDLE h, DWORD f, void *p) { (void)h; (void)f; free(p); return 1; }
static inline ULONGLONG GetTickCount64(void) { return (ULONGLONG)time(NULL) * 1000; }
typedef struct { DIR *d; char dir[4096]; char pat[256]; } FindState;
static inline BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW *f) {
    FindState *s = h; struct dirent *e;
    while ((e = readdir(s->d))) { if (fnmatch(s->pat, e->d_name, FNM_CASEFOLD)) continue;
        char full[8192]; snprintf(full, sizeof full, "%s/%s", s->dir, e->d_name); struct stat st; stat(full, &st);
        memset(f, 0, sizeof *f); f->nFileSizeLow = (DWORD)st.st_size; f->ftLastWriteTime.dwLowDateTime = (uint32_t)st.st_mtime;
        f->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0;
        size_t i = 0; for (; e->d_name[i]; ++i) f->cFileName[i] = (wchar_t)(unsigned char)e->d_name[i]; f->cFileName[i] = 0; return 1; }
    return 0; }
static inline HANDLE FindFirstFileW(const wchar_t *p, WIN32_FIND_DATAW *f) {
    FindState *s = calloc(1, sizeof *s); char b[4096]; to_utf8(p, b); char *sl = strrchr(b, '/');
    *sl = 0; strcpy(s->dir, b); strcpy(s->pat, sl + 1); s->d = opendir(s->dir);
    if (!s->d || !FindNextFileW(s, f)) { free(s); return INVALID_HANDLE_VALUE; } return s; }
static inline BOOL FindClose(HANDLE h) { FindState *s = h; closedir(s->d); free(s); return 1; }
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
static inline DWORD GetFileAttributesW(const wchar_t *p) { char b[4096]; to_utf8(p, b); struct stat st; if (stat(b, &st)) return INVALID_FILE_ATTRIBUTES; return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL; }
static inline BOOL SetFileAttributesW(const wchar_t *p, DWORD a) { (void)p; (void)a; return 1; }
static inline BOOL RemoveDirectoryW(const wchar_t *p) { char b[4096]; to_utf8(p, b); return rmdir(b) == 0; }
typedef void *HWND;
