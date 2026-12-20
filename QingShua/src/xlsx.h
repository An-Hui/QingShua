#ifndef QS_XLSX_H
#define QS_XLSX_H

#include <stddef.h>

typedef struct {
    char **cells;   /* NULL for a missing cell */
    int ncols;
} XlsxRow;

typedef struct {
    char *name;
    int hidden;
    XlsxRow *rows;
    int n_rows;
} XlsxSheet;

typedef struct {
    XlsxSheet *sheets;
    int n_sheets;
} XlsxWorkbook;

/* Loads an .xlsx workbook from memory. Returns NULL and sets *err on failure. */
XlsxWorkbook *xlsx_load(const unsigned char *data, size_t len, char **err);
void xlsx_free(XlsxWorkbook *wb);

#endif