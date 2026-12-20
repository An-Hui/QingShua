#ifndef QS_BANK_H
#define QS_BANK_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

typedef enum {
    QT_SINGLE = 0,
    QT_MULTI = 1,
    QT_FILL = 2,
    QT_PROGRAM = 3,
    QT_SHORT = 4,
    QT_COUNT = 5
} QType;

typedef struct {
    char *id;        /* 16 hex chars */
    uint64_t hash;
    int sheet_id;
    int type;
    char *chapter;
    char *kp;
    char *stem;
    char **options;
    int n_options;
    char *answer;    /* canonical letters for choice; raw reference answer otherwise */
} Question;

typedef struct {
    char *name;
    int question_count;
} BankSheet;

typedef struct {
    int loaded;
    char *name;
    long long imported_at;
    int import_total;
    int import_dups;
    int import_skipped;
    char **warnings;
    int n_warnings;
    int warn_cap;
    BankSheet *sheets;
    int n_sheets;
    Question *questions;
    int n_questions;
    int q_cap;
} Bank;

typedef struct {
    uint64_t hash;
    int attempts;
    int correct;
    int wrong;
    int streak;
    int box;       /* 0 = new, 1..5 = Leitner stage */
    long long last_at;
    long long due_at;
} Progress;

typedef struct {
    int day;       /* YYYYMMDD */
    int answered;
    int correct;
} DayStat;

typedef struct {
    int daily_goal;
    char exam_date[16]; /* YYYY-MM-DD or empty */
    Progress *prog;     /* aligned with bank.questions */
    int n_prog;
    unsigned char *recite; /* aligned with bank.questions: 0 new, 1 need, 2 known */
    int n_recite;
    /* 背题位置记忆：当前范围、顺序里的位置、是否背完、当前位置题目的 hash。
       hash 用于顺序按标记重排后仍能找回同一道题。 */
    int recite_sheet;
    int recite_pos;
    int recite_finished;
    uint64_t recite_hash;
    DayStat *days;
    int n_days;
    int cap_days;
} StudyState;

typedef struct {
    int valid;
    uint64_t hash;
    Progress prev;
    int day;
    int day_answered;
    int day_correct;
    int prev_was_wrong;
} LastGrade;

typedef struct {
    Bank bank;
    StudyState state;
    LastGrade last;
    char data_dir[1024];
} AppCore;

typedef struct {
    int ok;
    char error[256];
    int needs_self;
    int correct;
    int can_override;
    int overridden;
    int q_index;
    int box;
    int streak;
    int wrong_count;
    int is_wrong_now;
    int today_answered;
    int today_correct;
    int daily_goal;
} GradeOutcome;

/* ---------- bank ---------- */
void bank_init(Bank *b);
void bank_free(Bank *b);
int  bank_import_xlsx(Bank *out, const unsigned char *data, size_t len, const char *filename, char **err);
int  bank_apply_import(AppCore *app, Bank *new_bank); /* takes ownership of new_bank on success */
int  bank_find_hash(const Bank *b, uint64_t hash);
const char *qtype_key(int type);
const char *qtype_name(int type);

/* ---------- state / app ---------- */
void app_init_empty(AppCore *app, const char *data_dir);
void app_free(AppCore *app);
void state_reset_progress(AppCore *app);
void app_set_settings(AppCore *app, int daily_goal, const char *exam_date, int *changed);
int  app_get_today(AppCore *app, int *answered, int *correct);
int  app_streak_days(AppCore *app);
int  progress_is_wrong(const Progress *p);
int  app_recite_get(const AppCore *app, int qi);
int  app_recite_set(AppCore *app, uint64_t hash, int mark);
int  app_select_questions(AppCore *app, const char *mode, int sheet_filter, int type_filter,
                          int count, int *out_idx, int max_out);

/* self: -1 = automatic (or reveal-only for short answer), 0/1 = self assessment for short answer */
int  app_grade(AppCore *app, uint64_t hash, const char *response, int self, GradeOutcome *out);
int  app_override(AppCore *app, uint64_t hash, GradeOutcome *out);

/* ---------- persistence ---------- */
int  app_save_bank(const AppCore *app);
int  app_save_state(const AppCore *app);
int  app_load_all(AppCore *app);
void app_bank_path(const AppCore *app, char *out, size_t outsz);
void app_state_path(const AppCore *app, char *out, size_t outsz);

#endif