#include "bank.h"
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void app_bank_path(const AppCore *app, char *out, size_t outsz) {
    path_join(out, outsz, app->data_dir, "bank.qsb");
}

void app_state_path(const AppCore *app, char *out, size_t outsz) {
    path_join(out, outsz, app->data_dir, "state.qss");
}

static void put_hex_field(Buf *b, const char *s) {
    if (s) hex_encode(b, s, strlen(s));
}

int app_save_bank(const AppCore *app) {
    if (!app->bank.loaded) return -1;
    const Bank *bk = &app->bank;
    Buf b; buf_init(&b);
    buf_puts(&b, "QSBANK\t1\n");
    buf_puts(&b, "NAME\t"); put_hex_field(&b, bk->name ? bk->name : ""); buf_putc(&b, '\n');
    buf_printf(&b, "META\t%lld\t%d\t%d\t%d\t%d\t%d\n",
               bk->imported_at, bk->import_total, bk->import_dups, bk->import_skipped,
               bk->n_sheets, bk->n_questions);
    for (int i = 0; i < bk->n_sheets; i++) {
        buf_printf(&b, "SHEET\t%d\t", i);
        put_hex_field(&b, bk->sheets[i].name ? bk->sheets[i].name : "");
        buf_putc(&b, '\n');
    }
    for (int i = 0; i < bk->n_questions; i++) {
        const Question *q = &bk->questions[i];
        Buf opts; buf_init(&opts);
        for (int k = 0; k < q->n_options; k++) {
            if (k) buf_putc(&opts, '\x1e');
            buf_puts(&opts, q->options[k] ? q->options[k] : "");
        }
        buf_printf(&b, "Q\t%s\t%d\t%d\t", q->id, q->sheet_id, q->type);
        put_hex_field(&b, q->chapter ? q->chapter : ""); buf_putc(&b, '\t');
        put_hex_field(&b, q->kp ? q->kp : ""); buf_putc(&b, '\t');
        put_hex_field(&b, q->stem ? q->stem : ""); buf_putc(&b, '\t');
        buf_printf(&b, "%d\t", q->n_options);
        if (opts.len) hex_encode(&b, opts.data, opts.len);
        buf_putc(&b, '\t');
        put_hex_field(&b, q->answer ? q->answer : "");
        buf_putc(&b, '\n');
        buf_free(&opts);
    }
    char path[1200];
    app_bank_path(app, path, sizeof(path));
    int rc = file_write_atomic(path, b.data ? b.data : "", b.len);
    buf_free(&b);
    return rc;
}

int app_save_state(const AppCore *app) {
    const StudyState *st = &app->state;
    Buf b; buf_init(&b);
    buf_puts(&b, "QSSTATE\t1\n");
    buf_printf(&b, "SET\t%d\t", st->daily_goal);
    put_hex_field(&b, st->exam_date);
    buf_putc(&b, '\n');
    {
        char cid[17];
        hex_u64(st->recite_hash, cid);
        buf_printf(&b, "RECITE_POS\t%d\t%d\t%d\t%s\n",
                   st->recite_sheet, st->recite_pos, st->recite_finished ? 1 : 0, cid);
    }
    for (int i = 0; i < st->n_days; i++) {
        buf_printf(&b, "DAY\t%d\t%d\t%d\n", st->days[i].day, st->days[i].answered, st->days[i].correct);
    }
    if (app->bank.loaded) {
        for (int i = 0; i < app->bank.n_questions && i < st->n_prog; i++) {
            const Progress *p = &st->prog[i];
            if (p->attempts == 0 && p->box == 0) continue;
            char idhex[17];
            hex_u64(app->bank.questions[i].hash, idhex);
            buf_printf(&b, "PROG\t%s\t%d\t%d\t%d\t%d\t%d\t%lld\t%lld\n",
                       idhex, p->attempts, p->correct, p->wrong, p->streak, p->box,
                       p->last_at, p->due_at);
        }
        for (int i = 0; i < app->bank.n_questions && i < st->n_recite; i++) {
            if (!st->recite || st->recite[i] == 0) continue;
            char idhex[17];
            hex_u64(app->bank.questions[i].hash, idhex);
            buf_printf(&b, "RECITE\t%s\t%d\n", idhex, st->recite[i]);
        }
    }
    char path[1200];
    app_state_path(app, path, sizeof(path));
    int rc = file_write_atomic(path, b.data ? b.data : "", b.len);
    buf_free(&b);
    return rc;
}

int bank_apply_import(AppCore *app, Bank *new_bank) {
    int n = new_bank->n_questions;
    Progress *new_prog = (Progress *)xcalloc((size_t)(n > 0 ? n : 1), sizeof(Progress));
    for (int i = 0; i < n; i++) {
        new_prog[i].hash = new_bank->questions[i].hash;
        if (app->bank.loaded && app->state.prog) {
            int old = bank_find_hash(&app->bank, new_bank->questions[i].hash);
            if (old >= 0 && old < app->state.n_prog) {
                new_prog[i] = app->state.prog[old];
                new_prog[i].hash = new_bank->questions[i].hash;
            }
        }
    }
    unsigned char *new_recite = (unsigned char *)xcalloc((size_t)(n > 0 ? n : 1), 1);
    for (int i = 0; i < n; i++) {
        if (app->bank.loaded && app->state.recite) {
            int old = bank_find_hash(&app->bank, new_bank->questions[i].hash);
            if (old >= 0 && old < app->state.n_recite) new_recite[i] = app->state.recite[old];
        }
    }
    bank_free(&app->bank);
    app->bank = *new_bank;
    memset(new_bank, 0, sizeof(*new_bank));
    free(app->state.prog);
    app->state.prog = new_prog;
    app->state.n_prog = n;
    free(app->state.recite);
    app->state.recite = new_recite;
    app->state.n_recite = n;
    /* 换了题库，旧的背题位置不再适用，从头开始。 */
    app->state.recite_sheet = -1;
    app->state.recite_pos = 0;
    app->state.recite_finished = 0;
    app->state.recite_hash = 0;
    app->last.valid = 0;
    if (app_save_bank(app) != 0) fprintf(stderr, "[warn] failed to save bank\n");
    if (app_save_state(app) != 0) fprintf(stderr, "[warn] failed to save state\n");
    return 0;
}

static int split_tabs(char *line, char **f, int maxf) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
    int n = 0;
    f[n++] = line;
    for (char *p = line; *p; p++) {
        if (*p == '\t') {
            *p = '\0';
            if (n < maxf) f[n++] = p + 1;
        }
    }
    return n;
}

static char *next_line(char **cursor) {
    char *p = *cursor;
    if (!p || !*p) return NULL;
    char *nl = strchr(p, '\n');
    if (nl) { *nl = '\0'; *cursor = nl + 1; }
    else { *cursor = p + strlen(p); }
    return p;
}

static int load_bank_file(AppCore *app, const char *path) {
    char *raw = file_read_all(path, NULL);
    if (!raw) return 0;
    Bank bk; bank_init(&bk);
    bk.name = xstrdup("我的题库");
    int ok = 0;
    char *cur = raw;
    char *line = next_line(&cur);
    if (!line) { bank_free(&bk); free(raw); return 0; }
    char *f[24];
    int nf = split_tabs(line, f, 24);
    if (nf < 1 || strcmp(f[0], "QSBANK") != 0) { bank_free(&bk); free(raw); return 0; }

    while ((line = next_line(&cur)) != NULL) {
        nf = split_tabs(line, f, 24);
        if (nf < 2) continue;
        if (strcmp(f[0], "NAME") == 0) {
            free(bk.name); bk.name = hex_decode_dup(f[1], NULL);
        } else if (strcmp(f[0], "META") == 0 && nf >= 7) {
            bk.imported_at = strtoll(f[1], NULL, 10);
            bk.import_total = atoi(f[2]);
            bk.import_dups = atoi(f[3]);
            bk.import_skipped = atoi(f[4]);
        } else if (strcmp(f[0], "SHEET") == 0 && nf >= 3) {
            int idx = atoi(f[1]);
            if (idx >= 0 && idx < 512) {
                if (idx >= bk.n_sheets) {
                    int old = bk.n_sheets;
                    bk.sheets = (BankSheet *)xrealloc(bk.sheets, (size_t)(idx + 1) * sizeof(BankSheet));
                    memset(bk.sheets + old, 0, (size_t)(idx + 1 - old) * sizeof(BankSheet));
                    for (int i = old; i <= idx; i++) bk.sheets[i].name = xstrdup("章节");
                    bk.n_sheets = idx + 1;
                }
                free(bk.sheets[idx].name);
                bk.sheets[idx].name = hex_decode_dup(f[2], NULL);
            }
        } else if (strcmp(f[0], "Q") == 0 && nf >= 10) {
            Question q; memset(&q, 0, sizeof(q));
            q.sheet_id = atoi(f[2]);
            q.type = atoi(f[3]);
            if (q.type < 0 || q.type >= QT_COUNT) q.type = QT_SINGLE;
            q.chapter = hex_decode_dup(f[4], NULL);
            q.kp = hex_decode_dup(f[5], NULL);
            q.stem = hex_decode_dup(f[6], NULL);
            q.n_options = atoi(f[7]);
            if (q.n_options < 0) q.n_options = 0;
            if (q.n_options > 26) q.n_options = 26;
            if (q.n_options > 0) {
                size_t olen = 0;
                char *joined = hex_decode_dup(f[8], &olen);
                q.options = (char **)xcalloc((size_t)q.n_options, sizeof(char *));
                char *p = joined;
                char *end = joined + olen;
                int k = 0;
                while (k < q.n_options) {
                    char *sep = (char *)memchr(p, '\x1e', (size_t)(end - p));
                    if (!sep) {
                        q.options[k++] = xstrdup(p);
                        break;
                    }
                    q.options[k++] = xstrndup(p, (size_t)(sep - p));
                    p = sep + 1;
                }
                while (k < q.n_options) q.options[k++] = xstrdup("");
                free(joined);
            }
            q.answer = hex_decode_dup(f[9], NULL);
            if (parse_hex_u64(f[1], &q.hash) != 0) q.hash = fnv1a_64(q.stem ? q.stem : "", q.stem ? strlen(q.stem) : 0);
            char idhex[17]; hex_u64(q.hash, idhex);
            q.id = xstrdup(idhex);
            if (bk.n_questions == bk.q_cap) {
                bk.q_cap = bk.q_cap ? bk.q_cap * 2 : 128;
                bk.questions = (Question *)xrealloc(bk.questions, (size_t)bk.q_cap * sizeof(Question));
            }
            bk.questions[bk.n_questions++] = q;
        }
    }
    free(raw);
    if (bk.n_questions == 0 || bk.n_sheets == 0) { bank_free(&bk); return 0; }
    for (int i = 0; i < bk.n_questions; i++) {
        int sid = bk.questions[i].sheet_id;
        if (sid >= 0 && sid < bk.n_sheets) bk.sheets[sid].question_count++;
        else bk.questions[i].sheet_id = 0;
    }
    bk.loaded = 1;
    app->bank = bk;
    app->state.prog = (Progress *)xcalloc((size_t)bk.n_questions, sizeof(Progress));
    app->state.n_prog = bk.n_questions;
    for (int i = 0; i < bk.n_questions; i++) app->state.prog[i].hash = bk.questions[i].hash;
    free(app->state.recite);
    app->state.recite = (unsigned char *)xcalloc((size_t)bk.n_questions, 1);
    app->state.n_recite = bk.n_questions;
    ok = 1;
    return ok;
}

static void load_state_file(AppCore *app, const char *path) {
    char *raw = file_read_all(path, NULL);
    if (!raw) return;
    StudyState *st = &app->state;
    char *cur = raw;
    char *line = next_line(&cur);
    char *f[24];
    if (!line) { free(raw); return; }
    int nf = split_tabs(line, f, 24);
    if (nf < 1 || strcmp(f[0], "QSSTATE") != 0) { free(raw); return; }
    while ((line = next_line(&cur)) != NULL) {
        nf = split_tabs(line, f, 24);
        if (nf < 2) continue;
        if (strcmp(f[0], "SET") == 0 && nf >= 3) {
            int goal = atoi(f[1]);
            if (goal < 1) goal = 1;
            if (goal > 500) goal = 500;
            st->daily_goal = goal;
            char *exam = hex_decode_dup(f[2], NULL);
            if (parse_day_key(exam) != 0) snprintf(st->exam_date, sizeof(st->exam_date), "%s", exam);
            else st->exam_date[0] = '\0';
            free(exam);
        } else if (strcmp(f[0], "RECITE_POS") == 0 && nf >= 5) {
            int sh = atoi(f[1]);
            if (sh < -1 || sh >= app->bank.n_sheets) sh = -1;
            int pos = atoi(f[2]);
            if (pos < 0) pos = 0;
            int fin = atoi(f[3]) ? 1 : 0;
            uint64_t h = 0;
            parse_hex_u64(f[4], &h);
            st->recite_sheet = sh;
            st->recite_pos = pos;
            st->recite_finished = fin;
            st->recite_hash = h;
        } else if (strcmp(f[0], "DAY") == 0 && nf >= 4) {
            int day = atoi(f[1]);
            if (day <= 0) continue;
            DayStat *found = NULL;
            for (int i = 0; i < st->n_days; i++) if (st->days[i].day == day) { found = &st->days[i]; break; }
            if (!found) {
                if (st->n_days == st->cap_days) {
                    st->cap_days = st->cap_days ? st->cap_days * 2 : 16;
                    st->days = (DayStat *)xrealloc(st->days, (size_t)st->cap_days * sizeof(DayStat));
                }
                found = &st->days[st->n_days++];
                found->day = day; found->answered = 0; found->correct = 0;
            }
            found->answered = atoi(f[2]);
            found->correct = atoi(f[3]);
        } else if (strcmp(f[0], "PROG") == 0 && nf >= 9) {
            uint64_t h = 0;
            if (parse_hex_u64(f[1], &h) != 0) continue;
            int qi = bank_find_hash(&app->bank, h);
            if (qi < 0) continue;
            Progress p; memset(&p, 0, sizeof(p));
            p.hash = h;
            p.attempts = atoi(f[2]);
            p.correct = atoi(f[3]);
            p.wrong = atoi(f[4]);
            p.streak = atoi(f[5]);
            p.box = atoi(f[6]);
            if (p.box < 0) p.box = 0;
            if (p.box > 5) p.box = 5;
            p.last_at = strtoll(f[7], NULL, 10);
            p.due_at = strtoll(f[8], NULL, 10);
            st->prog[qi] = p;
        } else if (strcmp(f[0], "RECITE") == 0 && nf >= 3) {
            uint64_t h = 0;
            if (parse_hex_u64(f[1], &h) != 0) continue;
            int qi = bank_find_hash(&app->bank, h);
            if (qi < 0 || !st->recite || qi >= st->n_recite) continue;
            int mark = atoi(f[2]);
            if (mark < 0) mark = 0;
            if (mark > 2) mark = 2;
            st->recite[qi] = (unsigned char)mark;
        }
    }
    free(raw);
}

int app_load_all(AppCore *app) {
    mkdir_p(app->data_dir);
    char bpath[1200], spath[1200];
    app_bank_path(app, bpath, sizeof(bpath));
    app_state_path(app, spath, sizeof(spath));
    int loaded = load_bank_file(app, bpath);
    if (!loaded) return 0;
    app->state.daily_goal = 15;
    app->state.exam_date[0] = '\0';
    app->state.n_days = 0;
    app->state.recite_sheet = -1;
    app->state.recite_pos = 0;
    app->state.recite_finished = 0;
    app->state.recite_hash = 0;
    load_state_file(app, spath);
    return 1;
}