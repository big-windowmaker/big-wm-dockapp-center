/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "packages.h"

#include <glib/gi18n.h>
#include <string.h>

/* A transaction writes one directory for each package. */
#define SETTLE_MS 400

struct _Packages {
	GHashTable *installed; /* name: version-release */
	GFileMonitor *monitor;
	guint settle;
	void (*changed)(gpointer);
	gpointer data;
};

static const char *database(void)
{
	return g_getenv("DOCKAPP_CENTER_PACMAN_DB") ?: "/var/lib/pacman/local";
}

/* Each installed package is a directory named NAME-VERSION-RELEASE. */
void packages_reload(Packages *packages)
{
	g_autoptr(GError) error = NULL;
	g_autoptr(GDir) dir = g_dir_open(database(), 0, &error);
	/* Not read is not uninstalled: what was known stays. */
	if (!dir) {
		g_warning("%s", error->message);
		return;
	}
	g_hash_table_remove_all(packages->installed);
	const char *entry;
	while ((entry = g_dir_read_name(dir))) {
		char *name = g_strdup(entry);
		char *release = strrchr(name, '-');
		char *version = release ? g_strrstr_len(name, release - name, "-") : NULL;
		if (!version) {
			g_free(name);
			continue;
		}
		*version = '\0';
		/* An interrupted transaction can leave two of one package; the
		 * version goes away with the name it is stored in. */
		g_hash_table_replace(packages->installed, name, version + 1);
	}
}

static gboolean on_settled(gpointer data)
{
	Packages *packages = data;
	packages->settle = 0;
	packages_reload(packages);
	packages->changed(packages->data);
	return G_SOURCE_REMOVE;
}

static void on_database_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event,
				gpointer data)
{
	Packages *packages = data;
	g_clear_handle_id(&packages->settle, g_source_remove);
	packages->settle = g_timeout_add(SETTLE_MS, on_settled, packages);
}

Packages *packages_new(void (*changed)(gpointer), gpointer data)
{
	Packages *packages = g_new0(Packages, 1);
	packages->changed = changed;
	packages->data = data;
	/* The version lives in the same allocation as the name. */
	packages->installed = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	g_autoptr(GFile) file = g_file_new_for_path(database());
	packages->monitor = g_file_monitor_directory(file, G_FILE_MONITOR_NONE, NULL, NULL);
	if (packages->monitor)
		g_signal_connect(packages->monitor, "changed", G_CALLBACK(on_database_changed), packages);
	packages_reload(packages);
	return packages;
}

void packages_free(Packages *packages)
{
	if (!packages)
		return;
	g_clear_handle_id(&packages->settle, g_source_remove);
	g_clear_object(&packages->monitor);
	g_hash_table_unref(packages->installed);
	g_free(packages);
}

const char *packages_version(const Packages *packages, const char *name)
{
	return name ? g_hash_table_lookup(packages->installed, name) : NULL;
}

void package_details_free(PackageDetails *details)
{
	if (!details)
		return;
	g_free(details->version);
	g_free(details->repository);
	g_free(details->installed_size);
	g_free(details->download_size);
	g_free(details->packager);
	g_free(details->depends);
	g_free(details->required_by);
	g_free(details);
}

/* "Field    : value" lines; only the first package of the output. */
static PackageDetails *parse_details(const char *output)
{
	PackageDetails *details = g_new0(PackageDetails, 1);
	const struct {
		const char *field;
		char **value;
	} fields[] = {
		{"Version", &details->version},		      {"Repository", &details->repository},
		{"Installed Size", &details->installed_size}, {"Download Size", &details->download_size},
		{"Packager", &details->packager},	      {"Depends On", &details->depends},
		{"Required By", &details->required_by},
	};
	g_auto(GStrv) lines = g_strsplit(output, "\n", -1);
	for (char **line = lines; *line && **line; line++) {
		const char *colon = strstr(*line, " : ");
		if (!colon)
			continue;
		g_autofree char *field = g_strndup(*line, (gsize)(colon - *line));
		g_strchomp(field);
		for (gsize i = 0; i < G_N_ELEMENTS(fields); i++)
			if (g_str_equal(field, fields[i].field) && !*fields[i].value && !g_str_equal(colon + 3, "None"))
				*fields[i].value = g_strdup(colon + 3);
	}
	return details;
}

static void on_query_output(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GTask) task = data;
	GError *error = NULL;
	g_autofree char *output = NULL, *errors = NULL;
	if (!g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), result, &output, &errors, &error)) {
		g_task_return_error(task, error);
	} else if (*output || strstr(errors, "was not found")) {
		g_task_return_pointer(task, *output ? parse_details(output) : NULL,
				      (GDestroyNotify)package_details_free);
	} else {
		g_strchomp(errors);
		g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", errors);
	}
}

void packages_query_async(const Packages *packages, const char *name, GCancellable *cancellable,
			  GAsyncReadyCallback callback, gpointer data)
{
	GTask *task = g_task_new(NULL, cancellable, callback, data);
	GError *error = NULL;
	g_autoptr(GSubprocessLauncher) launcher =
		g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
	g_subprocess_launcher_setenv(launcher, "LC_ALL", "C", TRUE);
	g_autoptr(GSubprocess) process = g_subprocess_launcher_spawn(
		launcher, &error, "pacman", packages_version(packages, name) ? "-Qi" : "-Si", "--", name, NULL);
	if (!process) {
		g_task_return_error(task, error);
		g_object_unref(task);
		return;
	}
	g_subprocess_communicate_utf8_async(process, NULL, cancellable, on_query_output, task);
}

PackageDetails *packages_query_finish(GAsyncResult *result, GError **error)
{
	return g_task_propagate_pointer(G_TASK(result), error);
}

static void on_change_done(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GTask) task = data;
	g_subprocess_wait_finish(G_SUBPROCESS(source), result, NULL);
	g_task_return_pointer(task, NULL, NULL);
}

void packages_change_async(const char *const *targets, gboolean remove, GCancellable *cancellable,
			   GAsyncReadyCallback callback, gpointer data)
{
	GTask *task = g_task_new(NULL, cancellable, callback, data);
	const char *installer = g_getenv("DOCKAPP_CENTER_INSTALLER") ?: "pamac-installer";
	g_autoptr(GPtrArray) argv = g_ptr_array_new();
	g_ptr_array_add(argv, (gpointer)installer);
	if (remove)
		g_ptr_array_add(argv, (gpointer)"--remove");
	for (; *targets; targets++)
		g_ptr_array_add(argv, (gpointer)*targets);
	g_ptr_array_add(argv, NULL);
	g_autoptr(GSubprocess) process =
		g_subprocess_newv((const char *const *)argv->pdata, G_SUBPROCESS_FLAGS_NONE, NULL);
	if (!process) {
		g_task_return_pointer(task,
				      g_strdup(_("The package installer (pamac-installer, of pamac-gtk) is missing.")),
				      g_free);
		g_object_unref(task);
		return;
	}
	g_subprocess_wait_async(process, cancellable, on_change_done, task);
}

char *packages_change_finish(GAsyncResult *result)
{
	return g_task_propagate_pointer(G_TASK(result), NULL);
}
