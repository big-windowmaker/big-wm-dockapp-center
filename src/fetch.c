/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "fetch.h"

#include <glib/gstdio.h>
#include <string.h>

#include "files.h"

static char *make_directory(GError **error)
{
	g_autofree char *parent = g_build_filename(g_get_user_cache_dir(), "big-wm-dockapp-center", NULL);
	/* One Center runs at a time: what is there was left by one that crashed. */
	files_remove_tree(parent);
	g_autofree char *directory = g_build_filename(parent, "XXXXXX", NULL);
	g_mkdir_with_parents(parent, 0700);
	if (!g_mkdtemp(directory)) {
		int code = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(code), "%s: %s", parent, g_strerror(code));
		return NULL;
	}
	return g_steal_pointer(&directory);
}

static void on_cancelled(GCancellable *cancellable, gpointer process)
{
	g_subprocess_force_exit(process);
}

/* Every process that wrote in the directory is gone by now, cancelled or not:
 * they hold the pipe that ended. */
static void on_done(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GTask) task = data;
	g_application_release(g_application_get_default());
	GSubprocess *process = G_SUBPROCESS(source);
	const char *directory = g_task_get_task_data(task);
	g_autofree char *errors = NULL;
	GError *error = NULL;
	gboolean finished = g_subprocess_communicate_utf8_finish(process, result, NULL, &errors, &error);
	if (finished && g_subprocess_get_successful(process) &&
	    !g_cancellable_is_cancelled(g_task_get_cancellable(task))) {
		g_task_return_pointer(task, g_strdup(directory), g_free);
		return;
	}
	files_remove_tree(directory);
	if (finished) {
		/* pacman says why in its last line. */
		g_strchomp(errors);
		const char *last = strrchr(errors, '\n');
		error = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_FAILED, last ? last + 1 : errors);
	}
	g_task_return_error(task, error);
}

void fetch_async(const char *package, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
	GTask *task = g_task_new(NULL, cancellable, callback, data);
	GError *error = NULL;
	char *directory = make_directory(&error);
	if (!directory) {
		g_task_return_error(task, error);
		g_object_unref(task);
		return;
	}
	g_task_set_task_data(task, directory, g_free);
	/* pacman wants to be root: it is, in a namespace that can write only
	 * there and ends with this process. */
	const char *argv[] = {"bwrap", "--unshare-user", "--uid", "0", "--gid", "0", "--unshare-pid", "--die-with-parent",
			      "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--bind", directory, directory,
			      g_getenv("DOCKAPP_CENTER_FETCH") ?: FETCH_PACKAGE, package, directory, NULL};
	g_autoptr(GSubprocess) process = g_subprocess_newv(
		argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE, &error);
	if (!process) {
		files_remove_tree(directory);
		g_task_return_error(task, error);
		g_object_unref(task);
		return;
	}
	g_cancellable_connect(cancellable, G_CALLBACK(on_cancelled), g_object_ref(process), g_object_unref);
	/* Its window may close first, and on_done still has the files to delete. */
	g_application_hold(g_application_get_default());
	g_subprocess_communicate_utf8_async(process, NULL, NULL, on_done, task);
}

char *fetch_finish(GAsyncResult *result, GError **error)
{
	return g_task_propagate_pointer(G_TASK(result), error);
}
