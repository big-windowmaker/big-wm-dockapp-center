/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "source.h"

#include <glib/gi18n.h>
#include <string.h>

#include "files.h"

/* dockapp-install's exit status. */
enum { NOT_A_SOURCE = 2, NOT_BUILT = 3, NO_PROGRAM = 4, LACKS_SOMETHING = 5, NOT_DOWNLOADED = 6 };

gboolean source_is_archive(const char *path)
{
	const char *const suffixes[] = {".tar.gz", ".tgz", ".tar.bz2", ".tbz2", ".tbz", ".tar.xz",
					".txz",	   ".tar.zst", ".tar.Z",   ".tar",  ".zip"};
	for (gsize i = 0; i < G_N_ELEMENTS(suffixes); i++)
		if (g_str_has_suffix(path, suffixes[i]))
			return strstr(path, ".pkg.tar") == NULL;
	return FALSE;
}

static char *parent_directory(void)
{
	return g_build_filename(g_get_user_data_dir(), "big-wm", "dockapps", NULL);
}

char *source_directory(const char *id)
{
	g_autofree char *parent = parent_directory();
	return g_build_filename(parent, id, NULL);
}

char *source_directory_of(const char *program)
{
	g_autofree char *parent = parent_directory();
	gsize length = strlen(parent);
	if (!g_str_has_prefix(program, parent) || program[length] != '/')
		return NULL;
	const char *id = program + length + 1;
	g_autofree char *name = g_strndup(id, strcspn(id, "/"));
	return g_build_filename(parent, name, NULL);
}

void source_remove(const char *id)
{
	g_autofree char *directory = source_directory(id);
	files_remove_tree(directory);
}

void source_build_free(SourceBuild *build)
{
	if (!build)
		return;
	g_strfreev(build->programs);
	g_strfreev(build->packages);
	g_free(build);
}

char *source_log_path(void)
{
	return g_build_filename(g_get_user_cache_dir(), "big-wm-dockapp-build.log", NULL);
}

/* The values of the "key<TAB>value" lines with that key. */
static char **values_of(const char *output, const char *key)
{
	g_autoptr(GStrvBuilder) values = g_strv_builder_new();
	g_auto(GStrv) lines = g_strsplit(output, "\n", -1);
	gsize length = strlen(key);
	for (char **line = lines; *line; line++)
		if (g_str_has_prefix(*line, key) && (*line)[length] == '\t')
			g_strv_builder_add(values, *line + length + 1);
	return g_strv_builder_end(values);
}

static GError *build_error(int status, const char *output)
{
	g_auto(GStrv) missing = values_of(output, "missing");
	if (status == NOT_DOWNLOADED)
		return g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
					   _("Its source could not be downloaded. Check the network and try again."));
	if (status == NOT_A_SOURCE)
		return g_error_new_literal(G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
					   _("This archive could not be opened."));
	if (status == NO_PROGRAM)
		return g_error_new_literal(G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
					   _("There is no program in it: it can be a library or a theme."));
	if (status == LACKS_SOMETHING && *missing) {
		g_autofree char *names = g_strjoinv(", ", missing);
		return g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
				   _("It was written for something that is no longer there: %s"), names);
	}
	return g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED,
				   _("It did not build: its code is too old for this system, or needs changes."));
}

static void on_built(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GTask) task = data;
	g_application_release(g_application_get_default());
	g_autofree char *output = NULL, *log = NULL;
	GError *error = NULL;
	if (!g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), result, &output, &log, &error)) {
		g_task_return_error(task, error);
		return;
	}
	if (!g_subprocess_get_successful(G_SUBPROCESS(source))) {
		g_autofree char *path = source_log_path();
		g_file_set_contents(path, log, -1, NULL);
		int status = g_subprocess_get_if_exited(G_SUBPROCESS(source)) ?
				     g_subprocess_get_exit_status(G_SUBPROCESS(source)) :
				     NOT_BUILT;
		g_task_return_error(task, build_error(status, output));
		return;
	}
	SourceBuild *build = g_new0(SourceBuild, 1);
	build->programs = values_of(output, "program");
	build->packages = values_of(output, "package");
	g_task_return_pointer(task, build, (GDestroyNotify)source_build_free);
}

void source_build_async(const char *id, const char *const *addresses, const char *sha256, const char *subdirectory,
			GAsyncReadyCallback callback, gpointer data)
{
	GTask *task = g_task_new(NULL, NULL, callback, data);
	GError *error = NULL;
	g_autofree char *directory = source_directory(id);
	g_autoptr(GPtrArray) argv = g_ptr_array_new();
	g_ptr_array_add(argv, (gpointer)(g_getenv("DOCKAPP_CENTER_INSTALL_SOURCE") ?: INSTALL_SOURCE));
	g_ptr_array_add(argv, directory);
	g_ptr_array_add(argv, (gpointer)(subdirectory ?: ""));
	g_ptr_array_add(argv, (gpointer)(sha256 ?: ""));
	for (; *addresses; addresses++)
		g_ptr_array_add(argv, (gpointer)*addresses);
	g_ptr_array_add(argv, NULL);
	g_autoptr(GSubprocess) process = g_subprocess_newv(
		(const char *const *)argv->pdata, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
	if (!process) {
		g_task_return_error(task, error);
		g_object_unref(task);
		return;
	}
	/* Its window may close first, and the files still have to go. */
	g_application_hold(g_application_get_default());
	g_subprocess_communicate_utf8_async(process, NULL, NULL, on_built, task);
}

SourceBuild *source_build_finish(GAsyncResult *result, GError **error)
{
	return g_task_propagate_pointer(G_TASK(result), error);
}
