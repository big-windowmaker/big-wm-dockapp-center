/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Downloads a package and what it still needs, checked by pacman, and unpacks
 * them in the user's cache for one preview. Nothing is installed. */
#pragma once

#include <gio/gio.h>

void fetch_async(const char *package, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
/* The directory with the unpacked files; fetch_remove deletes it. */
char *fetch_finish(GAsyncResult *result, GError **error);
void fetch_remove(const char *root);
