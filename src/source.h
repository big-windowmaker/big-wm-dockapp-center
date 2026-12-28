/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dockapps built from their source, for this user only: each in a directory of
 * its own, below ~/.local/share/big-wm/dockapps. */
#pragma once

#include <gio/gio.h>

/* A .tar.gz, .zip and the like, by its name. */
gboolean source_is_archive(const char *path);

/* Where the dockapp with that id goes. */
char *source_directory(const char *id);
/* The one of those directories that a program is in, or NULL. */
char *source_directory_of(const char *program);
/* What its tile looks like, as last seen: apart from what the build can write. */
char *source_picture(const char *id);
void source_remove(const char *id);

typedef struct {
	char **programs; /* paths, the likeliest dockapp first */
	char **packages; /* they need these to run, and this computer lacks them */
} SourceBuild;

void source_build_free(SourceBuild *build);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(SourceBuild, source_build_free)

/* Downloads if needed, builds in a sandbox and puts the result in
 * source_directory(id). addresses: a file, or where to download it from, in
 * order of preference; sha256 and subdirectory: of the archive, or NULL. What
 * the directory had stays there if this fails or is cancelled. */
void source_build_async(const char *id, const char *const *addresses, const char *sha256, const char *subdirectory,
			GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
SourceBuild *source_build_finish(GAsyncResult *result, GError **error);

/* What the last build wrote. */
char *source_log_path(void);
