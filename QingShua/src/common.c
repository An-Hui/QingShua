#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#include <direct.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* ================= buffer ================= */

void buf_init(Buf *b) { b->data = NULL; b->len = 0; b->cap = 0; }

void buf_free(Buf *b) { free(b->data); b->data = NULL; b->len = b->cap = 0; }

void buf_clear(Buf *b) { b->len = 0; if (b->data) b->data[0] = '\0'; }

int buf_reserve(Buf *b, size_t extra) {
    size_t need = b->len + extra + 1;
    if (need <= b->cap) return 0;
    size_t cap = b->cap ? b->cap : 128;
    while (cap < need) {
        if (cap > (size_t)-1 / 2) return -1;
        cap *= 2;
    }
    char *p = (char *)realloc(b->data, cap);
    if (!p) return -1;
    b->data = p;
    b->cap = cap;
    return 0;
}

void buf_append(Buf *b, const void *p, size_t n) {
    if (buf_reserve(b, n) != 0) return;
    if (n) memcpy(b->data + b->len, p, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void buf_puts(Buf *b, const char *s) {
    if (!s) s = "";
    buf_append(b, s, strlen(s));
}

void buf_putc(Buf *b, char c) {
    if (buf_reserve(b, 1) != 0) return;
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
}

void buf_printf(Buf *b, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) { va_end(ap2); return; }
    if (buf_reserve(b, (size_t)n) != 0) { va_end(ap2); return; }
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

const char *buf_cstr(Buf *b) {
    if (!b->data) buf_reserve(b, 0);
    if (b->data) b->data[b->len] = '\0';
    return b->data ? b->data : "";
}

char *buf_detach(Buf *b) {
    if (!b->data) buf_reserve(b, 0);
    char *p = b->data;
    b->data = NULL; b->len = b->cap = 0;
    return p;
}

/* ================= memory & strings ================= */

void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
    return p;
}

void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n ? n : 1, sz ? sz : 1);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
    return p;
}

void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) { fprintf(stderr, "out of memory\n"); exit(1); }
    return q;
}

char *xstrdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)xmalloc(n + 1);
    memcpy(p, s, n + 1);
    return p;
}

char *xstrndup(const char *s, size_t n) {
    if (!s) return NULL;
    char *p = (char *)xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static size_t ws_len_at(const unsigned char *p, size_t avail) {
    if (avail == 0) return 0;
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\v' || *p == '\f') return 1;
    if (avail >= 2 && p[0] == 0xC2 && p[1] == 0xA0) return 2;
    if (avail >= 3 && p[0] == 0xE3 && p[1] == 0x80 && p[2] == 0x80) return 3;
    return 0;
}

char *trim_dup(const char *s, size_t len) {
    if (!s) return xstrdup("");
    size_t start = 0, end = len;
    while (start < end) {
        size_t w = ws_len_at((const unsigned char *)s + start, end - start);
        if (!w) break;
        start += w;
    }
    while (end > start) {
        unsigned char c = (unsigned char)s[end - 1];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f') { end--; continue; }
        if (end - start >= 2 && (unsigned char)s[end - 2] == 0xC2 && c == 0xA0) { end -= 2; continue; }
        if (end - start >= 3 && (unsigned char)s[end - 3] == 0xE3 &&
            (unsigned char)s[end - 2] == 0x80 && c == 0x80) { end -= 3; continue; }
        break;
    }
    return xstrndup(s + start, end - start);
}

char *str_lower_dup(const char *s) {
    if (!s) return xstrdup("");
    size_t n = strlen(s);
    char *p = (char *)xmalloc(n + 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        p[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : (char)c;
    }
    p[n] = '\0';
    return p;
}

int ascii_ieq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

int ascii_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !*needle) return 1;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

size_t utf8_decode(const unsigned char *s, size_t len, uint32_t *cp) {
    if (len == 0) { *cp = 0; return 0; }
    unsigned char c = s[0];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && len >= 2 && (s[1] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x1F) << 6) | (s[1] & 0x3F);
        if (v >= 0x80) { *cp = v; return 2; }
    } else if ((c & 0xF0) == 0xE0 && len >= 3 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        if (v >= 0x800) { *cp = v; return 3; }
    } else if ((c & 0xF8) == 0xF0 && len >= 4 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) | ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        if (v >= 0x10000 && v <= 0x10FFFF) { *cp = v; return 4; }
    }
    *cp = c;
    return 1;
}

void utf8_encode(Buf *b, uint32_t cp) {
    char tmp[4];
    size_t n = 0;
    if (cp < 0x80) { tmp[0] = (char)cp; n = 1; }
    else if (cp < 0x800) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    } else if (cp <= 0x10FFFF) {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    } else {
        tmp[0] = '?'; n = 1;
    }
    buf_append(b, tmp, n);
}

/* ================= hashing / hex ================= */

uint64_t fnv1a_64(const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

void hex_u64(uint64_t v, char out[17]) {
    static const char *hex = "0123456789abcdef";
    for (int i = 15; i >= 0; i--) { out[i] = hex[v & 15]; v >>= 4; }
    out[16] = '\0';
}

int parse_hex_u64(const char *s, uint64_t *out) {
    if (!s || !*s) return -1;
    uint64_t v = 0;
    int digits = 0;
    for (; *s; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        else return -1;
        if (digits >= 16) return -1;
        v = (v << 4) | (uint64_t)d;
        digits++;
    }
    if (digits == 0) return -1;
    *out = v;
    return 0;
}

/* ================= JSON ================= */

void json_escape(Buf *b, const char *s) {
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        switch (c) {
            case '"':  buf_puts(b, "\\\""); break;
            case '\\': buf_puts(b, "\\\\"); break;
            case '\b': buf_puts(b, "\\b"); break;
            case '\f': buf_puts(b, "\\f"); break;
            case '\n': buf_puts(b, "\\n"); break;
            case '\r': buf_puts(b, "\\r"); break;
            case '\t': buf_puts(b, "\\t"); break;
            default:
                if (c < 0x20) buf_printf(b, "\\u%04x", c);
                else buf_putc(b, (char)c);
        }
    }
}

void json_string(Buf *b, const char *s) {
    buf_putc(b, '"');
    json_escape(b, s ? s : "");
    buf_putc(b, '"');
}

/* ================= URL / form ================= */

static int hex_val(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

char *url_decode(const char *s, size_t len) {
    char *out = (char *)xmalloc(len + 1);
    size_t o = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '+') { out[o++] = ' '; continue; }
        if (c == '%' && i + 2 < len) {
            int a = hex_val((unsigned char)s[i + 1]), b = hex_val((unsigned char)s[i + 2]);
            if (a >= 0 && b >= 0) {
                out[o++] = (char)((a << 4) | b);
                i += 2;
                continue;
            }
        }
        out[o++] = (char)c;
    }
    out[o] = '\0';
    return out;
}

void url_encode(Buf *b, const char *s) {
    static const char *hex = "0123456789ABCDEF";
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            buf_putc(b, (char)c);
        } else if (c == ' ') {
            buf_putc(b, '+');
        } else {
            buf_putc(b, '%'); buf_putc(b, hex[c >> 4]); buf_putc(b, hex[c & 15]);
        }
    }
}

static bool kv_get_impl(const char *s, size_t len, char sep, const char *key, char *out, size_t outsz) {
    if (!s || !key || !out || outsz == 0) return false;
    size_t klen = strlen(key);
    size_t pos = 0;
    while (pos <= len) {
        size_t end = pos;
        while (end < len && s[end] != sep) end++;
        size_t eq = pos;
        while (eq < end && s[eq] != '=') eq++;
        size_t raw_klen = eq - pos;
        /* tolerate encoded keys too */
        char *dec_key = url_decode(s + pos, raw_klen);
        bool match = (raw_klen == klen && memcmp(s + pos, key, klen) == 0) ||
                     (strlen(dec_key) == klen && memcmp(dec_key, key, klen) == 0);
        if (match) {
            size_t vlen = (eq < end) ? (end - eq - 1) : 0;
            char *v = url_decode(s + eq + 1, vlen);
            size_t vl = strlen(v);
            if (vl >= outsz) vl = outsz - 1;
            memcpy(out, v, vl);
            out[vl] = '\0';
            free(v); free(dec_key);
            return true;
        }
        free(dec_key);
        if (end >= len) break;
        pos = end + 1;
    }
    return false;
}

bool form_get(const char *body, size_t len, const char *key, char *out, size_t outsz) {
    return kv_get_impl(body, len, '&', key, out, outsz);
}

bool query_get(const char *query, const char *key, char *out, size_t outsz) {
    if (!query) return false;
    if (*query == '?') query++;
    return kv_get_impl(query, strlen(query), '&', key, out, outsz);
}

/* ================= dates ================= */

static int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int *y, int *m, int *d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t yy = (int64_t)yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned dd = doy - (153 * mp + 2) / 5 + 1;
    const unsigned mm = mp + (mp < 10 ? 3 : -9);
    *y = (int)(yy + (mm <= 2));
    *m = (int)mm;
    *d = (int)dd;
}

static int ymd_to_key(int y, int m, int d) { return y * 10000 + m * 100 + d; }

static void key_to_ymd(int key, int *y, int *m, int *d) {
    *y = key / 10000; *m = (key / 100) % 100; *d = key % 100;
}

int day_key(time_t t) {
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    return ymd_to_key(tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
}

void day_to_iso(int day, char out[11]) {
    int y, m, d;
    key_to_ymd(day, &y, &m, &d);
    snprintf(out, 11, "%04d-%02d-%02d", y, m, d);
}

int parse_day_key(const char *s) {
    if (!s) return 0;
    int y = 0, m = 0, d = 0;
    if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int maxd = mdays[m - 1];
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) maxd = 29;
    if (d > maxd) return 0;
    return ymd_to_key(y, m, d);
}

int day_add(int day, int delta) {
    int y, m, d;
    key_to_ymd(day, &y, &m, &d);
    int64_t z = days_from_civil(y, (unsigned)m, (unsigned)d) + delta;
    int ny, nm, nd;
    civil_from_days(z, &ny, &nm, &nd);
    return ymd_to_key(ny, nm, nd);
}

int day_diff(int later, int earlier) {
    int y1, m1, d1, y2, m2, d2;
    key_to_ymd(later, &y1, &m1, &d1);
    key_to_ymd(earlier, &y2, &m2, &d2);
    return (int)(days_from_civil(y1, (unsigned)m1, (unsigned)d1) - days_from_civil(y2, (unsigned)m2, (unsigned)d2));
}

/* ================= filesystem ================= */

char *file_read_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)xmalloc((size_t)sz + 1);
    size_t rd = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

char *file_read_all_w(const wchar_t *path, size_t *out_len) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER li;
    if (!GetFileSizeEx(h, &li) || li.QuadPart < 0 || li.QuadPart > (LONGLONG)512 * 1024 * 1024) {
        CloseHandle(h);
        return NULL;
    }
    size_t sz = (size_t)li.QuadPart;
    char *buf = (char *)xmalloc(sz + 1);
    size_t got = 0;
    while (got < sz) {
        DWORD want = (DWORD)((sz - got) > 0x100000 ? 0x100000 : (sz - got));
        DWORD rd = 0;
        if (!ReadFile(h, buf + got, want, &rd, NULL) || rd == 0) break;
        got += rd;
    }
    CloseHandle(h);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

int file_write_atomic(const char *path, const void *data, size_t len) {
    char tmp[1200];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    size_t wr = len ? fwrite(data, 1, len, f) : 0;
    int bad = (wr != len) || fflush(f) != 0;
    if (fclose(f) != 0) bad = 1;
    if (bad) { remove(tmp); return -1; }
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        remove(path);
        if (rename(tmp, path) != 0) { remove(tmp); return -1; }
    }
#else
    if (rename(tmp, path) != 0) { remove(tmp); return -1; }
#endif
    return 0;
}

int mkdir_p(const char *path) {
    if (!path || !*path) return -1;
    char tmp[1024];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    for (size_t i = 3; i < n; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char save = tmp[i];
            tmp[i] = '\0';
            _mkdir(tmp);
            tmp[i] = save;
        }
    }
    if (_mkdir(tmp) != 0 && errno != EEXIST) return -1;
    return 0;
}

void path_join(char *out, size_t outsz, const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    size_t al = strlen(a);
    if (al > 0 && (a[al - 1] == '/' || a[al - 1] == '\\')) snprintf(out, outsz, "%s%s", a, b);
    else snprintf(out, outsz, "%s/%s", a, b);
}

char *basename_noext(const char *path) {
    if (!path) return xstrdup("我的题库");
    const char *p = path;
    for (const char *q = path; *q; q++) if (*q == '/' || *q == '\\') p = q + 1;
    char *s = xstrdup(p);
    char *dot = strrchr(s, '.');
    if (dot && dot != s) *dot = '\0';
    /* trim */
    char *t = trim_dup(s, strlen(s));
    free(s);
    if (!*t) { free(t); return xstrdup("我的题库"); }
    return t;
}

/* ================= hex persistence ================= */

void hex_encode(Buf *out, const void *data, size_t len) {
    static const char *hex = "0123456789abcdef";
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < len; i++) {
        buf_putc(out, hex[p[i] >> 4]);
        buf_putc(out, hex[p[i] & 15]);
    }
}

char *hex_decode_dup(const char *hex, size_t *out_len) {
    if (!hex) hex = "";
    size_t n = strlen(hex) / 2;
    char *out = (char *)xmalloc(n + 1);
    size_t o = 0;
    for (size_t i = 0; i + 1 < strlen(hex); i += 2) {
        int a = hex_val((unsigned char)hex[i]), b = hex_val((unsigned char)hex[i + 1]);
        if (a < 0 || b < 0) break;
        out[o++] = (char)((a << 4) | b);
    }
    out[o] = '\0';
    if (out_len) *out_len = o;
    return out;
}