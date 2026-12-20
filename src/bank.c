#include "bank.h"
#include "common.h"
#include "xlsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

/* ================= small helpers ================= */

void bank_init(Bank *b) {
    memset(b, 0, sizeof(*b));
    b->imported_at = (long long)time(NULL);
}

static void question_free(Question *q) {
    free(q->id);
    free(q->chapter);
    free(q->kp);
    free(q->stem);
    for (int i = 0; i < q->n_options; i++) free(q->options[i]);
    free(q->options);
    free(q->answer);
    memset(q, 0, sizeof(*q));
}

void bank_free(Bank *b) {
    if (!b) return;
    free(b->name);
    for (int i = 0; i < b->n_warnings; i++) free(b->warnings[i]);
    free(b->warnings);
    for (int i = 0; i < b->n_sheets; i++) free(b->sheets[i].name);
    free(b->sheets);
    for (int i = 0; i < b->n_questions; i++) question_free(&b->questions[i]);
    free(b->questions);
    memset(b, 0, sizeof(*b));
}

static void bank_add_warning(Bank *b, const char *fmt, ...) {
    if (b->n_warnings >= 8) return;
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (b->n_warnings == b->warn_cap) {
        b->warn_cap = b->warn_cap ? b->warn_cap * 2 : 4;
        b->warnings = (char **)xrealloc(b->warnings, (size_t)b->warn_cap * sizeof(char *));
    }
    b->warnings[b->n_warnings++] = xstrdup(tmp);
}

const char *qtype_key(int type) {
    switch (type) {
        case QT_SINGLE: return "single";
        case QT_MULTI: return "multi";
        case QT_FILL: return "fill";
        case QT_PROGRAM: return "program";
        case QT_SHORT: return "short";
        default: return "single";
    }
}

const char *qtype_name(int type) {
    switch (type) {
        case QT_SINGLE: return "单选题";
        case QT_MULTI: return "多选题";
        case QT_FILL: return "填空题";
        case QT_PROGRAM: return "程序填空题";
        case QT_SHORT: return "简答题";
        default: return "题目";
    }
}

int bank_find_hash(const Bank *b, uint64_t hash) {
    for (int i = 0; i < b->n_questions; i++) if (b->questions[i].hash == hash) return i;
    return -1;
}

static const char *cell_at(const XlsxRow *row, int col) {
    if (!row || col < 0 || col >= row->ncols || !row->cells[col]) return "";
    return row->cells[col];
}

/* ================= normalization ================= */

static int is_ws_cp(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == '\v' || cp == '\f' ||
           cp == 0x3000 || cp == 0x00A0;
}

/* remove whitespace, lowercase ascii */
static char *norm_for_hash(const char *s) {
    Buf b; buf_init(&b);
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    size_t len = strlen((const char *)p);
    while (len > 0) {
        uint32_t cp;
        size_t n = utf8_decode(p, len, &cp);
        if (!is_ws_cp(cp)) {
            if (cp >= 'A' && cp <= 'Z') cp = cp - 'A' + 'a';
            utf8_encode(&b, cp);
        }
        p += n; len -= n;
    }
    char *r = buf_detach(&b);
    return r ? r : xstrdup("");
}

static int norm_letters(const char *s, char out[32]) {
    int n = 0;
    if (!s) { out[0] = '\0'; return 0; }
    for (const unsigned char *p = (const unsigned char *)s; *p && n < 30; p++) {
        int c = *p;
        if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        if (c >= 'A' && c <= 'Z') {
            int dup = 0;
            for (int i = 0; i < n; i++) if (out[i] == (char)c) { dup = 1; break; }
            if (!dup) out[n++] = (char)c;
        }
    }
    out[n] = '\0';
    for (int i = 1; i < n; i++) {
        char key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j] > key) { out[j + 1] = out[j]; j--; }
        out[j + 1] = key;
    }
    return n;
}

/* ================= choice option parsing ================= */

typedef struct {
    int letter;
    size_t mstart;
    size_t cstart;
} OptMark;

static size_t opt_punct_len(const unsigned char *p, size_t rem) {
    if (rem == 0) return 0;
    if (*p == '.' || *p == ':' || *p == ')' || *p == ']' || *p == ',') return 1;
    /* U+FF0E fullwidth full stop, U+FF1A fullwidth colon, U+FF09 fullwidth right paren */
    if (rem >= 3 && p[0] == 0xEF && p[1] == 0xBC && (p[2] == 0x8E || p[2] == 0x9A || p[2] == 0x89)) return 3;
    /* U+3001 ideographic comma */
    if (rem >= 3 && p[0] == 0xE3 && p[1] == 0x80 && p[2] == 0x81) return 3;
    return 0;
}

static size_t ws_len_bytes(const unsigned char *p, size_t rem) {
    if (rem == 0) return 0;
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') return 1;
    if (rem >= 2 && p[0] == 0xC2 && p[1] == 0xA0) return 2;
    if (rem >= 3 && p[0] == 0xE3 && p[1] == 0x80 && p[2] == 0x80) return 3;
    return 0;
}

static int marker_boundary(const char *s, size_t pos) {
    if (pos == 0) return 1;
    unsigned char c = (unsigned char)s[pos - 1];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') return 1;
    if (c == ')' || c == '?' || c == ';' || c == ',' || c == ']') return 1;
    if (pos >= 2 && (unsigned char)s[pos - 2] == 0xC2 && c == 0xA0) return 1;
    if (pos >= 3) {
        const unsigned char *q = (const unsigned char *)s + pos - 3;
        if (q[0] == 0xE3 && q[1] == 0x80 && q[2] == 0x80) return 1; /* U+3000 */
        if (q[0] == 0xE3 && q[1] == 0x80 && q[2] == 0x82) return 1; /* U+3002 。 */
        if (q[0] == 0xE3 && q[1] == 0x80 && q[2] == 0x81) return 1; /* U+3001 、 */
        if (q[0] == 0xEF && q[1] == 0xBC && (q[2] == 0x89 || q[2] == 0x9A || q[2] == 0x9F ||
                                             q[2] == 0x9B || q[2] == 0x8C)) return 1; /* ） ： ？ ； ， */
    }
    return 0;
}

static int parse_choice_markers(const char *text, char **out_stem, char ***out_opts, int *out_n) {
    *out_stem = NULL; *out_opts = NULL; *out_n = 0;
    size_t len = strlen(text);
    OptMark *marks = NULL;
    int n = 0, cap = 0;
    for (size_t i = 0; i + 1 < len; i++) {
        char c = text[i];
        if (c < 'A' || c > 'H') continue;
        if (!marker_boundary(text, i)) continue;
        size_t rem = len - (i + 1);
        size_t pl = opt_punct_len((const unsigned char *)text + i + 1, rem);
        if (!pl) continue;
        size_t cs = i + 1 + pl;
        while (cs < len) {
            size_t w = ws_len_bytes((const unsigned char *)text + cs, len - cs);
            if (!w) break;
            cs += w;
        }
        if (n == cap) { cap = cap ? cap * 2 : 16; marks = (OptMark *)xrealloc(marks, (size_t)cap * sizeof(OptMark)); }
        marks[n].letter = c - 'A';
        marks[n].mstart = i;
        marks[n].cstart = cs;
        n++;
    }
    int best_count = 0, best_start = -1;
    int best_seq[16];
    for (int i = 0; i < n; i++) {
        if (marks[i].letter != 0) continue;
        int seq[16];
        int cnt = 0;
        seq[cnt++] = i;
        int expected = 1;
        for (int j = i + 1; j < n && expected < 8; j++) {
            if (marks[j].letter == expected) {
                seq[cnt++] = j;
                expected++;
            }
        }
        if (cnt >= 2 && cnt > best_count) {
            best_count = cnt;
            best_start = i;
            for (int k = 0; k < cnt; k++) best_seq[k] = seq[k];
        }
        (void)best_start;
    }
    if (best_count < 2) { free(marks); return 0; }
    *out_stem = trim_dup(text, marks[best_seq[0]].mstart);
    char **opts = (char **)xcalloc((size_t)best_count, sizeof(char *));
    for (int k = 0; k < best_count; k++) {
        size_t cs = marks[best_seq[k]].cstart;
        size_t ce = (k + 1 < best_count) ? marks[best_seq[k + 1]].mstart : len;
        opts[k] = trim_dup(text + cs, ce - cs);
    }
    *out_opts = opts;
    *out_n = best_count;
    free(marks);
    return 1;
}

/* ================= header / type detection ================= */

enum { ROLE_TYPE, ROLE_CONTENT, ROLE_EXPLAIN, ROLE_ANSWER, ROLE_CHAPTER, ROLE_KP, ROLE_COUNT };

static int header_role(const char *raw) {
    if (!raw || !*raw) return -1;
    char *low = str_lower_dup(raw);
    int role = -1;
    if (strstr(low, "题型") || strstr(low, "题目类型") || strstr(low, "类型") || strstr(low, "type")) role = ROLE_TYPE;
    else if (strstr(low, "题目内容") || strstr(low, "题干") || strstr(low, "试题") || strstr(low, "question") || strstr(low, "stem")) role = ROLE_CONTENT;
    else if (strstr(low, "题目") && !strstr(low, "序号") && !strstr(low, "编号") && !strstr(low, "答案")) role = ROLE_CONTENT;
    else if (strstr(low, "问题")) role = ROLE_CONTENT;
    else if (strstr(low, "解析") || strstr(low, "详解") || strstr(low, "explanation") || strstr(low, "analysis")) role = ROLE_EXPLAIN;
    else if (strstr(low, "答案") || strstr(low, "answer") || strstr(low, "correct")) role = ROLE_ANSWER;
    else if (strstr(low, "章节") || strstr(low, "模块") || strstr(low, "chapter") || strstr(low, "section")) role = ROLE_CHAPTER;
    else if (strstr(low, "知识点") || strstr(low, "考点") || strstr(low, "标签") || strstr(low, "knowledge") || strstr(low, "tag")) role = ROLE_KP;
    free(low);
    return role;
}

static int detect_type(const char *raw) {
    if (!raw || !*raw) return -1;
    char *low = str_lower_dup(raw);
    int t = -1;
    if (strstr(low, "程序填") || strstr(low, "代码填") || strstr(low, "编程填") || strstr(low, "program")) t = QT_PROGRAM;
    else if (strstr(low, "多选") || strstr(low, "多项选择") || strstr(low, "不定项") || strstr(low, "multi")) t = QT_MULTI;
    else if (strstr(low, "单选") || strstr(low, "单项选择") || strstr(low, "single")) t = QT_SINGLE;
    else if (strstr(low, "填空") || strstr(low, "fill") || strstr(low, "blank")) t = QT_FILL;
    else if (strstr(low, "简答") || strstr(low, "问答") || strstr(low, "论述") || strstr(low, "名词解释") ||
             strstr(low, "short") || strstr(low, "essay") || strstr(low, "subjective")) t = QT_SHORT;
    free(low);
    return t;
}

/* ================= fill-answer comparison ================= */

static int starts_with(const char *p, const char *lit) {
    return strncmp(p, lit, strlen(lit)) == 0;
}

/* canonical form: fullwidth -> ascii, lower, no whitespace, unified separators */
static char *canonical_fill(const char *s, int is_ref) {
    Buf b; buf_init(&b);
    const char *p = s ? s : "";
    size_t len = strlen(p);
    int last_comma = 0;
    while (len > 0) {
        /* reference blank labels: 第X空 / 第X空： */
        if (is_ref && starts_with(p, "\xE7\xAC\xAC")) { /* 第 */
            const char *q = p + 3;
            int found = 0;
            for (int steps = 0; steps < 5; steps++) {
                uint32_t cp; size_t n = utf8_decode((const unsigned char *)q, len - (size_t)(q - p), &cp);
                if (n == 0) break;
                if (cp == 0x7A7A) { /* 空 */
                    q += n;
                    if (starts_with(q, ":") || starts_with(q, "\xEF\xBC\x9A")) q += starts_with(q, ":") ? 1 : 3;
                    found = 1;
                    break;
                }
                if (is_ws_cp(cp) || (cp >= '0' && cp <= '9') || (cp >= 0x4E00 && cp <= 0x9FFF)) { q += n; continue; }
                break;
            }
            if (found) {
                if (!last_comma && b.len > 0) { buf_putc(&b, ','); last_comma = 1; }
                len -= (size_t)(q - p);
                p = q;
                continue;
            }
        }
        uint32_t cp;
        size_t n = utf8_decode((const unsigned char *)p, len, &cp);
        p += n; len -= n;
        if (cp >= 0xFF01 && cp <= 0xFF5E) cp -= 0xFEE0;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        if (is_ws_cp(cp)) continue;
        if (cp == 0x3002) continue; /* 。 */
        if (cp == 0x3001) cp = ','; /* 、 */
        if (cp == ';') cp = ',';
        if (cp == 0xFF0C) cp = ',';
        if (cp >= 0x2460 && cp <= 0x2469) cp = ','; /* ①..⑩ */
        if (cp == ',') {
            if (b.len == 0 || last_comma) continue;
            buf_putc(&b, ',');
            last_comma = 1;
            continue;
        }
        utf8_encode(&b, cp);
        last_comma = 0;
    }
    while (b.len > 0 && b.data[b.len - 1] == ',') b.len--;
    if (b.data) b.data[b.len] = '\0';
    char *r = buf_detach(&b);
    return r ? r : xstrdup("");
}

/* removes parenthesised explanations from a canonical string, collapses commas */
static char *strip_parens_canon(const char *s) {
    Buf b; buf_init(&b);
    int depth = 0;
    for (const char *p = s ? s : ""; *p; p++) {
        if (*p == '(') { depth++; continue; }
        if (*p == ')') { if (depth > 0) depth--; continue; }
        if (depth > 0) continue;
        if (*p == ',') {
            if (b.len == 0) continue;
            if (b.data[b.len - 1] == ',') continue;
        }
        buf_putc(&b, *p);
    }
    while (b.len > 0 && b.data[b.len - 1] == ',') b.len--;
    if (b.data) b.data[b.len] = '\0';
    char *r = buf_detach(&b);
    return r ? r : xstrdup("");
}

typedef struct {
    char **items;
    int n;
} TokList;

static void toks_push(TokList *tl, char *s) {
    tl->items = (char **)xrealloc(tl->items, (size_t)(tl->n + 1) * sizeof(char *));
    tl->items[tl->n++] = s;
}

static TokList split_fill_tokens(const char *s, int is_ref) {
    TokList tl = {0};
    Buf cur; buf_init(&cur);
    const char *p = s ? s : "";
    size_t len = strlen(p);
    int any = 0;
    while (len > 0) {
        if (is_ref && starts_with(p, "\xE7\xAC\xAC")) {
            const char *q = p + 3; int found = 0;
            for (int steps = 0; steps < 5; steps++) {
                uint32_t cp; size_t n = utf8_decode((const unsigned char *)q, len - (size_t)(q - p), &cp);
                if (n == 0) break;
                if (cp == 0x7A7A) { q += n; if (starts_with(q, ":") || starts_with(q, "\xEF\xBC\x9A")) q += starts_with(q, ":") ? 1 : 3; found = 1; break; }
                if (is_ws_cp(cp) || (cp >= '0' && cp <= '9') || (cp >= 0x4E00 && cp <= 0x9FFF)) { q += n; continue; }
                break;
            }
            if (found) {
                if (any) { char *tok = trim_dup(buf_cstr(&cur), cur.len); if (*tok) { buf_clear(&cur); any = 0; buf_clear(&cur); toks_push(&tl, canonical_fill(tok, 0)); free(tok); } else buf_clear(&cur); }
                len -= (size_t)(q - p); p = q; continue;
            }
        }
        uint32_t cp; size_t n = utf8_decode((const unsigned char *)p, len, &cp);
        p += n; len -= n;
        if (is_ws_cp(cp) || cp == ',' || cp == 0x3001 || cp == ';' || cp == 0xFF0C || cp == 0xFF1B ||
            cp == 0x3002 || (cp >= 0x2460 && cp <= 0x2469)) {
            if (cur.len > 0) {
                char *part = trim_dup(buf_cstr(&cur), cur.len);
                if (*part) toks_push(&tl, canonical_fill(part, 0));
                free(part);
                buf_clear(&cur);
            }
            continue;
        }
        if (cp >= 0xFF01 && cp <= 0xFF5E) cp -= 0xFEE0;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        utf8_encode(&cur, cp);
        any = 1;
    }
    if (cur.len > 0) {
        char *part = trim_dup(buf_cstr(&cur), cur.len);
        if (*part) toks_push(&tl, canonical_fill(part, 0));
        free(part);
    }
    buf_free(&cur);
    return tl;
}

static void toks_free(TokList *tl) {
    for (int i = 0; i < tl->n; i++) free(tl->items[i]);
    free(tl->items);
    memset(tl, 0, sizeof(*tl));
}

static int fill_matches(const char *ref, const char *user) {
    char *cr = canonical_fill(ref, 1);
    char *cu = canonical_fill(user, 0);
    int ok = 0;
    if (strcmp(cr, cu) == 0) ok = 1;
    if (!ok) {
        char *cr_np = strip_parens_canon(cr);
        if (strcmp(cr_np, cu) == 0) ok = 1;
        free(cr_np);
    }
    if (!ok) {
        TokList tr = split_fill_tokens(ref, 1);
        TokList tu = split_fill_tokens(user, 0);
        if (tr.n >= 2 && tr.n == tu.n) {
            ok = 1;
            for (int i = 0; i < tr.n; i++) {
                char *a = tr.items[i];
                char *a_np = strip_parens_canon(a);
                if (strcmp(a, tu.items[i]) != 0 && strcmp(a_np, tu.items[i]) != 0) { ok = 0; free(a_np); break; }
                free(a_np);
            }
        }
        toks_free(&tr);
        toks_free(&tu);
    }
    free(cr); free(cu);
    return ok;
}

/* ================= import ================= */

static uint64_t build_question_hash(int type, const char *stem, char **options, int n_opts, const char *answer) {
    Buf key; buf_init(&key);
    buf_printf(&key, "%d\x1f", type);
    char *ns = norm_for_hash(stem);
    buf_puts(&key, ns);
    free(ns);
    buf_putc(&key, '\x1f');
    for (int i = 0; i < n_opts; i++) {
        char *no = norm_for_hash(options[i]);
        buf_puts(&key, no);
        free(no);
        buf_putc(&key, '\x1e');
    }
    buf_putc(&key, '\x1f');
    char *na = norm_for_hash(answer);
    buf_puts(&key, na);
    free(na);
    uint64_t h = fnv1a_64(key.data ? key.data : "", key.len);
    buf_free(&key);
    return h;
}

static int bank_push_question(Bank *b, Question *q) {
    if (b->n_questions == b->q_cap) {
        b->q_cap = b->q_cap ? b->q_cap * 2 : 128;
        b->questions = (Question *)xrealloc(b->questions, (size_t)b->q_cap * sizeof(Question));
    }
    b->questions[b->n_questions++] = *q;
    return 0;
}

static int sheet_row_has_data(const XlsxSheet *sh) {
    for (int r = 0; r < sh->n_rows; r++) {
        for (int c = 0; c < sh->rows[r].ncols; c++) {
            const char *v = sh->rows[r].cells[c];
            if (v && *v) return 1;
        }
    }
    return 0;
}

int bank_import_xlsx(Bank *out, const unsigned char *data, size_t len, const char *filename, char **err) {
    if (err) *err = NULL;
    bank_init(out);
    out->name = basename_noext(filename ? filename : "我的题库");
    out->imported_at = (long long)time(NULL);

    XlsxWorkbook *wb = xlsx_load(data, len, err);
    if (!wb) { bank_free(out); return -1; }

    for (int si = 0; si < wb->n_sheets; si++) {
        XlsxSheet *sh = &wb->sheets[si];
        if (sh->hidden) continue;
        if (sh->n_rows == 0) continue;

        int cols[ROLE_COUNT];
        for (int i = 0; i < ROLE_COUNT; i++) cols[i] = -1;
        int header_row = -1;
        int scan = sh->n_rows < 20 ? sh->n_rows : 20;
        for (int r = 0; r < scan && header_row < 0; r++) {
            int tmp[ROLE_COUNT];
            for (int i = 0; i < ROLE_COUNT; i++) tmp[i] = -1;
            for (int c = 0; c < sh->rows[r].ncols; c++) {
                int role = header_role(sh->rows[r].cells[c]);
                if (role >= 0 && tmp[role] < 0) tmp[role] = c;
            }
            if (tmp[ROLE_CONTENT] >= 0 && tmp[ROLE_ANSWER] >= 0) {
                for (int i = 0; i < ROLE_COUNT; i++) cols[i] = tmp[i];
                header_row = r;
            }
        }
        if (header_row < 0) {
            if (sheet_row_has_data(sh)) {
                bank_add_warning(out, "工作表《%s》未识别到表头（至少需要“题目内容/题干”和“参考答案/答案”两列），已跳过。", sh->name);
            }
            continue;
        }

        int sheet_id = out->n_sheets;
        out->sheets = (BankSheet *)xrealloc(out->sheets, (size_t)(out->n_sheets + 1) * sizeof(BankSheet));
        out->sheets[sheet_id].name = xstrdup(sh->name);
        out->sheets[sheet_id].question_count = 0;
        out->n_sheets++;

        for (int r = header_row + 1; r < sh->n_rows; r++) {
            const XlsxRow *row = &sh->rows[r];
            const char *raw_content = cell_at(row, cols[ROLE_CONTENT]);
            const char *raw_answer = cell_at(row, cols[ROLE_ANSWER]);
            const char *raw_type = cols[ROLE_TYPE] >= 0 ? cell_at(row, cols[ROLE_TYPE]) : "";
            const char *raw_chapter = cols[ROLE_CHAPTER] >= 0 ? cell_at(row, cols[ROLE_CHAPTER]) : "";
            const char *raw_kp = cols[ROLE_KP] >= 0 ? cell_at(row, cols[ROLE_KP]) : "";

            char *content = trim_dup(raw_content, strlen(raw_content));
            char *answer_raw = trim_dup(raw_answer, strlen(raw_answer));
            if (!*content && !*answer_raw) { free(content); free(answer_raw); continue; }
            out->import_total++;
            if (!*content || !*answer_raw) {
                out->import_skipped++;
                bank_add_warning(out, "工作表《%s》第 %d 行缺少题目或答案，已跳过。", sh->name, r + 1);
                free(content); free(answer_raw);
                continue;
            }

            int type = detect_type(raw_type);
            char *stem = NULL;
            char **opts = NULL;
            int n_opts = 0;
            char *answer = NULL;
            int parsed_choice = 0;

            if (type == QT_SINGLE || type == QT_MULTI || type == -1) {
                if (parse_choice_markers(content, &stem, &opts, &n_opts) && n_opts >= 2) {
                    parsed_choice = 1;
                } else {
                    stem = NULL; opts = NULL; n_opts = 0;
                }
            }

            if (parsed_choice) {
                char letters[32];
                int nl = norm_letters(answer_raw, letters);
                int valid = nl > 0 && nl <= n_opts;
                for (int i = 0; valid && i < nl; i++) if (letters[i] < 'A' || letters[i] >= 'A' + n_opts) valid = 0;
                if (!valid) {
                    out->import_skipped++;
                    bank_add_warning(out, "工作表《%s》第 %d 行选择题答案无法匹配选项，已跳过。", sh->name, r + 1);
                    for (int i = 0; i < n_opts; i++) free(opts[i]);
                    free(opts); free(stem); free(content); free(answer_raw);
                    continue;
                }
                if (type == -1) type = nl > 1 ? QT_MULTI : QT_SINGLE;
                if (type == QT_SINGLE && nl > 1) type = QT_MULTI;
                answer = xstrdup(letters);
                if (!stem || !*stem) { free(stem); stem = xstrdup("请选择正确答案"); }
                free(content);
                free(answer_raw);
            } else {
                /* non-choice question */
                if (type == QT_SINGLE || type == QT_MULTI) {
                    out->import_skipped++;
                    bank_add_warning(out, "工作表《%s》第 %d 行未解析出选项，已跳过。", sh->name, r + 1);
                    free(content); free(answer_raw);
                    continue;
                }
                if (type == -1) {
                    type = (strstr(content, "\xEF\xBC\xBF") || strstr(content, "___")) ? QT_FILL : QT_SHORT;
                }
                stem = xstrdup(content);
                answer = xstrdup(answer_raw);
                free(content); free(answer_raw);
            }

            char *chapter = trim_dup(raw_chapter, strlen(raw_chapter));
            if (!*chapter) { free(chapter); chapter = xstrdup(sh->name); }
            char *kp = trim_dup(raw_kp, strlen(raw_kp));
            if (!*kp) { free(kp); kp = xstrdup("综合"); }

            uint64_t h = build_question_hash(type, stem, opts, n_opts, answer);
            if (bank_find_hash(out, h) >= 0) {
                out->import_dups++;
                free(chapter); free(kp); free(stem); free(answer);
                for (int i = 0; i < n_opts; i++) free(opts[i]);
                free(opts);
                continue;
            }
            Question q;
            memset(&q, 0, sizeof(q));
            char idhex[17];
            hex_u64(h, idhex);
            q.id = xstrdup(idhex);
            q.hash = h;
            q.sheet_id = sheet_id;
            q.type = type;
            q.chapter = chapter;
            q.kp = kp;
            q.stem = stem;
            q.options = opts;
            q.n_options = n_opts;
            q.answer = answer;
            bank_push_question(out, &q);
            out->sheets[sheet_id].question_count++;
        }

        if (out->sheets[sheet_id].question_count == 0) {
            free(out->sheets[sheet_id].name);
            out->n_sheets--;
        }
    }

    xlsx_free(wb);

    if (out->n_questions == 0) {
        if (err) *err = xstrdup("没有读到任何题目。请确认工作簿中至少有一个工作表包含“题目内容/题干”和“参考答案/答案”两列。");
        bank_free(out);
        return -1;
    }
    out->loaded = 1;
    return 0;
}

/* ================= state helpers ================= */

static DayStat *find_day(AppCore *app, int day, int create) {
    StudyState *st = &app->state;
    for (int i = 0; i < st->n_days; i++) if (st->days[i].day == day) return &st->days[i];
    if (!create) return NULL;
    if (st->n_days == st->cap_days) {
        st->cap_days = st->cap_days ? st->cap_days * 2 : 16;
        st->days = (DayStat *)xrealloc(st->days, (size_t)st->cap_days * sizeof(DayStat));
    }
    DayStat *d = &st->days[st->n_days++];
    d->day = day; d->answered = 0; d->correct = 0;
    return d;
}

static void ensure_recite(AppCore *app) {
    int n = app->bank.loaded ? app->bank.n_questions : 0;
    if (app->state.n_recite != n || (!app->state.recite && n > 0)) {
        free(app->state.recite);
        app->state.recite = n > 0 ? (unsigned char *)xcalloc((size_t)n, 1) : NULL;
        app->state.n_recite = n;
    }
}

static void ensure_prog(AppCore *app) {
    int n = app->bank.loaded ? app->bank.n_questions : 0;
    if (app->state.n_prog != n) {
        app->state.prog = (Progress *)xrealloc(app->state.prog, (size_t)(n > 0 ? n : 1) * sizeof(Progress));
        if (n > 0) memset(app->state.prog, 0, (size_t)n * sizeof(Progress));
        app->state.n_prog = n;
    }
    for (int i = 0; i < n; i++) app->state.prog[i].hash = app->bank.questions[i].hash;
    ensure_recite(app);
}

void app_init_empty(AppCore *app, const char *data_dir) {
    memset(app, 0, sizeof(*app));
    snprintf(app->data_dir, sizeof(app->data_dir), "%s", data_dir ? data_dir : ".");
    app->state.daily_goal = 15;
    app->state.exam_date[0] = '\0';
    app->state.recite_sheet = -1;
    app->state.recite_pos = 0;
    app->state.recite_finished = 0;
    app->state.recite_hash = 0;
}

void app_free(AppCore *app) {
    if (!app) return;
    bank_free(&app->bank);
    free(app->state.prog);
    free(app->state.recite);
    free(app->state.days);
    memset(&app->state, 0, sizeof(app->state));
}

void state_reset_progress(AppCore *app) {
    int n = app->state.n_prog;
    if (app->state.prog && n > 0) memset(app->state.prog, 0, (size_t)n * sizeof(Progress));
    for (int i = 0; i < n; i++) app->state.prog[i].hash = app->bank.questions[i].hash;
    if (app->state.recite && app->state.n_recite > 0) memset(app->state.recite, 0, (size_t)app->state.n_recite);
    app->state.recite_sheet = -1;
    app->state.recite_pos = 0;
    app->state.recite_finished = 0;
    app->state.recite_hash = 0;
    app->state.n_days = 0;
    app->last.valid = 0;
}

int progress_is_wrong(const Progress *p) {
    return p && p->wrong > 0 && p->box < 3;
}

int app_recite_get(const AppCore *app, int qi) {
    if (!app || qi < 0 || qi >= app->state.n_recite || !app->state.recite) return 0;
    return app->state.recite[qi];
}

int app_recite_set(AppCore *app, uint64_t hash, int mark) {
    if (!app || !app->bank.loaded) return 0;
    int qi = bank_find_hash(&app->bank, hash);
    if (qi < 0) return 0;
    ensure_recite(app);
    if (mark < 0) mark = 0;
    if (mark > 2) mark = 2;
    if (app->state.recite[qi] == (unsigned char)mark) return 1;
    app->state.recite[qi] = (unsigned char)mark;
    app_save_state(app);
    return 1;
}

int app_get_today(AppCore *app, int *answered, int *correct) {
    int today = day_key(time(NULL));
    DayStat *d = find_day(app, today, 0);
    if (answered) *answered = d ? d->answered : 0;
    if (correct) *correct = d ? d->correct : 0;
    return today;
}

int app_streak_days(AppCore *app) {
    int today = day_key(time(NULL));
    int cur = today;
    DayStat *d = find_day(app, today, 0);
    if (!d || d->answered <= 0) cur = day_add(today, -1);
    int streak = 0;
    while (streak < 3650) {
        DayStat *x = find_day(app, cur, 0);
        if (!x || x->answered <= 0) break;
        streak++;
        cur = day_add(cur, -1);
    }
    return streak;
}

void app_set_settings(AppCore *app, int daily_goal, const char *exam_date, int *changed) {
    if (changed) *changed = 0;
    if (daily_goal < 1) daily_goal = 1;
    if (daily_goal > 500) daily_goal = 500;
    if (daily_goal != app->state.daily_goal) { app->state.daily_goal = daily_goal; if (changed) *changed = 1; }
    const char *ed = exam_date ? exam_date : "";
    if (strcmp(ed, app->state.exam_date) != 0) {
        snprintf(app->state.exam_date, sizeof(app->state.exam_date), "%s", ed);
        if (changed) *changed = 1;
    }
}

/* ================= grading ================= */

static const int BOX_DAYS[6] = {0, 1, 2, 4, 7, 15};

static void apply_progress(Progress *p, int correct, time_t now) {
    if (correct) {
        p->correct++;
        p->streak++;
        p->box = p->box < 1 ? 1 : (p->box < 5 ? p->box + 1 : 5);
        p->due_at = (long long)now + (long long)BOX_DAYS[p->box] * 86400LL;
    } else {
        p->wrong++;
        p->streak = 0;
        p->box = 1;
        p->due_at = (long long)now;
    }
    p->attempts++;
    p->last_at = (long long)now;
}

static void fill_outcome_basic(AppCore *app, GradeOutcome *out, int qi) {
    app_get_today(app, &out->today_answered, &out->today_correct);
    out->daily_goal = app->state.daily_goal;
    out->box = app->state.prog[qi].box;
    out->streak = app->state.prog[qi].streak;
    out->wrong_count = app->state.prog[qi].wrong;
    out->is_wrong_now = progress_is_wrong(&app->state.prog[qi]);
    out->q_index = qi;
}

int app_grade(AppCore *app, uint64_t hash, const char *response, int self, GradeOutcome *out) {
    memset(out, 0, sizeof(*out));
    if (!app->bank.loaded) { snprintf(out->error, sizeof(out->error), "还没有导入题库。"); return -1; }
    int qi = bank_find_hash(&app->bank, hash);
    if (qi < 0) { snprintf(out->error, sizeof(out->error), "题目不存在，可能题库已更换。"); return -1; }
    ensure_prog(app);
    Question *q = &app->bank.questions[qi];

    if (q->type == QT_SHORT && self != 0 && self != 1) {
        out->ok = 1;
        out->needs_self = 1;
        out->correct = -1;
        fill_outcome_basic(app, out, qi);
        return 0;
    }

    int correct = 0;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        char letters[32];
        norm_letters(response ? response : "", letters);
        correct = (strcmp(letters, q->answer) == 0);
    } else if (q->type == QT_FILL || q->type == QT_PROGRAM) {
        correct = fill_matches(q->answer, response ? response : "");
    } else if (q->type == QT_SHORT) {
        correct = (self == 1);
    }

    time_t now = time(NULL);
    int today = day_key(now);
    DayStat *td = find_day(app, today, 1);
    Progress *p = &app->state.prog[qi];

    app->last.valid = 1;
    app->last.hash = hash;
    app->last.prev = *p;
    app->last.day = today;
    app->last.day_answered = td->answered;
    app->last.day_correct = td->correct;
    app->last.prev_was_wrong = !correct;

    apply_progress(p, correct, now);
    td->answered++;
    if (correct) td->correct++;
    app_save_state(app);

    out->ok = 1;
    out->correct = correct;
    out->can_override = (!correct && (q->type == QT_FILL || q->type == QT_PROGRAM));
    out->needs_self = 0;
    fill_outcome_basic(app, out, qi);
    return 0;
}

int app_override(AppCore *app, uint64_t hash, GradeOutcome *out) {
    memset(out, 0, sizeof(*out));
    if (!app->last.valid || app->last.hash != hash || !app->last.prev_was_wrong) {
        snprintf(out->error, sizeof(out->error), "当前没有可以改判的答案。");
        return -1;
    }
    int qi = bank_find_hash(&app->bank, hash);
    if (qi < 0) { snprintf(out->error, sizeof(out->error), "题目不存在。"); return -1; }
    Question *q = &app->bank.questions[qi];
    if (q->type != QT_FILL && q->type != QT_PROGRAM) {
        snprintf(out->error, sizeof(out->error), "只有填空题支持手动改判。");
        return -1;
    }
    /* restore previous progress and previous day's counters, then apply as correct */
    app->state.prog[qi] = app->last.prev;
    DayStat *old = find_day(app, app->last.day, 1);
    if (old) { old->answered = app->last.day_answered; old->correct = app->last.day_correct; }

    time_t now = time(NULL);
    int today = day_key(now);
    DayStat *td = find_day(app, today, 1);
    apply_progress(&app->state.prog[qi], 1, now);
    td->answered++;
    td->correct++;
    app->last.valid = 0;
    app_save_state(app);

    out->ok = 1;
    out->correct = 1;
    out->overridden = 1;
    out->can_override = 0;
    fill_outcome_basic(app, out, qi);
    return 0;
}

/* ================= question selection ================= */

typedef struct {
    int idx;
    int sheet;
    int qtype;
    int bid;
    double w;
} Cand;

static double base_weight(const AppCore *app, int qi, time_t now, int wrong_mode) {
    const Progress *p = &app->state.prog[qi];
    int wrong = progress_is_wrong(p);
    if (wrong_mode) {
        return wrong ? (1.0 + (double)p->wrong * 0.45 + (p->box == 1 ? 0.7 : 0.0)) : 0.0;
    }
    if (wrong) return 7.0 + (p->due_at <= (long long)now ? 2.0 : 0.0);
    if (p->attempts == 0) return 4.4;
    if (p->box == 1) return 2.8;
    if (p->box == 2) return 2.4;
    if (p->due_at <= (long long)now) return 3.0;
    return 0.75;
}

int app_select_questions(AppCore *app, const char *mode, int sheet_filter, int type_filter,
                         int count, int *out_idx, int max_out) {
    if (!app->bank.loaded || count <= 0 || max_out <= 0) return 0;
    ensure_prog(app);
    int wrong_mode = (mode && strcmp(mode, "wrong") == 0);
    time_t now = time(NULL);
    int n = app->bank.n_questions;
    if (n <= 0) return 0;
    Cand *cands = (Cand *)xcalloc((size_t)n, sizeof(Cand));
    int *slot_sheet = (int *)xmalloc((size_t)n * sizeof(int));
    int nslots = 0;
    int m = 0;
    for (int i = 0; i < n; i++) {
        Question *q = &app->bank.questions[i];
        if (sheet_filter >= 0 && q->sheet_id != sheet_filter) continue;
        if (type_filter >= 0 && type_filter < QT_COUNT && q->type != type_filter) continue;
        double w = base_weight(app, i, now, wrong_mode);
        if (w <= 0.0) continue;
        int slot = -1;
        for (int s = 0; s < nslots; s++) {
            if (slot_sheet[s] == q->sheet_id) { slot = s; break; }
        }
        if (slot < 0) {
            slot = nslots++;
            slot_sheet[slot] = q->sheet_id;
        }
        int qt = q->type;
        if (qt < 0 || qt >= QT_COUNT) qt = QT_COUNT - 1;
        cands[m].idx = i;
        cands[m].sheet = q->sheet_id;
        cands[m].qtype = qt;
        cands[m].bid = slot * QT_COUNT + qt;
        cands[m].w = w;
        m++;
    }
    if (count > max_out) count = max_out;
    if (count > m) count = m;
    if (m <= 0) {
        free(slot_sheet);
        free(cands);
        return 0;
    }

    /* 按 (章节, 题型) 分桶：同桶内的相邻惩罚系数完全一致。
       每一步先按“桶权重和 × 惩罚系数”选桶，再在桶内按基础权重抽题，
       分布与逐个候选加权抽样一致，但复杂度从 O(题量 × 候选数) 降为近似线性。 */
    int nb = nslots * QT_COUNT;
    if (nb <= 0) nb = 1;
    int *bcount = (int *)xcalloc((size_t)nb, sizeof(int));
    int *bsheet = (int *)xmalloc((size_t)nb * sizeof(int));
    int *btype = (int *)xmalloc((size_t)nb * sizeof(int));
    for (int b = 0; b < nb; b++) {
        bsheet[b] = slot_sheet[b / QT_COUNT];
        btype[b] = b % QT_COUNT;
    }
    for (int j = 0; j < m; j++) bcount[cands[j].bid]++;
    int *bstart = (int *)xcalloc((size_t)nb, sizeof(int));
    int off = 0;
    for (int b = 0; b < nb; b++) { bstart[b] = off; off += bcount[b]; }
    int *bcur = (int *)xmalloc((size_t)nb * sizeof(int));
    memcpy(bcur, bstart, (size_t)nb * sizeof(int));
    int *ids = (int *)xmalloc((size_t)m * sizeof(int));
    double *bsum = (double *)xcalloc((size_t)nb, sizeof(double));
    for (int j = 0; j < m; j++) {
        int b = cands[j].bid;
        ids[bcur[b]++] = j;
        bsum[b] += cands[j].w;
    }
    int *alive = (int *)xmalloc((size_t)nb * sizeof(int));
    memcpy(alive, bcount, (size_t)nb * sizeof(int));
    double *bw = (double *)xmalloc((size_t)nb * sizeof(double));
    free(bcur);
    free(bcount);

    int picked = 0;
    int prev1 = -1, prev2 = -1;
    for (int k = 0; k < count; k++) {
        double total = 0.0;
        for (int b = 0; b < nb; b++) {
            if (alive[b] <= 0) { bw[b] = 0.0; continue; }
            double w = bsum[b];
            if (!wrong_mode) {
                if (prev1 >= 0) {
                    int ss = (bsheet[b] == bsheet[prev1]);
                    int tt = (btype[b] == btype[prev1]);
                    if (ss) w *= 0.22;
                    if (tt) w *= 0.35;
                    if (ss && tt) w *= 0.65;
                }
                if (prev2 >= 0) {
                    if (bsheet[b] == bsheet[prev2]) w *= 0.55;
                    if (btype[b] == btype[prev2]) w *= 0.70;
                }
            } else if (prev1 >= 0 && btype[b] == btype[prev1]) {
                w *= 0.55;
            }
            bw[b] = w;
            total += w;
        }
        int chosen_b = -1;
        if (total > 0.0) {
            double r = ((double)rand() + 0.5) / ((double)RAND_MAX + 1.0) * total;
            double acc = 0.0;
            for (int b = 0; b < nb; b++) {
                if (alive[b] <= 0) continue;
                acc += bw[b];
                if (r <= acc) { chosen_b = b; break; }
            }
        }
        if (chosen_b < 0) {
            for (int b = 0; b < nb; b++) if (alive[b] > 0) { chosen_b = b; break; }
        }
        if (chosen_b < 0) break;

        int s = bstart[chosen_b];
        int av = alive[chosen_b];
        int chosen = -1;
        if (av == 1) {
            chosen = ids[s];
        } else {
            double tot2 = 0.0;
            for (int p = s; p < s + av; p++) tot2 += cands[ids[p]].w;
            if (tot2 > 0.0) {
                double r2 = ((double)rand() + 0.5) / ((double)RAND_MAX + 1.0) * tot2;
                double acc2 = 0.0;
                for (int p = s; p < s + av; p++) {
                    acc2 += cands[ids[p]].w;
                    if (r2 <= acc2) { chosen = ids[p]; break; }
                }
            }
            if (chosen < 0) chosen = ids[s + av - 1];
        }
        int pos = -1;
        for (int p = s; p < s + av; p++) {
            if (ids[p] == chosen) { pos = p; break; }
        }
        if (pos < 0) pos = s + av - 1;
        ids[pos] = ids[s + av - 1];
        alive[chosen_b]--;
        bsum[chosen_b] -= cands[chosen].w;
        if (bsum[chosen_b] < 0.0) bsum[chosen_b] = 0.0;

        out_idx[picked++] = cands[chosen].idx;
        prev2 = prev1;
        prev1 = chosen_b;
    }

    free(bw);
    free(alive);
    free(bsum);
    free(ids);
    free(bstart);
    free(btype);
    free(bsheet);
    free(slot_sheet);
    free(cands);
    return picked;
}