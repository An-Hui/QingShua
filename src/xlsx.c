#include "xlsx.h"
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "miniz.h"

#define XLSX_MAX_SHEETS 128
#define XLSX_MAX_ROWS   300000
#define XLSX_MAX_COLS   64
#define XLSX_MAX_ENTRY  (160u * 1024u * 1024u)

/* ================= minimal XML tokenizer ================= */

typedef struct {
    const char *tag_start;  /* points at '<' */
    const char *after_open; /* points just after '>' */
    const char *next;       /* next scan position */
    int is_close;
    int self_close;
    char local[40];         /* lower-cased local name */
} XmlTok;

static const char *find_sub(const char *hay, const char *end, const char *needle) {
    size_t nl = strlen(needle);
    if (nl == 0) return hay;
    while (hay + nl <= end) {
        const char *p = (const char *)memchr(hay, needle[0], (size_t)(end - hay - nl + 1));
        if (!p) return NULL;
        if (memcmp(p, needle, nl) == 0) return p;
        hay = p + 1;
    }
    return NULL;
}

static void lower_copy(char *dst, size_t dstsz, const char *src, size_t n) {
    size_t o = 0;
    for (size_t i = 0; i < n && o + 1 < dstsz; i++) dst[o++] = (char)tolower((unsigned char)src[i]);
    dst[o] = '\0';
}

static int xml_next_tok(const char *p, const char *end, XmlTok *t) {
    memset(t, 0, sizeof(*t));
    while (p < end) {
        const char *lt = (const char *)memchr(p, '<', (size_t)(end - p));
        if (!lt) return 0;
        if (lt + 4 <= end && memcmp(lt, "<!--", 4) == 0) {
            const char *e = find_sub(lt + 4, end, "-->");
            if (!e) return 0;
            p = e + 3;
            continue;
        }
        if (lt + 9 <= end && memcmp(lt, "<![CDATA[", 9) == 0) {
            const char *e = find_sub(lt + 9, end, "]]>");
            if (!e) return 0;
            p = e + 3;
            continue;
        }
        if (lt + 2 <= end && lt[1] == '?') {
            const char *e = find_sub(lt + 2, end, "?>");
            if (!e) return 0;
            p = e + 2;
            continue;
        }
        if (lt + 2 <= end && lt[1] == '!') {
            /* DOCTYPE or similar: skip to next '>' */
            const char *e = (const char *)memchr(lt + 2, '>', (size_t)(end - (lt + 2)));
            if (!e) return 0;
            p = e + 1;
            continue;
        }
        /* find tag end, respecting quotes */
        const char *q = lt + 1;
        char quote = 0;
        int is_close = 0;
        if (q < end && *q == '/') { is_close = 1; q++; }
        const char *name_start = q;
        while (q < end && *q != '>' && *q != '/' && !isspace((unsigned char)*q)) q++;
        const char *name_end = q;
        if (name_end == name_start) {
            /* malformed or angular text; skip one char */
            p = lt + 1;
            continue;
        }
        const char *gt = q;
        while (gt < end) {
            char c = *gt;
            if (quote) {
                if (c == quote) quote = 0;
            } else if (c == '\'' || c == '"') {
                quote = c;
            } else if (c == '>') {
                break;
            }
            gt++;
        }
        if (gt >= end) return 0;
        /* local name: after last ':' */
        const char *ls = name_start;
        for (const char *r = name_start; r < name_end; r++) if (*r == ':') ls = r + 1;
        lower_copy(t->local, sizeof(t->local), ls, (size_t)(name_end - ls));
        t->tag_start = lt;
        t->after_open = gt + 1;
        t->next = gt + 1;
        t->is_close = is_close;
        int self = 0;
        const char *r = gt - 1;
        while (r > lt && isspace((unsigned char)*r)) r--;
        if (r > lt && *r == '/') self = 1;
        t->self_close = self;
        return 1;
    }
    return 0;
}

static int xml_find_close(const char *p, const char *end, const char *name,
                          const char **close_start, const char **after_close) {
    XmlTok t;
    while (xml_next_tok(p, end, &t)) {
        if (t.is_close && strcmp(t.local, name) == 0) {
            if (close_start) *close_start = t.tag_start;
            if (after_close) *after_close = t.after_open;
            return 1;
        }
        p = t.next;
    }
    return 0;
}

/* ================= XML entity decoding ================= */

static char *xml_unescape_dup(const char *s, size_t len) {
    Buf b; buf_init(&b);
    const char *end = s + len;
    const char *p = s;
    while (p < end) {
        if (*p != '&') { buf_putc(&b, *p++); continue; }
        const char *semi = (const char *)memchr(p, ';', (size_t)(end - p));
        if (!semi || semi - p > 14) { buf_putc(&b, *p++); continue; }
        const char *ent = p + 1;
        size_t elen = (size_t)(semi - ent);
        if (elen == 2 && memcmp(ent, "lt", 2) == 0) buf_putc(&b, '<');
        else if (elen == 2 && memcmp(ent, "gt", 2) == 0) buf_putc(&b, '>');
        else if (elen == 3 && memcmp(ent, "amp", 3) == 0) buf_putc(&b, '&');
        else if (elen == 4 && memcmp(ent, "quot", 4) == 0) buf_putc(&b, '"');
        else if (elen == 4 && memcmp(ent, "apos", 4) == 0) buf_putc(&b, '\'');
        else if (elen >= 2 && ent[0] == '#') {
            uint32_t cp = 0;
            int ok = 0;
            if (ent[1] == 'x' || ent[1] == 'X') {
                ok = elen > 2;
                for (size_t i = 2; i < elen && ok; i++) {
                    int c = (unsigned char)ent[i];
                    int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                            (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
                    if (d < 0) { ok = 0; break; }
                    cp = (cp << 4) | (uint32_t)d;
                    if (cp > 0x10FFFF) { ok = 0; break; }
                }
            } else {
                ok = 1;
                for (size_t i = 1; i < elen && ok; i++) {
                    int c = (unsigned char)ent[i];
                    if (c < '0' || c > '9') { ok = 0; break; }
                    cp = cp * 10u + (uint32_t)(c - '0');
                    if (cp > 0x10FFFF) { ok = 0; break; }
                }
            }
            if (ok && cp != 0) {
                /* surrogate pairs are sometimes emitted as two numeric refs */
                utf8_encode(&b, cp);
            } else {
                buf_append(&b, p, (size_t)(semi - p + 1));
            }
        } else {
            buf_putc(&b, *p++);
            continue;
        }
        p = semi + 1;
    }
    char *out = buf_detach(&b);
    return out ? out : xstrdup("");
}

static char *xml_attr_dup(const char *tag_start, const char *after_open, const char *want) {
    const char *p = tag_start + 1;
    if (p < after_open && *p == '/') p++;
    while (p < after_open && *p != '>' && *p != '/' && !isspace((unsigned char)*p)) p++; /* skip name */
    while (p < after_open) {
        while (p < after_open && isspace((unsigned char)*p)) p++;
        if (p >= after_open || *p == '>' || *p == '/') break;
        const char *ns = p;
        while (p < after_open && !isspace((unsigned char)*p) && *p != '=' && *p != '>' && *p != '/') p++;
        const char *ne = p;
        while (p < after_open && isspace((unsigned char)*p)) p++;
        if (p >= after_open || *p != '=') continue;
        p++;
        while (p < after_open && isspace((unsigned char)*p)) p++;
        if (p >= after_open || (*p != '"' && *p != '\'')) continue;
        char q = *p++;
        const char *vs = p;
        while (p < after_open && *p != q) p++;
        const char *ve = p;
        if (p < after_open) p++;
        size_t nlen = (size_t)(ne - ns);
        if (strlen(want) == nlen) {
            size_t i = 0;
            while (i < nlen && tolower((unsigned char)ns[i]) == tolower((unsigned char)want[i])) i++;
            if (i == nlen) return xml_unescape_dup(vs, (size_t)(ve - vs));
        }
    }
    return NULL;
}

/* ================= shared string text collection ================= */

static void collect_t_text(const char *start, const char *end, Buf *out) {
    XmlTok t;
    const char *p = start;
    while (p < end && xml_next_tok(p, end, &t)) {
        if (t.is_close) { p = t.next; continue; }
        if (strcmp(t.local, "rph") == 0) {
            if (t.self_close) { p = t.next; continue; }
            const char *after = NULL;
            if (!xml_find_close(t.after_open, end, "rph", NULL, &after)) break;
            p = after;
            continue;
        }
        if (strcmp(t.local, "t") == 0) {
            if (t.self_close) { p = t.next; continue; }
            const char *cs = NULL, *after = NULL;
            if (!xml_find_close(t.after_open, end, "t", &cs, &after)) break;
            char *txt = xml_unescape_dup(t.after_open, (size_t)(cs - t.after_open));
            buf_puts(out, txt);
            free(txt);
            p = after;
            continue;
        }
        p = t.next;
    }
}

static char *extract_tag_text(const char *start, const char *end, const char *name) {
    XmlTok t;
    const char *p = start;
    while (p < end && xml_next_tok(p, end, &t)) {
        if (!t.is_close && strcmp(t.local, name) == 0) {
            if (t.self_close) return xstrdup("");
            const char *cs = NULL, *after = NULL;
            if (!xml_find_close(t.after_open, end, name, &cs, &after)) return xstrdup("");
            return xml_unescape_dup(t.after_open, (size_t)(cs - t.after_open));
        }
        p = t.next;
    }
    return NULL;
}

/* ================= zip helpers ================= */

static char *zip_extract(mz_zip_archive *zip, const char *name, size_t *out_len) {
    size_t sz = 0;
    void *p = mz_zip_reader_extract_file_to_heap(zip, name, &sz, 0);
    if (!p) return NULL;
    if (sz > XLSX_MAX_ENTRY) { mz_free(p); return NULL; }
    char *s = (char *)xmalloc(sz + 1);
    memcpy(s, p, sz);
    s[sz] = '\0';
    mz_free(p);
    if (out_len) *out_len = sz;
    return s;
}

/* ================= sharedStrings ================= */

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} SharedStrings;

static void shared_push(SharedStrings *ss, char *s) {
    if (ss->count == ss->cap) {
        ss->cap = ss->cap ? ss->cap * 2 : 256;
        ss->items = (char **)xrealloc(ss->items, ss->cap * sizeof(char *));
    }
    ss->items[ss->count++] = s;
}

static void parse_shared_strings(const char *xml, size_t len, SharedStrings *ss) {
    memset(ss, 0, sizeof(*ss));
    if (!xml) return;
    const char *end = xml + len;
    XmlTok t;
    const char *p = xml;
    while (p < end && xml_next_tok(p, end, &t)) {
        if (t.is_close) { p = t.next; continue; }
        if (strcmp(t.local, "si") == 0) {
            if (t.self_close) { shared_push(ss, xstrdup("")); p = t.next; continue; }
            const char *cs = NULL, *after = NULL;
            if (!xml_find_close(t.after_open, end, "si", &cs, &after)) break;
            Buf b; buf_init(&b);
            collect_t_text(t.after_open, cs, &b);
            char *s = buf_detach(&b);
            shared_push(ss, s ? s : xstrdup(""));
            p = after;
            continue;
        }
        p = t.next;
    }
}

static void shared_free(SharedStrings *ss) {
    for (size_t i = 0; i < ss->count; i++) free(ss->items[i]);
    free(ss->items);
    memset(ss, 0, sizeof(*ss));
}

/* ================= workbook / rels ================= */

typedef struct {
    char *name;
    char *rid;
    int hidden;
} SheetRef;

typedef struct {
    char *id;
    char *target;
} RelRef;

static int parse_workbook_sheets(const char *xml, size_t len, SheetRef **out_refs, int *out_n) {
    *out_refs = NULL; *out_n = 0;
    if (!xml) return -1;
    const char *end = xml + len;
    XmlTok t;
    const char *p = xml;
    SheetRef *refs = NULL; int n = 0, cap = 0;
    while (p < end && xml_next_tok(p, end, &t)) {
        if (!t.is_close && strcmp(t.local, "sheet") == 0) {
            char *name = xml_attr_dup(t.tag_start, t.after_open, "name");
            char *state = xml_attr_dup(t.tag_start, t.after_open, "state");
            char *rid = xml_attr_dup(t.tag_start, t.after_open, "r:id");
            if (!rid) rid = xml_attr_dup(t.tag_start, t.after_open, "id");
            if (n < XLSX_MAX_SHEETS) {
                if (n == cap) { cap = cap ? cap * 2 : 8; refs = (SheetRef *)xrealloc(refs, (size_t)cap * sizeof(SheetRef)); }
                refs[n].name = name ? name : xstrdup("Sheet");
                refs[n].rid = rid ? rid : xstrdup("");
                refs[n].hidden = state && (ascii_ieq(state, "hidden") || ascii_ieq(state, "veryHidden"));
                n++;
            } else {
                free(name); free(rid);
            }
            free(state);
        }
        p = t.next;
    }
    *out_refs = refs; *out_n = n;
    return n > 0 ? 0 : -1;
}

static int parse_rels(const char *xml, size_t len, RelRef **out_rels, int *out_n) {
    *out_rels = NULL; *out_n = 0;
    if (!xml) return 0;
    const char *end = xml + len;
    XmlTok t;
    const char *p = xml;
    RelRef *rels = NULL; int n = 0, cap = 0;
    while (p < end && xml_next_tok(p, end, &t)) {
        if (!t.is_close && strcmp(t.local, "relationship") == 0) {
            char *id = xml_attr_dup(t.tag_start, t.after_open, "Id");
            char *target = xml_attr_dup(t.tag_start, t.after_open, "Target");
            if (id && target) {
                if (n == cap) { cap = cap ? cap * 2 : 16; rels = (RelRef *)xrealloc(rels, (size_t)cap * sizeof(RelRef)); }
                rels[n].id = id; rels[n].target = target; n++;
            } else { free(id); free(target); }
        }
        p = t.next;
    }
    *out_rels = rels; *out_n = n;
    return 0;
}

static const char *rel_target(RelRef *rels, int n, const char *rid) {
    if (!rid || !*rid) return NULL;
    for (int i = 0; i < n; i++) if (ascii_ieq(rels[i].id, rid)) return rels[i].target;
    return NULL;
}

/* ================= worksheet ================= */

typedef struct {
    XlsxRow *rows;
    int count;
    int cap;
} RowVec;

static void rowvec_push(RowVec *rv, XlsxRow row) {
    if (rv->count == rv->cap) {
        rv->cap = rv->cap ? rv->cap * 2 : 64;
        rv->rows = (XlsxRow *)xrealloc(rv->rows, (size_t)rv->cap * sizeof(XlsxRow));
    }
    rv->rows[rv->count++] = row;
}

static int col_from_ref(const char *ref) {
    if (!ref) return -1;
    int col = 0, n = 0;
    for (const char *p = ref; *p && n < 4; p++, n++) {
        if (*p >= 'A' && *p <= 'Z') col = col * 26 + (*p - 'A' + 1);
        else if (*p >= 'a' && *p <= 'z') col = col * 26 + (*p - 'a' + 1);
        else break;
    }
    return n > 0 ? col - 1 : -1;
}

static int parse_worksheet(const char *xml, size_t len, const SharedStrings *ss, XlsxSheet *sh) {
    sh->rows = NULL; sh->n_rows = 0;
    if (!xml || len == 0) return 0;
    const char *end = xml + len;
    XmlTok t;
    const char *p = xml;
    int in_sheetdata = 0;
    RowVec rv; memset(&rv, 0, sizeof(rv));

    while (p < end && xml_next_tok(p, end, &t)) {
        if (!in_sheetdata) {
            if (!t.is_close && strcmp(t.local, "sheetdata") == 0) {
                if (t.self_close) break;
                in_sheetdata = 1;
            }
            p = t.next;
            continue;
        }
        if (t.is_close && strcmp(t.local, "sheetdata") == 0) break;
        if (t.is_close || strcmp(t.local, "row") != 0) { p = t.next; continue; }
        if (t.self_close) { p = t.next; continue; }
        if (rv.count >= XLSX_MAX_ROWS) break;

        char *cells[XLSX_MAX_COLS];
        memset(cells, 0, sizeof(cells));
        int maxcol = -1, lastcol = -1;
        const char *row_after = NULL;
        int has_row_close = xml_find_close(t.after_open, end, "row", NULL, &row_after);
        const char *row_end = has_row_close ? row_after : end;
        const char *rp = t.after_open;
        XmlTok ct;
        while (rp < row_end && xml_next_tok(rp, row_end, &ct)) {
            if (ct.is_close) { rp = ct.next; continue; }
            if (strcmp(ct.local, "c") != 0) { rp = ct.next; continue; }
            char *ref = xml_attr_dup(ct.tag_start, ct.after_open, "r");
            char *type = xml_attr_dup(ct.tag_start, ct.after_open, "t");
            int col = col_from_ref(ref);
            if (col < 0) col = lastcol + 1;
            free(ref);
            if (ct.self_close) {
                lastcol = col;
                if (col >= 0 && col < XLSX_MAX_COLS && col > maxcol) maxcol = col;
                free(type);
                rp = ct.next;
                continue;
            }
            const char *cs = NULL, *cafter = NULL;
            if (!xml_find_close(ct.after_open, row_end, "c", &cs, &cafter)) { free(type); break; }
            char *val = NULL;
            if (type && ascii_ieq(type, "s")) {
                char *v = extract_tag_text(ct.after_open, cs, "v");
                if (v) {
                    char *trimmed = trim_dup(v, strlen(v));
                    long idx = strtol(trimmed, NULL, 10);
                    free(trimmed);
                    if (idx >= 0 && (size_t)idx < ss->count) val = xstrdup(ss->items[idx]);
                    else val = xstrdup("");
                    free(v);
                }
            } else if (type && ascii_ieq(type, "inlineStr")) {
                Buf b; buf_init(&b);
                collect_t_text(ct.after_open, cs, &b);
                val = buf_detach(&b);
            } else if (type && ascii_ieq(type, "b")) {
                char *v = extract_tag_text(ct.after_open, cs, "v");
                val = xstrdup(v && strcmp(v, "0") == 0 ? "FALSE" : (v && *v) ? "TRUE" : "");
                free(v);
            } else {
                char *v = extract_tag_text(ct.after_open, cs, "v");
                val = v ? v : xstrdup("");
            }
            free(type);
            if (col >= 0 && col < XLSX_MAX_COLS) {
                if (cells[col]) free(cells[col]);
                cells[col] = val ? val : xstrdup("");
                if (col > maxcol) maxcol = col;
            } else {
                free(val);
            }
            if (col > lastcol) lastcol = col;
            rp = cafter;
        }
        /* determine whether the row has any visible content */
        int nonempty = 0;
        for (int i = 0; i <= maxcol && i < XLSX_MAX_COLS; i++) {
            if (!cells[i]) continue;
            for (const unsigned char *s = (const unsigned char *)cells[i]; *s; s++) {
                if (*s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') { nonempty = 1; break; }
            }
            if (nonempty) break;
        }
        if (nonempty) {
            XlsxRow row;
            row.ncols = maxcol + 1;
            row.cells = (char **)xcalloc((size_t)row.ncols, sizeof(char *));
            for (int i = 0; i <= maxcol && i < XLSX_MAX_COLS; i++) row.cells[i] = cells[i];
            rowvec_push(&rv, row);
        } else {
            for (int i = 0; i < XLSX_MAX_COLS; i++) free(cells[i]);
        }
        if (!has_row_close) break;
        p = row_after;
    }

    sh->rows = rv.rows;
    sh->n_rows = rv.count;
    return 0;
}

/* ================= public API ================= */

static void xlsx_free_partial(XlsxWorkbook *wb) {
    if (!wb) return;
    for (int i = 0; i < wb->n_sheets; i++) {
        XlsxSheet *sh = &wb->sheets[i];
        free(sh->name);
        for (int r = 0; r < sh->n_rows; r++) {
            for (int c = 0; c < sh->rows[r].ncols; c++) free(sh->rows[r].cells[c]);
            free(sh->rows[r].cells);
        }
        free(sh->rows);
    }
    free(wb->sheets);
    free(wb);
}

void xlsx_free(XlsxWorkbook *wb) { xlsx_free_partial(wb); }

XlsxWorkbook *xlsx_load(const unsigned char *data, size_t len, char **err) {
    if (err) *err = NULL;
    if (!data || len < 4) {
        if (err) *err = xstrdup("文件内容为空，无法读取。");
        return NULL;
    }
    if (memcmp(data, "PK", 2) != 0) {
        if (err) *err = xstrdup("这不是有效的 .xlsx 文件。若是旧版 .xls，请先用 Excel/WPS 另存为 .xlsx。");
        return NULL;
    }
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_mem(&zip, data, len, 0)) {
        if (err) *err = xstrdup("无法打开 .xlsx 压缩包，文件可能已损坏或被加密。");
        return NULL;
    }

    char *wb_xml = zip_extract(&zip, "xl/workbook.xml", NULL);
    char *rels_xml = zip_extract(&zip, "xl/_rels/workbook.xml.rels", NULL);
    if (!wb_xml) {
        mz_zip_reader_end(&zip);
        free(rels_xml);
        if (err) *err = xstrdup("缺少 xl/workbook.xml，这不是标准的 Excel 工作簿。");
        return NULL;
    }

    SharedStrings ss;
    char *sst_xml = zip_extract(&zip, "xl/sharedStrings.xml", NULL);
    if (sst_xml) { parse_shared_strings(sst_xml, strlen(sst_xml), &ss); free(sst_xml); }
    else memset(&ss, 0, sizeof(ss));

    SheetRef *refs = NULL; int n_refs = 0;
    RelRef *rels = NULL; int n_rels = 0;
    parse_workbook_sheets(wb_xml, strlen(wb_xml), &refs, &n_refs);
    parse_rels(rels_xml, rels_xml ? strlen(rels_xml) : 0, &rels, &n_rels);

    XlsxWorkbook *wb = (XlsxWorkbook *)xcalloc(1, sizeof(XlsxWorkbook));
    wb->sheets = (XlsxSheet *)xcalloc((size_t)(n_refs > 0 ? n_refs : 1), sizeof(XlsxSheet));

    for (int i = 0; i < n_refs; i++) {
        const char *target = rel_target(rels, n_rels, refs[i].rid);
        char path[512];
        char *sheet_xml = NULL;
        if (target) {
            const char *t = target;
            while (*t == '/') t++;
            if (strncmp(t, "xl/", 3) == 0) snprintf(path, sizeof(path), "%s", t);
            else snprintf(path, sizeof(path), "xl/%s", t);
            sheet_xml = zip_extract(&zip, path, NULL);
            if (!sheet_xml) {
                /* handle targets such as /xl/worksheets/sheet1.xml already covered; try raw */
                sheet_xml = zip_extract(&zip, target, NULL);
            }
        }
        if (!sheet_xml) {
            snprintf(path, sizeof(path), "xl/worksheets/sheet%d.xml", i + 1);
            sheet_xml = zip_extract(&zip, path, NULL);
        }
        if (!sheet_xml) continue;

        XlsxSheet *sh = &wb->sheets[wb->n_sheets];
        sh->name = xstrdup(refs[i].name);
        sh->hidden = refs[i].hidden;
        parse_worksheet(sheet_xml, strlen(sheet_xml), &ss, sh);
        free(sheet_xml);
        wb->n_sheets++;
    }

    for (int i = 0; i < n_refs; i++) { free(refs[i].name); free(refs[i].rid); }
    free(refs);
    for (int i = 0; i < n_rels; i++) { free(rels[i].id); free(rels[i].target); }
    free(rels);
    shared_free(&ss);
    free(wb_xml);
    free(rels_xml);
    mz_zip_reader_end(&zip);

    if (wb->n_sheets == 0) {
        xlsx_free(wb);
        if (err) *err = xstrdup("工作簿里没有可读取的工作表。");
        return NULL;
    }
    return wb;
}