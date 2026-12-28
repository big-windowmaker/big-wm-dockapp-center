/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <gtk/gtk.h>

/* NULL when the catalog cannot be read, after telling the user. */
GtkWidget *window_new(GtkApplication *application);

/* Selects that dockapp of the catalog; it does nothing with it. */
void window_show_dockapp(GtkWidget *window, const char *id);
/* Opens "Add a local dockapp" with that file. */
void window_add_file(GtkWidget *window, const char *path);
