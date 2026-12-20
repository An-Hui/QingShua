#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "bank.h"
#include "gui.h"

static char *wide_to_utf8_dup(const wchar_t *w) {
    if (!w) return xstrdup("");
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return xstrdup("");
    char *out = (char *)xmalloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL);
    return out;
}

static char *wide_to_ansi_dup(const wchar_t *w) {
    if (!w) return xstrdup("");
    int n = WideCharToMultiByte(CP_ACP, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return xstrdup("");
    char *out = (char *)xmalloc((size_t)n);
    WideCharToMultiByte(CP_ACP, 0, w, -1, out, n, NULL, NULL);
    return out;
}

/* Import an .xlsx into the app data directory without opening a window.
   Used by `--import FILE.xlsx` (also handy for automated setup). */
static int run_import_cli(AppCore *app, const wchar_t *xlsx_path) {
    size_t len = 0;
    char *data = file_read_all_w(xlsx_path, &len);
    if (!data) return 2;
    const wchar_t *base = xlsx_path;
    for (const wchar_t *p = xlsx_path; *p; p++) {
        if (*p == L'\\' || *p == L'/') base = p + 1;
    }
    char *filename = wide_to_utf8_dup(base);
    Bank bk;
    char *err = NULL;
    int rc = bank_import_xlsx(&bk, (const unsigned char *)data, len, filename, &err);
    free(filename);
    free(data);
    if (rc != 0) {
        free(err);
        return 3;
    }
    bank_apply_import(app, &bk);
    return 0;
}

int main(void) {
    SetProcessDPIAware();

    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const wchar_t *data_dir_w = NULL;
    const wchar_t *import_path = NULL;

    for (int i = 1; argv && i < argc; i++) {
        if (wcscmp(argv[i], L"--data-dir") == 0 && i + 1 < argc) {
            data_dir_w = argv[++i];
        } else if (wcscmp(argv[i], L"--import") == 0 && i + 1 < argc) {
            import_path = argv[++i];
        }
    }

    char data_dir[1024];
    if (data_dir_w) {
        char *a = wide_to_ansi_dup(data_dir_w);
        snprintf(data_dir, sizeof(data_dir), "%s", a);
        free(a);
    } else {
        wchar_t wbuf[1024];
        DWORD wn = GetEnvironmentVariableW(L"LOCALAPPDATA", wbuf, 1024);
        if (wn > 0 && wn < 1024) {
            wchar_t full[1200];
            _snwprintf(full, 1200, L"%ls\\QingShua", wbuf);
            char *a = wide_to_ansi_dup(full);
            snprintf(data_dir, sizeof(data_dir), "%s", a);
            free(a);
        } else {
            snprintf(data_dir, sizeof(data_dir), "QingShuaData");
        }
    }

    AppCore app;
    app_init_empty(&app, data_dir);
    app_load_all(&app);

    int exit_code = 0;
    if (import_path) {
        exit_code = run_import_cli(&app, import_path);
    } else {
        exit_code = gui_run(&app);
    }

    app_free(&app);
    if (argv) LocalFree(argv);
    return exit_code;
}