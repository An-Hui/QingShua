/* ============================================================
   轻刷 QingShua · 原生 Win32 / GDI+ 桌面界面
   纯 C11，无 HTML、无浏览器、无 WebView、无外部运行时。
   ============================================================ */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>

#include "common.h"
#include "bank.h"
#include "gui.h"

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif
#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
#define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((HANDLE)-4)
#endif

#define QS_CLASS L"QingShuaNativeWindow"
#define QS_TITLE L"轻刷 QingShua · 期末刷题"
#define QS_VERSION L"2.3.1"
#define QS_ICON_RES 1
#define TOPBAR 64.0f
#define TIMER_TOAST 1
#define TIMER_ANIM 2
#define ANIM_HOVER_MS 140
#define ANIM_PAGE_MS 220
#define ANIM_RING_MS 650
#define ANIM_MODAL_MS 180
#define ANIM_PAGE_SLIDE 26.0f   /* 页面切换时新页滑入的逻辑像素距离 */
#define WM_APP_SUBMIT (WM_APP + 1)
#define WM_APP_EDIT_ENTER (WM_APP + 2)
#define WM_APP_EDIT_BLUR (WM_APP + 3)

/* ================= palette ================= */
static const ARGB C_BG = 0xFFF4F0E7u;
static const ARGB C_PAPER = 0xFFFFFCF5u;
static const ARGB C_PAPER_SOLID = 0xFFFFFDF8u;
static const ARGB C_INK = 0xFF22302Bu;
static const ARGB C_INK_SOFT = 0xFF3E4C46u;
static const ARGB C_MUTED = 0xFF758077u;
static const ARGB C_FAINT = 0xFF9C9C90u;
static const ARGB C_LINE = 0xFFE6DECDu;
static const ARGB C_LINE_SOFT = 0xFFEFE9DCu;
static const ARGB C_GREEN = 0xFF3F6E5Au;
static const ARGB C_GREEN_DEEP = 0xFF2F5747u;
static const ARGB C_GREEN_SOFT = 0xFFE7F0EAu;
static const ARGB C_GREEN_TINT = 0xFFF1F6F2u;
static const ARGB C_AMBER = 0xFFBF7F43u;
static const ARGB C_AMBER_DEEP = 0xFF8D5A28u;
static const ARGB C_AMBER_SOFT = 0xFFF8ECDDu;
static const ARGB C_RED = 0xFFB25F51u;
static const ARGB C_RED_DEEP = 0xFF8F463Bu;
static const ARGB C_RED_SOFT = 0xFFFAEAE5u;
static const ARGB C_WHITE = 0xFFFFFFFFu;

static ARGB alpha_c(ARGB c, unsigned a) { return (c & 0x00FFFFFFu) | ((ARGB)(a & 0xFFu) << 24); }

/* ================= enums ================= */
typedef enum { VIEW_HOME = 0, VIEW_RECITE, VIEW_QUIZ, VIEW_WRONG, VIEW_DATA } View;
typedef enum { QM_SMART = 0, QM_CHAPTER, QM_WRONG } QuizMode;
typedef enum { F_SANS = 0, F_SERIF = 1, F_MONO = 2 } FontFam;
typedef enum { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 } AlignX;
typedef enum { VA_TOP = 0, VA_MIDDLE = 1, VA_BOTTOM = 2 } AlignY;
typedef enum { BTN_PRIMARY = 0, BTN_SECONDARY, BTN_GHOST, BTN_SOFT, BTN_DANGER, BTN_LINK, BTN_DARK } BtnStyle;
typedef enum { CHIP_NORMAL = 0, CHIP_SELECTED } ChipStyle;

enum {
    H_NONE = 1,
    H_NAV_HOME, H_NAV_RECITE, H_NAV_QUIZ, H_NAV_WRONG, H_NAV_DATA, H_TODAY_CHIP,
    H_FULLSCREEN,
    H_PICK_FILE,
    H_START_QUIZ_HOME, H_GO_QUIZ_SETUP, H_GO_RECITE_HOME, H_OPEN_DATA,
    H_RECITE_CHAPTER, H_QUIZ_CHAPTER, H_CHAPTER_CARD,
    H_RECITE_CHIP, H_RECITE_PREV, H_RECITE_NEXT, H_RECITE_RANDOM,
    H_RECITE_KNOWN, H_RECITE_NEED, H_RECITE_RESTART, H_RECITE_TO_QUIZ,
    H_SETUP_MODE, H_SETUP_SHEET, H_SETUP_COUNT_MINUS, H_SETUP_COUNT_PLUS,
    H_SETUP_COUNT_PRESET, H_SETUP_START,
    H_OPTION, H_SUBMIT, H_NEXT, H_OVERRIDE, H_SELF_YES, H_SELF_NO, H_EXIT_SESSION,
    H_SUMMARY_RETRY, H_SUMMARY_RECITE, H_SUMMARY_HOME,
    H_WRONG_CHIP, H_WRONG_START, H_WRONG_ROW, H_WRONG_PREV, H_WRONG_NEXT, H_WRONG_GO_QUIZ,
    H_GOAL_MINUS, H_GOAL_PLUS, H_GOAL_PRESET, H_GOAL_APPLY, H_DATE_SAVE,
    H_CHANGE_BANK, H_RESET_PROGRESS, H_DESIGN_NOTES,
    H_MODAL_PRIMARY, H_MODAL_SECONDARY, H_MODAL_CLOSE,
    H_TEST_ONLY
};

typedef enum {
    MODAL_NONE = 0,
    MODAL_IMPORT_CONFIRM,
    MODAL_IMPORT_ERROR,
    MODAL_IMPORT_OK,
    MODAL_CONFIRM_RESET,
    MODAL_CONFIRM_EXIT_QUIZ,
    MODAL_DESIGN
} ModalKind;

typedef enum { ACT_NONE = 0, ACT_RESET, ACT_EXIT_QUIZ, ACT_IMPORT_OK_DATA, ACT_IMPORT_OK_HOME } ModalAction;

enum { EDIT_SINGLE = 0, EDIT_MULTI = 1, EDIT_GOAL = 2, EDIT_DATE = 3, EDIT_COUNT = 4, EDIT_SLOTS = 5 };

/* ================= app UI state ================= */
typedef struct {
    int qi;
    int revisit;
    int orig_no;
    int answered;
    int correct;
    int overridden;
} QuizItem;

typedef struct {
    int active;
    int finished;
    int mode;          /* QuizMode */
    int sheet_filter;
    int type_filter;   /* for QM_WRONG, -1 = all */
    int target;
    int idx;
    int n;
    QuizItem *items;   /* 动态容量：一组题量可以自定义到当前范围的全部题目 */
    int cap_items;
    int answered_original;
    int correct_original;
    int revisit_total;
    int revisit_correct;
    time_t started_at;
    char title[160];
    /* current question input state */
    int sel[8];
    char single_pick;
    int submitted;
    int short_revealed;
    int overridden;
    char *cur_response;
    GradeOutcome outcome;
    int scroll_bottom_once;
} QuizState;

typedef struct {
    int filter_sheet;  /* -1 = all */
    int *order;
    int n_order;
    int cap_order;
    int pos;
    int finished;
} ReciteState;

typedef struct {
    int id, arg;
    int space;         /* 0 = screen, 1 = content */
    float x, y, w, h;
} Hot;

typedef struct {
    int vis;
    float x, y, w, h;  /* logical screen coordinates */
} EditWant;

typedef struct {
    AppCore *app;
    HWND hwnd;
    HWND edits[EDIT_SLOTS];
    WNDPROC edit_old[EDIT_SLOTS];
    HFONT hf_edit_single;
    HFONT hf_edit_multi;
    HFONT hf_edit_code;
    HFONT hf_edit_small;
    HFONT hf_edit_big;
    HBRUSH edit_bg;
    int edit_font_set[EDIT_SLOTS];
    /* 上次真正 SetWindowPos/ShowWindow 的输入框状态：几何没变就不重复动窗口，
       否则每次 render 里的 SetWindowPos 会让父窗口不断失效，空闲时也 60fps 空转重绘。 */
    int edit_app_vis[EDIT_SLOTS];
    int edit_app_x[EDIT_SLOTS], edit_app_y[EDIT_SLOTS], edit_app_w[EDIT_SLOTS], edit_app_h[EDIT_SLOTS];

    GpBitmap *back;
    GpBitmap *logo_bmp;  /* 顶栏左上角使用的应用图标（由图标资源转成 GDI+ 位图） */
    GpGraphics *g;
    int Wpx, Hpx;
    int bmp_w, bmp_h;
    /* 上一帧的 GDI DIB 副本：用 GDI BitBlt/StretchBlt 贴屏比 GDI+ 整图贴屏快两个数量级，
       拖动窗口/拖边框缩放时只拉伸这张副本，不重排页面。 */
    HDC dib_dc;
    HBITMAP dib_bmp;
    HBITMAP dib_old;
    void *dib_bits;
    int dib_w, dib_h;
    float W, H;
    float scale;
    float CX, CW;

    View view;
    int scroll;
    int content_h;
    int max_scroll;
    int hot_space;
    Hot hots[512];
    int n_hots;
    int hover_id, hover_arg;
    int mouse_down;
    ULONGLONG last_click_tick;
    EditWant want[EDIT_SLOTS];
    int focus_edit;      /* EDIT_SLOTS = none */
    int focus_main;
    int select_all;
    int swallow_enter_char; /* Ctrl+Enter 提交后吞掉 TranslateMessage 生成的 '\r'，避免多行框多出空行或系统提示音 */
    int quitting;
    int in_size_move;    /* 正在拖动标题栏移动窗口或拖动边框缩放 */
    int size_move_focus; /* 拖动结束后要还给哪个输入框焦点 */
    int fullscreen;      /* 无边框全屏模式（Esc 退出） */
    LONG_PTR fs_style;
    LONG_PTR fs_exstyle;
    WINDOWPLACEMENT fs_place;

    /* ---- 动画状态：全部由时间戳驱动，TIMER_ANIM 统一推进 ---- */
    int anim_timer_on;
    int page_anim;       /* 页面切换滑动过渡（缓存帧 GDI 合成） */
    int page_dir;        /* +1 新页从右进，-1 从左进 */
    ULONGLONG page_t0;
    HDC prev_dc, comp_dc;
    HBITMAP prev_bmp, prev_old, comp_bmp, comp_old;
    void *prev_bits, *comp_bits;
    int prev_w, prev_h, comp_w, comp_h;
    int hover_prev_id, hover_prev_arg;
    ULONGLONG hover_t0;
    int ring_inited, ring_anim;
    float ring_from, ring_to, ring_shown;
    ULONGLONG ring_t0;
    int modal_anim_on;
    ULONGLONG modal_t0;

    char toast[200];
    ULONGLONG toast_until;

    ModalKind modal;
    ModalAction modal_action;
    char modal_title[160];
    char modal_body[4096];
    char modal_primary[64];
    char modal_secondary[64];
    int modal_icon;      /* 0 none, 1 warn, 2 ok, 3 error */
    Bank *pending_bank;
    wchar_t pending_path[1024];
    char pending_name[512];

    QuizState quiz;
    ReciteState recite;

    int quiz_setup_mode;
    int quiz_setup_sheet;
    int quiz_setup_count;

    int wrong_filter;    /* -1 all or QType */
    int wrong_page;
    int wrong_expanded;  /* qi or -1 */

    char date_msg[128];
    int date_msg_ok;

    float last_content_h;
} UI;

static UI U;

/* ================= forward declarations ================= */
static void repaint_now(void);
static void sync_edits(void);
static void after_action(void);
static void set_view(View v);
static void modal_close(void);
static int quiz_start(int mode, int sheet, int type_filter, int count);
static void quiz_reset_input(int focus_edit);
static int quiz_available_count(int mode, int sheet, int type_filter);
static int setup_available_count(void);
static void count_edit_sync(int force);
static void commit_count_from_edit(int show_toast);
static void recite_enter(int filter_sheet, int rebuild, int resume);
static void recite_save_cursor(void);
static void handle_import_path(const wchar_t *wpath);
static void apply_goal_value(int g, int set_edit);
static void settings_fill_edits(void);
static void action_submit(void);
static void anim_kick(void);
static void page_anim_begin(View from, View to);
static void page_anim_tick(HWND hwnd);
static void page_anim_cancel(void);
static void render(void);
static void toast(const char *msg);
static void toggle_fullscreen(void);

/* ================= small utilities ================= */
static double now_seconds(void) { return (double)GetTickCount64() / 1000.0; }

static wchar_t *to_wide(const char *s) {
    if (!s) s = "";
    /* 先把裸 \n 规范成 \r\n，GDI+ DrawString 对 CRLF 的换行最稳定 */
    Buf b; buf_init(&b);
    for (const char *p = s; *p; p++) {
        if (*p == '\r') continue;
        if (*p == '\n') buf_puts(&b, "\r\n");
        else buf_putc(&b, *p);
    }
    const char *src = b.data ? b.data : "";
    int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, NULL, 0);
    if (n < 1) n = 1;
    wchar_t *w = (wchar_t *)xcalloc((size_t)n + 1, sizeof(wchar_t));
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, src, -1, w, n);
    buf_free(&b);
    return w;
}

static char *wide_to_utf8(const wchar_t *w) {
    if (!w) return xstrdup("");
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return xstrdup("");
    char *out = (char *)xmalloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL);
    return out;
}

static void get_window_text_utf8(HWND h, char *out, size_t outsz) {
    out[0] = '\0';
    if (!h) return;
    int len = GetWindowTextLengthW(h);
    wchar_t *wb = (wchar_t *)xcalloc((size_t)len + 2, sizeof(wchar_t));
    GetWindowTextW(h, wb, len + 1);
    char *u = wide_to_utf8(wb);
    snprintf(out, outsz, "%s", u);
    free(u);
    free(wb);
}

static void trim_inplace(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
    size_t st = 0;
    while (s[st] == ' ' || s[st] == '\t') st++;
    if (st > 0) memmove(s, s + st, strlen(s + st) + 1);
}

static const char *short_type(int t) {
    switch (t) {
        case QT_SINGLE: return "单选";
        case QT_MULTI: return "多选";
        case QT_FILL: return "填空";
        case QT_PROGRAM: return "程序填空";
        case QT_SHORT: return "简答";
        default: return "题目";
    }
}

static const char *long_type(int t) {
    switch (t) {
        case QT_SINGLE: return "单选题";
        case QT_MULTI: return "多选题";
        case QT_FILL: return "填空题";
        case QT_PROGRAM: return "程序填空题";
        case QT_SHORT: return "简答题";
        default: return "题目";
    }
}

static void type_colors(int t, ARGB *bg, ARGB *fg) {
    switch (t) {
        case QT_MULTI: *bg = C_AMBER_SOFT; *fg = C_AMBER_DEEP; break;
        case QT_FILL: *bg = 0xFFEAF0F3u; *fg = 0xFF4E6878u; break;
        case QT_PROGRAM: *bg = 0xFFEEEAF6u; *fg = 0xFF5C4E86u; break;
        case QT_SHORT: *bg = 0xFFF8EAE2u; *fg = 0xFF9A5A3Eu; break;
        default: *bg = C_GREEN_SOFT; *fg = C_GREEN_DEEP; break;
    }
}

static const char *sheet_name(const AppCore *app, int sheet_id) {
    if (sheet_id >= 0 && sheet_id < app->bank.n_sheets && app->bank.sheets[sheet_id].name) return app->bank.sheets[sheet_id].name;
    return "未分章";
}

static void format_choice(const char *letters, char *out, size_t outsz) {
    out[0] = '\0';
    if (!letters) return;
    size_t k = 0;
    int first = 1;
    for (const char *p = letters; *p && k + 8 < outsz; p++) {
        char c = *p;
        if (c < 'A' || c > 'Z') continue;
        if (!first) { out[k++] = (char)0xE3; out[k++] = (char)0x80; out[k++] = (char)0x81; } /* 、 */
        out[k++] = c;
        first = 0;
    }
    out[k] = '\0';
}

static int answer_has(const char *answer, char letter) {
    if (!answer) return 0;
    for (const char *p = answer; *p; p++) if (*p == letter) return 1;
    return 0;
}

static void fmt_int(char *out, size_t n, int v) { snprintf(out, n, "%d", v); }

/* ================= GDI+ resources ================= */
typedef struct { ARGB color; GpSolidFill *b; } BrushEntry;
static BrushEntry g_brushes[128];
static int g_nbrushes = 0;

static GpSolidFill *brush_for(ARGB c) {
    for (int i = 0; i < g_nbrushes; i++) if (g_brushes[i].color == c) return g_brushes[i].b;
    GpSolidFill *b = NULL;
    if (GdipCreateSolidFill(c, &b) != Ok || !b) return NULL;
    if (g_nbrushes < 128) { g_brushes[g_nbrushes].color = c; g_brushes[g_nbrushes].b = b; g_nbrushes++; }
    return b;
}

typedef struct { ARGB color; float w; int cap; int dash; GpPen *p; } PenEntry;
static PenEntry g_pens[64];
static int g_npens = 0;

static GpPen *pen_for(ARGB c, float w, int cap, int dash) {
    for (int i = 0; i < g_npens; i++)
        if (g_pens[i].color == c && g_pens[i].w == w && g_pens[i].cap == cap && g_pens[i].dash == dash) return g_pens[i].p;
    GpPen *p = NULL;
    if (GdipCreatePen1(c, w, UnitPixel, &p) != Ok || !p) return NULL;
    if (cap) { GdipSetPenStartCap(p, LineCapRound); GdipSetPenEndCap(p, LineCapRound); GdipSetPenLineJoin(p, LineJoinRound); }
    if (dash) GdipSetPenDashStyle(p, DashStyleDash);
    if (g_npens < 64) { g_pens[g_npens].color = c; g_pens[g_npens].w = w; g_pens[g_npens].cap = cap; g_pens[g_npens].dash = dash; g_pens[g_npens].p = p; g_npens++; }
    return p;
}

typedef struct { int fam; float px; int bold; GpFont *f; } FontEntry;
static FontEntry g_fonts[96];
static int g_nfonts = 0;
static GpFontFamily *g_fams[3] = {NULL, NULL, NULL};

static GpFontFamily *make_family(const wchar_t *const *names, int count, int serif_fallback) {
    for (int i = 0; i < count; i++) {
        GpFontFamily *f = NULL;
        if (GdipCreateFontFamilyFromName(names[i], NULL, &f) == Ok && f) return f;
    }
    GpFontFamily *f = NULL;
    if (serif_fallback) GdipGetGenericFontFamilySerif(&f);
    else GdipGetGenericFontFamilySansSerif(&f);
    return f;
}

static void init_fonts(void) {
    if (g_fams[F_SERIF]) return;
    static const wchar_t *sans_names[] = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"SimHei"};
    static const wchar_t *serif_names[] = {L"SimSun", L"NSimSun", L"STZhongsong", L"Microsoft YaHei"};
    static const wchar_t *mono_names[] = {L"Consolas", L"Cascadia Mono", L"Courier New", L"SimSun"};
    g_fams[F_SANS] = make_family(sans_names, 3, 0);
    g_fams[F_SERIF] = make_family(serif_names, 4, 1);
    g_fams[F_MONO] = make_family(mono_names, 4, 0);
}

static GpFont *font_for(int fam, float px, int bold) {
    if (px < 6.0f) px = 6.0f;
    for (int i = 0; i < g_nfonts; i++)
        if (g_fonts[i].fam == fam && g_fonts[i].bold == bold && g_fonts[i].px == px) return g_fonts[i].f;
    GpFont *f = NULL;
    if (GdipCreateFont(g_fams[fam], px, bold ? FontStyleBold : FontStyleRegular, UnitPixel, &f) != Ok || !f) return NULL;
    if (g_nfonts < 96) { g_fonts[g_nfonts].fam = fam; g_fonts[g_nfonts].px = px; g_fonts[g_nfonts].bold = bold; g_fonts[g_nfonts].f = f; g_nfonts++; }
    return f;
}

/* ================= drawing primitives ================= */
static GpPath *make_round_path(float x, float y, float w, float h, float r) {
    GpPath *p = NULL;
    if (w <= 0 || h <= 0) return NULL;
    if (GdipCreatePath(FillModeWinding, &p) != Ok || !p) return NULL;
    if (r <= 0.1f) {
        GdipAddPathRectangle(p, x, y, w, h);
        return p;
    }
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;
    float d = r * 2.0f;
    GdipAddPathArc(p, x, y, d, d, 180.0f, 90.0f);
    GdipAddPathArc(p, x + w - d, y, d, d, 270.0f, 90.0f);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    GdipAddPathArc(p, x, y + h - d, d, d, 90.0f, 90.0f);
    GdipClosePathFigure(p);
    return p;
}

/* 说明：整页统一使用 SmoothingModeNone 做几何绘制。GDI+ 的几何抗锯齿在大卡片上
   逐像素超采样，单次填充可达 2~3ms 且每次切换模式都会重建管线；统一关闭后
   纯色块/圆角矩形速度提升约 6 倍，2x DPI 下边缘依旧干净，文本仍单独走抗锯齿。 */
static void fill_round(float x, float y, float w, float h, float r, ARGB color) {
    if (!U.g || w <= 0 || h <= 0 || (color >> 24) == 0) return;
    GpPath *p = make_round_path(x, y, w, h, r);
    if (!p) return;
    GdipFillPath(U.g, (GpBrush *)brush_for(color), p);
    GdipDeletePath(p);
}

static void stroke_round(float x, float y, float w, float h, float r, ARGB color, float width) {
    if (!U.g || w <= 0 || h <= 0 || (color >> 24) == 0) return;
    GpPath *p = make_round_path(x, y, w, h, r);
    if (!p) return;
    GdipDrawPath(U.g, pen_for(color, width, 0, 0), p);
    GdipDeletePath(p);
}

static void fill_rect(float x, float y, float w, float h, ARGB color) {
    if (!U.g || w <= 0 || h <= 0 || (color >> 24) == 0) return;
    GdipFillRectangle(U.g, (GpBrush *)brush_for(color), x, y, w, h);
}

static void fill_circle(float cx, float cy, float r, ARGB color) {
    if (!U.g || r <= 0 || (color >> 24) == 0) return;
    GdipFillEllipse(U.g, (GpBrush *)brush_for(color), cx - r, cy - r, r * 2, r * 2);
}

static void stroke_circle(float cx, float cy, float r, ARGB color, float width) {
    if (!U.g || r <= 0) return;
    GdipDrawEllipse(U.g, pen_for(color, width, 0, 0), cx - r, cy - r, r * 2, r * 2);
}

static void stroke_arc(float cx, float cy, float r, float start, float sweep, ARGB color, float width, int round_cap) {
    if (!U.g || r <= 0 || sweep <= 0.01f) return;
    GdipDrawArc(U.g, pen_for(color, width, round_cap ? 1 : 0, 0), cx - r, cy - r, r * 2, r * 2, start, sweep);
}

static void draw_line(float x1, float y1, float x2, float y2, ARGB color, float width, int round_cap) {
    if (!U.g) return;
    GdipDrawLine(U.g, pen_for(color, width, round_cap ? 1 : 0, 0), x1, y1, x2, y2);
}

static void dashed_line(float x1, float y1, float x2, float y2, ARGB color, float width) {
    if (!U.g) return;
    GdipDrawLine(U.g, pen_for(color, width, 0, 1), x1, y1, x2, y2);
}

static void draw_check(float cx, float cy, float size, ARGB color, float width) {
    float s = size * 0.5f;
    draw_line(cx - s, cy + s * 0.05f, cx - s * 0.15f, cy + s * 0.72f, color, width, 1);
    draw_line(cx - s * 0.15f, cy + s * 0.72f, cx + s, cy - s * 0.62f, color, width, 1);
}

static void draw_cross(float cx, float cy, float size, ARGB color, float width) {
    float s = size * 0.5f;
    draw_line(cx - s, cy - s, cx + s, cy + s, color, width, 1);
    draw_line(cx + s, cy - s, cx - s, cy + s, color, width, 1);
}

/* ================= text ================= */
static float text_w_ex(const char *s, int fam, float px, int bold) {
    if (!s || !*s || !U.g) return 0;
    wchar_t *ws = to_wide(s);
    GpFont *f = font_for(fam, px, bold);
    GpStringFormat *fmt = NULL;
    GdipCreateStringFormat(0, LANG_NEUTRAL, &fmt);
    GdipSetStringFormatFlags(fmt, StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    GdipSetStringFormatTrimming(fmt, StringTrimmingNone);
    RectF layout = {0, 0, 8000, 2000}, bound;
    GdipMeasureString(U.g, ws, (INT)wcslen(ws), f, &layout, fmt, &bound, NULL, NULL);
    float w = bound.Width;
    GdipDeleteStringFormat(fmt);
    free(ws);
    return w;
}

static float text_h_wrap(const char *s, int fam, float px, int bold, float width) {
    if (!s || !*s || !U.g || width <= 1) return 0;
    wchar_t *ws = to_wide(s);
    GpFont *f = font_for(fam, px, bold);
    GpStringFormat *fmt = NULL;
    GdipCreateStringFormat(0, LANG_NEUTRAL, &fmt);
    GdipSetStringFormatTrimming(fmt, StringTrimmingNone);
    RectF layout = {0, 0, width, 20000}, bound;
    GdipMeasureString(U.g, ws, (INT)wcslen(ws), f, &layout, fmt, &bound, NULL, NULL);
    float h = bound.Height + 2.0f;
    GdipDeleteStringFormat(fmt);
    free(ws);
    return h;
}

static void draw_text_ex(float x, float y, float w, float h, const char *s, int fam, float px, int bold,
                         ARGB color, int align, int valign, int wrap) {
    if (!s || !*s || !U.g || w <= 0 || h <= 0) return;
    wchar_t *ws = to_wide(s);
    GpFont *f = font_for(fam, px, bold);
    GpStringFormat *fmt = NULL;
    GdipCreateStringFormat(0, LANG_NEUTRAL, &fmt);
    GdipSetStringFormatFlags(fmt, wrap ? 0 : StringFormatFlagsNoWrap);
    GdipSetStringFormatTrimming(fmt, wrap ? StringTrimmingNone : StringTrimmingEllipsisCharacter);
    GdipSetStringFormatAlign(fmt, align == AL_CENTER ? StringAlignmentCenter : align == AL_RIGHT ? StringAlignmentFar : StringAlignmentNear);
    GdipSetStringFormatLineAlign(fmt, valign == VA_MIDDLE ? StringAlignmentCenter : valign == VA_BOTTOM ? StringAlignmentFar : StringAlignmentNear);
    RectF rc = {x, y, w, h};
    GdipDrawString(U.g, ws, (INT)wcslen(ws), f, &rc, fmt, (GpBrush *)brush_for(color));
    GdipDeleteStringFormat(fmt);
    free(ws);
}

static void text_line(float x, float y, float w, float h, const char *s, float px, int bold, ARGB color, int align) {
    draw_text_ex(x, y, w, h, s, F_SANS, px, bold, color, align, VA_MIDDLE, 0);
}

static void text_wrap(float x, float y, float w, float h, const char *s, float px, int bold, ARGB color) {
    draw_text_ex(x, y, w, h, s, F_SANS, px, bold, color, AL_LEFT, VA_TOP, 1);
}

static void text_serif(float x, float y, float w, float h, const char *s, float px, ARGB color, int align) {
    draw_text_ex(x, y, w, h, s, F_SERIF, px, 1, color, align, VA_TOP, 0);
}

/* ================= hot regions & edit wants ================= */
static void hot_add(int id, int arg, float x, float y, float w, float h) {
    if (U.n_hots >= (int)(sizeof(U.hots) / sizeof(U.hots[0]))) return;
    Hot *ht = &U.hots[U.n_hots++];
    ht->id = id; ht->arg = arg; ht->space = U.hot_space; ht->x = x; ht->y = y; ht->w = w; ht->h = h;
}

/* ================= animation helpers (time-driven) ================= */
static float ease_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

static ARGB mixc(ARGB a, ARGB b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    int ar = (int)((a >> 16) & 0xFF), ag = (int)((a >> 8) & 0xFF), ab = (int)(a & 0xFF), aa = (int)((a >> 24) & 0xFF);
    int br = (int)((b >> 16) & 0xFF), bg = (int)((b >> 8) & 0xFF), bb = (int)(b & 0xFF), ba = (int)((b >> 24) & 0xFF);
    int r = ar + (int)((br - ar) * t + (br >= ar ? 0.5f : -0.5f));
    int g = ag + (int)((bg - ag) * t + (bg >= ag ? 0.5f : -0.5f));
    int bl = ab + (int)((bb - ab) * t + (bb >= ab ? 0.5f : -0.5f));
    int al = aa + (int)((ba - aa) * t + (ba >= aa ? 0.5f : -0.5f));
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (bl < 0) bl = 0; else if (bl > 255) bl = 255;
    if (al < 0) al = 0; else if (al > 255) al = 255;
    return ((ARGB)al << 24) | ((ARGB)r << 16) | ((ARGB)g << 8) | (ARGB)bl;
}

/* 悬停强度 0..1：进入/离开都做 140ms 缓出过渡，不再瞬间跳色 */
static float hover_amt(int id, int arg) {
    if (id == H_NONE) return 0.0f;
    ULONGLONG now = GetTickCount64();
    ULONGLONG el = now >= U.hover_t0 ? now - U.hover_t0 : 0;
    float e = ease_out_cubic((float)el / (float)ANIM_HOVER_MS);
    if (U.hover_id == id && U.hover_arg == arg) return e;
    if ((U.hover_prev_id == id && U.hover_prev_arg == arg) && e < 1.0f) return 1.0f - e;
    return 0.0f;
}

static float modal_ease(void) {
    if (!U.modal_anim_on) return 1.0f;
    ULONGLONG now = GetTickCount64();
    ULONGLONG el = now >= U.modal_t0 ? now - U.modal_t0 : 0;
    return ease_out_cubic((float)el / (float)ANIM_MODAL_MS);
}

/* 首页进度环：首次 0→当前进度，之后数据变化时从旧值平滑扫到新值 */
static float ring_value(float target) {
    if (target < 0.0f) target = 0.0f;
    if (target > 1.0f) target = 1.0f;
    ULONGLONG now = GetTickCount64();
    float diff = U.ring_to - target;
    if (diff < 0.0f) diff = -diff;
    if (!U.ring_inited) {
        U.ring_inited = 1;
        U.ring_from = 0.0f; U.ring_to = target; U.ring_shown = 0.0f;
        U.ring_t0 = now; U.ring_anim = 1;
        anim_kick();
    } else if (U.ring_anim) {
        if (diff > 0.0005f) { U.ring_from = U.ring_shown; U.ring_to = target; U.ring_t0 = now; }
        ULONGLONG el = now >= U.ring_t0 ? now - U.ring_t0 : 0;
        float p = (float)el / (float)ANIM_RING_MS;
        if (p >= 1.0f) { U.ring_shown = U.ring_to; U.ring_anim = 0; }
        else U.ring_shown = U.ring_from + (U.ring_to - U.ring_from) * ease_out_cubic(p);
    } else if (diff > 0.0005f) {
        U.ring_from = U.ring_shown; U.ring_to = target; U.ring_t0 = now; U.ring_anim = 1;
        anim_kick();
    }
    return U.ring_shown;
}

static int hit_index(float x, float y) {
    for (int i = U.n_hots - 1; i >= 0; i--) {
        Hot *ht = &U.hots[i];
        if (U.modal != MODAL_NONE) {
            if (ht->space != 0) continue;
        } else if (y < TOPBAR) {
            if (ht->space != 0) continue;
        } else {
            if (ht->space != 1) continue;
        }
        float tx = x, ty = y;
        if (ht->space == 1) ty = y - TOPBAR + (float)U.scroll;
        if (tx >= ht->x && tx <= ht->x + ht->w && ty >= ht->y && ty <= ht->y + ht->h) return i;
    }
    return -1;
}

static void want_edit(int slot, float cx, float cy, float cw, float ch) {
    if (slot < 0 || slot >= EDIT_SLOTS) return;
    float sy = TOPBAR + cy - (float)U.scroll;
    if (sy < TOPBAR + 2.0f || sy + ch > U.H - 2.0f) return; /* 避免盖住顶栏/越界 */
    U.want[slot].vis = 1;
    U.want[slot].x = cx; U.want[slot].y = sy; U.want[slot].w = cw; U.want[slot].h = ch;
}

static void clear_wants(void) { memset(U.want, 0, sizeof(U.want)); }

/* ================= cards & buttons ================= */
/* 卡片投影预先与背景 C_BG 混合成不透明色：GDI+ 直接写像素，比每张卡两次半透明
   填充（每次 ~0.8ms）快一个数量级，视觉上与原来的 0x16/0x0B 柔影一致。 */
static const ARGB C_SHADOW_1 = 0xFFE4DFD5u;
static const ARGB C_SHADOW_2 = 0xFFECE8DEu;
static void draw_card(float x, float y, float w, float h, float r, ARGB fill, ARGB border) {
    fill_round(x, y + 6, w, h, r, C_SHADOW_1);
    fill_round(x, y + 2, w, h, r, C_SHADOW_2);
    fill_round(x, y, w, h, r, fill);
    if ((border >> 24) != 0) stroke_round(x + 0.5f, y + 0.5f, w - 1, h - 1, r, border, 1.0f);
}

static void card_default(float x, float y, float w, float h, float r) {
    draw_card(x, y, w, h, r, C_PAPER, C_LINE);
}

static float button_width(const char *label, float px, int bold, float padx) {
    return text_w_ex(label, F_SANS, px, bold) + padx * 2.0f;
}

static void draw_button(float x, float y, float w, float h, const char *label, BtnStyle st,
                        int hot_id, int arg, int enabled, float px) {
    float hv = (enabled && hot_id) ? hover_amt(hot_id, arg) : 0.0f;
    int bold = (st == BTN_PRIMARY || st == BTN_SECONDARY || st == BTN_DARK) ? 1 : 0;
    ARGB nbg = C_PAPER, hbg = C_PAPER, nfg = C_INK, hfg = C_INK;
    ARGB nbc = C_LINE, hbc = C_LINE;
    int has_border = 0;
    switch (st) {
        case BTN_PRIMARY:
            nbg = C_GREEN; hbg = C_GREEN_DEEP; nfg = hfg = C_WHITE;
            if (!enabled) { nbg = hbg = 0xFFEDE7DAu; nfg = hfg = C_FAINT; }
            break;
        case BTN_SECONDARY:
            nbg = C_GREEN_SOFT; hbg = 0xFFDCE9E1u; nfg = hfg = C_GREEN_DEEP;
            if (!enabled) { nbg = hbg = 0xFFF0ECE2u; nfg = hfg = C_FAINT; }
            break;
        case BTN_GHOST:
            has_border = 1;
            nbg = C_PAPER; hbg = C_PAPER_SOLID; nfg = C_INK_SOFT; hfg = C_INK;
            nbc = C_LINE; hbc = C_GREEN;
            if (!enabled) { nfg = hfg = C_FAINT; nbc = hbc = C_LINE_SOFT; nbg = hbg = C_PAPER; }
            break;
        case BTN_SOFT:
            nbg = C_AMBER_SOFT; hbg = 0xFFF3E2CDu; nfg = hfg = C_AMBER_DEEP;
            if (!enabled) { nbg = hbg = 0xFFF0ECE2u; nfg = hfg = C_FAINT; }
            break;
        case BTN_DANGER:
            nbg = C_RED_SOFT; hbg = 0xFFF5DCD4u; nfg = hfg = C_RED_DEEP;
            if (!enabled) { nbg = hbg = 0xFFF0ECE2u; nfg = hfg = C_FAINT; }
            break;
        case BTN_DARK:
            nbg = C_INK; hbg = 0xFF2F3F39u; nfg = hfg = C_WHITE;
            break;
        case BTN_LINK: {
            ARGB base = enabled ? C_GREEN : C_FAINT;
            ARGB hovc = enabled ? C_GREEN_DEEP : C_FAINT;
            draw_text_ex(x, y, w, h, label, F_SANS, px, bold, mixc(base, hovc, hv), AL_CENTER, VA_MIDDLE, 0);
            if (enabled && hot_id) hot_add(hot_id, arg, x, y, w, h);
            return;
        }
        default: break;
    }
    fill_round(x, y, w, h, h * 0.5f, mixc(nbg, hbg, hv));
    if (has_border) stroke_round(x + 0.5f, y + 0.5f, w - 1, h - 1, h * 0.5f, mixc(nbc, hbc, hv), 1.0f);
    draw_text_ex(x, y, w, h, label, F_SANS, px, bold, mixc(nfg, hfg, hv), AL_CENTER, VA_MIDDLE, 0);
    if (enabled && hot_id) hot_add(hot_id, arg, x, y, w, h);
}

static float draw_chip(float x, float y, const char *label, int selected, int hot_id, int arg, float maxw) {
    float px = 12.5f, h = 32.0f;
    float w = text_w_ex(label, F_SANS, px, selected) + 26.0f;
    if (maxw > 0 && w > maxw) w = maxw;
    float hv = hot_id ? hover_amt(hot_id, arg) : 0.0f;
    ARGB bg, fg, border = 0;
    if (selected) { bg = C_GREEN_DEEP; fg = C_WHITE; border = 0; }
    else { bg = mixc(C_PAPER, C_GREEN_TINT, hv); fg = mixc(C_INK_SOFT, C_INK, hv); border = C_LINE; }
    fill_round(x, y, w, h, h * 0.5f, bg);
    if (border) stroke_round(x + 0.5f, y + 0.5f, w - 1, h - 1, h * 0.5f, border, 1.0f);
    draw_text_ex(x + 12, y, w - 24, h, label, F_SANS, px, selected, fg, AL_CENTER, VA_MIDDLE, 0);
    if (hot_id) hot_add(hot_id, arg, x, y, w, h);
    return w;
}

static void draw_pill(float x, float y, const char *label, ARGB bg, ARGB fg, float px, float h, float padx, float *out_w) {
    float w = text_w_ex(label, F_SANS, px, 0) + padx * 2.0f;
    fill_round(x, y, w, h, h * 0.5f, bg);
    draw_text_ex(x, y, w, h, label, F_SANS, px, 0, fg, AL_CENTER, VA_MIDDLE, 0);
    if (out_w) *out_w = w;
}

/* ================= stats helpers ================= */
static void compute_stats(const AppCore *app, int *seen, int *mastered, int *wrong, int *due, int *attempts, int *correct) {
    int s = 0, m = 0, wr = 0, du = 0, at = 0, co = 0;
    if (app->bank.loaded) {
        time_t now = time(NULL);
        int n = app->bank.n_questions;
        for (int i = 0; i < n && i < app->state.n_prog; i++) {
            const Progress *p = &app->state.prog[i];
            if (p->attempts > 0) s++;
            if (p->box >= 3) m++;
            if (progress_is_wrong(p)) wr++;
            else if (p->attempts > 0 && p->due_at <= (long long)now) du++;
            at += p->attempts;
            co += p->correct;
        }
    }
    if (seen) *seen = s;
    if (mastered) *mastered = m;
    if (wrong) *wrong = wr;
    if (due) *due = du;
    if (attempts) *attempts = at;
    if (correct) *correct = co;
}

static int count_wrong_filtered(const AppCore *app, int type_filter) {
    int cnt = 0;
    if (!app->bank.loaded) return 0;
    for (int i = 0; i < app->bank.n_questions && i < app->state.n_prog; i++) {
        if (type_filter >= 0 && app->bank.questions[i].type != type_filter) continue;
        if (progress_is_wrong(&app->state.prog[i])) cnt++;
    }
    return cnt;
}

static void sheet_stats(const AppCore *app, int sheet_id, int *total, int *seen, int *mastered, int *known, int *wrong) {
    int t = 0, s = 0, m = 0, k = 0, w = 0;
    if (app->bank.loaded) {
        for (int i = 0; i < app->bank.n_questions; i++) {
            const Question *q = &app->bank.questions[i];
            if (q->sheet_id != sheet_id) continue;
            t++;
            if (i < app->state.n_prog) {
                if (app->state.prog[i].attempts > 0) s++;
                if (app->state.prog[i].box >= 3) m++;
                if (progress_is_wrong(&app->state.prog[i])) w++;
            }
            if (app_recite_get(app, i) == 2) k++;
        }
    }
    if (total) *total = t;
    if (seen) *seen = s;
    if (mastered) *mastered = m;
    if (known) *known = k;
    if (wrong) *wrong = w;
}

static int exam_days_left(const AppCore *app) {
    if (!app->state.exam_date[0]) return -9999;
    int ed = parse_day_key(app->state.exam_date);
    if (ed <= 0) return -9999;
    return day_diff(ed, day_key(time(NULL)));
}

static void format_clock(char *out, size_t n, time_t t) {
    struct tm *tmv = localtime(&t);
    if (!tmv) { if (n > 0) out[0] = '\0'; return; }
    static const char *wd[] = {"日", "一", "二", "三", "四", "五", "六"};
    snprintf(out, n, "%d 月 %d 日 · 周%s", tmv->tm_mon + 1, tmv->tm_mday, wd[tmv->tm_wday % 7]);
}

static const char *greeting_word(void) {
    time_t t = time(NULL);
    struct tm *tmv = localtime(&t);
    int h = tmv ? tmv->tm_hour : 20;
    if (h < 5) return "夜深了";
    if (h < 9) return "早上好";
    if (h < 12) return "上午好";
    if (h < 14) return "中午好";
    if (h < 18) return "下午好";
    return "晚上好";
}

/* ================= button convenience ================= */
static float btn_auto(float x, float y, float h, const char *label, BtnStyle st, int hot_id, int arg, int enabled, float px, float padx) {
    int bold = (st == BTN_PRIMARY || st == BTN_SECONDARY || st == BTN_DARK) ? 1 : 0;
    float w = button_width(label, px, bold, padx);
    draw_button(x, y, w, h, label, st, hot_id, arg, enabled, px);
    return w;
}

/* ================= toast ================= */
static void toast(const char *msg) {
    snprintf(U.toast, sizeof(U.toast), "%s", msg ? msg : "");
    U.toast_until = GetTickCount64() + 2400;
    if (U.hwnd) SetTimer(U.hwnd, TIMER_TOAST, 2400, NULL);
    if (U.hwnd) InvalidateRect(U.hwnd, NULL, FALSE);
}

/* ================= modal helpers ================= */
static void modal_open(ModalKind kind, int icon, const char *title, const char *body,
                       const char *primary, const char *secondary, ModalAction action) {
    U.modal = kind;
    U.modal_icon = icon;
    snprintf(U.modal_title, sizeof(U.modal_title), "%s", title ? title : "");
    snprintf(U.modal_body, sizeof(U.modal_body), "%s", body ? body : "");
    snprintf(U.modal_primary, sizeof(U.modal_primary), "%s", primary ? primary : "");
    snprintf(U.modal_secondary, sizeof(U.modal_secondary), "%s", secondary ? secondary : "");
    U.modal_action = action;
    U.focus_edit = -1;
    U.focus_main = 0;
    U.modal_t0 = GetTickCount64();
    U.modal_anim_on = 1;
    anim_kick();
}

static void modal_close(void) {
    if (U.modal == MODAL_IMPORT_CONFIRM && U.pending_bank) {
        bank_free(U.pending_bank);
        free(U.pending_bank);
        U.pending_bank = NULL;
    }
    U.modal = MODAL_NONE;
    U.modal_anim_on = 0;
    U.modal_action = ACT_NONE;
    U.modal_body[0] = '\0';
    U.modal_title[0] = '\0';
    U.modal_primary[0] = '\0';
    U.modal_secondary[0] = '\0';
}

static void open_design_modal(void) {
    modal_open(MODAL_DESIGN, 0, "轻刷的设计小心思", "", "知道了", "", ACT_NONE);
}

static void open_import_ok_modal(const char *name) {
    char body[2048];
    snprintf(body, sizeof(body),
             "《%s》已导入。\n\n%d 个章节 · %d 道题\n原始 %d 行，合并重复 %d 行，跳过 %d 行。\n\n"
             "下一步：给自己定一个每天能完成的小目标。每日目标支持 1–500 题，可以直接输入任意数字；之后在「数据」页随时都能改。",
             name ? name : "题库",
             U.app->bank.n_sheets, U.app->bank.n_questions, U.app->bank.import_total,
             U.app->bank.import_dups, U.app->bank.import_skipped);
    modal_open(MODAL_IMPORT_OK, 2, "题库导入成功", body, "去设置目标", "先看首页", ACT_IMPORT_OK_DATA);
}

static void open_import_error_modal(const char *name, const char *reason) {
    char body[2048];
    snprintf(body, sizeof(body),
             "文件：%s\n\n%s\n\n请确认这是标准的 .xlsx 题库文件：至少包含「题目内容 / 题干」和「参考答案 / 答案」两列。",
             name && *name ? name : "（未命名文件）",
             reason && *reason ? reason : "无法解析这个文件。");
    modal_open(MODAL_IMPORT_ERROR, 3, "导入没成功", body, "知道了", "", ACT_NONE);
}

static void on_bank_changed(void) {
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    if (U.quiz.items) { free(U.quiz.items); }
    memset(&U.quiz, 0, sizeof(U.quiz));
    U.recite.n_order = 0;
    U.recite.pos = 0;
    U.recite.finished = 0;
    U.recite.filter_sheet = -1;
    U.wrong_filter = -1;
    U.wrong_page = 0;
    U.wrong_expanded = -1;
    U.view = VIEW_HOME;
    U.scroll = 0;
    U.date_msg[0] = '\0';
    if (U.app->bank.loaded && U.app->bank.n_questions > 0 && U.quiz_setup_count > U.app->bank.n_questions)
        U.quiz_setup_count = U.app->bank.n_questions;
    if (U.quiz_setup_count < 1) U.quiz_setup_count = 1;
    settings_fill_edits();
}

/* ================= settings ================= */
static void settings_fill_edits(void) {
    if (U.edits[EDIT_GOAL]) {
        wchar_t wb[32];
        _snwprintf(wb, 32, L"%d", U.app->state.daily_goal);
        SetWindowTextW(U.edits[EDIT_GOAL], wb);
    }
    if (U.edits[EDIT_DATE]) {
        wchar_t *wd = to_wide(U.app->state.exam_date);
        SetWindowTextW(U.edits[EDIT_DATE], wd);
        free(wd);
    }
    count_edit_sync(1);
}

static void apply_goal_value(int g, int set_edit) {
    if (g < 1) g = 1;
    if (g > 500) g = 500;
    int changed = 0;
    app_set_settings(U.app, g, U.app->state.exam_date, &changed);
    if (changed) app_save_state(U.app);
    if (set_edit) settings_fill_edits();
    char msg[128];
    snprintf(msg, sizeof(msg), "每日刷题目标已设为 %d 题", g);
    toast(msg);
}

static void apply_goal_from_edit(void) {
    char buf[32];
    get_window_text_utf8(U.edits[EDIT_GOAL], buf, sizeof(buf));
    trim_inplace(buf);
    if (!buf[0]) { toast("请输入 1–500 之间的目标题数。"); return; }
    int v = atoi(buf);
    if (v < 1 || v > 500) { toast("每日目标范围是 1–500 题，请重新输入。"); return; }
    U.date_msg[0] = '\0';
    apply_goal_value(v, 1);
}

static int valid_iso_date(const char *s) {
    if (!s || strlen(s) != 10) return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) { if (s[i] != '-') return 0; }
        else if (s[i] < '0' || s[i] > '9') return 0;
    }
    int d = parse_day_key(s);
    if (d <= 0) return 0;
    char iso[16];
    day_to_iso(d, iso);
    return strcmp(iso, s) == 0;
}

static void save_date_from_edit(void) {
    char buf[64];
    get_window_text_utf8(U.edits[EDIT_DATE], buf, sizeof(buf));
    trim_inplace(buf);
    if (!buf[0]) {
        int changed = 0;
        app_set_settings(U.app, U.app->state.daily_goal, "", &changed);
        if (changed) app_save_state(U.app);
        snprintf(U.date_msg, sizeof(U.date_msg), "已清除考试日期，只按自己的节奏来。");
        U.date_msg_ok = 1;
        toast("已清除考试日期");
        return;
    }
    if (!valid_iso_date(buf)) {
        snprintf(U.date_msg, sizeof(U.date_msg), "日期格式不对，请按 2026-12-30 这样填写。");
        U.date_msg_ok = 0;
        return;
    }
    int changed = 0;
    app_set_settings(U.app, U.app->state.daily_goal, buf, &changed);
    if (changed) app_save_state(U.app);
    snprintf(U.date_msg, sizeof(U.date_msg), "已保存：距期末考试还有 %d 天。", exam_days_left(U.app));
    U.date_msg_ok = 1;
    settings_fill_edits();
    toast("考试日期已保存");
}

/* ================= import ================= */
static void handle_import_path(const wchar_t *wpath) {
    if (!wpath || !*wpath) return;
    const wchar_t *base = wpath;
    for (const wchar_t *p = wpath; *p; p++) if (*p == L'\\' || *p == L'/') base = p + 1;
    wchar_t stem[512];
    wcsncpy(stem, base, 511);
    stem[511] = L'\0';
    for (size_t i = 0; stem[i]; i++) if (stem[i] == L'.') { stem[i] = L'\0'; break; }
    char *name_u8 = wide_to_utf8(stem);

    size_t len = 0;
    char *data = file_read_all_w(wpath, &len);
    if (!data) {
        open_import_error_modal(name_u8, "读取不到这个文件（可能被占用，或者没有读取权限）。");
        free(name_u8);
        return;
    }
    Bank *nb = (Bank *)xcalloc(1, sizeof(Bank));
    char *err = NULL;
    int rc = bank_import_xlsx(nb, (const unsigned char *)data, len, name_u8, &err);
    free(data);
    if (rc != 0) {
        open_import_error_modal(name_u8, err ? err : "无法解析这个文件。");
        free(err);
        free(name_u8);
        free(nb);
        return;
    }
    free(err);

    if (U.app->bank.loaded) {
        if (U.pending_bank) { bank_free(U.pending_bank); free(U.pending_bank); }
        U.pending_bank = nb;
        snprintf(U.pending_name, sizeof(U.pending_name), "%s", name_u8);
        _snwprintf(U.pending_path, sizeof(U.pending_path) / sizeof(wchar_t), L"%ls", wpath);
        char body[2048];
        snprintf(body, sizeof(body),
                 "将导入《%s》，替换当前的《%s》。\n\n新题库：%d 个章节 · %d 道题（原始 %d 行，合并重复 %d 行）。\n\n"
                 "同一道题的作答和背题进度会保留（题型、题干、选项、答案都相同才算），其余旧进度会清空。",
                 name_u8, U.app->bank.name ? U.app->bank.name : "当前题库",
                 nb->n_sheets, nb->n_questions, nb->import_total, nb->import_dups);
        modal_open(MODAL_IMPORT_CONFIRM, 1, "导入新题库？", body, "继续导入", "先不换", ACT_NONE);
    } else {
        bank_apply_import(U.app, nb);
        free(nb);
        snprintf(U.pending_name, sizeof(U.pending_name), "%s", name_u8);
        on_bank_changed();
        open_import_ok_modal(name_u8);
    }
    free(name_u8);
}

static void pick_file(void) {
    static wchar_t file_buf[4096];
    file_buf[0] = L'\0';
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = U.hwnd;
    ofn.lpstrFilter = L"Excel 题库 (*.xlsx)\0*.xlsx\0所有文件 (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = 4096;
    ofn.lpstrTitle = L"选择题库文件（.xlsx）";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) {
        U.focus_main = 1;
        handle_import_path(file_buf);
    } else {
        U.focus_main = 1;
    }
}

/* ================= recite logic ================= */
static void recite_store_cursor(void) {
    StudyState *st = &U.app->state;
    st->recite_sheet = U.recite.filter_sheet;
    st->recite_pos = U.recite.pos;
    st->recite_finished = U.recite.finished ? 1 : 0;
    st->recite_hash = 0;
    if (U.app->bank.loaded && U.recite.n_order > 0 &&
        U.recite.pos >= 0 && U.recite.pos < U.recite.n_order) {
        int qi = U.recite.order[U.recite.pos];
        if (qi >= 0 && qi < U.app->bank.n_questions)
            st->recite_hash = U.app->bank.questions[qi].hash;
    }
}

static void recite_save_cursor(void) {
    if (!U.app->bank.loaded || U.recite.n_order <= 0) return;
    if (U.recite.pos < 0 || U.recite.pos >= U.recite.n_order) return;
    recite_store_cursor();
    app_save_state(U.app);
}

/* rebuild=1 时按背题标记重新排序；resume=1 时恢复 state 里记住的范围与位置。
   恢复时先用题目 hash 找回同一道题，再把它挪回记住的序号，保证「第 10 题」
   既是同一道题，页码也仍然是第 10 题。 */
static void recite_enter(int filter_sheet, int rebuild, int resume) {
    AppCore *app = U.app;
    if (!app->bank.loaded) {
        U.recite.n_order = 0; U.recite.pos = 0; U.recite.finished = 0;
        return;
    }
    if (filter_sheet < -1 || filter_sheet >= app->bank.n_sheets) filter_sheet = -1;
    if (resume && filter_sheet != app->state.recite_sheet) resume = 0;
    if (filter_sheet != U.recite.filter_sheet) rebuild = 1;
    U.recite.filter_sheet = filter_sheet;
    if (rebuild || U.recite.n_order == 0) {
        int n = app->bank.n_questions;
        if (U.recite.cap_order < n) {
            U.recite.order = (int *)xrealloc(U.recite.order, (size_t)(n > 0 ? n : 1) * sizeof(int));
            U.recite.cap_order = n;
        }
        int k = 0;
        for (int pass = 0; pass < 3; pass++) {
            for (int i = 0; i < n; i++) {
                const Question *q = &app->bank.questions[i];
                if (filter_sheet >= 0 && q->sheet_id != filter_sheet) continue;
                int mark = app_recite_get(app, i);
                int grp = mark == 1 ? 0 : mark == 0 ? 1 : 2;
                if (grp == pass) U.recite.order[k++] = i;
            }
        }
        U.recite.n_order = k;
        U.recite.pos = 0;
        U.recite.finished = 0;
        U.scroll = 0;
        if (resume && k > 0) {
            StudyState *st = &app->state;
            int target = st->recite_pos;
            if (target < 0) target = 0;
            if (target >= k) target = k - 1;
            if (st->recite_finished) {
                U.recite.finished = 1;
                U.recite.pos = target;
            } else {
                int found = -1;
                if (st->recite_hash) {
                    for (int i = 0; i < k; i++) {
                        if (app->bank.questions[U.recite.order[i]].hash == st->recite_hash) { found = i; break; }
                    }
                }
                if (found >= 0 && found != target) {
                    int v = U.recite.order[found];
                    if (found > target)
                        memmove(&U.recite.order[target + 1], &U.recite.order[target],
                                (size_t)(found - target) * sizeof(int));
                    else
                        memmove(&U.recite.order[found], &U.recite.order[found + 1],
                                (size_t)(target - found) * sizeof(int));
                    U.recite.order[target] = v;
                }
                U.recite.pos = target;
            }
        }
    } else if (U.recite.pos >= U.recite.n_order) {
        U.recite.pos = U.recite.n_order > 0 ? U.recite.n_order - 1 : 0;
    }
    if (U.recite.n_order > 0) {
        recite_store_cursor();
        app_save_state(app);
    }
}

static void recite_mark(int mark) {
    if (!U.app->bank.loaded || U.recite.n_order <= 0 || U.recite.finished) return;
    if (U.recite.pos < 0 || U.recite.pos >= U.recite.n_order) return;
    int qi = U.recite.order[U.recite.pos];
    uint64_t qh = U.app->bank.questions[qi].hash;
    int same = (app_recite_get(U.app, qi) == mark);
    if (U.recite.pos + 1 < U.recite.n_order) {
        U.recite.pos++;
        U.scroll = 0;
    } else {
        U.recite.finished = 1;
    }
    recite_store_cursor();
    if (same) app_save_state(U.app);   /* app_recite_set 在标记没变时不会落盘 */
    else app_recite_set(U.app, qh, mark); /* 内部会连带刚更新的背题位置一起保存 */
}

/* ================= quiz count helpers ================= */
static int quiz_available_count(int mode, int sheet, int type_filter) {
    AppCore *app = U.app;
    if (!app || !app->bank.loaded) return 0;
    if (mode == QM_CHAPTER) {
        if (sheet < 0 || sheet >= app->bank.n_sheets) return 0;
        return app->bank.sheets[sheet].question_count;
    }
    if (mode == QM_WRONG) return count_wrong_filtered(app, type_filter);
    return app->bank.n_questions;
}

static int setup_available_count(void) {
    int sheet = U.quiz_setup_sheet;
    if (U.app->bank.n_sheets <= 0 || sheet < 0 || sheet >= U.app->bank.n_sheets) sheet = 0;
    return quiz_available_count(U.quiz_setup_mode, sheet, U.wrong_filter);
}

static void setup_clamp_count(void) {
    int avail = setup_available_count();
    int maxn = avail > 0 ? avail : 1;
    if (U.quiz_setup_count < 1) U.quiz_setup_count = 1;
    if (U.quiz_setup_count > maxn) U.quiz_setup_count = maxn;
}

static void count_edit_sync(int force) {
    HWND h = U.edits[EDIT_COUNT];
    if (!h) return;
    if (!force && GetFocus() == h) return;
    wchar_t wb[32], cur[32];
    _snwprintf(wb, 32, L"%d", U.quiz_setup_count);
    wb[31] = L'\0';
    cur[0] = L'\0';
    GetWindowTextW(h, cur, 32);
    if (wcscmp(wb, cur) != 0) SetWindowTextW(h, wb);
}

/* 读取「本组题量」输入框并落到 1..当前可选总数；空内容回退到原值，超上限夹到总数。 */
static void commit_count_from_edit(int show_toast) {
    int avail = setup_available_count();
    int maxn = avail > 0 ? avail : 1;
    if (U.quiz_setup_count < 1) U.quiz_setup_count = 1;
    if (U.quiz_setup_count > maxn) U.quiz_setup_count = maxn;
    HWND h = U.edits[EDIT_COUNT];
    if (!h) return;
    char buf[32];
    get_window_text_utf8(h, buf, sizeof(buf));
    trim_inplace(buf);
    if (!buf[0]) { count_edit_sync(1); return; }
    int digits = 1;
    for (const char *p = buf; *p; p++) {
        if (*p < '0' || *p > '9') { digits = 0; break; }
    }
    if (!digits) {
        if (show_toast) toast("请输入数字题量，比如 35。");
        count_edit_sync(1);
        return;
    }
    int v = atoi(buf);
    if (v < 1) v = 1;
    if (avail <= 0) {
        U.quiz_setup_count = 1;
        count_edit_sync(1);
        if (show_toast) toast("当前范围里还没有题目，先去刷几题吧。");
        return;
    }
    if (v > maxn) {
        v = maxn;
        char msg[100];
        snprintf(msg, sizeof(msg), "当前范围最多 %d 题，已调整为 %d 题。", maxn, maxn);
        toast(msg);
    }
    U.quiz_setup_count = v;
    count_edit_sync(1);
}

/* ================= quiz logic ================= */
static QuizItem *quiz_cur_item(void) {
    if (!U.quiz.active || U.quiz.finished || !U.quiz.items || U.quiz.idx < 0 || U.quiz.idx >= U.quiz.n) return NULL;
    return &U.quiz.items[U.quiz.idx];
}

static Question *quiz_cur_q(void) {
    QuizItem *it = quiz_cur_item();
    if (!it || !U.app->bank.loaded) return NULL;
    if (it->qi < 0 || it->qi >= U.app->bank.n_questions) return NULL;
    return &U.app->bank.questions[it->qi];
}

static void quiz_reset_input(int focus_edit) {
    memset(U.quiz.sel, 0, sizeof(U.quiz.sel));
    U.quiz.single_pick = 0;
    U.quiz.submitted = 0;
    U.quiz.short_revealed = 0;
    U.quiz.overridden = 0;
    U.quiz.scroll_bottom_once = 0;
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    memset(&U.quiz.outcome, 0, sizeof(U.quiz.outcome));
    if (U.edits[EDIT_SINGLE]) SetWindowTextW(U.edits[EDIT_SINGLE], L"");
    if (U.edits[EDIT_MULTI]) SetWindowTextW(U.edits[EDIT_MULTI], L"");
    if (focus_edit) {
        Question *q = quiz_cur_q();
        if (q && (q->type == QT_FILL || q->type == QT_PROGRAM || q->type == QT_SHORT)) {
            U.focus_edit = (q->type == QT_FILL) ? EDIT_SINGLE : EDIT_MULTI;
            U.focus_main = 0;
        } else {
            U.focus_main = 1;
        }
    }
}

static void quiz_free_items(void) {
    if (U.quiz.items) free(U.quiz.items);
    U.quiz.items = NULL;
    U.quiz.cap_items = 0;
}

static int quiz_start(int mode, int sheet, int type_filter, int count) {
    AppCore *app = U.app;
    if (!app->bank.loaded) { toast("先导入一份 Excel 题库吧。"); return 0; }
    if (mode < QM_SMART || mode > QM_WRONG) mode = QM_SMART;
    const char *mstr = mode == QM_CHAPTER ? "chapter" : mode == QM_WRONG ? "wrong" : "smart";
    int sf = mode == QM_CHAPTER ? sheet : -1;
    int tf = mode == QM_WRONG ? type_filter : -1;
    if (sf >= app->bank.n_sheets) sf = 0;
    if (sf < 0 && mode == QM_CHAPTER) sf = 0;
    if (tf < -1 || tf >= QT_COUNT) tf = -1;

    int avail = quiz_available_count(mode, sf, tf);
    if (avail <= 0) {
        if (mode == QM_WRONG) toast("当前筛选下还没有错题，先去刷几题吧。");
        else toast("没有筛选到可以练习的题目。");
        setup_clamp_count();
        count_edit_sync(0);
        return 0;
    }
    if (count < 1) count = 1;
    if (count > avail) count = avail;

    int *idxs = (int *)xmalloc((size_t)avail * sizeof(int));
    int n = app_select_questions(app, mstr, sf, tf, count, idxs, avail);
    if (n <= 0) {
        free(idxs);
        if (mode == QM_WRONG) toast("当前筛选下还没有错题，先去刷几题吧。");
        else toast("没有筛选到可以练习的题目。");
        return 0;
    }
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    quiz_free_items();
    memset(&U.quiz, 0, sizeof(U.quiz));
    /* 每组最多再插入 n 道错题回访，容量预留 2n+8，支持「全部题目」一组刷完。 */
    int cap = n * 2 + 8;
    U.quiz.items = (QuizItem *)xcalloc((size_t)cap, sizeof(QuizItem));
    U.quiz.cap_items = cap;
    U.quiz.active = 1;
    U.quiz.mode = mode;
    U.quiz.sheet_filter = sf;
    U.quiz.type_filter = tf;
    U.quiz.target = n;
    U.quiz.n = n;
    U.quiz.idx = 0;
    U.quiz.started_at = time(NULL);
    U.quiz_setup_mode = mode;
    if (mode == QM_CHAPTER && sf >= 0) U.quiz_setup_sheet = sf;
    U.quiz_setup_count = count;
    for (int i = 0; i < n; i++) {
        U.quiz.items[i].qi = idxs[i];
        U.quiz.items[i].revisit = 0;
        U.quiz.items[i].orig_no = i + 1;
        U.quiz.items[i].answered = 0;
        U.quiz.items[i].correct = -1;
        U.quiz.items[i].overridden = 0;
    }
    free(idxs);
    count_edit_sync(0);
    if (mode == QM_SMART) snprintf(U.quiz.title, sizeof(U.quiz.title), "智能练习");
    else if (mode == QM_CHAPTER) snprintf(U.quiz.title, sizeof(U.quiz.title), "章节练习 · %s", sheet_name(app, sf));
    else snprintf(U.quiz.title, sizeof(U.quiz.title), "错题重练");
    U.view = VIEW_QUIZ;
    U.scroll = 0;
    U.wrong_expanded = -1;
    quiz_reset_input(1);
    return 1;
}

static void quiz_schedule_revisit(int qi, int orig_no) {
    if (!U.quiz.items || U.quiz.n >= U.quiz.cap_items) return;
    for (int i = 0; i < U.quiz.n; i++) {
        if (U.quiz.items[i].revisit && U.quiz.items[i].qi == qi) return;
    }
    int pos = U.quiz.idx + 3;
    if (pos > U.quiz.n) pos = U.quiz.n;
    if (pos < 0) pos = 0;
    memmove(&U.quiz.items[pos + 1], &U.quiz.items[pos], (size_t)(U.quiz.n - pos) * sizeof(QuizItem));
    QuizItem *it = &U.quiz.items[pos];
    memset(it, 0, sizeof(*it));
    it->qi = qi;
    it->revisit = 1;
    it->orig_no = orig_no;
    it->correct = -1;
    U.quiz.n++;
}

static void quiz_finish_current(int correct, const GradeOutcome *out, int overridden) {
    QuizItem *it = quiz_cur_item();
    if (!it) return;
    it->answered = 1;
    it->correct = correct;
    it->overridden = overridden;
    U.quiz.outcome = *out;
    U.quiz.submitted = 1;
    U.quiz.short_revealed = 0;
    U.quiz.overridden = overridden;
    if (it->revisit) {
        U.quiz.revisit_total++;
        if (correct) U.quiz.revisit_correct++;
    } else {
        U.quiz.answered_original++;
        if (correct) U.quiz.correct_original++;
    }
    if (!correct && !it->revisit) quiz_schedule_revisit(it->qi, it->orig_no);
    U.quiz.scroll_bottom_once = 1;
}

static void quiz_grade_choice(const char *resp) {
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q || U.quiz.submitted) return;
    GradeOutcome out;
    if (app_grade(U.app, q->hash, resp, -1, &out) != 0) { toast(out.error); return; }
    if (U.quiz.cur_response) free(U.quiz.cur_response);
    U.quiz.cur_response = xstrdup(resp);
    quiz_finish_current(out.correct, &out, 0);
    U.focus_main = 1;
}

static void quiz_pick_single(int opt_i) {
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q || U.quiz.submitted || opt_i < 0 || opt_i >= q->n_options) return;
    char resp[2];
    resp[0] = (char)('A' + opt_i);
    resp[1] = '\0';
    U.quiz.single_pick = resp[0];
    quiz_grade_choice(resp);
}

static void action_submit(void) {
    if (U.modal != MODAL_NONE) return;
    if (U.view != VIEW_QUIZ) return;
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q || U.quiz.submitted || U.quiz.short_revealed) return;

    if (q->type == QT_MULTI) {
        char resp[16];
        int k = 0;
        for (int i = 0; i < q->n_options && i < 8; i++) if (U.quiz.sel[i]) resp[k++] = (char)('A' + i);
        resp[k] = '\0';
        if (k == 0) { toast("先选出你认为正确的选项，再提交。"); U.focus_main = 1; return; }
        quiz_grade_choice(resp);
        return;
    }
    if (q->type == QT_FILL || q->type == QT_PROGRAM || q->type == QT_SHORT) {
        HWND he = U.edits[q->type == QT_FILL ? EDIT_SINGLE : EDIT_MULTI];
        char resp[4096];
        get_window_text_utf8(he, resp, sizeof(resp));
        trim_inplace(resp);
        if (!resp[0]) {
            toast(q->type == QT_SHORT ? "先写下你的思路要点，再提交对照答案。" : "先写下你的答案，再提交。");
            if (he) SetFocus(he);
            return;
        }
        if (U.quiz.cur_response) free(U.quiz.cur_response);
        U.quiz.cur_response = xstrdup(resp);
        GradeOutcome out;
        if (app_grade(U.app, q->hash, resp, -1, &out) != 0) { toast(out.error); return; }
        if (out.needs_self) {
            U.quiz.outcome = out;
            U.quiz.short_revealed = 1;
            U.quiz.scroll_bottom_once = 1;
            U.focus_main = 1;
            return;
        }
        quiz_finish_current(out.correct, &out, 0);
        U.focus_main = 1;
    }
}

static void quiz_self(int yes) {
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q || !U.quiz.short_revealed || U.quiz.submitted) return;
    GradeOutcome out;
    if (app_grade(U.app, q->hash, U.quiz.cur_response ? U.quiz.cur_response : "", yes, &out) != 0) { toast(out.error); return; }
    quiz_finish_current(out.correct, &out, 0);
    U.focus_main = 1;
}

static void quiz_override_current(void) {
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q || !U.quiz.submitted || !U.quiz.outcome.can_override || U.quiz.overridden) return;
    GradeOutcome out;
    if (app_override(U.app, q->hash, &out) != 0) { toast(out.error); return; }
    if (!it->correct) {
        if (it->revisit) {
            if (U.quiz.revisit_correct < U.quiz.revisit_total) U.quiz.revisit_correct++;
        } else {
            if (U.quiz.correct_original < U.quiz.answered_original) U.quiz.correct_original++;
        }
    }
    it->correct = 1;
    it->overridden = 1;
    U.quiz.outcome = out;
    U.quiz.overridden = 1;
    U.quiz.scroll_bottom_once = 0;
    toast("已改判为答对，今日统计已同步修正。");
}

static void quiz_next(void) {
    if (!U.quiz.active || U.quiz.finished || !U.quiz.submitted) return;
    if (U.quiz.idx + 1 < U.quiz.n) {
        U.quiz.idx++;
        U.scroll = 0;
        quiz_reset_input(1);
    } else {
        U.quiz.finished = 1;
        U.quiz.short_revealed = 0;
        U.quiz.submitted = 0;
        U.scroll = 0;
        U.focus_main = 1;
    }
}

static void quiz_confirm_exit(void) {
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    quiz_free_items();
    memset(&U.quiz, 0, sizeof(U.quiz));
    U.scroll = 0;
    U.view = VIEW_QUIZ;
    U.focus_main = 1;
}

static void quiz_exit_request(void) {
    if (!U.quiz.active) return;
    if (U.quiz.finished) { quiz_confirm_exit(); return; }
    int any = 0;
    for (int i = 0; i < U.quiz.n; i++) if (U.quiz.items[i].answered) any = 1;
    if (!any) { quiz_confirm_exit(); return; }
    char body[512];
    snprintf(body, sizeof(body),
             "这一组已经完成 %d / %d 题，已作答的统计和错题都已经自动保存。\n\n退出后，本组剩下的题不会继续；下次可以从新的一组开始。",
             U.quiz.answered_original, U.quiz.target);
    modal_open(MODAL_CONFIRM_EXIT_QUIZ, 1, "先歇一会？", body, "退出本组", "继续做题", ACT_EXIT_QUIZ);
}

static void confirm_reset_progress(void) {
    state_reset_progress(U.app);
    app_save_state(U.app);
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    quiz_free_items();
    memset(&U.quiz, 0, sizeof(U.quiz));
    U.recite.n_order = 0;
    U.recite.pos = 0;
    U.recite.finished = 0;
    U.wrong_filter = -1;
    U.wrong_page = 0;
    U.wrong_expanded = -1;
    U.scroll = 0;
    U.date_msg[0] = '\0';
    settings_fill_edits();
    toast("学习进度已清空，题库和目标设置保留。");
}

/* ================= navigation ================= */
static void set_view(View v) {
    if (!U.app->bank.loaded && (v == VIEW_RECITE || v == VIEW_QUIZ || v == VIEW_WRONG)) {
        toast("先导入一份 Excel 题库，再开始背题和刷题。");
        v = VIEW_HOME;
    }
    View prev = U.view;
    if (prev == VIEW_RECITE && v != VIEW_RECITE && U.app->bank.loaded) recite_save_cursor();
    U.view = v;
    U.scroll = 0;
    if (v == VIEW_RECITE && U.app->bank.loaded) {
        if (prev != VIEW_RECITE || U.recite.n_order == 0)
            recite_enter(U.app->state.recite_sheet, 1, 1);
    } else if (v == VIEW_QUIZ) {
        setup_clamp_count();
        count_edit_sync(0);
    } else if (v == VIEW_DATA) {
        U.date_msg[0] = '\0';
        settings_fill_edits();
    } else if (v == VIEW_WRONG) {
        U.wrong_expanded = -1;
    }
}

static void open_reset_modal(void) {
    modal_open(MODAL_CONFIRM_RESET, 1, "清空学习进度？",
               "会清空所有作答记录、错题、背题标记和最近 7 天统计；题库、每日目标和考试日期会保留。\n\n此操作不能撤销。",
               "确认清空", "取消", ACT_RESET);
}

/* ================= fullscreen ================= */
/* 无边框全屏：记住原来的窗口样式与位置，覆盖当前显示器（含任务栏区域）。
   退出时恢复普通/最大化状态；切换后按新客户区尺寸重排整页。 */
static void set_fullscreen(int on) {
    if (!U.hwnd) return;
    on = on ? 1 : 0;
    if (on == U.fullscreen) return;
    HWND hwnd = U.hwnd;
    HWND prev_focus = GetFocus();
    if (on) {
        U.fs_place.length = sizeof(WINDOWPLACEMENT);
        if (!GetWindowPlacement(hwnd, &U.fs_place)) memset(&U.fs_place, 0, sizeof(U.fs_place));
        U.fs_style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        U.fs_exstyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        MONITORINFO mi;
        memset(&mi, 0, sizeof(mi));
        mi.cbSize = sizeof(mi);
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        RECT tr;
        if (mon && GetMonitorInfoW(mon, &mi)) tr = mi.rcMonitor;
        else {
            tr.left = 0; tr.top = 0;
            tr.right = GetSystemMetrics(SM_CXSCREEN);
            tr.bottom = GetSystemMetrics(SM_CYSCREEN);
        }
        LONG_PTR drop = (LONG_PTR)(WS_OVERLAPPEDWINDOW | WS_POPUP | WS_MAXIMIZE | WS_MINIMIZE |
                                   WS_BORDER | WS_DLGFRAME | WS_THICKFRAME | WS_CAPTION |
                                   WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
        LONG_PTR st = (U.fs_style & ~drop) | (LONG_PTR)(WS_POPUP | WS_VISIBLE);
        SetWindowLongPtrW(hwnd, GWL_STYLE, st);
        LONG_PTR ex = (U.fs_exstyle & ~(LONG_PTR)WS_EX_WINDOWEDGE) | (LONG_PTR)WS_EX_APPWINDOW;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
        U.fullscreen = 1;
        SetWindowPos(hwnd, HWND_TOP, tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        toast("已进入全屏，按 Esc 退出。");
    } else {
        U.fullscreen = 0;
        U.toast[0] = '\0';
        U.toast_until = 0;
        KillTimer(hwnd, TIMER_TOAST);
        SetWindowLongPtrW(hwnd, GWL_STYLE, U.fs_style);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, U.fs_exstyle);
        if (U.fs_place.length == sizeof(WINDOWPLACEMENT)) {
            if (U.fs_place.showCmd == SW_SHOWMINIMIZED) U.fs_place.showCmd = SW_SHOWNORMAL;
            SetWindowPlacement(hwnd, &U.fs_place);
        }
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }
    if (U.page_anim) page_anim_cancel();
    U.in_size_move = 0;
    U.hover_id = H_NONE; U.hover_arg = 0;
    U.hover_prev_id = H_NONE; U.hover_prev_arg = 0;
    SetForegroundWindow(hwnd);
    if (prev_focus && IsWindow(prev_focus) && (prev_focus == hwnd || IsChild(hwnd, prev_focus))) SetFocus(prev_focus);
    else SetFocus(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
    UpdateWindow(hwnd);
}

static void toggle_fullscreen(void) { set_fullscreen(!U.fullscreen); }

/* ================= action dispatch ================= */
static void dispatch_action(int id, int arg) {
    AppCore *app = U.app;
    switch (id) {
        case H_NAV_HOME: set_view(VIEW_HOME); break;
        case H_NAV_RECITE: set_view(VIEW_RECITE); break;
        case H_NAV_QUIZ: set_view(VIEW_QUIZ); break;
        case H_NAV_WRONG: set_view(VIEW_WRONG); break;
        case H_NAV_DATA: case H_TODAY_CHIP: case H_OPEN_DATA: set_view(VIEW_DATA); break;
        case H_FULLSCREEN: toggle_fullscreen(); break;
        case H_PICK_FILE: pick_file(); break;

        case H_START_QUIZ_HOME:
            quiz_start(QM_SMART, -1, -1, U.quiz_setup_count);
            break;
        case H_GO_QUIZ_SETUP: set_view(VIEW_QUIZ); break;
        case H_GO_RECITE_HOME:
            recite_enter(app->state.recite_sheet, 1, 1);
            U.view = VIEW_RECITE;
            U.scroll = 0;
            break;
        case H_RECITE_CHAPTER:
            if (arg == app->state.recite_sheet) recite_enter(arg, 1, 1);
            else recite_enter(arg, 1, 0);
            U.view = VIEW_RECITE;
            U.scroll = 0;
            break;
        case H_QUIZ_CHAPTER:
            quiz_start(QM_CHAPTER, arg, -1, U.quiz_setup_count);
            break;
        case H_CHAPTER_CARD:
            if (arg >= 0 && arg < app->bank.n_sheets) {
                U.quiz_setup_mode = QM_CHAPTER;
                U.quiz_setup_sheet = arg;
                setup_clamp_count();
                count_edit_sync(0);
                set_view(VIEW_QUIZ);
            }
            break;

        case H_RECITE_CHIP:
            if (arg != U.recite.filter_sheet || U.recite.n_order == 0) recite_enter(arg, 1, 0);
            break;
        case H_RECITE_PREV:
            if (U.recite.pos > 0) {
                U.recite.pos--;
                U.recite.finished = 0;
                U.scroll = 0;
                recite_save_cursor();
            }
            break;
        case H_RECITE_NEXT:
            if (U.recite.pos + 1 < U.recite.n_order) {
                U.recite.pos++;
                U.scroll = 0;
            } else if (U.recite.n_order > 0) {
                U.recite.finished = 1;
            }
            recite_save_cursor();
            break;
        case H_RECITE_RANDOM:
            if (U.recite.n_order > 1) {
                int p = (int)((unsigned)rand() % (unsigned)U.recite.n_order);
                if (p == U.recite.pos) p = (p + 1) % U.recite.n_order;
                U.recite.pos = p;
                U.recite.finished = 0;
                U.scroll = 0;
                recite_save_cursor();
            }
            break;
        case H_RECITE_KNOWN: recite_mark(2); break;
        case H_RECITE_NEED: recite_mark(1); break;
        case H_RECITE_RESTART:
            recite_enter(U.recite.filter_sheet, 1, 0);
            break;
        case H_RECITE_TO_QUIZ:
            if (U.recite.filter_sheet >= 0) quiz_start(QM_CHAPTER, U.recite.filter_sheet, -1, U.quiz_setup_count);
            else quiz_start(QM_SMART, -1, -1, U.quiz_setup_count);
            break;

        case H_SETUP_MODE:
            if (arg >= QM_SMART && arg <= QM_WRONG) {
                commit_count_from_edit(0);
                U.quiz_setup_mode = arg;
                setup_clamp_count();
                count_edit_sync(0);
            }
            break;
        case H_SETUP_SHEET:
            if (arg >= 0 && arg < app->bank.n_sheets) {
                commit_count_from_edit(0);
                U.quiz_setup_sheet = arg;
                setup_clamp_count();
                count_edit_sync(0);
            }
            break;
        case H_SETUP_COUNT_MINUS:
            commit_count_from_edit(0);
            if (U.quiz_setup_count > 1) U.quiz_setup_count--;
            count_edit_sync(0);
            break;
        case H_SETUP_COUNT_PLUS: {
            commit_count_from_edit(0);
            int avail = setup_available_count();
            int maxn = avail > 0 ? avail : 1;
            if (U.quiz_setup_count < maxn) U.quiz_setup_count++;
            count_edit_sync(0);
            break;
        }
        case H_SETUP_COUNT_PRESET: {
            commit_count_from_edit(0);
            int avail = setup_available_count();
            int maxn = avail > 0 ? avail : 1;
            if (avail > 0) {
                if (arg == 0) {
                    U.quiz_setup_count = maxn;
                } else if (arg >= 1) {
                    if (arg > maxn) {
                        U.quiz_setup_count = maxn;
                        char msg[100];
                        snprintf(msg, sizeof(msg), "当前范围最多 %d 题，已设为 %d 题。", maxn, maxn);
                        toast(msg);
                    } else {
                        U.quiz_setup_count = arg;
                    }
                }
            }
            count_edit_sync(0);
            break;
        }
        case H_SETUP_START:
            commit_count_from_edit(0);
            if (U.quiz_setup_mode == QM_SMART) quiz_start(QM_SMART, -1, -1, U.quiz_setup_count);
            else if (U.quiz_setup_mode == QM_CHAPTER) quiz_start(QM_CHAPTER, U.quiz_setup_sheet, -1, U.quiz_setup_count);
            else quiz_start(QM_WRONG, -1, U.wrong_filter, U.quiz_setup_count);
            count_edit_sync(0);
            break;

        case H_OPTION:
            {
                QuizItem *it = quiz_cur_item();
                Question *q = quiz_cur_q();
                if (!it || !q || U.quiz.submitted || U.quiz.short_revealed) break;
                if (q->type == QT_SINGLE) quiz_pick_single(arg);
                else if (q->type == QT_MULTI) {
                    if (arg >= 0 && arg < q->n_options && arg < 8) U.quiz.sel[arg] = !U.quiz.sel[arg];
                    U.focus_main = 1;
                }
            }
            break;
        case H_SUBMIT: action_submit(); break;
        case H_NEXT: quiz_next(); break;
        case H_OVERRIDE: quiz_override_current(); break;
        case H_SELF_YES: quiz_self(1); break;
        case H_SELF_NO: quiz_self(0); break;
        case H_EXIT_SESSION: quiz_exit_request(); break;
        case H_SUMMARY_RETRY:
            quiz_start(U.quiz.mode, U.quiz.sheet_filter, U.quiz.type_filter, U.quiz.target);
            break;
        case H_SUMMARY_RECITE:
            if (U.quiz.mode == QM_CHAPTER && U.quiz.sheet_filter >= 0) recite_enter(U.quiz.sheet_filter, 1, 0);
            else recite_enter(-1, 1, 0);
            U.view = VIEW_RECITE;
            U.scroll = 0;
            break;
        case H_SUMMARY_HOME: set_view(VIEW_HOME); break;

        case H_WRONG_CHIP:
            U.wrong_filter = arg;
            U.wrong_page = 0;
            U.wrong_expanded = -1;
            U.scroll = 0;
            break;
        case H_WRONG_START:
            {
                int cnt = count_wrong_filtered(app, U.wrong_filter);
                if (cnt <= 0) { toast("当前筛选下还没有错题。"); break; }
                quiz_start(QM_WRONG, -1, U.wrong_filter, cnt);
            }
            break;
        case H_WRONG_ROW:
            U.wrong_expanded = (U.wrong_expanded == arg) ? -1 : arg;
            break;
        case H_WRONG_PREV:
            if (U.wrong_page > 0) { U.wrong_page--; U.wrong_expanded = -1; U.scroll = 0; }
            break;
        case H_WRONG_NEXT:
            U.wrong_page++;
            U.wrong_expanded = -1;
            U.scroll = 0;
            break;
        case H_WRONG_GO_QUIZ:
            quiz_start(QM_SMART, -1, -1, U.quiz_setup_count);
            break;

        case H_GOAL_MINUS: apply_goal_value(app->state.daily_goal - 1, 1); break;
        case H_GOAL_PLUS: apply_goal_value(app->state.daily_goal + 1, 1); break;
        case H_GOAL_PRESET: apply_goal_value(arg, 1); break;
        case H_GOAL_APPLY: apply_goal_from_edit(); break;
        case H_DATE_SAVE: save_date_from_edit(); break;
        case H_CHANGE_BANK: pick_file(); break;
        case H_RESET_PROGRESS: open_reset_modal(); break;
        case H_DESIGN_NOTES: open_design_modal(); break;

        case H_MODAL_CLOSE:
            if (U.modal == MODAL_DESIGN || U.modal == MODAL_IMPORT_ERROR) modal_close();
            else if (U.modal != MODAL_NONE && U.modal != MODAL_IMPORT_OK && U.modal != MODAL_IMPORT_CONFIRM) modal_close();
            else if (U.modal == MODAL_IMPORT_CONFIRM || U.modal == MODAL_IMPORT_OK) modal_close();
            break;
        case H_MODAL_SECONDARY:
            if (U.modal == MODAL_IMPORT_OK) {
                modal_close();
                set_view(VIEW_HOME);
            } else if (U.modal != MODAL_NONE) {
                modal_close();
            }
            break;
        case H_MODAL_PRIMARY:
            if (U.modal == MODAL_IMPORT_CONFIRM) {
                Bank *nb = U.pending_bank;
                U.pending_bank = NULL;
                char name[512];
                snprintf(name, sizeof(name), "%s", U.pending_name);
                U.modal = MODAL_NONE;
                if (nb) {
                    bank_apply_import(app, nb);
                    free(nb);
                    on_bank_changed();
                    open_import_ok_modal(name);
                }
            } else if (U.modal == MODAL_IMPORT_OK) {
                modal_close();
                set_view(VIEW_DATA);
                U.focus_edit = EDIT_GOAL;
                U.select_all = 1;
                U.focus_main = 0;
            } else if (U.modal == MODAL_CONFIRM_RESET) {
                modal_close();
                confirm_reset_progress();
                set_view(VIEW_DATA);
            } else if (U.modal == MODAL_CONFIRM_EXIT_QUIZ) {
                modal_close();
                quiz_confirm_exit();
            } else if (U.modal == MODAL_DESIGN || U.modal == MODAL_IMPORT_ERROR) {
                modal_close();
            }
            break;
        default: break;
    }
}

/* ================= common view helpers ================= */
static float block_h(const char *s, float px, float w) {
    if (!s || !*s) return px * 1.45f;
    float h = text_h_wrap(s, F_SANS, px, 0, w);
    if (h < px * 1.45f) h = px * 1.45f;
    return h + 2.0f;
}

static void draw_block(float x, float y, float w, float h, const char *s, float px, int bold, ARGB color) {
    draw_text_ex(x, y, w, h + 2, s ? s : "", F_SANS, px, bold, color, AL_LEFT, VA_TOP, 1);
}

static void draw_section_label(float x, float y, const char *num, const char *title) {
    char txt[160];
    snprintf(txt, sizeof(txt), "%s  %s", num, title);
    text_line(x, y, 500, 22, txt, 13.0f, 1, C_GREEN_DEEP, AL_LEFT);
}

static void draw_doc_icon(float cx, float cy, float scale) {
    /* 一枚小小的「题库文档」图标 */
    float w = 44 * scale, h = 54 * scale;
    fill_round(cx - w * 0.5f, cy - h * 0.5f, w, h, 9 * scale, C_PAPER_SOLID);
    stroke_round(cx - w * 0.5f + 0.5f, cy - h * 0.5f + 0.5f, w - 1, h - 1, 9 * scale, C_LINE, 1.5f);
    fill_round(cx - w * 0.5f + 8 * scale, cy - h * 0.5f + 10 * scale, w - 16 * scale, 5 * scale, 2.5f * scale, C_GREEN);
    text_line(cx - w * 0.5f, cy - 5 * scale, w, 20 * scale, "XLSX", 11.5f * scale, 1, C_GREEN_DEEP, AL_CENTER);
}

/* ================= top bar ================= */
static void draw_topbar(void) {
    AppCore *app = U.app;
    U.hot_space = 0;
    fill_rect(0, 0, U.W, TOPBAR, C_PAPER);
    draw_line(0, TOPBAR - 0.5f, U.W, TOPBAR - 0.5f, C_LINE, 1.0f, 0);

    float cy = TOPBAR * 0.5f;
    float x = U.CX;
    /* brand mark: use the real app icon (paper stack) instead of the old check block */
    if (U.logo_bmp) {
        GdipSetInterpolationMode(U.g, InterpolationModeHighQualityBilinear);
        GdipDrawImageRect(U.g, (GpImage *)U.logo_bmp, x - 3.0f, cy - 20.0f, 40.0f, 40.0f);
        GdipSetInterpolationMode(U.g, InterpolationModeDefault);
    } else {
        fill_round(x, cy - 17, 34, 34, 11, C_GREEN_DEEP);
        draw_check(x + 17, cy, 15, C_WHITE, 2.6f);
    }
    /* title */
    text_serif(x + 44, cy - 18, 80, 34, "轻刷", 25.0f, C_INK, AL_LEFT);
    text_line(x + 44 + 54, cy - 1, 80, 18, "QingShua", 10.5f, 0, C_MUTED, AL_LEFT);

    /* nav */
    static const char *labels[] = {"首页", "背题", "刷题", "错题本", "数据"};
    static const int nav_ids[] = {H_NAV_HOME, H_NAV_RECITE, H_NAV_QUIZ, H_NAV_WRONG, H_NAV_DATA};
    static const int nav_views[] = {VIEW_HOME, VIEW_RECITE, VIEW_QUIZ, VIEW_WRONG, VIEW_DATA};
    float nx = x + 182;
    for (int i = 0; i < 5; i++) {
        float tw = text_w_ex(labels[i], F_SANS, 14.0f, 1);
        float w = tw + 28.0f;
        int active = ((int)U.view == nav_views[i]);
        float hv = active ? 0.0f : hover_amt(nav_ids[i], 0);
        if (active) {
            fill_round(nx, cy - 18, w, 36, 18, C_GREEN_SOFT);
        } else if (hv > 0.001f) {
            fill_round(nx, cy - 18, w, 36, 18, mixc(C_PAPER, C_GREEN_TINT, hv));
        }
        draw_text_ex(nx, cy - 18, w, 36, labels[i], F_SANS, 14.0f, active ? 1 : 0,
                     active ? C_GREEN_DEEP : mixc(C_INK_SOFT, C_INK, hv), AL_CENTER, VA_MIDDLE, 0);
        hot_add(nav_ids[i], 0, nx, cy - 18, w, 36);
        nx += w + 2;
    }

    /* today's progress pill */
    int answered = 0, correct = 0;
    app_get_today(app, &answered, &correct);
    int goal = app->state.daily_goal > 0 ? app->state.daily_goal : 10;
    int done = answered >= goal;
    float pw = 176, ph = 36;
    float fsw = 78;
    float fsx = U.CX + U.CW - fsw;
    float px = fsx - 10 - pw, py = cy - ph * 0.5f;
    float hv = done ? 0.0f : hover_amt(H_TODAY_CHIP, 0);
    fill_round(px, py, pw, ph, ph * 0.5f, done ? C_GREEN_SOFT : mixc(C_PAPER_SOLID, C_GREEN_TINT, hv));
    stroke_round(px + 0.5f, py + 0.5f, pw - 1, ph - 1, ph * 0.5f,
                 done ? 0xFFD2E3D8u : mixc(C_LINE, C_GREEN, hv), 1.0f);
    float rcx = px + 23, rcy = cy, rr = 8.5f;
    stroke_circle(rcx, rcy, rr, 0xFFE3DAC8u, 3.0f);
    float frac = (float)answered / (goal > 0 ? (float)goal : 1.0f);
    if (frac > 1.0f) frac = 1.0f;
    if (frac > 0.001f) stroke_arc(rcx, rcy, rr, -90.0f, 360.0f * frac, done ? C_GREEN_DEEP : C_GREEN, 3.2f, 1);
    if (done) draw_check(rcx, rcy, 7.5f, C_GREEN_DEEP, 2.0f);
    char lbl[64];
    snprintf(lbl, sizeof(lbl), "今日 %d / %d", answered, goal);
    draw_text_ex(px + 38, py, pw - 46, ph, lbl, F_SANS, 12.5f, done ? 1 : 0,
                 done ? C_GREEN_DEEP : C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
    hot_add(H_TODAY_CHIP, 0, px, py, pw, ph);

    /* fullscreen toggle */
    draw_button(fsx, cy - 18, fsw, ph, U.fullscreen ? "退出全屏" : "全屏",
                U.fullscreen ? BTN_SECONDARY : BTN_GHOST, H_FULLSCREEN, 0, 1, 12.5f);
}

/* ================= HOME ================= */
static void draw_home_copyright(float content_bottom) {
    float view_h = U.H - TOPBAR;
    float y = view_h - 28.0f;
    if (y < content_bottom + 8.0f) y = content_bottom + 8.0f;
    text_line(U.CX, y, U.CW, 18, "© 2026   https://github.com/An-Hui/QingShua", 11.5f, 0, C_FAINT, AL_CENTER);
    U.last_content_h = y + 22.0f;
}

static void draw_home_empty(void) {
    AppCore *app = U.app;
    (void)app;
    float cx = U.CX, cw = U.CW;
    float y = 34;

    /* hero */
    float hh = 244;
    draw_card(cx, y, cw, hh, 26, C_PAPER, C_LINE);
    /* 右侧装饰：几道柔和的弧线 + 圆点，不抢文字 */
    float dcx = cx + cw - 168, dcy = y + hh * 0.5f;
    stroke_circle(dcx, dcy, 82, 0xFFEDE4D2u, 1.4f);
    stroke_circle(dcx, dcy, 58, 0xFFE7DCC8u, 1.4f);
    stroke_circle(dcx, dcy, 34, 0xFFE0D2B9u, 1.4f);
    fill_circle(dcx, dcy, 17, C_GREEN);
    draw_check(dcx, dcy, 15, C_WHITE, 3.0f);
    fill_circle(dcx + 58, dcy - 58, 6, C_AMBER);
    fill_circle(dcx - 70, dcy + 52, 4, C_GREEN);
    fill_circle(dcx + 38, dcy + 76, 3, 0xFFD8C7A9u);

    float tx = cx + 40, tw = cw - 300;
    text_line(tx, y + 34, tw, 24, "轻刷 QingShua · 纯 C 原生桌面版", 12.5f, 1, C_GREEN_DEEP, AL_LEFT);
    text_serif(tx, y + 66, tw, 56, "把期末，拆成今天的一小步。", 38.0f, C_INK, AL_LEFT);
    draw_text_ex(tx, y + 140, tw, 76,
                 "导入你的 Excel 题库，轻刷会把它整理成章节、背题和刷题三件事。每天一点点，期末不慌张。",
                 F_SANS, 15.5f, 0, C_INK_SOFT, AL_LEFT, VA_TOP, 1);

    /* dropzone */
    float dy = y + hh + 22, dh = 300;
    float hv = hover_amt(H_PICK_FILE, 0);
    fill_round(cx, dy, cw, dh, 24, mixc(0xFFF7F3E9u, 0xFFF8F5ECu, hv));
    /* dashed border */
    GpPath *path = make_round_path(cx + 1, dy + 1, cw - 2, dh - 2, 24);
    if (path) {
        GpPen *pen = pen_for(mixc(0xFFC9BFA9u, C_GREEN, hv), 1.6f, 0, 1);
        if (pen) GdipDrawPath(U.g, pen, path);
        GdipDeletePath(path);
    }
    hot_add(H_PICK_FILE, 0, cx, dy, cw, dh);

    draw_doc_icon(cx + cw * 0.5f, dy + 68, 1.0f);
    text_line(cx, dy + 106, cw, 34, "把 Excel 题库拖到这个窗口", 22.0f, 1, C_INK, AL_CENTER);
    char sub[200];
    snprintf(sub, sizeof(sub), "支持 .xlsx · 自动识别工作表为章节 · 自动去重 · 单个文件即可开始");
    text_line(cx, dy + 142, cw, 22, sub, 13.5f, 0, C_MUTED, AL_CENTER);

    float bw = 196, bh = 46;
    float bx = cx + (cw - bw) * 0.5f, by = dy + 184;
    draw_button(bx, by, bw, bh, "选择题库文件", BTN_PRIMARY, H_PICK_FILE, 0, 1, 15.0f);
    text_line(cx, dy + 246, cw, 22, "也可以直接把 .xlsx 文件拖进来", 12.5f, 0, C_FAINT, AL_CENTER);

    /* privacy note */
    float fy = dy + dh + 22;
    float fw = text_w_ex("你的题库和学习记录只保存在这台电脑上，不会上传。", F_SANS, 12.5f, 0);
    fill_circle(cx + (cw - fw - 16) * 0.5f + 4, fy + 10, 3.5f, C_GREEN);
    text_line(cx, fy, cw, 20, "你的题库和学习记录只保存在这台电脑上，不会上传。", 12.5f, 0, C_MUTED, AL_CENTER);
    U.last_content_h = fy + 30;
    draw_home_copyright(U.last_content_h);
}

static void draw_home_loaded(void) {
    AppCore *app = U.app;
    float cx = U.CX, cw = U.CW;
    float y = 16;
    int answered = 0, correct = 0;
    app_get_today(app, &answered, &correct);
    int goal = app->state.daily_goal > 0 ? app->state.daily_goal : 10;
    int done = answered >= goal;
    int total_known = 0, total_need = 0, total_q = app->bank.n_questions;
    for (int i = 0; i < total_q; i++) {
        int mk = app_recite_get(app, i);
        if (mk == 2) total_known++;
        else if (mk == 1) total_need++;
    }

    /* ---- hero ---- */
    float hh = 188;
    draw_card(cx, y, cw, hh, 24, C_PAPER, C_LINE);
    float tx = cx + 34, tw = cw - 290;
    char head[160];
    snprintf(head, sizeof(head), "%s，今天也轻轻刷一点。", greeting_word());
    text_serif(tx, y + 26, tw, 48, head, 33.0f, C_INK, AL_LEFT);
    char clock[80];
    format_clock(clock, sizeof(clock), time(NULL));
    text_line(tx, y + 80, tw, 22, clock, 13.0f, 0, C_MUTED, AL_LEFT);
    char ctxline[256];
    int days = exam_days_left(app);
    if (days >= 0) {
        snprintf(ctxline, sizeof(ctxline), "离期末考试还有 %d 天 · 今天已刷 %d 题，每日目标 %d 题。", days, answered, goal);
    } else if (days > -9999) {
        snprintf(ctxline, sizeof(ctxline), "期末考试已经过去 %d 天，还在复盘的话，赞一个。", -days);
    } else {
        snprintf(ctxline, sizeof(ctxline), "今天已刷 %d 题，每日目标 %d 题。考试日期可以在「数据」里设置。", answered, goal);
    }
    draw_text_ex(tx, y + 108, tw, 24, ctxline, F_SANS, 14.0f, 0, C_INK_SOFT, AL_LEFT, VA_TOP, 0);
    if (done) text_line(tx, y + 140, tw, 22, "今日目标已达成 ✓ 接下来是多学一点，不是必须要做。", 13.5f, 1, C_GREEN_DEEP, AL_LEFT);
    else text_line(tx, y + 140, tw, 22, "不用一下子做完，先开始眼前这一小段就好。", 13.5f, 0, C_MUTED, AL_LEFT);

    /* daily ring on right */
    float rcx = cx + cw - 112, rcy = y + 86, rr = 54, thick = 11;
    stroke_circle(rcx, rcy, rr, 0xFFEBE3D2u, thick);
    float frac = (float)answered / (float)(goal > 0 ? goal : 1);
    if (frac > 1.0f) frac = 1.0f;
    float frac_shown = ring_value(frac);
    if (frac_shown > 0.001f) stroke_arc(rcx, rcy, rr, -90.0f, 360.0f * frac_shown, done ? C_GREEN_DEEP : C_GREEN, thick, 1);
    char big[24], small[48];
    snprintf(big, sizeof(big), "%d", answered);
    draw_text_ex(rcx - 60, rcy - 34, 120, 44, big, F_SANS, answered >= 100 ? 30.0f : 34.0f, 1, C_INK, AL_CENTER, VA_MIDDLE, 0);
    snprintf(small, sizeof(small), "/ %d 题", goal);
    text_line(rcx - 60, rcy + 10, 120, 20, small, 12.5f, 0, C_MUTED, AL_CENTER);
    text_line(rcx - 70, y + hh - 28, 140, 18, done ? "今日目标 · 达成" : "今日目标", 12.0f, 0, done ? C_GREEN_DEEP : C_MUTED, AL_CENTER);

    /* ---- two mode cards ---- */
    float my = y + hh + 12, mh = 152;
    float mw = (cw - 16) * 0.5f;
    ARGB acc_bg[2] = {C_GREEN_SOFT, C_AMBER_SOFT};
    ARGB acc_fg[2] = {C_GREEN_DEEP, C_AMBER_DEEP};
    const char *acc_ch[2] = {"背", "练"};
    const char *mtitle[2] = {"背题环节", "刷题环节"};
    const char *mdesc[2] = {
        "先和题目混个脸熟：直接看题、看答案，再决定记没记住。",
        "一次只做一道，选完立刻知道对错；答错的题，过几题会再来找你。"
    };
    int mhot[2] = {H_GO_RECITE_HOME, H_GO_QUIZ_SETUP};
    for (int k = 0; k < 2; k++) {
        float x = cx + (float)k * (mw + 16);
        float hv = hover_amt(mhot[k], 0);
        draw_card(x, my, mw, mh, 22, mixc(C_PAPER, C_PAPER_SOLID, hv), mixc(C_LINE, C_GREEN, hv));
        fill_round(x + 24, my + 22, 46, 46, 15, acc_bg[k]);
        text_line(x + 24, my + 22, 46, 46, acc_ch[k], 20.0f, 1, acc_fg[k], AL_CENTER);
        text_line(x + 84, my + 24, mw - 110, 30, mtitle[k], 21.0f, 1, C_INK, AL_LEFT);
        char n1[80];
        if (k == 0) snprintf(n1, sizeof(n1), "已记住 %d 题 · 还没记住 %d 题", total_known, total_need);
        else {
            int pct = answered > 0 ? (correct * 100 + answered / 2) / answered : 0;
            snprintf(n1, sizeof(n1), "今日已刷 %d / %d 题 · 正确率 %d%%", answered, goal, pct);
        }
        text_line(x + 84, my + 54, mw - 108, 20, n1, 12.5f, 0, C_MUTED, AL_LEFT);
        draw_text_ex(x + 26, my + 82, mw - 52, 36, mdesc[k], F_SANS, 13.5f, 0, C_INK_SOFT, AL_LEFT, VA_TOP, 1);
        char cta[80];
        if (k == 0) {
            StudyState *st = &app->state;
            if (st->recite_finished && st->recite_hash) snprintf(cta, sizeof(cta), "背题已完成 · 查看 →");
            else if (st->recite_hash && st->recite_pos > 0) snprintf(cta, sizeof(cta), "继续背题 · 第 %d 题 →", st->recite_pos + 1);
            else if (st->recite_hash) snprintf(cta, sizeof(cta), "继续背题 →");
            else snprintf(cta, sizeof(cta), "进入背题 →");
        } else {
            int shown = U.quiz_setup_count;
            if (shown < 1) shown = 1;
            if (app->bank.n_questions > 0 && shown > app->bank.n_questions) shown = app->bank.n_questions;
            snprintf(cta, sizeof(cta), "开始一组 · %d 题 →", shown);
        }
        text_line(x + 26, my + mh - 36, mw - 52, 22, cta, 13.5f, 1, acc_fg[k], AL_LEFT);
        hot_add(mhot[k], 0, x, my, mw, mh);
    }

    /* ---- chapters ---- */
    float sy = my + mh + 20;
    text_line(cx, sy, 300, 30, "按章节推进", 20.0f, 1, C_INK, AL_LEFT);
    text_line(cx + cw - 520, sy + 4, 520, 22, "点卡片直接练这一章，或用右侧小按钮选择背 / 练", 12.5f, 0, C_MUTED, AL_RIGHT);
    float gy = sy + 38;
    int ns = app->bank.n_sheets;
    if (ns <= 0) {
        draw_card(cx, gy, cw, 96, 18, C_PAPER, C_LINE);
        text_line(cx, gy, cw, 96, "题库里没有识别到工作表章节，可以直接从上面的「刷题环节」开始。", 14.0f, 0, C_MUTED, AL_CENTER);
        U.last_content_h = gy + 96 + 30;
        draw_home_copyright(U.last_content_h);
        return;
    }
    float cw2 = (cw - 16) * 0.5f, chh = 118, gap = 10;
    for (int i = 0; i < ns; i++) {
        float x = cx + (float)(i % 2) * (cw2 + 16);
        float yy = gy + (float)(i / 2) * (chh + gap);
        int total = 0, seen = 0, mastered = 0, known = 0, wrong = 0;
        sheet_stats(app, i, &total, &seen, &mastered, &known, &wrong);
        float hv = hover_amt(H_CHAPTER_CARD, i);
        draw_card(x, yy, cw2, chh, 20, mixc(C_PAPER, C_PAPER_SOLID, hv), mixc(C_LINE, C_GREEN, hv));
        hot_add(H_CHAPTER_CARD, i, x, yy, cw2, chh);
        char nm[160];
        snprintf(nm, sizeof(nm), "%s", sheet_name(app, i));
        text_line(x + 22, yy + 14, cw2 - 44, 26, nm, 16.5f, 1, C_INK, AL_LEFT);
        char sub[200];
        if (wrong > 0) snprintf(sub, sizeof(sub), "%d 题 · 已掌握 %d · 背会 %d · 错题 %d", total, mastered, known, wrong);
        else snprintf(sub, sizeof(sub), "%d 题 · 已掌握 %d · 背会 %d", total, mastered, known);
        text_line(x + 22, yy + 42, cw2 - 44, 20, sub, 12.5f, 0, C_MUTED, AL_LEFT);
        /* progress bar */
        float barx = x + 22, barw = cw2 - 44, bary = yy + 70;
        fill_round(barx, bary, barw, 6, 3, 0xFFEDE6D8u);
        if (total > 0 && mastered > 0) {
            float fw = barw * (float)mastered / (float)total;
            if (fw < 6) fw = 6;
            fill_round(barx, bary, fw, 6, 3, C_GREEN);
        }
        /* buttons */
        float bh = 30, px = 12.5f, padx = 14;
        float w1 = button_width("背这章", px, 0, padx);
        float w2 = button_width("练这章", px, 1, padx);
        float by = yy + chh - bh - 14;
        float bx2 = x + cw2 - 22 - w2;
        float bx1 = bx2 - 8 - w1;
        draw_button(bx1, by, w1, bh, "背这章", BTN_SECONDARY, H_RECITE_CHAPTER, i, 1, px);
        draw_button(bx2, by, w2, bh, "练这章", BTN_PRIMARY, H_QUIZ_CHAPTER, i, 1, px);
    }
    int rows = (ns + 1) / 2;
    float endy = gy + (float)rows * (chh + gap) - gap + 14;
    char foot[200];
    snprintf(foot, sizeof(foot), "共 %d 章 · %d 道题 · 背题已记住 %d 题 · 学习记录只保存在本机", ns, total_q, total_known);
    text_line(cx, endy, cw, 20, foot, 12.0f, 0, C_FAINT, AL_CENTER);
    U.last_content_h = endy + 20;
    draw_home_copyright(U.last_content_h);
}

static void draw_home(void) {
    if (!U.app->bank.loaded) draw_home_empty();
    else draw_home_loaded();
}

/* ================= RECITE ================= */
static void draw_sheet_chips(float y, int selected_sheet, int hot_id) {
    AppCore *app = U.app;
    float x = U.CX;
    float maxx = U.CX + U.CW;
    float rowH = 32, gap = 8;
    int n = app->bank.n_sheets;
    /* 全部 */
    {
        char lbl[64];
        int total = app->bank.n_questions;
        snprintf(lbl, sizeof(lbl), "全部 %d", total);
        float w = text_w_ex(lbl, F_SANS, 12.5f, selected_sheet == -1) + 26;
        if (x + w > maxx) { x = U.CX; y += rowH + gap; }
        draw_chip(x, y, lbl, selected_sheet == -1, hot_id, -1, 0);
        x += w + gap;
    }
    for (int i = 0; i < n; i++) {
        int cnt = 0;
        for (int k = 0; k < app->bank.n_questions; k++) if (app->bank.questions[k].sheet_id == i) cnt++;
        char lbl[220];
        snprintf(lbl, sizeof(lbl), "%s %d", sheet_name(app, i), cnt);
        float w = text_w_ex(lbl, F_SANS, 12.5f, selected_sheet == i) + 26;
        if (x + w > maxx && x > U.CX) { x = U.CX; y += rowH + gap; }
        draw_chip(x, y, lbl, selected_sheet == i, hot_id, i, maxx - x);
        x += w + gap;
    }
    /* 记录最后一行位置 */
    U.last_content_h = (int)(y + rowH);
}

static float draw_chips_return_bottom(float y, int selected_sheet, int hot_id) {
    AppCore *app = U.app;
    float x = U.CX, maxx = U.CX + U.CW, rowH = 32, gap = 8;
    int n = app->bank.n_sheets;
    for (int idx = -1; idx < n; idx++) {
        char lbl[240];
        if (idx == -1) snprintf(lbl, sizeof(lbl), "全部 %d", app->bank.n_questions);
        else {
            int cnt = 0;
            for (int k = 0; k < app->bank.n_questions; k++) if (app->bank.questions[k].sheet_id == idx) cnt++;
            snprintf(lbl, sizeof(lbl), "%s %d", sheet_name(app, idx), cnt);
        }
        float w = text_w_ex(lbl, F_SANS, 12.5f, selected_sheet == idx) + 26;
        if (w > maxx - U.CX) w = maxx - U.CX;
        if (x + w > maxx && x > U.CX + 0.5f) { x = U.CX; y += rowH + gap; }
        draw_chip(x, y, lbl, selected_sheet == idx, hot_id, idx, 0);
        x += w + gap;
    }
    return y + rowH;
}

static float recite_question_bottom(float top, const Question *q, float lw, float card_h_out_unused, int *out_left_bottom) {
    (void)top; (void)card_h_out_unused; (void)out_left_bottom;
    return 0;
}

static void draw_recite(void) {
    AppCore *app = U.app;
    float cx = U.CX, cw = U.CW;
    float y = 22;
    float chips_bottom = draw_chips_return_bottom(y, U.recite.filter_sheet, H_RECITE_CHIP);
    y = chips_bottom + 18;

    if (U.recite.n_order <= 0) {
        draw_card(cx, y, cw, 200, 22, C_PAPER, C_LINE);
        text_line(cx, y, cw, 200, "这个范围里还没有题目。", 16.0f, 0, C_MUTED, AL_CENTER);
        U.last_content_h = (int)(y + 230);
        return;
    }

    if (U.recite.finished) {
        /* 完成页 */
        int known = 0, need = 0, unmarked = 0;
        for (int i = 0; i < U.recite.n_order; i++) {
            int qi = U.recite.order[i];
            int mk = app_recite_get(app, qi);
            if (mk == 2) known++;
            else if (mk == 1) need++;
            else unmarked++;
        }
        float cardh = 392;
        draw_card(cx, y, cw, cardh, 26, C_PAPER, C_LINE);
        float cxm = cx + cw * 0.5f;
        fill_circle(cxm, y + 76, 38, C_GREEN_SOFT);
        draw_check(cxm, y + 76, 30, C_GREEN_DEEP, 4.0f);
        text_line(cx, y + 126, cw, 48, "这一轮背完了。", 34.0f, 1, C_INK, AL_CENTER);
        char body[300];
        snprintf(body, sizeof(body), "一共过了 %d 道题：记住了 %d 道，还没记住 %d 道。\n标了「还没记住」的题，下一轮会优先出现在前面。",
                 U.recite.n_order, known, need);
        draw_text_ex(cx + 60, y + 184, cw - 120, 62, body, F_SANS, 14.5f, 0, C_INK_SOFT, AL_CENTER, VA_TOP, 1);
        if (unmarked > 0) {
            char um[120];
            snprintf(um, sizeof(um), "还有 %d 道没来得及标记，下一轮会排在中间。", unmarked);
            text_line(cx, y + 242, cw, 20, um, 12.5f, 0, C_MUTED, AL_CENTER);
        } else {
            text_line(cx, y + 242, cw, 20, "标记只用于安排背题顺序，不会计入刷题正确率。", 12.5f, 0, C_MUTED, AL_CENTER);
        }
        float bw1 = button_width("再背一遍", 14.5f, 1, 24);
        float bw2 = button_width(U.recite.filter_sheet >= 0 ? "去刷这一章" : "去刷一组", 14.5f, 1, 24);
        float bw3 = button_width("回首页", 14.5f, 0, 22);
        float total = bw1 + bw2 + bw3 + 24;
        float bx = cxm - total * 0.5f, by = y + 296, bh = 48;
        draw_button(bx, by, bw1, bh, "再背一遍", BTN_PRIMARY, H_RECITE_RESTART, 0, 1, 14.5f);
        bx += bw1 + 12;
        draw_button(bx, by, bw2, bh, U.recite.filter_sheet >= 0 ? "去刷这一章" : "去刷一组", BTN_SECONDARY, H_RECITE_TO_QUIZ, 0, 1, 14.5f);
        bx += bw2 + 12;
        draw_button(bx, by, bw3, bh, "回首页", BTN_GHOST, H_NAV_HOME, 0, 1, 14.5f);
        U.last_content_h = (int)(y + cardh + 30);
        return;
    }

    int qi = U.recite.order[U.recite.pos];
    const Question *q = &app->bank.questions[qi];
    float rw = 306, gap = 16;
    float lw = cw - rw - gap;
    if (lw < 420) { lw = cw - rw - gap; }
    float lx = cx, rx = cx + lw + gap;
    float pad = 28, innerW = lw - pad * 2;

    /* ---- pre-measure left card ---- */
    float optH[8] = {0}, optPx = 16.5f, optGap = 10;
    float optTextW = innerW - 50 - 46;
    float leftH;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        for (int i = 0; i < q->n_options && i < 8; i++) {
            float th = block_h(q->options[i] ? q->options[i] : "", optPx, optTextW);
            optH[i] = th + 25;
            if (optH[i] < 52) optH[i] = 52;
        }
    }
    float stemH = block_h(q->stem, 19.0f, innerW);
    float stemY = y + 24 + 28 + 18;
    float cur = stemY + stemH;
    float bodyEnd;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        cur += 20;
        for (int i = 0; i < q->n_options && i < 8; i++) { cur += optH[i] + optGap; }
        bodyEnd = cur - optGap;
    } else {
        cur += 18;
        float ansH = block_h(q->answer, 15.5f, innerW - 36);
        bodyEnd = cur + 16 + 22 + 8 + ansH + 22;
    }
    leftH = bodyEnd - y + 28;
    if (leftH < 220) leftH = 220;

    draw_card(lx, y, lw, leftH, 22, C_PAPER, C_LINE);

    /* left header pills */
    float hx = lx + pad, hy = y + 24, phh = 26;
    ARGB tbg, tfg;
    type_colors(q->type, &tbg, &tfg);
    float pw = 0;
    draw_pill(hx, hy, long_type(q->type), tbg, tfg, 12.0f, phh, 12, &pw);
    hx += pw + 8;
    {
        char sn[160];
        snprintf(sn, sizeof(sn), "%s", sheet_name(app, q->sheet_id));
        float maxw = lx + lw - pad - 130 - hx;
        if (maxw > 70) {
            float nw = text_w_ex(sn, F_SANS, 12.0f, 0) + 24;
            if (nw > maxw) {
                float w = maxw;
                fill_round(hx, hy, w, phh, phh * 0.5f, 0xFFF3EEE2u);
                draw_text_ex(hx + 12, hy, w - 24, phh, sn, F_SANS, 12.0f, 0, C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
                hx += w + 8;
            } else {
                draw_pill(hx, hy, sn, 0xFFF3EEE2u, C_INK_SOFT, 12.0f, phh, 12, &pw);
                hx += pw + 8;
            }
        }
    }
    /* right meta */
    char meta[64];
    snprintf(meta, sizeof(meta), "第 %d / %d 题", U.recite.pos + 1, U.recite.n_order);
    text_line(lx + lw - pad - 190, hy, 190, phh, meta, 12.5f, 0, C_MUTED, AL_RIGHT);

    /* stem */
    draw_block(lx + pad, stemY, innerW, stemH, q->stem, 19.0f, 0, C_INK);

    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        float oy = stemY + stemH + 20;
        for (int i = 0; i < q->n_options && i < 8; i++) {
            char letter = (char)('A' + i);
            int is_ans = answer_has(q->answer, letter);
            float oh = optH[i];
            ARGB bg = is_ans ? C_GREEN_TINT : C_PAPER_SOLID;
            ARGB bd = is_ans ? C_GREEN : C_LINE_SOFT;
            fill_round(lx + pad, oy, innerW, oh, 14, bg);
            stroke_round(lx + pad + 0.5f, oy + 0.5f, innerW - 1, oh - 1, 14, bd, is_ans ? 1.4f : 1.0f);
            /* letter badge */
            fill_circle(lx + pad + 28, oy + oh * 0.5f, 14, is_ans ? C_GREEN : 0xFFEFE8DAu);
            char lb[2] = {letter, 0};
            text_line(lx + pad + 14, oy + oh * 0.5f - 14, 28, 28, lb, 13.5f, 1, is_ans ? C_WHITE : C_INK_SOFT, AL_CENTER);
            /* text vertically centered */
            float th = block_h(q->options[i] ? q->options[i] : "", optPx, optTextW);
            float ty = oy + (oh - th) * 0.5f;
            draw_block(lx + pad + 50, ty, optTextW, th, q->options[i] ? q->options[i] : "", optPx, is_ans ? 1 : 0, is_ans ? C_INK : C_INK_SOFT);
            if (is_ans) {
                draw_check(lx + pad + innerW - 26, oy + oh * 0.5f, 13, C_GREEN_DEEP, 2.4f);
            }
            oy += oh + optGap;
        }
    } else {
        float by = stemY + stemH + 18;
        float ansH = block_h(q->answer, 15.5f, innerW - 36);
        float bh = 16 + 22 + 8 + ansH + 22;
        fill_round(lx + pad, by, innerW, bh, 16, C_GREEN_TINT);
        stroke_round(lx + pad + 0.5f, by + 0.5f, innerW - 1, bh - 1, 16, 0xFFD6E5DBu, 1.0f);
        text_line(lx + pad + 18, by + 14, innerW - 36, 22, "参考答案", 12.5f, 1, C_GREEN_DEEP, AL_LEFT);
        draw_block(lx + pad + 18, by + 16 + 22 + 6, innerW - 36, ansH, q->answer, 15.5f, 0, C_INK);
    }

    /* ---- right answer panel ---- */
    float ry = y;
    float apad = 22, aw = rw - apad * 2;
    int is_choice = (q->type == QT_SINGLE || q->type == QT_MULTI);
    char ansfmt[32] = "";
    float panH;
    float ansTextH = 0;
    if (is_choice) {
        format_choice(q->answer, ansfmt, sizeof(ansfmt));
        ansTextH = block_h(ansfmt, 30.0f, aw);
        panH = 22 + 22 + 10 + ansTextH + 18 + 20 + block_h(q->kp && q->kp[0] ? q->kp : "—", 14.5f, aw) + 22;
    } else {
        ansTextH = block_h(q->answer, 15.5f, aw);
        panH = 22 + 22 + 10 + ansTextH + 18 + 20 + block_h(q->kp && q->kp[0] ? q->kp : "—", 14.5f, aw) + 22;
    }
    if (panH < 150) panH = 150;
    draw_card(rx, ry, rw, panH, 20, 0xFFF7FBF8u, 0xFFD6E5DBu);
    float py = ry + 22;
    text_line(rx + apad, py, aw, 20, is_choice ? "正确选项" : "参考答案", 12.5f, 1, C_GREEN_DEEP, AL_LEFT);
    py += 20 + 10;
    if (is_choice) {
        draw_block(rx + apad, py, aw, ansTextH, ansfmt, 30.0f, 1, C_GREEN_DEEP);
    } else {
        draw_block(rx + apad, py, aw, ansTextH, q->answer, 15.5f, 0, C_INK);
    }
    py += ansTextH + 14;
    draw_line(rx + apad, py, rx + rw - apad, py, 0xFFDCE8DFu, 1.0f, 0);
    py += 14;
    text_line(rx + apad, py, aw, 18, "知识点", 12.0f, 0, C_MUTED, AL_LEFT);
    py += 20;
    float kpH = block_h(q->kp && q->kp[0] ? q->kp : "—", 14.5f, aw);
    draw_block(rx + apad, py, aw, kpH, q->kp && q->kp[0] ? q->kp : "—", 14.5f, 1, C_INK_SOFT);
    float r1end = ry + panH;

    float y2 = r1end + 14;
    float c2h = 158;
    draw_card(rx, y2, rw, c2h, 20, C_PAPER, C_LINE);
    text_line(rx + apad, y2 + 18, aw, 22, "刚才在脑子里过了一遍吗？", 14.5f, 1, C_INK, AL_LEFT);
    float bw = (aw - 10) * 0.5f, bh = 46, by2 = y2 + 52;
    draw_button(rx + apad, by2, bw, bh, "还没记住", BTN_SOFT, H_RECITE_NEED, 0, 1, 14.0f);
    draw_button(rx + apad + bw + 10, by2, bw, bh, "记住了", BTN_PRIMARY, H_RECITE_KNOWN, 0, 1, 14.0f);
    draw_text_ex(rx + apad, y2 + 108, aw, 40, "标记只影响背题顺序：没记住的下轮优先出现，不计入刷题正确率和每日目标。",
                 F_SANS, 12.0f, 0, C_MUTED, AL_LEFT, VA_TOP, 1);
    float r2end = y2 + c2h;

    /* bottom nav */
    float ny = (leftH + y > r2end ? leftH + y : r2end) + 18;
    float nb = 42;
    float wprev = button_width("← 上一题", 13.5f, 0, 18);
    float wnext = button_width("下一题 →", 13.5f, 0, 18);
    float wrand = button_width("随机一题", 13.5f, 0, 18);
    float wgo = button_width("背完去刷题 →", 14.5f, 1, 24);
    float bx = cx;
    draw_button(bx, ny, wprev, nb, "← 上一题", BTN_GHOST, H_RECITE_PREV, 0, U.recite.pos > 0, 13.5f);
    bx += wprev + 8;
    draw_button(bx, ny, wnext, nb, "下一题 →", BTN_GHOST, H_RECITE_NEXT, 0, U.recite.pos + 1 < U.recite.n_order, 13.5f);
    bx += wnext + 8;
    if (U.recite.n_order > 1) draw_button(bx, ny, wrand, nb, "随机一题", BTN_GHOST, H_RECITE_RANDOM, 0, 1, 13.5f);
    draw_button(cx + cw - wgo, ny, wgo, nb, "背完去刷题 →", BTN_PRIMARY, H_RECITE_TO_QUIZ, 0, 1, 14.5f);

    float bottom = ny + nb + 30;
    U.last_content_h = (int)bottom;
}

/* ================= QUIZ: setup ================= */
static int wrong_count_type(const AppCore *app, int type_filter) {
    return count_wrong_filtered(app, type_filter);
}

static void draw_quiz_setup(void) {
    AppCore *app = U.app;
    float cw = fminf(U.CW, 880.0f);
    float px = U.CX + (U.CW - cw) * 0.5f;
    float y = 24;

    text_line(px, y, cw, 44, "刷题环节", 32.0f, 1, C_INK, AL_LEFT);
    text_line(px, y + 48, cw, 24, "选好范围和题量再开始。一次只做一道，做完立刻有反馈。", 14.0f, 0, C_MUTED, AL_LEFT);
    y += 88;

    int mode = U.quiz_setup_mode;
    int ns = app->bank.n_sheets;
    if (U.quiz_setup_sheet < 0 || U.quiz_setup_sheet >= ns) U.quiz_setup_sheet = 0;
    int avail_count = setup_available_count();
    int max_count = avail_count > 0 ? avail_count : 1;
    if (U.quiz_setup_count < 1) U.quiz_setup_count = 1;
    if (U.quiz_setup_count > max_count) U.quiz_setup_count = max_count;

    float padX = 30, innerX = px + padX, innerW = cw - padX * 2;
    float modeH = 112;
    float rangeH;
    int chapter_rows = (ns + 1) / 2;
    if (chapter_rows < 1) chapter_rows = 1;
    int wrong_total = count_wrong_filtered(app, -1);
    int wrong_filtered = count_wrong_filtered(app, U.wrong_filter);
    if (mode == QM_CHAPTER) rangeH = (float)chapter_rows * 44 + (float)(chapter_rows - 1) * 8 + (ns <= 0 ? 28 : 0);
    else if (mode == QM_WRONG) rangeH = 32 + (wrong_total == 0 ? 30 : 0);
    else rangeH = 46;
    float stepH = 52 + 16 + 22;
    float startH = 52;
    float cardH = 24 + (32 + modeH) + 24 + (32 + rangeH) + 24 + (32 + stepH) + 24 + startH + 26;
    draw_card(px, y, cw, cardH, 24, C_PAPER, C_LINE);

    float cy = y + 24;
    /* ---- 01 mode ---- */
    draw_section_label(innerX, cy, "01", "选择模式");
    cy += 32;
    float mw = (innerW - 28) / 3.0f;
    const char *mtitle[3] = {"智能组题", "章节专项", "错题重练"};
    const char *mdesc[3] = {
        "混合全部章节与题型：没刷过的优先，再按复习节奏抽取。",
        "只练你选中的那一章，适合刚学完或考前集中突破。",
        "把错题本里还没掌握的题重新组一组，连对 2 次就毕业。"
    };
    for (int m = 0; m < 3; m++) {
        float x = innerX + (float)m * (mw + 14);
        int sel = (mode == m);
        float hv = sel ? 0.0f : hover_amt(H_SETUP_MODE, m);
        fill_round(x, cy, mw, modeH, 18, sel ? C_GREEN_TINT : mixc(C_PAPER_SOLID, 0xFFFAF7F0u, hv));
        stroke_round(x + 0.5f, cy + 0.5f, mw - 1, modeH - 1, 18,
                     sel ? C_GREEN : mixc(C_LINE, 0xFFA9C2B4u, hv), sel ? 1.8f : 1.0f);
        hot_add(H_SETUP_MODE, m, x, cy, mw, modeH);
        /* radio */
        float rx = x + 22 + 9, ry = cy + 24;
        if (sel) {
            fill_circle(rx, ry, 9, C_GREEN);
            draw_check(rx, ry, 8.5f, C_WHITE, 2.0f);
        } else {
            stroke_circle(rx, ry, 8.5f, C_LINE, 1.5f);
        }
        text_line(x + 46, cy + 12, mw - 60, 26, mtitle[m], 17.0f, 1, sel ? C_GREEN_DEEP : C_INK, AL_LEFT);
        draw_text_ex(x + 22, cy + 50, mw - 44, 52, mdesc[m], F_SANS, 12.5f, 0, sel ? C_INK_SOFT : C_MUTED, AL_LEFT, VA_TOP, 1);
    }
    cy += modeH + 24;

    /* ---- 02 range ---- */
    if (mode == QM_CHAPTER) {
        draw_section_label(innerX, cy, "02", "章节范围");
        cy += 32;
        if (ns <= 0) {
            text_line(innerX, cy, innerW, 28, "题库里没有识别到章节，请改用「智能组题」。", 13.5f, 0, C_RED_DEEP, AL_LEFT);
            cy += 28;
        } else {
            float tw = (innerW - 12) * 0.5f;
            for (int i = 0; i < ns; i++) {
                float x = innerX + (float)(i % 2) * (tw + 12);
                float yy = cy + (float)(i / 2) * 52;
                int sel = (U.quiz_setup_sheet == i);
                float hv = sel ? 0.0f : hover_amt(H_SETUP_SHEET, i);
                fill_round(x, yy, tw, 44, 12, sel ? C_GREEN_SOFT : mixc(C_PAPER_SOLID, C_GREEN_TINT, hv));
                stroke_round(x + 0.5f, yy + 0.5f, tw - 1, 43, 12,
                             sel ? C_GREEN : mixc(C_LINE, 0xFFA9C2B4u, hv), sel ? 1.5f : 1.0f);
                hot_add(H_SETUP_SHEET, i, x, yy, tw, 44);
                char cnt[48];
                snprintf(cnt, sizeof(cnt), "共 %d 题", app->bank.sheets[i].question_count);
                float cw2 = text_w_ex(cnt, F_SANS, 12.0f, 0) + 8;
                draw_text_ex(x + 14, yy, tw - 28 - cw2, 44, sheet_name(app, i), F_SANS, 13.5f, sel ? 1 : 0, sel ? C_GREEN_DEEP : C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
                text_line(x + tw - 14 - cw2, yy, cw2, 44, cnt, 12.0f, 0, C_MUTED, AL_RIGHT);
            }
            cy += rangeH;
        }
    } else if (mode == QM_WRONG) {
        draw_section_label(innerX, cy, "02", "错题范围");
        cy += 32;
        float x = innerX;
        static const char *tn[6] = {"全部", "单选", "多选", "填空", "程序填空", "简答"};
        for (int t = -1; t < QT_COUNT; t++) {
            char lbl[64];
            int cnt = (t == -1) ? wrong_total : wrong_count_type(app, t);
            snprintf(lbl, sizeof(lbl), "%s %d", tn[t + 1], cnt);
            float w = text_w_ex(lbl, F_SANS, 12.5f, U.wrong_filter == t) + 26;
            draw_chip(x, cy, lbl, U.wrong_filter == t, H_WRONG_CHIP, t, 0);
            x += w + 8;
        }
        cy += 32;
        if (wrong_total == 0) {
            text_line(innerX, cy + 4, innerW, 20, "错题本现在是空的。先去「智能组题」或「章节专项」刷几题，答错的题会自动收进来。", 12.5f, 0, C_MUTED, AL_LEFT);
            cy += 30;
        }
    } else {
        draw_section_label(innerX, cy, "02", "抽取方式");
        cy += 32;
        fill_round(innerX, cy, innerW, 46, 12, C_GREEN_TINT);
        draw_text_ex(innerX + 18, cy, innerW - 36, 46, "没刷过的题优先出现；做过但到期的题会按记忆节奏回来复习；已经掌握的题较少打扰。",
                     F_SANS, 13.0f, 0, C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
        cy += 46;
    }
    cy += 24;

    /* ---- 03 count ---- */
    char sec03[96];
    if (avail_count > 0) snprintf(sec03, sizeof(sec03), "本组题量（1–%d 题，可自定义）", avail_count);
    else snprintf(sec03, sizeof(sec03), "本组题量（当前范围没有题目）");
    draw_section_label(innerX, cy, "03", sec03);
    cy += 32;
    float by = cy;
    draw_button(innerX, by, 48, 52, "−", BTN_GHOST, H_SETUP_COUNT_MINUS, 0,
                avail_count > 0 && U.quiz_setup_count > 1, 22.0f);
    float bx = innerX + 56;
    fill_round(bx, by, 160, 52, 14, C_GREEN_TINT);
    count_edit_sync(0);
    want_edit(EDIT_COUNT, bx + 12, by + 10, 104, 32);
    text_line(bx + 122, by, 28, 52, "题", 13.0f, 0, C_MUTED, AL_LEFT);
    draw_button(bx + 168, by, 48, 52, "＋", BTN_GHOST, H_SETUP_COUNT_PLUS, 0,
                avail_count > 0 && U.quiz_setup_count < max_count, 22.0f);
    float qx = bx + 168 + 48 + 24;
    text_line(qx, by, 36, 52, "快捷", 12.5f, 0, C_MUTED, AL_LEFT);
    qx += 40;
    static const char *presets[] = {"20", "50", "全部"};
    static const int pargs[] = {20, 50, 0};
    for (int i = 0; i < 3; i++) {
        int val = pargs[i];
        int sel;
        if (val == 0) sel = (avail_count > 0 && U.quiz_setup_count == avail_count);
        else sel = (avail_count > 0 && U.quiz_setup_count == val && avail_count != val);
        float w = text_w_ex(presets[i], F_SANS, 12.5f, sel) + 26;
        draw_chip(qx, by + 10, presets[i], sel, H_SETUP_COUNT_PRESET, val, 0);
        qx += w + 6;
    }
    {
        char maxtxt[64];
        if (avail_count > 0) snprintf(maxtxt, sizeof(maxtxt), "当前范围共 %d 题", avail_count);
        else snprintf(maxtxt, sizeof(maxtxt), "当前范围没有题目");
        text_line(innerX + innerW - 160, by, 160, 52, maxtxt, 12.0f, 0, C_MUTED, AL_RIGHT);
    }
    cy += 52 + 16;
    {
        char hint[220];
        if (avail_count > 0)
            snprintf(hint, sizeof(hint),
                     "可以直接输入 1–%d 题，也可以点「全部」一次刷完当前范围；一组做完，再决定要不要继续。",
                     avail_count);
        else
            snprintf(hint, sizeof(hint), "当前范围里还没有题目；换个模式或先去刷几题，再回来设置题量。");
        text_line(innerX, cy, innerW, 22, hint, 13.0f, 0, C_MUTED, AL_LEFT);
    }
    cy += 22 + 24;

    /* ---- start ---- */
    char slabel[96];
    snprintf(slabel, sizeof(slabel), "开始刷题 · %d 题", U.quiz_setup_count);
    int start_enabled = avail_count > 0;
    char rtext[300];
    if (mode == QM_SMART) {
        snprintf(rtext, sizeof(rtext), "智能组题 · 混合全部章节和题型");
    } else if (mode == QM_CHAPTER) {
        if (ns <= 0) { start_enabled = 0; snprintf(rtext, sizeof(rtext), "没有可练习的章节"); }
        else snprintf(rtext, sizeof(rtext), "章节专项 · %s", sheet_name(app, U.quiz_setup_sheet));
    } else {
        if (wrong_filtered <= 0) {
            start_enabled = 0;
            snprintf(rtext, sizeof(rtext), "当前筛选下没有错题，先去刷几题吧");
        } else {
            snprintf(rtext, sizeof(rtext), "错题重练 · 当前筛选下最多 %d 题", wrong_filtered);
        }
    }
    float sw = button_width(slabel, 16.0f, 1, 38);
    draw_button(innerX, cy, sw, 52, slabel, BTN_PRIMARY, H_SETUP_START, 0, start_enabled, 16.0f);
    draw_text_ex(innerX + sw + 18, cy, innerW - sw - 18, 52, rtext, F_SANS, 13.0f, 0, (mode == QM_WRONG && wrong_filtered <= 0) ? C_RED_DEEP : C_MUTED, AL_LEFT, VA_MIDDLE, 0);

    U.last_content_h = (int)(y + cardH + 30);
}

/* ================= QUIZ: summary ================= */
static void draw_quiz_summary(void) {
    float scw = fminf(U.CW, 880.0f);
    float sx = U.CX + (U.CW - scw) * 0.5f;
    float y = 24;
    float cardH = 418;
    draw_card(sx, y, scw, cardH, 26, C_PAPER, C_LINE);
    float cxm = sx + scw * 0.5f;
    fill_circle(cxm, y + 54, 28, C_GREEN_SOFT);
    draw_check(cxm, y + 54, 22, C_GREEN_DEEP, 3.4f);
    text_line(sx, y + 90, scw, 46, "这一组，刷完了。", 32.0f, 1, C_INK, AL_CENTER);
    long secs = (long)(time(NULL) - U.quiz.started_at);
    if (secs < 0) secs = 0;
    int mm = (int)(secs / 60), ss = (int)(secs % 60);
    char sub[320];
    if (U.quiz.revisit_total > 0)
        snprintf(sub, sizeof(sub), "%s · 本组 %d 题 · 另加错题回访 %d 次 · 用时 %02d:%02d", U.quiz.title, U.quiz.target, U.quiz.revisit_total, mm, ss);
    else
        snprintf(sub, sizeof(sub), "%s · 共 %d 题 · 用时 %02d:%02d", U.quiz.title, U.quiz.target, mm, ss);
    text_line(sx, y + 138, scw, 22, sub, 13.5f, 0, C_MUTED, AL_CENTER);

    int ans = U.quiz.answered_original > 0 ? U.quiz.answered_original : U.quiz.target;
    int cor = U.quiz.correct_original;
    int pct = ans > 0 ? (cor * 100 + ans / 2) / ans : 0;

    float statsW = scw * 0.80f;
    float stx = sx + (scw - statsW) * 0.5f;
    float sy = y + 172;
    float colW = statsW / 3.0f;
    draw_line(stx + colW, sy + 4, stx + colW, sy + 78, C_LINE, 1.0f, 0);
    draw_line(stx + colW * 2, sy + 4, stx + colW * 2, sy + 78, C_LINE, 1.0f, 0);
    char v1[48], v2[32], v3[48];
    snprintf(v1, sizeof(v1), "%d / %d", cor, ans);
    snprintf(v2, sizeof(v2), "%d%%", pct);
    draw_text_ex(stx, sy, colW, 46, v1, F_SANS, 31.0f, 1, C_INK, AL_CENTER, VA_MIDDLE, 0);
    text_line(stx, sy + 52, colW, 22, "答对 / 本组题量", 12.5f, 0, C_MUTED, AL_CENTER);
    draw_text_ex(stx + colW, sy, colW, 46, v2, F_SANS, 31.0f, 1, C_GREEN_DEEP, AL_CENTER, VA_MIDDLE, 0);
    text_line(stx + colW, sy + 52, colW, 22, "本组正确率", 12.5f, 0, C_MUTED, AL_CENTER);
    if (U.quiz.revisit_total > 0) {
        snprintf(v3, sizeof(v3), "%d / %d", U.quiz.revisit_correct, U.quiz.revisit_total);
        draw_text_ex(stx + colW * 2, sy, colW, 46, v3, F_SANS, 31.0f, 1, C_AMBER_DEEP, AL_CENTER, VA_MIDDLE, 0);
        text_line(stx + colW * 2, sy + 52, colW, 22, "错题回访答对", 12.5f, 0, C_MUTED, AL_CENTER);
    } else {
        draw_text_ex(stx + colW * 2, sy, colW, 46, "—", F_SANS, 28.0f, 0, C_FAINT, AL_CENTER, VA_MIDDLE, 0);
        text_line(stx + colW * 2, sy + 52, colW, 22, "错题回访（本组没有触发）", 12.5f, 0, C_MUTED, AL_CENTER);
    }

    char note[360];
    int wrong_orig = ans - cor;
    if (wrong_orig < 0) wrong_orig = 0;
    if (U.quiz.revisit_total > 0) {
        snprintf(note, sizeof(note),
                 "答错的题已经收进错题本；回访题不重复占本组题量，但它的作答和结果会计入统计。全部数据已自动保存。");
    } else if (wrong_orig > 0) {
        snprintf(note, sizeof(note), "本组有 %d 题答错，已经收进错题本；隔几题回访时没答对的题，下次会再和你见面。", wrong_orig);
    } else {
        snprintf(note, sizeof(note), "本组全部答对，状态不错。做完这一组就歇一会儿，让记忆自己沉一沉。");
    }
    draw_text_ex(sx + 60, y + 266, scw - 120, 42, note, F_SANS, 13.0f, 0, C_INK_SOFT, AL_CENTER, VA_TOP, 1);

    float bh = 48, gap = 10;
    const char *bl[4] = {"再来一组", "去背题", "回首页", "换模式 / 调题量"};
    float ws[4];
    for (int i = 0; i < 4; i++) ws[i] = button_width(bl[i], i < 3 ? 14.5f : 13.0f, (i == 0 || i == 1) ? 1 : 0, i < 3 ? 24 : 12);
    float total = ws[0] + ws[1] + ws[2] + ws[3] + 3 * gap;
    float bx = cxm - total * 0.5f, by = y + 330;
    draw_button(bx, by, ws[0], bh, bl[0], BTN_PRIMARY, H_SUMMARY_RETRY, 0, 1, 14.5f);
    bx += ws[0] + gap;
    draw_button(bx, by, ws[1], bh, bl[1], BTN_SECONDARY, H_SUMMARY_RECITE, 0, 1, 14.5f);
    bx += ws[1] + gap;
    draw_button(bx, by, ws[2], bh, bl[2], BTN_GHOST, H_SUMMARY_HOME, 0, 1, 14.5f);
    bx += ws[2] + gap;
    draw_button(bx, by, ws[3], bh, bl[3], BTN_LINK, H_EXIT_SESSION, 0, 1, 13.0f);

    /* item review */
    float ly = y + cardH + 26;
    text_line(sx, ly, 220, 30, "逐题回顾", 19.0f, 1, C_INK, AL_LEFT);
    text_line(sx + scw - 520, ly + 5, 520, 22, "原题答错后约第 4 题会插入一次回访；回访不占本组题量", 12.0f, 0, C_MUTED, AL_RIGHT);
    ly += 40;
    float rowOff = 0;
    for (int i = 0; i < U.quiz.n; i++) {
        QuizItem *it = &U.quiz.items[i];
        if (it->revisit) continue;
        QuizItem *rev = NULL;
        for (int k = 0; k < U.quiz.n; k++) {
            if (U.quiz.items[k].revisit && U.quiz.items[k].qi == it->qi) { rev = &U.quiz.items[k]; break; }
        }
        const Question *q = &U.app->bank.questions[it->qi];
        float stemW = scw - 86 - 220;
        float th = block_h(q->stem, 14.0f, stemW);
        float rowH = th + 24;
        if (rowH < 56) rowH = 56;
        float ry = ly + rowOff;
        draw_card(sx, ry, scw, rowH, 16, C_PAPER, C_LINE);
        int ok = it->correct;
        fill_circle(sx + 30, ry + rowH * 0.5f, 12, ok ? C_GREEN_SOFT : C_RED_SOFT);
        if (ok) draw_check(sx + 30, ry + rowH * 0.5f, 10, C_GREEN_DEEP, 2.2f);
        else draw_cross(sx + 30, ry + rowH * 0.5f, 8.5f, C_RED_DEEP, 2.2f);
        char num[16];
        snprintf(num, sizeof(num), "%02d", it->orig_no);
        text_line(sx + 52, ry, 30, rowH, num, 12.0f, 0, C_FAINT, AL_LEFT);
        draw_block(sx + 86, ry + (rowH - th) * 0.5f, stemW, th, q->stem, 14.0f, 0, C_INK_SOFT);
        char st[96];
        ARGB stc = ok ? C_GREEN_DEEP : C_RED_DEEP;
        if (ok && it->overridden) snprintf(st, sizeof(st), "改判答对");
        else if (ok) snprintf(st, sizeof(st), "答对");
        else snprintf(st, sizeof(st), "答错");
        if (rev) {
            char tail[32];
            snprintf(tail, sizeof(tail), " · 回访%s", rev->correct ? "✓" : "✗");
            strncat(st, tail, sizeof(st) - strlen(st) - 1);
            if (!rev->correct) stc = C_AMBER_DEEP;
        }
        text_line(sx + scw - 200, ry, 176, rowH, st, 13.0f, 1, stc, AL_RIGHT);
        rowOff += rowH + 8;
    }
    float endy = ly + rowOff + 20;
    U.last_content_h = (int)endy;
}

/* ================= QUIZ: question / feedback ================= */
static void build_multi_analysis(const Question *q, const char *resp, char *out, size_t n) {
    char sel[64], miss[32], extra[32], m2[64] = "", e2[64] = "";
    format_choice(resp ? resp : "", sel, sizeof(sel));
    int mk = 0, ek = 0;
    for (int i = 0; i < q->n_options && i < 8; i++) {
        char L = (char)('A' + i);
        int ina = answer_has(q->answer, L);
        int inr = answer_has(resp, L);
        if (ina && !inr) miss[mk++] = L;
        else if (!ina && inr) extra[ek++] = L;
    }
    miss[mk] = '\0';
    extra[ek] = '\0';
    format_choice(miss, m2, sizeof(m2));
    format_choice(extra, e2, sizeof(e2));
    snprintf(out, n, "你选了：%s", sel[0] ? sel : "未选");
    if (m2[0]) {
        strncat(out, "  ·  漏选：", n - strlen(out) - 1);
        strncat(out, m2, n - strlen(out) - 1);
    }
    if (e2[0]) {
        strncat(out, "  ·  错选：", n - strlen(out) - 1);
        strncat(out, e2, n - strlen(out) - 1);
    }
}

static float feedback_height(const Question *q, const QuizItem *it) {
    float pad = 22;
    float w = fminf(U.CW, 880.0f) - 80 - 2 * pad;
    float h = pad + 32 + 12;
    h += 20 + 4;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        char af[48];
        format_choice(q->answer, af, sizeof(af));
        h += block_h(af, 23.0f, w) + 10;
    } else {
        h += block_h(q->answer, 15.5f, w) + 10;
    }
    if (q->type == QT_MULTI && !it->correct) {
        char ana[400];
        build_multi_analysis(q, U.quiz.cur_response, ana, sizeof(ana));
        h += block_h(ana, 14.0f, w) + 8;
    }
    if (q->type == QT_SINGLE && !it->correct) {
        char ul[80];
        snprintf(ul, sizeof(ul), "你的选择：%s", (U.quiz.cur_response && U.quiz.cur_response[0]) ? U.quiz.cur_response : "未作答");
        h += block_h(ul, 14.0f, w) + 8;
    }
    h += 12 + 46 + pad;
    return h;
}

static void draw_feedback(float x, float y, float w, const Question *q, const QuizItem *it) {
    int ok = it->correct || U.quiz.overridden;
    float pad = 22;
    float ix = x + pad, iw = w - pad * 2;
    float cy = y + pad;
    ARGB mainc = ok ? C_GREEN_DEEP : C_RED_DEEP;
    fill_circle(ix + 15, cy + 16, 15, ok ? C_GREEN : C_RED);
    if (ok) draw_check(ix + 15, cy + 16, 14.0f, C_WHITE, 2.6f);
    else draw_cross(ix + 15, cy + 16, 11.0f, C_WHITE, 2.6f);
    const char *title;
    if (U.quiz.overridden) title = "已按你的判断改判为答对。";
    else if (ok) title = it->revisit ? "想起来了，这次答对了。" : "答对了。";
    else title = it->revisit ? "这次还是没想起来，下一轮再见面。" : "答错了，没关系，它过几题还会回来找你。";
    draw_text_ex(ix + 40, cy, iw - 40, 32, title, F_SANS, 18.0f, 1, mainc, AL_LEFT, VA_MIDDLE, 0);
    cy += 32 + 12;

    text_line(ix, cy, iw, 20, "正确答案", 12.5f, 1, C_MUTED, AL_LEFT);
    cy += 20 + 4;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        char af[48];
        format_choice(q->answer, af, sizeof(af));
        float th = block_h(af, 23.0f, iw);
        draw_block(ix, cy, iw, th, af, 23.0f, 1, C_INK);
        cy += th + 10;
    } else {
        float th = block_h(q->answer, 15.5f, iw);
        draw_block(ix, cy, iw, th, q->answer, 15.5f, 0, C_INK);
        cy += th + 10;
    }
    if (q->type == QT_MULTI && !it->correct) {
        char ana[400];
        build_multi_analysis(q, U.quiz.cur_response, ana, sizeof(ana));
        float th = block_h(ana, 14.0f, iw);
        draw_block(ix, cy, iw, th, ana, 14.0f, 0, C_INK_SOFT);
        cy += th + 8;
    }
    if (q->type == QT_SINGLE && !it->correct) {
        char ul[80];
        snprintf(ul, sizeof(ul), "你的选择：%s", (U.quiz.cur_response && U.quiz.cur_response[0]) ? U.quiz.cur_response : "未作答");
        float th = block_h(ul, 14.0f, iw);
        draw_block(ix, cy, iw, th, ul, 14.0f, 0, C_INK_SOFT);
        cy += th + 8;
    }

    float rowY = cy + 12;
    float bh = 46;
    if (q->type == QT_FILL || q->type == QT_PROGRAM) {
        if (U.quiz.outcome.can_override && !U.quiz.overridden) {
            btn_auto(ix, rowY, bh, "我写的其实对了，按答对计", BTN_SECONDARY, H_OVERRIDE, 0, 1, 13.5f, 18);
        } else if (U.quiz.overridden) {
            text_line(ix, rowY, 360, bh, "已改判为答对，今日统计已同步修正。", 13.0f, 0, C_GREEN_DEEP, AL_LEFT);
        }
    }
    const char *nextlabel = (U.quiz.idx + 1 >= U.quiz.n) ? "查看本组总结 →" : "下一题 →";
    float nw = button_width(nextlabel, 15.0f, 1, 28);
    draw_button(x + w - pad - nw, rowY, nw, bh, nextlabel, BTN_PRIMARY, H_NEXT, 0, 1, 15.0f);
}

static void draw_quiz_question(void) {
    AppCore *app = U.app;
    QuizItem *it = quiz_cur_item();
    Question *q = quiz_cur_q();
    if (!it || !q) return;

    float cw = U.CW;
    float qcw = fminf(cw, 880.0f);
    float qx = U.CX + (cw - qcw) * 0.5f;
    float cardTop = 84;
    float innerX = qx + 40, innerW = qcw - 80;
    int is_choice = (q->type == QT_SINGLE || q->type == QT_MULTI);
    int is_text = !is_choice;
    int editable = is_text && !U.quiz.submitted && !U.quiz.short_revealed;
    int showSelf = (q->type == QT_SHORT) && U.quiz.short_revealed && !U.quiz.submitted;
    int showFeedback = U.quiz.submitted;
    int graded_ok = it->correct || U.quiz.overridden;

    /* ---- top row + progress ---- */
    float ew = button_width("← 退出本组", 12.5f, 0, 14);
    draw_button(U.CX, 18, ew, 32, "← 退出本组", BTN_GHOST, H_EXIT_SESSION, 0, 1, 12.5f);
    text_line(U.CX, 18, cw, 32, U.quiz.title, 14.0f, 1, C_INK_SOFT, AL_CENTER);
    char done_lbl[200];
    if (U.quiz.revisit_total > 0)
        snprintf(done_lbl, sizeof(done_lbl), "已完成 %d / %d · 回访 %d 对 %d", U.quiz.answered_original, U.quiz.target, U.quiz.revisit_correct, U.quiz.revisit_total);
    else
        snprintf(done_lbl, sizeof(done_lbl), "已完成 %d / %d", U.quiz.answered_original, U.quiz.target);
    draw_text_ex(U.CX + cw - 320, 18, 320, 32, done_lbl, F_SANS, 13.5f, 1, C_GREEN_DEEP, AL_RIGHT, VA_MIDDLE, 0);

    float barX = U.CX, barY = 58, barW = cw, barH = 7;
    fill_round(barX, barY, barW, barH, barH * 0.5f, 0xFFE6DECDu);
    float frac = U.quiz.target > 0 ? (float)U.quiz.answered_original / (float)U.quiz.target : 0;
    if (frac > 1) frac = 1;
    if (frac > 0.0001f) {
        float fw = barW * frac;
        if (fw < barH) fw = barH;
        fill_round(barX, barY, fw, barH, barH * 0.5f, C_GREEN);
    }
    if (U.quiz.target > 1 && U.quiz.target <= 30) {
        for (int i = 5; i < U.quiz.target; i += 5) {
            float tx = barX + barW * (float)i / (float)U.quiz.target;
            fill_circle(tx, barY + barH * 0.5f, 2.2f, C_PAPER);
        }
    }

    /* ---- measurements ---- */
    float stemY = cardTop + 24 + 26 + 18;
    float stemH = block_h(q->stem, 20.0f, innerW);
    float textPx = 16.5f;
    float optY[8] = {0}, optH[8] = {0};
    float optTextW = innerW - 50 - 54;
    float bodyEnd = 0;
    float labelY = 0, boxY = 0, boxH = 0, hintY = 0, submitY = 0, respH = 0;
    float refY = 0, refTextH = 0, refH = 0, selfPromptY = 0, selfBtnY = 0;

    if (is_choice) {
        float oy = stemY + stemH + 22;
        for (int i = 0; i < q->n_options && i < 8; i++) {
            optY[i] = oy;
            float th = block_h(q->options[i] ? q->options[i] : "", textPx, optTextW);
            float oh = th + 25;
            if (oh < 52) oh = 52;
            optH[i] = oh;
            oy += oh + 10;
        }
        float optionsEnd = oy - 10;
        if (!showFeedback) {
            if (q->type == QT_SINGLE) bodyEnd = optionsEnd + 12 + 22;
            else bodyEnd = optionsEnd + 12 + 46;
        } else bodyEnd = optionsEnd;
    } else {
        labelY = stemY + stemH + 22;
        boxY = labelY + 24;
        if (editable) {
            boxH = (q->type == QT_FILL) ? 52 : 124;
            hintY = boxY + boxH + 8;
            submitY = hintY + 22 + 4;
            bodyEnd = submitY + 46;
        } else {
            const char *resp = U.quiz.cur_response ? U.quiz.cur_response : "";
            respH = block_h(resp, 15.5f, innerW - 30);
            if (q->type == QT_FILL) {
                boxH = respH + 26;
                if (boxH < 52) boxH = 52;
            } else {
                boxH = respH + 28;
                if (boxH < 84) boxH = 84;
            }
            bodyEnd = boxY + boxH;
        }
    }
    if (showSelf) {
        refY = bodyEnd + 16;
        refTextH = block_h(q->answer, 15.5f, innerW - 36);
        refH = 16 + 22 + 8 + refTextH + 20;
        selfPromptY = refY + refH + 14;
        selfBtnY = selfPromptY + 28;
        bodyEnd = selfBtnY + 46;
    }
    float fbY = 0, fbH = 0;
    if (showFeedback) {
        fbY = bodyEnd + 16;
        fbH = feedback_height(q, it);
        bodyEnd = fbY + fbH;
    }
    float cardH = bodyEnd - cardTop + 36;

    /* ---- card ---- */
    draw_card(qx, cardTop, qcw, cardH, 24, C_PAPER, C_LINE);

    /* header pills */
    float hx = innerX, hy = cardTop + 24, phh = 26, pw = 0;
    ARGB tbg, tfg;
    type_colors(q->type, &tbg, &tfg);
    draw_pill(hx, hy, long_type(q->type), tbg, tfg, 12.0f, phh, 12, &pw);
    hx += pw + 8;
    {
        char sn[160];
        snprintf(sn, sizeof(sn), "%s", sheet_name(app, q->sheet_id));
        float reserve = it->revisit ? 190.0f : 120.0f;
        float maxw = qx + qcw - 40 - reserve - hx;
        if (maxw > 70) {
            float nw = text_w_ex(sn, F_SANS, 12.0f, 0) + 24;
            if (nw > maxw) {
                fill_round(hx, hy, maxw, phh, phh * 0.5f, 0xFFF3EEE2u);
                draw_text_ex(hx + 12, hy, maxw - 24, phh, sn, F_SANS, 12.0f, 0, C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
                hx += maxw + 8;
            } else {
                draw_pill(hx, hy, sn, 0xFFF3EEE2u, C_INK_SOFT, 12.0f, phh, 12, &pw);
                hx += pw + 8;
            }
        }
    }
    if (it->revisit) {
        char rv[96];
        snprintf(rv, sizeof(rv), "错题回访 · 原第 %d 题", it->orig_no);
        float w = text_w_ex(rv, F_SANS, 12.0f, 1) + 24;
        draw_pill(qx + qcw - 40 - w, hy, rv, C_AMBER_SOFT, C_AMBER_DEEP, 12.0f, phh, 12, NULL);
    } else {
        char meta[48];
        snprintf(meta, sizeof(meta), "第 %d / %d 题", U.quiz.idx + 1, U.quiz.n);
        text_line(qx + qcw - 40 - 150, hy, 150, phh, meta, 12.5f, 0, C_MUTED, AL_RIGHT);
    }

    /* stem */
    draw_block(innerX, stemY, innerW, stemH, q->stem, 20.0f, 0, C_INK);

    if (is_choice) {
        for (int i = 0; i < q->n_options && i < 8; i++) {
            char letter = (char)('A' + i);
            int is_ans = answer_has(q->answer, letter);
            int selected;
            if (q->type == QT_SINGLE) {
                if (showFeedback) selected = (U.quiz.cur_response && U.quiz.cur_response[0] == letter);
                else selected = (U.quiz.single_pick == letter);
            } else {
                selected = (i < 8 && U.quiz.sel[i]) ? 1 : 0;
            }
            float hv = (!showFeedback && !selected) ? hover_amt(H_OPTION, i) : 0.0f;
            float oy = optY[i], oh = optH[i], midy = oy + oh * 0.5f;

            ARGB bg, bd, badge_bg, badge_fg, text_fg;
            int text_bold = 0;
            if (showFeedback) {
                if (is_ans) { bg = C_GREEN_TINT; bd = C_GREEN; badge_bg = C_GREEN; badge_fg = C_WHITE; text_fg = C_INK; text_bold = 1; }
                else if (selected) { bg = C_RED_SOFT; bd = C_RED; badge_bg = C_RED; badge_fg = C_WHITE; text_fg = C_RED_DEEP; }
                else { bg = C_PAPER_SOLID; bd = C_LINE_SOFT; badge_bg = 0xFFEFE8DAu; badge_fg = C_MUTED; text_fg = C_INK_SOFT; }
            } else {
                if (selected) { bg = C_GREEN_TINT; bd = C_GREEN; badge_bg = C_GREEN; badge_fg = C_WHITE; text_fg = C_INK; text_bold = 1; }
                else {
                    bg = mixc(C_PAPER_SOLID, C_GREEN_TINT, hv);
                    bd = mixc(C_LINE_SOFT, C_GREEN, hv);
                    badge_bg = mixc(0xFFEFE8DAu, C_GREEN_SOFT, hv);
                    badge_fg = mixc(C_INK_SOFT, C_GREEN_DEEP, hv);
                    text_fg = mixc(C_INK_SOFT, C_INK, hv);
                }
            }
            fill_round(innerX, oy, innerW, oh, 14, bg);
            stroke_round(innerX + 0.5f, oy + 0.5f, innerW - 1, oh - 1, 14, bd, (showFeedback && is_ans) || (!showFeedback && selected) ? 1.6f : 1.0f);
            fill_circle(innerX + 28, midy, 14, badge_bg);
            char lb[2] = {letter, 0};
            text_line(innerX + 14, midy - 14, 28, 28, lb, 13.5f, 1, badge_fg, AL_CENTER);
            float th = block_h(q->options[i] ? q->options[i] : "", textPx, optTextW);
            float ty = oy + (oh - th) * 0.5f;
            draw_block(innerX + 50, ty, optTextW, th, q->options[i] ? q->options[i] : "", textPx, text_bold, text_fg);

            float icx = innerX + innerW - 26, icy = midy;
            if (!showFeedback) {
                if (q->type == QT_SINGLE) {
                    stroke_circle(icx, icy, 9.0f, selected ? C_GREEN : mixc(C_LINE, C_GREEN, hv), 1.8f);
                    if (selected) fill_circle(icx, icy, 4.5f, C_GREEN);
                } else {
                    float sqx = icx - 10, sqy = icy - 10;
                    fill_round(sqx, sqy, 20, 20, 6, selected ? C_GREEN : C_PAPER_SOLID);
                    stroke_round(sqx + 0.5f, sqy + 0.5f, 19, 19, 6, selected ? C_GREEN : mixc(C_LINE, C_GREEN, hv), 1.6f);
                    if (selected) draw_check(icx, icy, 10.0f, C_WHITE, 2.0f);
                }
                hot_add(H_OPTION, i, innerX, oy, innerW, oh);
            } else {
                if (is_ans) draw_check(icx, icy, 14.0f, C_GREEN_DEEP, 2.6f);
                else if (selected) draw_cross(icx, icy, 11.0f, C_RED_DEEP, 2.6f);
            }
        }
        float optionsEnd = optY[q->n_options > 0 ? (q->n_options < 8 ? q->n_options - 1 : 7) : 0] + optH[q->n_options > 0 ? (q->n_options < 8 ? q->n_options - 1 : 7) : 0];
        if (!showFeedback) {
            if (q->type == QT_SINGLE) {
                text_line(innerX, optionsEnd + 12, innerW, 22, "点选一个选项，立刻判断对错。", 13.0f, 0, C_MUTED, AL_LEFT);
            } else {
                float sy = optionsEnd + 12;
                text_line(innerX, sy, innerW - 160, 46, "可多选；选好后点「提交答案」，漏选、错选都不得分。", 13.0f, 0, C_MUTED, AL_LEFT);
                float sw = button_width("提交答案", 15.0f, 1, 28);
                draw_button(innerX + innerW - sw, sy + 1, sw, 44, "提交答案", BTN_PRIMARY, H_SUBMIT, 0, 1, 15.0f);
            }
        }
    } else {
        if (editable) {
            const char *lab = (q->type == QT_FILL) ? "你的答案" : (q->type == QT_PROGRAM ? "你的代码 / 答案（可多行）" : "先写下你的思路要点（可多行）");
            text_line(innerX, labelY, innerW, 20, lab, 12.5f, 1, C_MUTED, AL_LEFT);
            fill_round(innerX, boxY, innerW, boxH, 14, C_PAPER_SOLID);
            stroke_round(innerX + 0.5f, boxY + 0.5f, innerW - 1, boxH - 1, 14, C_LINE, 1.2f);
            if (q->type == QT_FILL) {
                want_edit(EDIT_SINGLE, innerX + 14, boxY + (boxH - 30) * 0.5f, innerW - 28, 30);
            } else {
                want_edit(EDIT_MULTI, innerX + 14, boxY + 11, innerW - 28, boxH - 22);
            }
            const char *hint;
            if (q->type == QT_FILL) hint = "按 Enter 或点右侧按钮提交；系统会忽略首尾空格。";
            else if (q->type == QT_PROGRAM) hint = "按 Ctrl+Enter 或点右侧按钮提交；代码可以分多行写。";
            else hint = "按 Ctrl+Enter 或点右侧按钮提交；提交后先看参考答案，再自评。";
            text_line(innerX, hintY, innerW - 170, 20, hint, 12.5f, 0, C_MUTED, AL_LEFT);
            const char *sl = (q->type == QT_SHORT) ? "提交，对照参考答案" : "提交答案";
            float sw = button_width(sl, 15.0f, 1, 28);
            draw_button(innerX + innerW - sw, submitY, sw, 46, sl, BTN_PRIMARY, H_SUBMIT, 0, 1, 15.0f);
        } else {
            text_line(innerX, labelY, innerW, 20, "你的作答", 12.5f, 1, C_MUTED, AL_LEFT);
            fill_round(innerX, boxY, innerW, boxH, 14, C_PAPER_SOLID);
            stroke_round(innerX + 0.5f, boxY + 0.5f, innerW - 1, boxH - 1, 14, C_LINE, 1.0f);
            const char *resp = U.quiz.cur_response ? U.quiz.cur_response : "";
            float ty;
            if (q->type == QT_FILL) ty = boxY + (boxH - respH) * 0.5f;
            else ty = boxY + 12;
            draw_block(innerX + 15, ty, innerW - 30, respH, resp, 15.5f, 0, C_INK);
        }
    }

    if (showSelf) {
        fill_round(innerX, refY, innerW, refH, 16, C_PAPER_SOLID);
        stroke_round(innerX + 0.5f, refY + 0.5f, innerW - 1, refH - 1, 16, C_LINE, 1.0f);
        text_line(innerX + 18, refY + 14, innerW - 36, 22, "参考答案", 12.5f, 1, C_GREEN_DEEP, AL_LEFT);
        draw_block(innerX + 18, refY + 16 + 22 + 6, innerW - 36, refTextH, q->answer, 15.5f, 0, C_INK);
        text_line(innerX, selfPromptY, innerW, 24, "和参考答案对一下，你觉得自己答得怎么样？", 14.5f, 1, C_INK, AL_LEFT);
        float bw1 = button_width("基本答对", 14.5f, 1, 26);
        float bw2 = button_width("还没掌握", 14.5f, 0, 22);
        draw_button(innerX, selfBtnY, bw1, 46, "基本答对", BTN_PRIMARY, H_SELF_YES, 0, 1, 14.5f);
        draw_button(innerX + bw1 + 10, selfBtnY, bw2, 46, "还没掌握", BTN_GHOST, H_SELF_NO, 0, 1, 14.5f);
        text_line(innerX + bw1 + bw2 + 26, selfBtnY, innerW - bw1 - bw2 - 26, 46,
                  "坦诚自评就好：答对按掌握记，没掌握会继续安排复习。", 12.5f, 0, C_MUTED, AL_LEFT);
    }

    if (showFeedback) {
        fill_round(innerX, fbY, innerW, fbH, 16, graded_ok ? C_GREEN_TINT : 0xFFFBEEE9u);
        stroke_round(innerX + 0.5f, fbY + 0.5f, innerW - 1, fbH - 1, 16, graded_ok ? 0xFFD2E2D7u : 0xFFF0D3CAu, 1.0f);
        draw_feedback(innerX, fbY, innerW, q, it);
    }

    U.last_content_h = (int)(cardTop + cardH + 30);
}

static void draw_quiz(void) {
    if (!U.quiz.active) {
        draw_quiz_setup();
    } else if (U.quiz.finished) {
        draw_quiz_summary();
    } else {
        draw_quiz_question();
    }
}

/* ================= small chip ================= */
static void draw_small_chip(float x, float y, const char *label, int selected, int hot_id, int arg) {
    float px = 12.0f, h = 30.0f;
    float w = text_w_ex(label, F_SANS, px, selected) + 22.0f;
    float hv = hot_id ? hover_amt(hot_id, arg) : 0.0f;
    ARGB bg, fg, border = 0;
    if (selected) { bg = C_GREEN_DEEP; fg = C_WHITE; }
    else { bg = mixc(C_PAPER_SOLID, C_GREEN_TINT, hv); fg = mixc(C_INK_SOFT, C_INK, hv); border = C_LINE; }
    fill_round(x, y, w, h, h * 0.5f, bg);
    if (border) stroke_round(x + 0.5f, y + 0.5f, w - 1, h - 1, h * 0.5f, border, 1.0f);
    draw_text_ex(x + 10, y, w - 20, h, label, F_SANS, px, selected, fg, AL_CENTER, VA_MIDDLE, 0);
    if (hot_id) hot_add(hot_id, arg, x, y, w, h);
}

/* ================= WRONG BOOK ================= */
static void wrong_meta_text(const AppCore *app, int qi, char *out, size_t n) {
    const Question *q = &app->bank.questions[qi];
    const Progress *p = &app->state.prog[qi];
    int need = 3 - p->box;
    if (need < 1) need = 1;
    if (need > 2) need = 2;
    if (q->kp && q->kp[0])
        snprintf(out, n, "知识点：%s  ·  答错 %d 次 · 答对 %d 次 · 再连对 %d 次可毕业", q->kp, p->wrong, p->correct, need);
    else
        snprintf(out, n, "答错 %d 次 · 答对 %d 次 · 再连对 %d 次可毕业", p->wrong, p->correct, need);
}

static float wrong_header_h(const Question *q, float cw) {
    float pillW = text_w_ex(short_type(q->type), F_SANS, 12.0f, 0) + 24;
    float stemW = cw - 22 - 176 - (22 + pillW + 12);
    if (stemW < 80) stemW = 80;
    float h = block_h(q->stem, 15.0f, stemW) + 28;
    if (h < 64) h = 64;
    return h;
}

static float wrong_extra_h(const AppCore *app, int qi, float innerW) {
    const Question *q = &app->bank.questions[qi];
    float e = 16;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        for (int i = 0; i < q->n_options && i < 8; i++)
            e += block_h(q->options[i] ? q->options[i] : "", 15.0f, innerW - 26) + 6;
        e += 4;
    }
    e += 20 + 4;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        char af[48];
        format_choice(q->answer, af, sizeof(af));
        e += block_h(af, 15.5f, innerW) + 10;
    } else {
        e += block_h(q->answer, 15.0f, innerW) + 10;
    }
    char meta[512];
    wrong_meta_text(app, qi, meta, sizeof(meta));
    e += block_h(meta, 12.5f, innerW) + 16;
    return e;
}

static void draw_wrong_expanded(const AppCore *app, int qi, float x, float y, float w, float headerH) {
    const Question *q = &app->bank.questions[qi];
    float innerX = x + 22, innerW = w - 44;
    float cy = y + headerH + 16;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        for (int i = 0; i < q->n_options && i < 8; i++) {
            char letter = (char)('A' + i);
            int is_ans = answer_has(q->answer, letter);
            char pre[4] = {letter, '.', ' ', '\0'};
            text_line(innerX, cy, 26, 22, pre, 15.0f, is_ans ? 1 : 0, is_ans ? C_GREEN_DEEP : C_MUTED, AL_LEFT);
            float th = block_h(q->options[i] ? q->options[i] : "", 15.0f, innerW - 26);
            draw_block(innerX + 26, cy, innerW - 26, th, q->options[i] ? q->options[i] : "", 15.0f, is_ans ? 1 : 0, is_ans ? C_INK : C_INK_SOFT);
            cy += th + 6;
        }
        cy += 4;
    }
    text_line(innerX, cy, innerW, 20, "正确答案", 12.5f, 1, C_MUTED, AL_LEFT);
    cy += 24;
    if (q->type == QT_SINGLE || q->type == QT_MULTI) {
        char af[48];
        format_choice(q->answer, af, sizeof(af));
        float th = block_h(af, 15.5f, innerW);
        draw_block(innerX, cy, innerW, th, af, 15.5f, 1, C_GREEN_DEEP);
        cy += th + 10;
    } else {
        float th = block_h(q->answer, 15.0f, innerW);
        draw_block(innerX, cy, innerW, th, q->answer, 15.0f, 0, C_INK);
        cy += th + 10;
    }
    char meta[512];
    wrong_meta_text(app, qi, meta, sizeof(meta));
    float th = block_h(meta, 12.5f, innerW);
    draw_block(innerX, cy, innerW, th, meta, 12.5f, 0, C_MUTED);
}

static void draw_wrong(void) {
    AppCore *app = U.app;
    float cx = U.CX, cw = U.CW;
    /* header */
    text_line(cx, 22, 400, 44, "错题本", 32.0f, 1, C_INK, AL_LEFT);
    text_line(cx, 68, cw - 220, 22, "答错的题会留在这里；连续答对 2 次，它才真正「毕业」离开。", 14.0f, 0, C_MUTED, AL_LEFT);

    int total_wrong = 0;
    int counts[QT_COUNT] = {0};
    if (app->bank.loaded) {
        for (int i = 0; i < app->bank.n_questions && i < app->state.n_prog; i++) {
            if (progress_is_wrong(&app->state.prog[i])) {
                total_wrong++;
                int t = app->bank.questions[i].type;
                if (t >= 0 && t < QT_COUNT) counts[t]++;
            }
        }
    }
    int filtered_cnt = (U.wrong_filter < 0) ? total_wrong : ((U.wrong_filter < QT_COUNT) ? counts[U.wrong_filter] : 0);
    char blbl[80];
    snprintf(blbl, sizeof(blbl), "重练错题 · %d 题", filtered_cnt);
    float bw = button_width(blbl, 14.0f, 1, 22);
    draw_button(cx + cw - bw, 28, bw, 44, blbl, BTN_PRIMARY, H_WRONG_START, 0, filtered_cnt > 0, 14.0f);

    /* filter chips */
    float chy = 104;
    static const char *tn[6] = {"全部", "单选", "多选", "填空", "程序填空", "简答"};
    float x = cx;
    for (int t = -1; t < QT_COUNT; t++) {
        int cnt = (t == -1) ? total_wrong : counts[t];
        if (U.wrong_filter < -1 || U.wrong_filter >= QT_COUNT) U.wrong_filter = -1;
        char lbl[64];
        snprintf(lbl, sizeof(lbl), "%s %d", tn[t + 1], cnt);
        float w = text_w_ex(lbl, F_SANS, 12.5f, U.wrong_filter == t) + 26;
        draw_chip(x, chy, lbl, U.wrong_filter == t, H_WRONG_CHIP, t, 0);
        x += w + 8;
    }

    float y = 156;
    if (filtered_cnt == 0) {
        float eh = 330;
        draw_card(cx, y, cw, eh, 24, C_PAPER, C_LINE);
        float cxm = cx + cw * 0.5f;
        fill_circle(cxm, y + 72, 34, C_GREEN_SOFT);
        draw_check(cxm, y + 72, 26.0f, C_GREEN_DEEP, 3.2f);
        if (total_wrong == 0) {
            text_line(cx, y + 124, cw, 40, "错题本还是空的。", 28.0f, 1, C_INK, AL_CENTER);
            text_line(cx, y + 172, cw, 24, "去刷一组题吧。答错的题会自动收在这里；连续答对 2 次才会毕业离开。", 14.0f, 0, C_MUTED, AL_CENTER);
            float b1 = button_width("去刷一组", 14.5f, 1, 28);
            draw_button(cxm - b1 * 0.5f, y + 222, b1, 46, "去刷一组", BTN_PRIMARY, H_WRONG_GO_QUIZ, 0, 1, 14.5f);
        } else {
            text_line(cx, y + 124, cw, 40, "当前分类下没有错题。", 28.0f, 1, C_INK, AL_CENTER);
            text_line(cx, y + 172, cw, 24, "换个分类看看，或者去刷一组新的题。", 14.0f, 0, C_MUTED, AL_CENTER);
            float b1 = button_width("看全部错题", 14.5f, 1, 24);
            float b2 = button_width("去刷一组", 14.5f, 0, 22);
            float startx = cxm - (b1 + b2 + 12) * 0.5f;
            draw_button(startx, y + 222, b1, 46, "看全部错题", BTN_PRIMARY, H_WRONG_CHIP, -1, 1, 14.5f);
            draw_button(startx + b1 + 12, y + 222, b2, 46, "去刷一组", BTN_GHOST, H_WRONG_GO_QUIZ, 0, 1, 14.5f);
        }
        U.last_content_h = (int)(y + eh + 30);
        return;
    }

    int *list = (int *)xmalloc((size_t)(total_wrong > 0 ? total_wrong : 1) * sizeof(int));
    int cnt = 0;
    for (int i = 0; i < app->bank.n_questions && i < app->state.n_prog; i++) {
        if (!progress_is_wrong(&app->state.prog[i])) continue;
        if (U.wrong_filter >= 0 && app->bank.questions[i].type != U.wrong_filter) continue;
        list[cnt++] = i;
    }
    const int page_size = 5;
    int pages = (cnt + page_size - 1) / page_size;
    if (U.wrong_page < 0) U.wrong_page = 0;
    if (U.wrong_page >= pages) U.wrong_page = pages - 1;
    int start = U.wrong_page * page_size;
    int end = start + page_size;
    if (end > cnt) end = cnt;
    float listY = y;
    for (int k = start; k < end; k++) {
        int qi = list[k];
        const Question *q = &app->bank.questions[qi];
        const Progress *p = &app->state.prog[qi];
        int expanded = (U.wrong_expanded == qi);
        float innerW = cw - 44;
        float hh = wrong_header_h(q, cw);
        float extra = expanded ? wrong_extra_h(app, qi, innerW) : 0;
        float chh = hh + extra;
        float hv = hover_amt(H_WRONG_ROW, qi);
        ARGB row_bd = expanded ? C_GREEN : mixc(C_LINE, 0xFFB9CBBDu, hv);
        draw_card(cx, listY, cw, chh, 18, expanded ? C_PAPER_SOLID : C_PAPER, row_bd);
        hot_add(H_WRONG_ROW, qi, cx, listY, cw, chh);

        float px = cx + 22, pw = 0;
        ARGB tbg, tfg;
        type_colors(q->type, &tbg, &tfg);
        draw_pill(px, listY + (hh - 26) * 0.5f, short_type(q->type), tbg, tfg, 12.0f, 26, 12, &pw);
        float stemX = px + pw + 12;
        float rightZone = 176;
        float stemW = cx + cw - 22 - rightZone - stemX;
        float stemH = block_h(q->stem, 15.0f, stemW);
        draw_block(stemX, listY + (hh - stemH) * 0.5f, stemW, stemH, q->stem, 15.0f, 0, C_INK);

        int need = 3 - p->box;
        if (need < 1) need = 1;
        if (need > 2) need = 2;
        char l1[48], l2[48];
        snprintf(l1, sizeof(l1), "错 %d 次", p->wrong);
        snprintf(l2, sizeof(l2), "再连对 %d 次可毕业", need);
        float off = (hh - 64.0f) * 0.5f;
        draw_text_ex(cx + cw - 22 - rightZone, listY + 13 + off, rightZone - 26, 20, l1, F_SANS, 13.0f, 1, C_RED_DEEP, AL_RIGHT, VA_MIDDLE, 0);
        draw_text_ex(cx + cw - 22 - rightZone, listY + 33 + off, rightZone - 26, 18, l2, F_SANS, 12.0f, 0, C_MUTED, AL_RIGHT, VA_MIDDLE, 0);
        float chx = cx + cw - 25, chy2 = listY + hh * 0.5f;
        if (expanded) {
            draw_line(chx - 4.5f, chy2 + 2.0f, chx, chy2 - 2.5f, C_GREEN_DEEP, 1.7f, 1);
            draw_line(chx, chy2 - 2.5f, chx + 4.5f, chy2 + 2.0f, C_GREEN_DEEP, 1.7f, 1);
        } else {
            draw_line(chx - 4.5f, chy2 - 2.0f, chx, chy2 + 2.5f, C_MUTED, 1.7f, 1);
            draw_line(chx, chy2 + 2.5f, chx + 4.5f, chy2 - 2.0f, C_MUTED, 1.7f, 1);
        }
        if (expanded) {
            draw_line(cx + 22, listY + hh, cx + cw - 22, listY + hh, C_LINE_SOFT, 1.0f, 0);
            draw_wrong_expanded(app, qi, cx, listY, cw, hh);
        }
        listY += chh + 10;
    }
    free(list);

    float py = listY + 6;
    if (pages > 1) {
        float bwid = 92, bh = 36, gap = 12;
        float page_lw = 120;
        float total = bwid * 2 + gap * 2 + page_lw;
        float bx = cx + (cw - total) * 0.5f;
        draw_button(bx, py, bwid, bh, "← 上一页", BTN_GHOST, H_WRONG_PREV, 0, U.wrong_page > 0, 13.0f);
        char pl[64];
        snprintf(pl, sizeof(pl), "第 %d / %d 页", U.wrong_page + 1, pages);
        text_line(bx + bwid + gap, py, page_lw, bh, pl, 12.5f, 0, C_MUTED, AL_CENTER);
        draw_button(bx + bwid + gap + page_lw + gap, py, bwid, bh, "下一页 →", BTN_GHOST, H_WRONG_NEXT, 0, U.wrong_page + 1 < pages, 13.0f);
        py += bh + 30;
    } else {
        py += 20;
    }
    U.last_content_h = (int)py;
}

/* ================= DATA & SETTINGS ================= */
static int lookup_day_answered(const AppCore *app, int dk) {
    for (int i = 0; i < app->state.n_days; i++) if (app->state.days[i].day == dk) return app->state.days[i].answered;
    return 0;
}

static void draw_data(void) {
    AppCore *app = U.app;
    float cx = U.CX, cw = U.CW;
    float y0 = 96;
    /* header */
    text_line(cx, 22, 500, 44, "数据与设置", 32.0f, 1, C_INK, AL_LEFT);
    text_line(cx, 68, cw - 220, 22, "看得见的进步，比空泛的「再努力一点」更有用。目标和日期都由你说了算。", 14.0f, 0, C_MUTED, AL_LEFT);
    {
        float lw = button_width("轻刷的设计小心思", 13.5f, 1, 4);
        draw_button(cx + cw - lw, 32, lw, 32, "轻刷的设计小心思", BTN_LINK, H_DESIGN_NOTES, 0, 1, 13.5f);
    }

    float gap = 20;
    float LW = (cw - gap) * 0.56f;
    float RW = cw - gap - LW;
    float RX = cx + LW + gap;

    /* ---- 4 stat cards ---- */
    int seen = 0, mastered = 0, wrong = 0, due = 0, attempts = 0, correct = 0;
    compute_stats(app, &seen, &mastered, &wrong, &due, &attempts, &correct);
    int total_q = app->bank.n_questions;
    float sgap = 10;
    float sw = (LW - sgap * 3 - 1.5f) / 4.0f;
    float sh = 108;
    struct { const char *lab; char val[32]; char sub[64]; ARGB vc; } sc[4];
    snprintf(sc[0].val, sizeof(sc[0].val), "%d", attempts);
    snprintf(sc[0].sub, sizeof(sc[0].sub), "覆盖 %d / %d 题", seen, total_q);
    sc[0].lab = "累计作答"; sc[0].vc = C_INK;
    int acc = attempts > 0 ? (correct * 100 + attempts / 2) / attempts : 0;
    snprintf(sc[1].val, sizeof(sc[1].val), "%d%%", acc);
    snprintf(sc[1].sub, sizeof(sc[1].sub), "共答对 %d 次", correct);
    sc[1].lab = "正确率"; sc[1].vc = C_GREEN_DEEP;
    snprintf(sc[2].val, sizeof(sc[2].val), "%d", mastered);
    snprintf(sc[2].sub, sizeof(sc[2].sub), "连对达标 · 占 %d%%", total_q > 0 ? (mastered * 100 + total_q / 2) / total_q : 0);
    sc[2].lab = "已掌握"; sc[2].vc = C_GREEN_DEEP;
    snprintf(sc[3].val, sizeof(sc[3].val), "%d", wrong);
    snprintf(sc[3].sub, sizeof(sc[3].sub), "错题本待攻克");
    sc[3].lab = "错题待攻克"; sc[3].vc = wrong > 0 ? C_RED_DEEP : C_INK;
    for (int i = 0; i < 4; i++) {
        float x = cx + (float)i * (sw + sgap);
        draw_card(x, y0, sw, sh, 18, C_PAPER, C_LINE);
        text_line(x + 16, y0 + 14, sw - 32, 20, sc[i].lab, 12.5f, 0, C_MUTED, AL_LEFT);
        draw_text_ex(x + 16, y0 + 36, sw - 32, 38, sc[i].val, F_SANS, 28.0f, 1, sc[i].vc, AL_LEFT, VA_MIDDLE, 0);
        text_line(x + 16, y0 + 80, sw - 32, 18, sc[i].sub, 11.5f, 0, C_FAINT, AL_LEFT);
    }

    /* ---- 7 day chart ---- */
    float cy = y0 + sh + 14;
    float chh = 252;
    draw_card(cx, cy, LW, chh, 20, C_PAPER, C_LINE);
    text_line(cx + 24, cy + 18, 220, 26, "最近 7 天", 16.0f, 1, C_INK, AL_LEFT);
    {
        int goal = app->state.daily_goal > 0 ? app->state.daily_goal : 10;
        char gl[64];
        snprintf(gl, sizeof(gl), "每日目标 %d 题", goal);
        text_line(cx + LW - 24 - 160, cy + 20, 160, 22, gl, 12.0f, 0, C_MUTED, AL_RIGHT);
        float gw = text_w_ex(gl, F_SANS, 12.0f, 0);
        dashed_line(cx + LW - 24 - gw - 28, cy + 31, cx + LW - 24 - gw - 8, cy + 31, C_AMBER, 1.3f);
    }
    int goal = app->state.daily_goal > 0 ? app->state.daily_goal : 10;
    int today = day_key(time(NULL));
    int vals[7];
    int maxv = goal;
    for (int i = 0; i < 7; i++) {
        int dk = day_add(today, i - 6);
        vals[i] = lookup_day_answered(app, dk);
        if (vals[i] > maxv) maxv = vals[i];
    }
    if (maxv < 4) maxv = 4;
    float areaX = cx + 24, areaW = LW - 48;
    float top = cy + 74, baseline = cy + 216, chartH = baseline - top;
    float slotW = areaW / 7.0f;
    for (int i = 0; i < 7; i++) {
        float bxc = areaX + slotW * ((float)i + 0.5f);
        float barW = 24.0f;
        fill_round(bxc - barW * 0.5f, top, barW, chartH, 6, 0xFFF1EBDEu);
        float bh = (float)vals[i] / (float)maxv * chartH;
        if (vals[i] > 0 && bh < 6) bh = 6;
        if (vals[i] > 0) fill_round(bxc - barW * 0.5f, baseline - bh, barW, bh, 6, i == 6 ? C_GREEN_DEEP : C_GREEN);
        if (vals[i] > 0) {
            char nb[16];
            snprintf(nb, sizeof(nb), "%d", vals[i]);
            text_line(bxc - 24, baseline - bh - 19, 48, 16, nb, 11.5f, 1, i == 6 ? C_GREEN_DEEP : C_INK_SOFT, AL_CENTER);
        }
        char lbl[24];
        if (i == 6) snprintf(lbl, sizeof(lbl), "今天");
        else {
            char iso[16];
            int dk = day_add(today, i - 6);
            day_to_iso(dk, iso);
            snprintf(lbl, sizeof(lbl), "%d日", atoi(iso + 8));
        }
        text_line(bxc - 30, baseline + 10, 60, 18, lbl, 11.5f, i == 6 ? 1 : 0, i == 6 ? C_GREEN_DEEP : C_MUTED, AL_CENTER);
    }
    float ty = baseline - (float)goal / (float)maxv * chartH;
    dashed_line(areaX, ty, areaX + areaW, ty, C_AMBER, 1.3f);

    /* ---- chapter progress ---- */
    float hy = cy + chh + 14;
    int ns = app->bank.n_sheets;
    float hh = 68 + (float)(ns > 0 ? ns : 1) * 54 + 10;
    draw_card(cx, hy, LW, hh, 20, C_PAPER, C_LINE);
    text_line(cx + 24, hy + 18, 240, 26, "章节进度", 16.0f, 1, C_INK, AL_LEFT);
    text_line(cx + LW - 24 - 240, hy + 20, 240, 22, "按已掌握题数计算（连对达标）", 12.0f, 0, C_MUTED, AL_RIGHT);
    if (ns <= 0) {
        text_line(cx + 24, hy + 58, LW - 48, 40, "还没有章节数据。", 13.0f, 0, C_MUTED, AL_LEFT);
    }
    for (int i = 0; i < ns; i++) {
        int total = 0, seen2 = 0, mastered2 = 0, known2 = 0, wrong2 = 0;
        sheet_stats(app, i, &total, &seen2, &mastered2, &known2, &wrong2);
        float ry = hy + 56 + (float)i * 54;
        draw_text_ex(cx + 24, ry, LW - 48 - 180, 22, sheet_name(app, i), F_SANS, 13.5f, 1, C_INK_SOFT, AL_LEFT, VA_MIDDLE, 0);
        char st[96];
        snprintf(st, sizeof(st), "已掌握 %d / %d · 背会 %d", mastered2, total, known2);
        text_line(cx + LW - 24 - 200, ry, 200, 22, st, 12.0f, 0, C_MUTED, AL_RIGHT);
        float barx = cx + 24, barw = LW - 48, bary = ry + 28;
        fill_round(barx, bary, barw, 6, 3, 0xFFEDE6D8u);
        if (total > 0 && mastered2 > 0) {
            float fw = barw * (float)mastered2 / (float)total;
            if (fw < 6) fw = 6;
            fill_round(barx, bary, fw, 6, 3, C_GREEN);
        }
    }

    /* ================= RIGHT COLUMN ================= */
    float gy = y0;
    float goalH = 396;
    draw_card(RX, gy, RW, goalH, 22, C_PAPER, C_LINE);
    float gp = 24, gix = RX + gp, giw = RW - gp * 2;
    text_line(gix, gy + 20, 220, 28, "学习目标", 18.0f, 1, C_INK, AL_LEFT);
    text_line(gix, gy + 58, 160, 20, "每日刷题目标", 13.5f, 1, C_INK, AL_LEFT);
    text_line(gix + giw - 180, gy + 58, 180, 20, "1–500 题，可任意输入", 12.0f, 0, C_MUTED, AL_RIGHT);

    float sy = gy + 86;
    draw_button(gix, sy, 46, 48, "−", BTN_GHOST, H_GOAL_MINUS, 0, app->state.daily_goal > 1, 22.0f);
    float nb = gix + 54;
    fill_round(nb, sy, 112, 48, 14, C_GREEN_TINT);
    char gn[24];
    snprintf(gn, sizeof(gn), "%d", app->state.daily_goal);
    draw_text_ex(nb, sy, 86, 48, gn, F_SANS, 28.0f, 1, C_GREEN_DEEP, AL_CENTER, VA_MIDDLE, 0);
    text_line(nb + 84, sy, 28, 48, "题", 12.5f, 0, C_MUTED, AL_LEFT);
    draw_button(gix + 174, sy, 46, 48, "＋", BTN_GHOST, H_GOAL_PLUS, 0, app->state.daily_goal < 500, 22.0f);

    /* presets */
    float pyy = gy + 146;
    static const int pvals[] = {5, 10, 15, 20, 30, 50};
    float px2 = gix;
    for (int i = 0; i < 6; i++) {
        char pl[24];
        snprintf(pl, sizeof(pl), "%d 题", pvals[i]);
        float w = text_w_ex(pl, F_SANS, 12.0f, app->state.daily_goal == pvals[i]) + 22.0f;
        draw_small_chip(px2, pyy, pl, app->state.daily_goal == pvals[i], H_GOAL_PRESET, pvals[i]);
        px2 += w + 6;
    }

    /* custom goal input */
    float ry2 = gy + 188;
    text_line(gix, ry2, 46, 40, "自定义", 13.0f, 0, C_INK_SOFT, AL_LEFT);
    float gex = gix + 50, gey = ry2, gew = 104, geh = 40;
    fill_round(gex, gey, gew, geh, 10, C_PAPER_SOLID);
    stroke_round(gex + 0.5f, gey + 0.5f, gew - 1, geh - 1, 10, C_LINE, 1.1f);
    want_edit(EDIT_GOAL, gex + 10, gey + 9, gew - 20, 22);
    float abw = button_width("应用", 13.5f, 1, 18);
    draw_button(gex + gew + 8, gey, abw, geh, "应用", BTN_PRIMARY, H_GOAL_APPLY, 0, 1, 13.5f);
    text_line(gix, gy + 236, giw, 18, "改完点「应用」或按 Enter；设置会立刻保存。", 12.0f, 0, C_MUTED, AL_LEFT);

    draw_line(gix, gy + 264, gix + giw, gy + 264, C_LINE_SOFT, 1.0f, 0);
    text_line(gix, gy + 280, 200, 22, "期末考试日期", 13.5f, 1, C_INK, AL_LEFT);
    text_line(gix + giw - 200, gy + 280, 200, 22, "留空不显示倒计时", 12.0f, 0, C_MUTED, AL_RIGHT);

    float dy = gy + 308;
    float dex = gix, dew = 150, deh = 40;
    fill_round(dex, dy, dew, deh, 10, C_PAPER_SOLID);
    stroke_round(dex + 0.5f, dy + 0.5f, dew - 1, deh - 1, 10, C_LINE, 1.1f);
    want_edit(EDIT_DATE, dex + 10, dy + 9, dew - 20, 22);
    float dbw = button_width("保存日期", 13.5f, 0, 18);
    draw_button(dex + dew + 10, dy, dbw, deh, "保存日期", BTN_SECONDARY, H_DATE_SAVE, 0, 1, 13.5f);

    if (U.date_msg[0]) {
        text_line(gix, gy + 356, giw, 20, U.date_msg, 12.0f, U.date_msg_ok ? 0 : 1, U.date_msg_ok ? C_GREEN_DEEP : C_RED_DEEP, AL_LEFT);
    } else {
        text_line(gix, gy + 356, giw, 20, "格式：2026-12-30（留空为不设置）", 12.0f, 0, C_MUTED, AL_LEFT);
    }

    /* ---- operations card ---- */
    float oy = gy + goalH + 14;
    float oh = 164;
    draw_card(RX, oy, RW, oh, 22, C_PAPER, C_LINE);
    text_line(gix, oy + 14, 200, 22, "更换题库", 14.5f, 1, C_INK, AL_LEFT);
    text_line(gix, oy + 38, RW - 180, 20, "导入新的 .xlsx 替换当前题库，相同题目会保留进度", 12.0f, 0, C_MUTED, AL_LEFT);
    {
        float bw = button_width("选择文件", 13.0f, 0, 16);
        draw_button(RX + RW - gp - bw, oy + 18, bw, 34, "选择文件", BTN_GHOST, H_CHANGE_BANK, 0, 1, 13.0f);
    }
    draw_line(gix, oy + 80, RX + RW - gp, oy + 80, C_LINE_SOFT, 1.0f, 0);
    text_line(gix, oy + 94, 200, 22, "重置学习进度", 14.5f, 1, C_INK, AL_LEFT);
    text_line(gix, oy + 118, RW - 190, 20, "清空作答、错题和背题标记；题库、目标、日期保留", 12.0f, 0, C_MUTED, AL_LEFT);
    {
        float bw = button_width("清空进度", 13.0f, 0, 16);
        draw_button(RX + RW - gp - bw, oy + 98, bw, 34, "清空进度", BTN_DANGER, H_RESET_PROGRESS, 0, 1, 13.0f);
    }

    text_line(RX, oy + oh + 14, RW, 20, "轻刷 QingShua v2.3.1 · 纯 C 原生桌面程序 · 数据只保存在本机", 11.5f, 0, C_FAINT, AL_LEFT);

    float leftBottom = (ns > 0 ? hy + hh : hy + hh) + 22;
    float rightBottom = oy + oh + 14 + 20 + 28;
    U.last_content_h = (int)(leftBottom > rightBottom ? leftBottom : rightBottom);
}

/* ================= MODAL & TOAST ================= */
static const char *design_titles[6] = {
    "一次只看到一道题",
    "每 5 题一个小节点",
    "答错后隔几题再见",
    "连对两次才算「毕业」",
    "不设倒计时、不搞排名",
    "只给具体的正反馈"
};
static const char *design_descs[6] = {
    "屏幕上的选择越少，开始越不费劲。不用面对一整套卷子，只看眼前这一道。",
    "本组题量可以自己定，按钮只是快捷方式；直接输入数字，或点「全部」一次刷完当前范围。进度条上每 5 题刻一个小节点，把「再坚持一下」变得看得见。",
    "答错的题会在大约第 4 题后回访一次，趁记忆还在，把它轻轻捡回来。",
    "错题连续答对 2 次才会离开错题本，避免「蒙对一次就再也不管」。",
    "没有滴答作响的时钟，也没有别人家的进度；只和昨天的自己比。",
    "「今日目标完成」「这章掌握 12 / 47」——夸具体的事，不喊空口号。"
};

static void draw_modal(void) {
    if (U.modal == MODAL_NONE) return;
    U.hot_space = 0;
    float me = modal_ease();
    unsigned scrim_a = (unsigned)(0x8Cu * me + 0.5f);
    fill_rect(0, 0, U.W, U.H, ((ARGB)scrim_a << 24) | 0x0022302Bu);
    int is_design = (U.modal == MODAL_DESIGN);
    float bw = is_design ? 660.0f : 584.0f;
    float pad = 34.0f;
    float bodyW = bw - pad * 2;
    float bodyH = is_design ? 444.0f : (U.modal_body[0] ? block_h(U.modal_body, 14.5f, bodyW) : 0.0f);
    float titleH = 36.0f;
    float gap1 = 18.0f;
    float gap2 = (bodyH > 0) ? 24.0f : 8.0f;
    float btnH = 46.0f;
    float mh = pad + titleH + gap1 + bodyH + gap2 + btnH + pad;
    float mx = floorf((U.W - bw) * 0.5f + 0.5f);
    float my = floorf((U.H - mh) * 0.5f + 0.5f) + (1.0f - me) * 10.0f;
    if (my < 12) my = 12;
    if (mx < 12) mx = 12;
    draw_card(mx, my, bw, mh, 24, C_PAPER, C_LINE);
    float ix = mx + pad, ty = my + pad;

    if (!is_design && U.modal_icon) {
        ARGB ic = U.modal_icon == 2 ? C_GREEN : (U.modal_icon == 3 ? C_RED : C_AMBER);
        fill_circle(ix + 18, ty + 18, 18, ic);
        if (U.modal_icon == 2) draw_check(ix + 18, ty + 18, 17.0f, C_WHITE, 2.8f);
        else if (U.modal_icon == 3) draw_cross(ix + 18, ty + 18, 12.0f, C_WHITE, 2.8f);
        else text_line(ix, ty, 36, 36, "!", 19.0f, 1, C_WHITE, AL_CENTER);
        draw_text_ex(ix + 50, ty, bodyW - 50, 36, U.modal_title, F_SANS, 22.0f, 1, C_INK, AL_LEFT, VA_MIDDLE, 0);
    } else {
        draw_text_ex(ix, ty, bodyW, 36, U.modal_title, F_SANS, 22.0f, 1, C_INK, AL_LEFT, VA_MIDDLE, 0);
    }
    /* close X */
    float cxm = mx + bw - 28, cym = my + 28;
    float close_hv = hover_amt(H_MODAL_CLOSE, 0);
    if (close_hv > 0.001f) fill_circle(cxm, cym, 15, mixc(C_PAPER, C_GREEN_TINT, close_hv));
    draw_line(cxm - 5, cym - 5, cxm + 5, cym + 5, C_MUTED, 1.8f, 1);
    draw_line(cxm + 5, cym - 5, cxm - 5, cym + 5, C_MUTED, 1.8f, 1);
    hot_add(H_MODAL_CLOSE, 0, mx + bw - 48, my + 12, 36, 36);

    float by = ty + titleH + gap1;
    if (is_design) {
        for (int i = 0; i < 6; i++) {
            float iy = by + (float)i * 74.0f;
            fill_circle(ix + 14, iy + 13, 13, C_GREEN_SOFT);
            char num[8];
            snprintf(num, sizeof(num), "%d", i + 1);
            text_line(ix + 1, iy, 26, 26, num, 13.0f, 1, C_GREEN_DEEP, AL_CENTER);
            text_line(ix + 38, iy, bodyW - 38, 22, design_titles[i], 15.5f, 1, C_INK, AL_LEFT);
            draw_text_ex(ix + 38, iy + 24, bodyW - 38, 46, design_descs[i], F_SANS, 13.0f, 0, C_MUTED, AL_LEFT, VA_TOP, 1);
        }
    } else if (U.modal_body[0]) {
        draw_text_ex(ix, by, bodyW, bodyH + 2, U.modal_body, F_SANS, 14.5f, 0, C_INK_SOFT, AL_LEFT, VA_TOP, 1);
    }

    float btnY = my + mh - pad - btnH;
    float pw = button_width(U.modal_primary, 14.5f, 1, 24);
    float sw = U.modal_secondary[0] ? button_width(U.modal_secondary, 14.5f, 0, 22) : 0;
    float pxb = mx + bw - pad - pw;
    draw_button(pxb, btnY, pw, btnH, U.modal_primary, BTN_PRIMARY, H_MODAL_PRIMARY, 0, 1, 14.5f);
    if (sw > 0) draw_button(pxb - 12 - sw, btnY, sw, btnH, U.modal_secondary, BTN_GHOST, H_MODAL_SECONDARY, 0, 1, 14.5f);
}

static void draw_toast(void) {
    if (!U.toast[0]) return;
    if (GetTickCount64() >= U.toast_until) return;
    float tw = text_w_ex(U.toast, F_SANS, 13.5f, 0) + 44;
    if (tw > U.W - 40) tw = U.W - 40;
    float th = 42;
    float tx = (U.W - tw) * 0.5f, ty = U.H - 34 - th;
    fill_round(tx, ty + 3, tw, th, 21, 0x26000000u);
    fill_round(tx, ty, tw, th, 21, 0xF022302Bu);
    draw_text_ex(tx + 14, ty, tw - 28, th, U.toast, F_SANS, 13.5f, 0, C_WHITE, AL_CENTER, VA_MIDDLE, 0);
}

/* ================= native edit sync ================= */
static void sync_edits(void) {
    for (int slot = 0; slot < EDIT_SLOTS; slot++) {
        HWND h = U.edits[slot];
        if (!h) continue;
        if (U.want[slot].vis) {
            int tag = 4;
            HFONT hf = U.hf_edit_small;
            if (slot == EDIT_SINGLE) { tag = 1; hf = U.hf_edit_single; }
            else if (slot == EDIT_COUNT) { tag = 5; hf = U.hf_edit_big; }
            else if (slot == EDIT_MULTI) {
                Question *q = quiz_cur_q();
                if (q && q->type == QT_PROGRAM) { tag = 3; hf = U.hf_edit_code; }
                else { tag = 2; hf = U.hf_edit_multi; }
            }
            if (U.edit_font_set[slot] != tag && hf) {
                SendMessageW(h, WM_SETFONT, (WPARAM)hf, TRUE);
                U.edit_font_set[slot] = tag;
            }
            int px = (int)(U.want[slot].x * U.scale + 0.5f);
            int py = (int)(U.want[slot].y * U.scale + 0.5f);
            int pw = (int)(U.want[slot].w * U.scale + 0.5f);
            int ph = (int)(U.want[slot].h * U.scale + 0.5f);
            if (pw < 10) pw = 10;
            if (ph < 10) ph = 10;
            if (!U.edit_app_vis[slot] || !IsWindowVisible(h) ||
                U.edit_app_x[slot] != px || U.edit_app_y[slot] != py ||
                U.edit_app_w[slot] != pw || U.edit_app_h[slot] != ph) {
                SetWindowPos(h, HWND_TOP, px, py, pw, ph, SWP_SHOWWINDOW | SWP_NOACTIVATE);
                U.edit_app_vis[slot] = 1;
                U.edit_app_x[slot] = px; U.edit_app_y[slot] = py;
                U.edit_app_w[slot] = pw; U.edit_app_h[slot] = ph;
            }
        } else {
            if (IsWindowVisible(h)) ShowWindow(h, SW_HIDE);
            U.edit_app_vis[slot] = 0;
            if (GetFocus() == h) SetFocus(U.hwnd);
        }
    }
}

/* ================= render ================= */
static void ensure_back_buffer(int w, int h) {
    if (U.back && U.bmp_w == w && U.bmp_h == h) return;
    if (U.g) { GdipDeleteGraphics(U.g); U.g = NULL; }
    if (U.back) { GdipDisposeImage((GpImage *)U.back); U.back = NULL; }
    U.bmp_w = 0; U.bmp_h = 0;
    if (GdipCreateBitmapFromScan0(w, h, 0, PixelFormat32bppPARGB, NULL, &U.back) != Ok || !U.back) return;
    if (GdipGetImageGraphicsContext(U.back, &U.g) != Ok || !U.g) return;
    U.bmp_w = w; U.bmp_h = h;
    GdipSetSmoothingMode(U.g, SmoothingModeNone);
    GdipSetTextRenderingHint(U.g, TextRenderingHintAntiAliasGridFit);
    /* 关键：GDI+ 在 PixelOffsetModeHighQuality / CompositingQualityHighQuality 下，
       半透明大卡片填充会退化到 ~10ms/次（实测 12ms vs Default 0.8ms），这里保持 Default。 */
    GdipSetPixelOffsetMode(U.g, PixelOffsetModeDefault);
    GdipSetCompositingQuality(U.g, CompositingQualityDefault);
}

/* 通用 32 位 top-down DIB 管理（贴屏帧 / 过渡旧帧 / 过渡合成帧）。 */
static void free_dib(HDC *dc, HBITMAP *bmp, HBITMAP *old, void **bits, int *w, int *h) {
    if (*dc) {
        if (*old) SelectObject(*dc, *old);
        DeleteDC(*dc);
    }
    if (*bmp) DeleteObject(*bmp);
    *dc = NULL; *bmp = NULL; *old = NULL; *bits = NULL; *w = 0; *h = 0;
}

static int ensure_dib_ex(int w, int h, HDC *dcp, HBITMAP *bmpp, HBITMAP *oldp, void **bitsp, int *owp, int *ohp) {
    if (*dcp && *bmpp && *owp == w && *ohp == h) return 1;
    free_dib(dcp, bmpp, oldp, bitsp, owp, ohp);
    if (w <= 0 || h <= 0) return 0;
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   /* top-down，和 GDI+ 扫描行方向一致 */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return 0;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(dc);
        return 0;
    }
    *dcp = dc; *bmpp = bmp; *oldp = (HBITMAP)SelectObject(dc, bmp); *bitsp = bits;
    *owp = w; *ohp = h;
    return 1;
}

/* 准备与离屏位图同尺寸的 32 位 DIB 及内存 DC，只用于贴屏。 */
static void ensure_present_dib(int w, int h) {
    ensure_dib_ex(w, h, &U.dib_dc, &U.dib_bmp, &U.dib_old, &U.dib_bits, &U.dib_w, &U.dib_h);
}

/* 把离屏 GDI+ 位图拷贝进 DIB 内存（约 16MB，memcpy 只需几毫秒）。 */
static void copy_back_to_dib(void) {
    if (!U.back || !U.dib_dc || !U.dib_bits || U.bmp_w <= 0 || U.bmp_h <= 0) return;
    if (U.bmp_w != U.dib_w || U.bmp_h != U.dib_h) return;
    Rect r = {0, 0, U.bmp_w, U.bmp_h};
    BitmapData bd;
    ZeroMemory(&bd, sizeof(bd));
    if (GdipBitmapLockBits(U.back, &r, ImageLockModeRead, PixelFormat32bppPARGB, &bd) != Ok || !bd.Scan0) return;
    const unsigned char *src = (const unsigned char *)bd.Scan0;
    unsigned char *dst = (unsigned char *)U.dib_bits;
    int row = U.bmp_w * 4;
    for (int y = 0; y < U.bmp_h; y++)
        memcpy(dst + (size_t)y * (size_t)row, src + (ptrdiff_t)y * (ptrdiff_t)bd.Stride, (size_t)row);
    GdipBitmapUnlockBits(U.back, &bd);
}

/* 用 GDI 贴上一帧 DIB：stretch=0 为 1:1 BitBlt，stretch=1 为拉伸 StretchBlt。 */
static void present_dib(HDC hdc, int dw, int dh, int stretch) {
    if (!hdc || !U.dib_dc || U.dib_w <= 0 || U.dib_h <= 0 || dw <= 0 || dh <= 0) return;
    if (!stretch || (dw == U.dib_w && dh == U.dib_h)) {
        BitBlt(hdc, 0, 0, U.dib_w, U.dib_h, U.dib_dc, 0, 0, SRCCOPY);
    } else {
        SetStretchBltMode(hdc, COLORONCOLOR);
        StretchBlt(hdc, 0, 0, dw, dh, U.dib_dc, 0, 0, U.dib_w, U.dib_h, SRCCOPY);
    }
}

/* ================= 页面切换动画（缓存帧 GDI 合成，60fps 不吃 GDI+ 重绘） ================= */
static void anim_kick(void) {
    if (!U.hwnd) return;
    if (!U.anim_timer_on) {
        SetTimer(U.hwnd, TIMER_ANIM, 15, NULL);
        U.anim_timer_on = 1;
    }
}

static void page_anim_begin(View from, View to) {
    if (!U.hwnd || from == to) return;
    if (!U.dib_dc || !U.dib_bits || U.dib_w <= 0 || U.dib_h <= 0) return;
    if (U.page_anim) U.page_anim = 0; /* 上一段未播完：以当前帧作为新的旧帧 */
    if (!ensure_dib_ex(U.dib_w, U.dib_h, &U.prev_dc, &U.prev_bmp, &U.prev_old, &U.prev_bits, &U.prev_w, &U.prev_h)) return;
    if (!ensure_dib_ex(U.dib_w, U.dib_h, &U.comp_dc, &U.comp_bmp, &U.comp_old, &U.comp_bits, &U.comp_w, &U.comp_h)) return;
    BitBlt(U.prev_dc, 0, 0, U.dib_w, U.dib_h, U.dib_dc, 0, 0, SRCCOPY);
    for (int i = 0; i < EDIT_SLOTS; i++)
        if (U.edits[i] && IsWindowVisible(U.edits[i])) ShowWindow(U.edits[i], SW_HIDE);
    U.hover_id = H_NONE; U.hover_arg = 0;
    U.hover_prev_id = H_NONE; U.hover_prev_arg = 0;
    U.page_dir = ((int)to >= (int)from) ? 1 : -1;
    U.page_t0 = GetTickCount64();
    U.page_anim = 1;
    anim_kick();
    /* 关键：过渡期间 WM_PAINT 只合成缓存帧，必须先把新页面渲染进 dib，
       否则摆动的两帧都是旧页面，动画结束后画面停在旧页。 */
    render();
}

/* 把旧帧与新帧按缓动偏移合成到 comp DIB 再贴屏：只做 3 次 GDI 内存拷贝，约 1~3ms/帧。 */
static void page_anim_present(HDC hdc) {
    if (!U.page_anim || !hdc) return;
    int w = U.dib_w, h = U.dib_h;
    if (w <= 0 || h <= 0 || !U.prev_dc || U.prev_w != w || U.prev_h != h) {
        present_dib(hdc, w, h, 0);
        return;
    }
    if (!ensure_dib_ex(w, h, &U.comp_dc, &U.comp_bmp, &U.comp_old, &U.comp_bits, &U.comp_w, &U.comp_h)) {
        present_dib(hdc, w, h, 0);
        return;
    }
    ULONGLONG now = GetTickCount64();
    float p = now <= U.page_t0 ? 0.0f : (float)(now - U.page_t0) / (float)ANIM_PAGE_MS;
    if (p > 1.0f) p = 1.0f;
    float e = ease_out_cubic(p);
    int top = (int)(TOPBAR * U.scale + 0.5f);
    if (top > h) top = h;
    int shift = (int)(ANIM_PAGE_SLIDE * U.scale + 0.5f);
    int moved = (int)(shift * e + 0.5f);
    int dx_old = -U.page_dir * moved;
    int dx_new = U.page_dir * (shift - moved);
    int ch = h - top;
    if (ch > 0) {
        HBRUSH bg = CreateSolidBrush(RGB(244, 240, 231));
        RECT crc = {0, top, w, h};
        if (bg) { FillRect(U.comp_dc, &crc, bg); DeleteObject(bg); }
        BitBlt(U.comp_dc, dx_old, top, w, ch, U.prev_dc, 0, top, SRCCOPY);
        BitBlt(U.comp_dc, dx_new, top, w, ch, U.dib_dc, 0, top, SRCCOPY);
    }
    if (top > 0) BitBlt(U.comp_dc, 0, 0, w, top, U.dib_dc, 0, 0, SRCCOPY);
    BitBlt(hdc, 0, 0, w, h, U.comp_dc, 0, 0, SRCCOPY);
}

static void page_anim_finish(HWND hwnd) {
    if (!U.page_anim) return;
    U.page_anim = 0;
    if (U.dib_dc && U.dib_w > 0 && U.dib_h > 0) {
        HDC hdc = GetDC(hwnd);
        if (hdc) { present_dib(hdc, U.dib_w, U.dib_h, 0); ReleaseDC(hwnd, hdc); }
    }
    if (U.ring_anim) U.ring_t0 = GetTickCount64(); /* 等滑入完成再开始进度环缓动，衔接更自然 */
    sync_edits();
    if (U.focus_edit >= 0 && U.focus_edit < EDIT_SLOTS) {
        int fe = U.focus_edit;
        U.focus_edit = -1;
        HWND h = U.edits[fe];
        if (h && IsWindowVisible(h)) {
            SetFocus(h);
            if (U.select_all) SendMessageW(h, EM_SETSEL, 0, -1);
        }
        U.select_all = 0;
        U.focus_main = 0;
    } else if (U.focus_main) {
        U.focus_main = 0;
        SetFocus(hwnd);
    }
}

static void page_anim_tick(HWND hwnd) {
    if (!U.page_anim) return;
    ULONGLONG now = GetTickCount64();
    if (now >= U.page_t0 + ANIM_PAGE_MS) { page_anim_finish(hwnd); return; }
    HDC hdc = GetDC(hwnd);
    if (hdc) { page_anim_present(hdc); ReleaseDC(hwnd, hdc); }
}

static void page_anim_cancel(void) {
    U.page_anim = 0;
}

/* 统一动画定时器：页面过渡走缓存帧合成；悬停/弹窗/进度环走整页重绘（已优化到 ~15ms/帧）。 */
static void anim_on_timer(HWND hwnd) {
    if (U.in_size_move) return;
    if (U.page_anim) { page_anim_tick(hwnd); return; }
    ULONGLONG now = GetTickCount64();
    int active = 0;
    if ((U.hover_id != H_NONE || U.hover_prev_id != H_NONE) && now < U.hover_t0 + ANIM_HOVER_MS) active = 1;
    if (U.modal_anim_on && now < U.modal_t0 + ANIM_MODAL_MS) active = 1;
    if (U.ring_anim && now < U.ring_t0 + ANIM_RING_MS) active = 1;
    if (active) {
        InvalidateRect(hwnd, NULL, FALSE);
        UpdateWindow(hwnd);
        return;
    }
    int need_final = (U.hover_prev_id != H_NONE) || U.modal_anim_on || U.ring_anim ||
                     (U.hover_id != H_NONE && U.hover_t0 != 0 && now >= U.hover_t0 + ANIM_HOVER_MS);
    if (need_final) {
        InvalidateRect(hwnd, NULL, FALSE);
        UpdateWindow(hwnd);
    }
    U.hover_prev_id = H_NONE; U.hover_prev_arg = 0;
    U.modal_anim_on = 0;
    if (U.ring_anim) { U.ring_anim = 0; U.ring_shown = U.ring_to; }
    KillTimer(hwnd, TIMER_ANIM);
    U.anim_timer_on = 0;
}

static void render(void) {
    RECT rc;
    GetClientRect(U.hwnd, &rc);
    int nw = rc.right - rc.left, nh = rc.bottom - rc.top;
    if (nw <= 0 || nh <= 0) return;
    U.Wpx = nw; U.Hpx = nh;
    U.W = (float)nw / U.scale;
    U.H = (float)nh / U.scale;
    ensure_back_buffer(nw, nh);
    if (!U.g) return;

    GdipGraphicsClear(U.g, C_BG);
    /* 所有界面坐标都是逻辑坐标（96 DPI）；按系统缩放把整页映射到物理像素缓冲区，
       否则在 150%/200% 等高 DPI 屏幕上只会在窗口左上角画出半张页面。 */
    GdipResetWorldTransform(U.g);
    if (U.scale != 1.0f) GdipScaleWorldTransform(U.g, U.scale, U.scale, MatrixOrderPrepend);
    GdipSetSmoothingMode(U.g, SmoothingModeNone);
    GdipSetPixelOffsetMode(U.g, PixelOffsetModeDefault);
    GdipSetCompositingQuality(U.g, CompositingQualityDefault);
    GdipSetTextRenderingHint(U.g, TextRenderingHintAntiAliasGridFit);

    U.CW = fminf(1080.0f, U.W - 64.0f);
    if (U.CW < 600.0f) U.CW = U.W - 32.0f;
    if (U.CW < 320.0f) U.CW = 320.0f;
    U.CX = floorf((U.W - U.CW) * 0.5f + 0.5f);

    U.n_hots = 0;
    clear_wants();

    /* top bar (screen space) */
    U.hot_space = 0;
    draw_topbar();

    /* content viewport */
    GraphicsState state;
    GdipSaveGraphics(U.g, &state);
    GdipSetClipRect(U.g, 0, TOPBAR, U.W, U.H - TOPBAR, CombineModeReplace);
    GdipTranslateWorldTransform(U.g, 0, TOPBAR - (float)U.scroll, MatrixOrderPrepend);

    U.hot_space = 1;
    U.last_content_h = 0;
    switch (U.view) {
        case VIEW_HOME: draw_home(); break;
        case VIEW_RECITE: draw_recite(); break;
        case VIEW_QUIZ: draw_quiz(); break;
        case VIEW_WRONG: draw_wrong(); break;
        case VIEW_DATA: draw_data(); break;
        default: draw_home(); break;
    }
    U.content_h = (int)U.last_content_h;
    int viewport = (int)(U.H - TOPBAR);
    int maxs = U.content_h - viewport;
    if (maxs < 0) maxs = 0;
    int want_scroll = U.scroll;
    if (want_scroll > maxs) want_scroll = maxs;
    if (want_scroll < 0) want_scroll = 0;
    int need_repaint = 0;
    if (want_scroll != U.scroll) { U.scroll = want_scroll; need_repaint = 1; }
    U.max_scroll = maxs;
    if (U.quiz.scroll_bottom_once && U.view == VIEW_QUIZ && U.quiz.active && !U.quiz.finished) {
        U.quiz.scroll_bottom_once = 0;
        /* 只超出一点点时（例如单选反馈）保持顶部对齐，避免把标题栏挤出半个字 */
        int target = (maxs <= 44) ? 0 : maxs;
        if (U.scroll != target) { U.scroll = target; need_repaint = 1; }
    }
    if (U.view == VIEW_HOME && U.scroll > maxs) { U.scroll = maxs; need_repaint = 1; }

    GdipRestoreGraphics(U.g, state);

    /* modal + toast (screen space) */
    U.hot_space = 0;
    draw_modal();
    draw_toast();
    /* 弹窗是屏幕空间遮罩层；底层页面（数据页/答题输入区）的 wants 仍会被记录，
       但原生 EDIT 永远浮在 GDI+ 画面之上，弹窗打开时必须把它们隐藏，否则会穿模盖住弹窗按钮。 */
    if (U.modal != MODAL_NONE) clear_wants();

    /* present: 先同步到 DIB，再用 GDI BitBlt 贴屏（比 GdipDrawImageRectI 快很多） */
    ensure_present_dib(nw, nh);
    copy_back_to_dib();
    HDC hdc = GetDC(U.hwnd);
    if (hdc) {
        if (U.page_anim && U.prev_dc) page_anim_present(hdc);
        else present_dib(hdc, nw, nh, 0);
        ReleaseDC(U.hwnd, hdc);
    }

    if (U.page_anim) {
        /* 过渡期间先隐藏原生 EDIT，滑入结束再同步显示，避免输入框悬在半空 */
        for (int slot = 0; slot < EDIT_SLOTS; slot++)
            if (U.edits[slot] && IsWindowVisible(U.edits[slot])) ShowWindow(U.edits[slot], SW_HIDE);
    } else {
        sync_edits();
    }
    if (need_repaint) InvalidateRect(U.hwnd, NULL, FALSE);
}

static void repaint_now(void) {
    if (!U.hwnd) return;
    InvalidateRect(U.hwnd, NULL, FALSE);
    UpdateWindow(U.hwnd);
}

static void after_action(void) {
    U.hover_id = H_NONE;
    U.hover_arg = 0;
    U.hover_prev_id = H_NONE;
    U.hover_prev_arg = 0;
    if (!U.hwnd) return;
    InvalidateRect(U.hwnd, NULL, FALSE);
    UpdateWindow(U.hwnd);
    if (U.page_anim) {
        /* 页面切换过渡结束时会同步显示 EDIT 并接管焦点 */
        U.focus_main = 0;
        return;
    }
    if (U.focus_edit >= 0 && U.focus_edit < EDIT_SLOTS) {
        int fe = U.focus_edit;
        U.focus_edit = -1;
        HWND h = U.edits[fe];
        if (h && IsWindowVisible(h)) {
            SetFocus(h);
            if (U.select_all) SendMessageW(h, EM_SETSEL, 0, -1);
        }
        U.select_all = 0;
        U.focus_main = 0;
    } else if (U.focus_main) {
        U.focus_main = 0;
        SetFocus(U.hwnd);
    }
}

static void scroll_by(int delta) {
    int ns = U.scroll + delta;
    if (ns < 0) ns = 0;
    if (ns > U.max_scroll) ns = U.max_scroll;
    if (ns == U.scroll) return;
    U.scroll = ns;
    U.hover_id = H_NONE;
    U.hover_arg = 0;
    U.hover_prev_id = H_NONE;
    U.hover_prev_arg = 0;
    repaint_now();
}

/* ================= edit subclass ================= */
static void filter_paste(HWND h, int slot) {
    if (!OpenClipboard(h)) return;
    HANDLE hd = GetClipboardData(CF_UNICODETEXT);
    if (hd) {
        const wchar_t *txt = (const wchar_t *)GlobalLock(hd);
        if (txt) {
            wchar_t buf[256];
            int k = 0;
            for (const wchar_t *p = txt; *p && k < 200; p++) {
                int ok = 0;
                if (slot == EDIT_GOAL || slot == EDIT_COUNT) ok = (*p >= L'0' && *p <= L'9');
                else if (slot == EDIT_DATE) ok = ((*p >= L'0' && *p <= L'9') || *p == L'-');
                if (ok) buf[k++] = *p;
            }
            buf[k] = L'\0';
            if (k > 0) SendMessageW(h, EM_REPLACESEL, TRUE, (LPARAM)buf);
            GlobalUnlock(hd);
        }
    }
    CloseClipboard();
}

static LRESULT CALLBACK EditSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    int slot = -1;
    for (int i = 0; i < EDIT_SLOTS; i++) if (U.edits[i] == h) { slot = i; break; }
    if (slot < 0 || !U.edit_old[slot]) return DefWindowProcW(h, msg, wp, lp);

    if (msg == WM_MOUSEWHEEL) {
        return SendMessageW(U.hwnd, WM_MOUSEWHEEL, wp, lp);
    }
    if (msg == WM_KEYDOWN) {
        /* 输入框有焦点时也要能全屏 / 退出全屏：转交给主窗口统一处理 */
        if (wp == VK_F11) {
            if (!(lp & (1 << 30))) PostMessageW(U.hwnd, WM_KEYDOWN, VK_F11, 0);
            return 0;
        }
        if (wp == VK_ESCAPE && U.fullscreen) {
            PostMessageW(U.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
            return 0;
        }
        if (slot == EDIT_GOAL || slot == EDIT_DATE || slot == EDIT_COUNT) {
            if (wp == VK_RETURN) {
                PostMessageW(U.hwnd, WM_APP_EDIT_ENTER, (WPARAM)slot, 0);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                if (slot == EDIT_COUNT) count_edit_sync(1);
                SetFocus(U.hwnd);
                return 0;
            }
        } else if (slot == EDIT_SINGLE) {
            if (wp == VK_RETURN) {
                PostMessageW(U.hwnd, WM_APP_SUBMIT, 0, 0);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                SetFocus(U.hwnd);
                return 0;
            }
        } else if (slot == EDIT_MULTI) {
            if (wp == VK_RETURN) {
                if (GetKeyState(VK_CONTROL) & 0x8000) {
                    U.swallow_enter_char = 1;
                    PostMessageW(U.hwnd, WM_APP_SUBMIT, 0, 0);
                    return 0;
                }
                U.swallow_enter_char = 0; /* 普通 Enter 正常换行 */
            }
            if (wp == VK_ESCAPE) {
                SetFocus(U.hwnd);
                return 0;
            }
        }
        return CallWindowProcW(U.edit_old[slot], h, msg, wp, lp);
    }
    if (msg == WM_CHAR) {
        wint_t ch = (wint_t)wp;
        /* Enter 已在 WM_KEYDOWN 里提交；TranslateMessage 仍会给这个按键补发一个 WM_CHAR '\r'。
           单行 EDIT 的默认过程收到 '\r' 会发系统“叮”的提示音（答错反馈出现的同一刻尤其明显），
           这里直接吞掉；多行框只吞掉 Ctrl+Enter 补发的那一个，普通 Enter 仍正常换行。 */
        if (slot == EDIT_SINGLE) {
            if (ch == L'\r' || ch == L'\n') return 0;
        } else if (slot == EDIT_MULTI) {
            if (U.swallow_enter_char) {
                U.swallow_enter_char = 0;
                if (ch == L'\r' || ch == L'\n') return 0;
            }
        }
    }
    if (msg == WM_CHAR && (slot == EDIT_GOAL || slot == EDIT_DATE || slot == EDIT_COUNT)) {
        wint_t ch = (wint_t)wp;
        if (ch == L'\b' || ch == 127) return CallWindowProcW(U.edit_old[slot], h, msg, wp, lp);
        if (ch == 1 || ch == 3 || ch == 22 || ch == 24) return CallWindowProcW(U.edit_old[slot], h, msg, wp, lp);
        if (ch == L'\r' || ch == L'\n') return 0;
        if (slot == EDIT_GOAL || slot == EDIT_COUNT) {
            if (ch < L'0' || ch > L'9') return 0;
        } else {
            if (!((ch >= L'0' && ch <= L'9') || ch == L'-')) return 0;
        }
        return CallWindowProcW(U.edit_old[slot], h, msg, wp, lp);
    }
    if (msg == WM_PASTE && (slot == EDIT_GOAL || slot == EDIT_DATE || slot == EDIT_COUNT)) {
        filter_paste(h, slot);
        return 0;
    }
    if (msg == WM_KILLFOCUS) {
        if (slot == EDIT_MULTI) U.swallow_enter_char = 0;
        if (slot == EDIT_COUNT) PostMessageW(U.hwnd, WM_APP_EDIT_BLUR, (WPARAM)slot, 0);
    }
    return CallWindowProcW(U.edit_old[slot], h, msg, wp, lp);
}

/* ================= window proc ================= */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_ENTERSIZEMOVE:
            /* 拖动窗口/拖边框期间不重排整页：只把上一帧缓冲区直接贴到窗口上，
               松手（WM_EXITSIZEMOVE）后再按新尺寸完整重绘，避免卡顿。 */
            U.in_size_move = 1;
            U.size_move_focus = -1;
            page_anim_cancel();
            U.hover_prev_id = H_NONE; U.hover_prev_arg = 0;
            U.modal_anim_on = 0;
            if (U.ring_anim) { U.ring_anim = 0; U.ring_shown = U.ring_to; }
            if (U.anim_timer_on) { KillTimer(hwnd, TIMER_ANIM); U.anim_timer_on = 0; }
            {
                HWND f = GetFocus();
                for (int i = 0; i < EDIT_SLOTS; i++) {
                    if (f && f == U.edits[i]) U.size_move_focus = i;
                    if (U.edits[i] && IsWindowVisible(U.edits[i])) ShowWindow(U.edits[i], SW_HIDE);
                }
            }
            return 0;
        case WM_EXITSIZEMOVE: {
            U.in_size_move = 0;
            U.hover_id = H_NONE;
            U.hover_arg = 0;
            U.hover_prev_id = H_NONE;
            U.hover_prev_arg = 0;
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            int fi = U.size_move_focus;
            U.size_move_focus = -1;
            if (fi >= 0 && fi < EDIT_SLOTS && U.edits[fi] && IsWindowVisible(U.edits[fi])) SetFocus(U.edits[fi]);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (U.in_size_move && U.dib_dc) {
                /* 拖动/缩放过程中只做一次 GDI StretchBlt（上一帧画面），不重排、不重绘整页。 */
                RECT rc;
                GetClientRect(hwnd, &rc);
                int nw = rc.right - rc.left, nh = rc.bottom - rc.top;
                present_dib(hdc, nw, nh, 1);
            } else if (U.page_anim && U.prev_dc) {
                /* 页面滑入过渡：直接合成缓存帧，不重绘整页 */
                page_anim_present(hdc);
            } else {
                render();
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            if (U.page_anim) page_anim_cancel();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lp;
            if (U.fullscreen) {
                /* 全屏时不受普通窗口最小尺寸限制（小屏或高缩放也能铺满） */
                mmi->ptMinTrackSize.x = 1;
                mmi->ptMinTrackSize.y = 1;
                return 0;
            }
            float s = U.scale > 0.5f ? U.scale : 1.0f;
            mmi->ptMinTrackSize.x = (LONG)(1000 * s);
            mmi->ptMinTrackSize.y = (LONG)(620 * s);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (U.in_size_move || U.page_anim) return 0; /* 过渡中不叠加 hover 动画 */
            float x = (float)GET_X_LPARAM(lp) / U.scale;
            float y = (float)GET_Y_LPARAM(lp) / U.scale;
            int hi = hit_index(x, y);
            int hid = hi >= 0 ? U.hots[hi].id : H_NONE;
            int harg = hi >= 0 ? U.hots[hi].arg : 0;
            if (hid != U.hover_id || harg != U.hover_arg) {
                U.hover_prev_id = U.hover_id;
                U.hover_prev_arg = U.hover_arg;
                U.hover_id = hid;
                U.hover_arg = harg;
                U.hover_t0 = GetTickCount64();
                anim_kick();
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_SETCURSOR: {
            if ((HWND)wp == hwnd && LOWORD(lp) == HTCLIENT) {
                if (U.hover_id != H_NONE) SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND));
                else SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW));
                return TRUE;
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            float x = (float)GET_X_LPARAM(lp) / U.scale;
            float y = (float)GET_Y_LPARAM(lp) / U.scale;
            int hi = hit_index(x, y);
            if (hi >= 0) {
                ULONGLONG now = GetTickCount64();
                if (now - U.last_click_tick < 180) return 0;
                U.last_click_tick = now;
                if (U.page_anim) page_anim_finish(hwnd); /* 过渡中再点：先落定到目标页，再响应点击 */
                U.hover_id = H_NONE;
                U.hover_arg = 0;
                U.hover_prev_id = H_NONE;
                U.hover_prev_arg = 0;
                int id = U.hots[hi].id, arg = U.hots[hi].arg;
                View oldv = U.view;
                dispatch_action(id, arg);
                if (U.view != oldv) page_anim_begin(oldv, U.view);
                after_action();
            }
            return 0;
        }
        case WM_LBUTTONUP:
            U.mouse_down = 0;
            return 0;
        case WM_MOUSEWHEEL: {
            if (U.modal != MODAL_NONE) return 0;
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (delta == 0) return 0;
            int step = -(delta / WHEEL_DELTA) * 64;
            if (step == 0) step = delta > 0 ? -64 : 64;
            scroll_by(step);
            return 0;
        }
        case WM_DROPFILES: {
            HDROP hd = (HDROP)wp;
            if (U.modal == MODAL_NONE) {
                wchar_t buf[2048];
                if (DragQueryFileW(hd, 0, buf, 2048)) {
                    handle_import_path(buf);
                    after_action();
                }
            }
            DragFinish(hd);
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(34, 48, 43));
            SetBkColor(dc, RGB(255, 253, 248));
            if (U.edit_bg) return (LRESULT)U.edit_bg;
            break;
        }
        case WM_TIMER:
            if (wp == TIMER_ANIM) {
                anim_on_timer(hwnd);
                return 0;
            }
            if (wp == TIMER_TOAST) {
                if (GetTickCount64() >= U.toast_until) {
                    KillTimer(hwnd, TIMER_TOAST);
                    U.toast[0] = '\0';
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        case WM_APP_SUBMIT: {
            if (U.modal == MODAL_NONE && U.view == VIEW_QUIZ && U.quiz.active && !U.quiz.finished) {
                action_submit();
                after_action();
            }
            return 0;
        }
        case WM_APP_EDIT_ENTER: {
            int slot = (int)wp;
            if (slot == EDIT_GOAL) {
                apply_goal_from_edit();
                U.focus_main = 1;
            } else if (slot == EDIT_DATE) {
                save_date_from_edit();
                if (U.date_msg[0] && !U.date_msg_ok) U.focus_edit = EDIT_DATE;
                else U.focus_main = 1;
            } else if (slot == EDIT_COUNT) {
                commit_count_from_edit(1);
                U.focus_main = 1;
            }
            after_action();
            return 0;
        }
        case WM_APP_EDIT_BLUR: {
            int slot = (int)wp;
            if (slot == EDIT_COUNT && U.modal == MODAL_NONE &&
                U.view == VIEW_QUIZ && !U.quiz.active) {
                commit_count_from_edit(0);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (wp == VK_F11) {
                if (!(lp & (1 << 30))) toggle_fullscreen();
                after_action();
                return 0;
            }
            if (U.modal != MODAL_NONE) {
                if (wp == VK_ESCAPE) { modal_close(); after_action(); return 0; }
                if (wp == VK_RETURN) {
                    View oldv = U.view;
                    dispatch_action(H_MODAL_PRIMARY, 0);
                    if (U.view != oldv) page_anim_begin(oldv, U.view);
                    after_action();
                    return 0;
                }
                return 0;
            }
            if (wp == VK_ESCAPE) {
                if (U.fullscreen) { set_fullscreen(0); after_action(); return 0; }
                if (U.view == VIEW_QUIZ && U.quiz.active) {
                    if (U.quiz.finished) { quiz_confirm_exit(); after_action(); }
                    else { quiz_exit_request(); after_action(); }
                }
                return 0;
            }
            if (wp == VK_PRIOR) { scroll_by(-(int)(U.H - TOPBAR - 90)); return 0; }
            if (wp == VK_NEXT) { scroll_by((int)(U.H - TOPBAR - 90)); return 0; }
            if (U.view == VIEW_QUIZ && U.quiz.active && !U.quiz.finished) {
                QuizItem *it = quiz_cur_item();
                Question *q = quiz_cur_q();
                if (it && q) {
                    if (U.quiz.submitted) {
                        if (wp == VK_RETURN) { quiz_next(); after_action(); return 0; }
                    } else if (U.quiz.short_revealed) {
                        if (wp == '1') { quiz_self(1); after_action(); return 0; }
                        if (wp == '2') { quiz_self(0); after_action(); return 0; }
                    } else if (q->type == QT_SINGLE) {
                        int idx = -1;
                        if (wp >= 'A' && wp <= 'H') idx = (int)(wp - 'A');
                        else if (wp >= '1' && wp <= '8') idx = (int)(wp - '1');
                        else if (wp >= VK_NUMPAD1 && wp <= VK_NUMPAD8) idx = (int)(wp - VK_NUMPAD1);
                        if (idx >= 0 && idx < q->n_options) { quiz_pick_single(idx); after_action(); return 0; }
                    } else if (q->type == QT_MULTI) {
                        if (wp == VK_RETURN) { action_submit(); after_action(); return 0; }
                        int idx = -1;
                        if (wp >= 'A' && wp <= 'H') idx = (int)(wp - 'A');
                        else if (wp >= '1' && wp <= '8') idx = (int)(wp - '1');
                        else if (wp >= VK_NUMPAD1 && wp <= VK_NUMPAD8) idx = (int)(wp - VK_NUMPAD1);
                        if (idx >= 0 && idx < q->n_options && idx < 8) {
                            U.quiz.sel[idx] = !U.quiz.sel[idx];
                            U.focus_main = 1;
                            after_action();
                            return 0;
                        }
                    }
                }
                return 0;
            }
            if (U.view == VIEW_RECITE && U.app->bank.loaded && !U.recite.finished) {
                if (wp == VK_LEFT) { dispatch_action(H_RECITE_PREV, 0); after_action(); return 0; }
                if (wp == VK_RIGHT) { dispatch_action(H_RECITE_NEXT, 0); after_action(); return 0; }
                if (wp == '1') { recite_mark(1); after_action(); return 0; }
                if (wp == '2') { recite_mark(2); after_action(); return 0; }
            }
            break;
        }
        case WM_CLOSE:
            if (U.view == VIEW_RECITE && U.app->bank.loaded) recite_save_cursor();
            else if (U.app->bank.loaded) app_save_state(U.app);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ================= gui entry ================= */
static void cleanup_gfx(void) {
    for (int i = 0; i < g_nfonts; i++) if (g_fonts[i].f) GdipDeleteFont(g_fonts[i].f);
    g_nfonts = 0;
    for (int i = 0; i < g_nbrushes; i++) if (g_brushes[i].b) GdipDeleteBrush((GpBrush *)g_brushes[i].b);
    g_nbrushes = 0;
    for (int i = 0; i < g_npens; i++) if (g_pens[i].p) GdipDeletePen(g_pens[i].p);
    g_npens = 0;
    for (int i = 0; i < 3; i++) if (g_fams[i]) { GdipDeleteFontFamily(g_fams[i]); g_fams[i] = NULL; }
    if (U.g) { GdipDeleteGraphics(U.g); U.g = NULL; }
    if (U.back) { GdipDisposeImage((GpImage *)U.back); U.back = NULL; }
    if (U.logo_bmp) { GdipDisposeImage((GpImage *)U.logo_bmp); U.logo_bmp = NULL; }
    free_dib(&U.dib_dc, &U.dib_bmp, &U.dib_old, &U.dib_bits, &U.dib_w, &U.dib_h);
    free_dib(&U.prev_dc, &U.prev_bmp, &U.prev_old, &U.prev_bits, &U.prev_w, &U.prev_h);
    free_dib(&U.comp_dc, &U.comp_bmp, &U.comp_old, &U.comp_bits, &U.comp_w, &U.comp_h);
}

static HFONT make_edit_font(int px_logical, int bold, const wchar_t *face) {
    float s = U.scale > 0.5f ? U.scale : 1.0f;
    int h = -(int)((float)px_logical * s + 0.5f);
    return CreateFontW(h, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

int gui_run(AppCore *app) {
    memset(&U, 0, sizeof(U));
    U.app = app;
    U.scale = 1.0f;
    U.focus_edit = -1;
    U.wrong_filter = -1;
    U.wrong_expanded = -1;
    U.recite.filter_sheet = -1;
    U.quiz_setup_mode = QM_SMART;
    U.quiz_setup_sheet = 0;
    U.quiz_setup_count = 10;
    U.view = VIEW_HOME;

    GdiplusStartupInput gsi;
    memset(&gsi, 0, sizeof(gsi));
    gsi.GdiplusVersion = 1;
    ULONG_PTR gdip_token = 0;
    if (GdiplusStartup(&gdip_token, &gsi, NULL) != Ok) return 1;
    init_fonts();

    srand((unsigned)time(NULL) ^ (unsigned)GetCurrentProcessId() ^ (unsigned)GetTickCount64());

    HDC sdc = GetDC(NULL);
    int dpi = sdc ? GetDeviceCaps(sdc, LOGPIXELSX) : 96;
    if (sdc) ReleaseDC(NULL, sdc);
    if (dpi < 96) dpi = 96;
    U.scale = (float)dpi / 96.0f;

    HINSTANCE hi = GetModuleHandleW(NULL);
    /* 顶栏左上角品牌图标：从 exe 内嵌的图标资源取 128px 版本转成 GDI+ 位图，只加载一次。 */
    HICON logo_icon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(QS_ICON_RES), IMAGE_ICON, 128, 128, LR_DEFAULTCOLOR);
    if (logo_icon) {
        GdipCreateBitmapFromHICON(logo_icon, &U.logo_bmp);
        DestroyIcon(logo_icon);
    }
    HICON ico_big = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(QS_ICON_RES), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    HICON ico_small = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(QS_ICON_RES), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if (!ico_big) ico_big = LoadIconW(hi, MAKEINTRESOURCEW(QS_ICON_RES));
    if (!ico_small) ico_small = ico_big;
    HICON ico_fallback = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hIcon = ico_big ? ico_big : ico_fallback;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = QS_CLASS;
    wc.hIconSm = ico_small ? ico_small : ico_fallback;
    if (!RegisterClassExW(&wc)) {
        GdiplusShutdown(gdip_token);
        return 1;
    }

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int workW = wa.right - wa.left, workH = wa.bottom - wa.top;
    int ww = (int)(1230 * U.scale), wh = (int)(845 * U.scale);
    if (ww > workW - 24) ww = workW - 24;
    if (wh > workH - 24) wh = workH - 24;
    int wx = wa.left + (workW - ww) / 2;
    int wy = wa.top + (workH - wh) / 2;

    U.hwnd = CreateWindowExW(WS_EX_APPWINDOW, QS_CLASS, QS_TITLE, WS_OVERLAPPEDWINDOW,
                             wx, wy, ww, wh, NULL, NULL, hi, NULL);
    if (!U.hwnd) {
        GdiplusShutdown(gdip_token);
        return 1;
    }
    if (ico_big) SendMessageW(U.hwnd, WM_SETICON, ICON_BIG, (LPARAM)ico_big);
    if (ico_small) SendMessageW(U.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)ico_small);
    DragAcceptFiles(U.hwnd, TRUE);

    /* native edit controls */
    U.edit_bg = CreateSolidBrush(RGB(255, 253, 248));
    U.hf_edit_single = make_edit_font(16, 0, L"Microsoft YaHei UI");
    U.hf_edit_multi = make_edit_font(15, 0, L"Microsoft YaHei UI");
    U.hf_edit_code = make_edit_font(15, 0, L"Consolas");
    U.hf_edit_small = make_edit_font(14, 0, L"Microsoft YaHei UI");
    U.hf_edit_big = make_edit_font(20, 1, L"Microsoft YaHei UI");
    struct { DWORD extra; const wchar_t *cue; } es[EDIT_SLOTS] = {
        {ES_LEFT | ES_AUTOHSCROLL, L"在这里输入答案…"},
        {ES_LEFT | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | ES_NOHIDESEL, L"在这里写下你的思路 / 代码…（可多行）"},
        {ES_LEFT | ES_AUTOHSCROLL | ES_CENTER, L"输入 1–500"},
        {ES_LEFT | ES_AUTOHSCROLL, L"2026-12-30"},
        {ES_CENTER | ES_AUTOHSCROLL, L"输入题数"}
    };
    for (int slot = 0; slot < EDIT_SLOTS; slot++) {
        U.edits[slot] = CreateWindowExW(0, L"EDIT", L"",
                                        WS_CHILD | es[slot].extra, 0, 0, 10, 10, U.hwnd,
                                        (HMENU)(INT_PTR)(3000 + slot), hi, NULL);
        U.edit_font_set[slot] = 0;
        if (U.edits[slot]) {
            SendMessageW(U.edits[slot], EM_SETCUEBANNER, TRUE, (LPARAM)es[slot].cue);
            if (slot == EDIT_GOAL) SendMessageW(U.edits[slot], EM_SETLIMITTEXT, 3, 0);
            if (slot == EDIT_DATE) SendMessageW(U.edits[slot], EM_SETLIMITTEXT, 10, 0);
            if (slot == EDIT_COUNT) SendMessageW(U.edits[slot], EM_SETLIMITTEXT, 6, 0);
            if (slot == EDIT_MULTI) {
                SendMessageW(U.edits[slot], EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(2, 2));
            }
            U.edit_old[slot] = (WNDPROC)SetWindowLongPtrW(U.edits[slot], GWLP_WNDPROC, (LONG_PTR)EditSubclass);
        }
    }
    settings_fill_edits();

    ShowWindow(U.hwnd, SW_SHOW);
    UpdateWindow(U.hwnd);
    SetFocus(U.hwnd);

    ULONG_PTR dummy_tok = gdip_token;
    (void)dummy_tok;
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    for (int i = 0; i < EDIT_SLOTS; i++) {
        if (U.edits[i]) DestroyWindow(U.edits[i]);
        U.edits[i] = NULL;
    }
    if (ico_small && ico_small != ico_big) DestroyIcon(ico_small);
    if (ico_big && ico_big != ico_fallback) DestroyIcon(ico_big);
    if (U.hf_edit_single) DeleteObject(U.hf_edit_single);
    if (U.hf_edit_multi) DeleteObject(U.hf_edit_multi);
    if (U.hf_edit_code) DeleteObject(U.hf_edit_code);
    if (U.hf_edit_small) DeleteObject(U.hf_edit_small);
    if (U.hf_edit_big) DeleteObject(U.hf_edit_big);
    if (U.edit_bg) DeleteObject(U.edit_bg);
    if (U.recite.order) { free(U.recite.order); U.recite.order = NULL; }
    if (U.quiz.cur_response) { free(U.quiz.cur_response); U.quiz.cur_response = NULL; }
    if (U.quiz.items) { free(U.quiz.items); U.quiz.items = NULL; }
    if (U.pending_bank) { bank_free(U.pending_bank); free(U.pending_bank); U.pending_bank = NULL; }
    cleanup_gfx();
    GdiplusShutdown(gdip_token);
    return (int)msg.wParam;
}