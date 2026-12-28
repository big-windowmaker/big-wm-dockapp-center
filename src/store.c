/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"

#include <glib/gstdio.h>

static char *config_path(const char *name)
{
	return g_build_filename(g_get_user_config_dir(), "big-wm", name, NULL);
}

char *store_catalog_path(void)
{
	return config_path("dockapps.ini");
}

/* NULL when the file is there and cannot be read: it is not replaced. */
static GKeyFile *load(const char *path, GError **error)
{
	g_autoptr(GKeyFile) file = g_key_file_new();
	GError *failure = NULL;
	if (!g_key_file_load_from_file(file, path, G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS, &failure)) {
		if (!g_error_matches(failure, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
			g_propagate_error(error, failure);
			return NULL;
		}
		g_error_free(failure);
	}
	return g_steal_pointer(&file);
}

static gboolean save(GKeyFile *file, const char *path, GError **error)
{
	g_autofree char *directory = g_path_get_dirname(path);
	g_mkdir_with_parents(directory, 0700);
	gsize length;
	g_autofree char *contents = g_key_file_to_data(file, &length, NULL);
	return g_file_set_contents(path, contents, (gssize)length, error);
}

/* contents NULL: there is no such file yet. */
static gboolean read_text(const char *path, char **contents, GError **error)
{
	GError *failure = NULL;
	if (g_file_get_contents(path, contents, NULL, &failure))
		return TRUE;
	if (!g_error_matches(failure, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
		g_propagate_error(error, failure);
		return FALSE;
	}
	g_error_free(failure);
	return TRUE;
}

GHashTable *store_load_favorites(GError **error)
{
	g_autofree char *path = config_path("dockapp-favorites");
	g_autofree char *contents = NULL;
	if (!read_text(path, &contents, error))
		return NULL;
	GHashTable *favorites = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	g_auto(GStrv) ids = g_strsplit(contents ?: "", "\n", -1);
	for (char **id = ids; *id; id++)
		if (**id)
			g_hash_table_add(favorites, g_strdup(*id));
	return favorites;
}

gboolean store_set_favorite(const char *id, gboolean favorite, GError **error)
{
	g_autofree char *path = config_path("dockapp-favorites");
	g_autofree char *directory = g_path_get_dirname(path);
	g_autoptr(GHashTable) favorites = store_load_favorites(error);
	if (!favorites)
		return FALSE;
	if (favorite)
		g_hash_table_add(favorites, g_strdup(id));
	else
		g_hash_table_remove(favorites, id);
	g_autoptr(GString) contents = g_string_new(NULL);
	GHashTableIter iter;
	gpointer other;
	g_hash_table_iter_init(&iter, favorites);
	while (g_hash_table_iter_next(&iter, &other, NULL))
		g_string_append_printf(contents, "%s\n", (char *)other);
	g_mkdir_with_parents(directory, 0700);
	return g_file_set_contents(path, contents->str, (gssize)contents->len, error);
}

gboolean store_keep_autostart(const char *tile, GError **error)
{
	g_autofree char *path = config_path("dockapps-autolaunch");
	g_autofree char *contents = NULL;
	if (!read_text(path, &contents, error))
		return FALSE;
	g_auto(GStrv) tiles = g_strsplit(contents ?: "", "\n", -1);
	if (g_strv_contains((const char *const *)tiles, tile))
		return TRUE;
	gboolean ends_line = !contents || !*contents || g_str_has_suffix(contents, "\n");
	g_autofree char *list = g_strconcat(contents ?: "", ends_line ? "" : "\n", tile, "\n", NULL);
	g_autofree char *directory = g_path_get_dirname(path);
	g_mkdir_with_parents(directory, 0700);
	return g_file_set_contents(path, list, -1, error);
}

gboolean store_set_boolean(const char *id, const char *key, gboolean value, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return FALSE;
	g_key_file_set_boolean(file, id, key, value);
	return save(file, path, error);
}

gboolean store_set_string(const char *id, const char *key, const char *value, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return FALSE;
	g_key_file_set_string(file, id, key, value);
	return save(file, path, error);
}

gboolean store_set_list(const char *id, const char *key, const char *const *value, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return FALSE;
	if (value)
		g_key_file_set_string_list(file, id, key, value, g_strv_length((char **)value));
	else
		g_key_file_remove_key(file, id, key, NULL);
	return save(file, path, error);
}

/* "local-" and the program's name, in what a group name and a tile's name
 * can hold. */
static char *new_id(const Catalog *catalog, GKeyFile *file, const char *program)
{
	g_autofree char *base = g_path_get_basename(program);
	g_strcanon(base, G_CSET_A_2_Z G_CSET_a_2_z G_CSET_DIGITS "-_", '-');
	for (int i = 1;; i++) {
		char *id = i == 1 ? g_strdup_printf("local-%s", base) : g_strdup_printf("local-%s-%d", base, i);
		if (!catalog_find(catalog, id) && !g_key_file_has_group(file, id))
			return id;
		g_free(id);
	}
}

char *store_new_id(const Catalog *catalog, const char *program, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	return file ? new_id(catalog, file, program) : NULL;
}

gboolean store_install_source(const Dockapp *dockapp, const char *program, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return FALSE;
	g_auto(GStrv) command = g_strdupv(dockapp->command);
	g_set_str(&command[0], program);
	g_key_file_set_string(file, dockapp->id, "Name", dockapp->name);
	g_key_file_set_string_list(file, dockapp->id, "Command", (const char *const *)command, g_strv_length(command));
	const char *sessions[] = {"x11", "xwayland"};
	g_key_file_set_string_list(file, dockapp->id, "Sessions", sessions,
				   dockapp->sessions & SESSION_XWAYLAND ? G_N_ELEMENTS(sessions) : 1);
	if (dockapp->group)
		g_key_file_set_string(file, dockapp->id, "Group", dockapp->group);
	if (dockapp->wm_class) {
		g_key_file_set_string(file, dockapp->id, "Class", dockapp->wm_class);
		g_key_file_set_string(file, dockapp->id, "Instance", dockapp->wm_instance);
	}
	g_key_file_set_boolean(file, dockapp->id, "Trusted", TRUE);
	return save(file, path, error);
}

char *store_add_local(const Catalog *catalog, const char *wanted_id, const LocalDockapp *local, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return NULL;
	g_autofree char *id = wanted_id ? g_strdup(wanted_id) : new_id(catalog, file, local->argv[0]);
	g_key_file_set_string(file, id, "Name", local->name);
	if (local->comment && *local->comment)
		g_key_file_set_string(file, id, "Comment", local->comment);
	g_key_file_set_string_list(file, id, "Command", local->argv, g_strv_length((char **)local->argv));
	const char *sessions[] = {"x11", "xwayland"};
	const char *wayland[] = {"wayland"};
	g_key_file_set_string_list(file, id, "Sessions", local->wayland ? wayland : sessions, local->wayland ? 1 : 2);
	if (local->group)
		g_key_file_set_string(file, id, "Group", local->group);
	if (local->icon)
		g_key_file_set_string(file, id, "Icon", local->icon);
	return save(file, path, error) ? g_steal_pointer(&id) : NULL;
}

gboolean store_forget_local(const char *id, GError **error)
{
	g_autofree char *path = store_catalog_path();
	g_autoptr(GKeyFile) file = load(path, error);
	if (!file)
		return FALSE;
	g_key_file_remove_group(file, id, NULL);
	return save(file, path, error);
}
