/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <gtk/gtk.h>

/* NULL when the catalog cannot be read, after telling the user. */
GtkWidget *window_new(GtkApplication *application);
