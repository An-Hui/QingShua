#ifndef QS_COMMON_H
#define QS_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <time.h>

typedef unsigned char u8;

/* ---------- dynamic byte/string buffer ---------- */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} Buf;

void buf_init(Buf *b);
void buf_free(Buf *b);
void buf_clear(Buf *b);
int  buf_reserve(Buf *b, size_t extra);
void buf_append(Buf *b, const void *p, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_putc(Buf *b, char c);
void buf_printf(Buf *b, const char *fmt, ...);
const char *buf_cstr(Buf *b);
char *buf_detach(Buf *b);

/* ---------- memory & strings ---------- */
void *xmalloc(size_t n);
void *xcalloc(size_t n, size_t sz);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);
char *trim_dup(const char *s, size_t len);
char *str_lower_dup(const char *s);
int  ascii_ieq(const char *a, const char *b);
int  ascii_icontains(const char *hay, const char *needle);

/* UTF-8 helpers */
size_t utf8_decode(const unsigned char *s, size_t len, uint32_t *cp);
void   utf8_encode(Buf *b, uint32_t cp);

/* ---------- hashing ---------- */
uint64_t fnv1a_64(const void *data, size_t len);
void hex_u64(uint64_t v, char out[17]);
int  parse_hex_u64(const char *s, uint64_t *out);

/* ---------- JSON ---------- */
void json_escape(Buf *b, const char *s);
void json_string(Buf *b, const char *s);

/* ---------- URL / form ---------- */
char *url_decode(const char *s, size_t len);
void  url_encode(Buf *b, const char *s);
bool  form_get(const char *body, size_t len, const char *key, char *out, size_t outsz);
bool  query_get(const char *query, const char *key, char *out, size_t outsz);

/* ---------- dates ---------- */
int  day_key(time_t t);
void day_to_iso(int day, char out[11]);
int  parse_day_key(const char *s);
int  day_add(int day, int delta);
int  day_diff(int later, int earlier);

/* ---------- filesystem / files ---------- */
char *file_read_all(const char *path, size_t *out_len);
char *file_read_all_w(const wchar_t *path, size_t *out_len);
int   file_write_atomic(const char *path, const void *data, size_t len);
int   mkdir_p(const char *path);
void  path_join(char *out, size_t outsz, const char *a, const char *b);
char *basename_noext(const char *path);

/* ---------- hex encoding for persistence ---------- */
void hex_encode(Buf *out, const void *data, size_t len);
char *hex_decode_dup(const char *hex, size_t *out_len);

#endif