/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "Add a local dockapp": a program, a descriptor or a package file the user
 * already has. Nothing of it runs here. */
#pragma once

#include <gtk/gtk.h>

#include "catalog.h"

/* id: the entry made from it, or NULL when the user gave up. */
typedef void (*LocalDone)(const char *id, gpointer data);

void local_show_dialog(GtkWindow *parent, const Catalog *catalog, LocalDone done, gpointer data);
