#ifndef QS_GUI_H
#define QS_GUI_H

#include "bank.h"

/* Run the native Win32 desktop UI. Returns 0 when the user closes the window. */
int gui_run(AppCore *app);

#endif