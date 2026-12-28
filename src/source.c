/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "source.h"

#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>

#include "files.h"

/* dockapp-install's exit status. */
enum {
	NOT_A_SOURCE = 2,
	NOT_BUILT,
	NO_PROGRAM,
	LACKS_SOMETHING,
	NOT_DOWNLOADED,
	NOT_THE_SAME,
	NO_COMPILER,
	TOO_LONG,
};

/* One at a time: two can be of the same dockapp. */
static gboolean building;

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

char *source_picture(const char *id)
{
	g_autofree char *name = g_strconcat(id, ".png", NULL);
	return g_build_filename(g_get_user_data_dir(), "big-wm", "dockapp-pictures", name, NULL);
}

void source_remove(const char *id)
{
	g_autofree char *directory = source_directory(id);
	files_remove_tree(directory);
	g_autofree char *picture = source_picture(id);
	g_unlink(picture);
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
	const char *reason;
	GIOErrorEnum code = G_IO_ERROR_FAILED;
	switch (status) {
	case NOT_A_SOURCE:
		reason = _("This archive could not be opened.");
		break;
	case NOT_BUILT:
		reason = _("It did not build: its code is too old for this system, or needs changes.");
		break;
	case NO_PROGRAM:
		reason = _("There is no program in it: it can be a library or a theme.");
		break;
	case LACKS_SOMETHING: {
		g_autofree char *names = g_strjoinv(", ", missing);
		return g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
				   _("It was written for something that is no longer there: %s"), names);
	}
	case NOT_DOWNLOADED:
		code = G_IO_ERROR_NOT_FOUND;
		reason = _("Its source could not be downloaded. Check the network and try again.");
		break;
	case NOT_THE_SAME:
		code = G_IO_ERROR_NOT_FOUND;
		reason = _("What is at its address now is not the source that was tested. It was not used.");
		break;
	case NO_COMPILER:
		reason = _("The compiler or a library it needs could not be downloaded. Check the network, or update "
			   "the system, and try again.");
		break;
	case TOO_LONG:
		reason = _("It took more than 15 minutes to build, and was stopped.");
		break;
	default:
		reason = _("The build stopped before its end.");
	}
	return g_error_new_literal(G_IO_ERROR, code, reason);
}

static void on_built(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GTask) task = data;
	GSubprocess *process = G_SUBPROCESS(source);
	building = FALSE;
	g_application_release(g_application_get_default());
	g_autoptr(GBytes) bytes = NULL;
	GError *error = NULL;
	if (!g_subprocess_communicate_finish(process, result, &bytes, NULL, &error)) {
		g_task_return_error(task, error);
		return;
	}
	/* Names of files, which are of any encoding. */
	g_autofree char *output = g_utf8_make_valid(g_bytes_get_data(bytes, NULL) ?: "", (gssize)g_bytes_get_size(bytes));
	if (!g_subprocess_get_successful(process)) {
		if (!g_task_return_error_if_cancelled(task))
			g_task_return_error(task, build_error(g_subprocess_get_if_exited(process) ?
								      g_subprocess_get_exit_status(process) :
								      -1,
							      output));
		return;
	}
	SourceBuild *build = g_new0(SourceBuild, 1);
	build->programs = values_of(output, "program");
	build->packages = values_of(output, "package");
	g_task_return_pointer(task, build, (GDestroyNotify)source_build_free);
}

/* It puts back what was there before it ends. */
static void on_cancelled(GCancellable *cancellable, gpointer process)
{
	g_subprocess_send_signal(process, SIGTERM);
}

void source_build_async(const char *id, const char *const *addresses, const char *sha256, const char *subdirectory,
			GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
	GTask *task = g_task_new(NULL, cancellable, callback, data);
	/* Cancelled too late is done, and its files are the caller's. */
	g_task_set_check_cancellable(task, FALSE);
	if (building) {
		g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_BUSY, "%s",
					_("Another dockapp is being built. Wait for it to end."));
		g_object_unref(task);
		return;
	}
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
	g_autofree char *log = source_log_path();
	g_mkdir_with_parents(g_get_user_cache_dir(), 0700);
	g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE);
	g_subprocess_launcher_set_stderr_file_path(launcher, log);
	g_autoptr(GSubprocess) process =
		g_subprocess_launcher_spawnv(launcher, (const char *const *)argv->pdata, &error);
	if (!process) {
		g_task_return_error(task, error);
		g_object_unref(task);
		return;
	}
	building = TRUE;
	if (cancellable)
		g_cancellable_connect(cancellable, G_CALLBACK(on_cancelled), g_object_ref(process), g_object_unref);
	/* Its window may close first, and the files still have to go. */
	g_application_hold(g_application_get_default());
	g_subprocess_communicate_async(process, NULL, NULL, on_built, task);
}

SourceBuild *source_build_finish(GAsyncResult *result, GError **error)
{
	return g_task_propagate_pointer(G_TASK(result), error);
}
