/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "Add a local dockapp": a program, its source, a descriptor or a package file
 * the user already has. Nothing of it runs here; a source is built in a sandbox. */
#pragma once

#include <gtk/gtk.h>

#include "catalog.h"

/* id: the entry made from it, or NULL when the user gave up. */
typedef void (*LocalDone)(const char *id, gpointer data);

/* path: the file to start with, or NULL. */
void local_show_dialog(GtkWindow *parent, Catalog *catalog, const char *path, LocalDone done, gpointer data);
