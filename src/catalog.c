/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "catalog.h"

#include <string.h>

static void dockapp_free(gpointer data)
{
	Dockapp *dockapp = data;
	g_free(dockapp->id);
	g_free(dockapp->product);
	g_free(dockapp->name);
	g_free(dockapp->comment);
	g_free(dockapp->group);
	g_free(dockapp->package);
	g_free(dockapp->license);
	g_free(dockapp->homepage);
	g_strfreev(dockapp->authors);
	g_strfreev(dockapp->requires);
	g_free(dockapp->program);
	g_strfreev(dockapp->command);
	g_strfreev(dockapp->command_xwayland);
	g_strfreev(dockapp->command_configured);
	g_strfreev(dockapp->command_override);
	g_free(dockapp->wayland_reason);
	g_free(dockapp->wm_class);
	g_free(dockapp->wm_instance);
	for (int i = 0; i < DOCKAPP_OPTIONS; i++) {
		g_free(dockapp->options[i].flag);
		g_free(dockapp->options[i].name);
		g_free(dockapp->options[i].pattern);
	}
	g_free(dockapp->config_file);
	g_free(dockapp->config_template);
	g_strfreev(dockapp->configure);
	g_free(dockapp->preview_note);
	g_free(dockapp->preview_demo);
	g_free(dockapp->preview_home);
	g_strfreev(dockapp->preview_command);
	g_free(dockapp->icon);
	g_strfreev(dockapp->source);
	g_free(dockapp->sha256);
	g_free(dockapp->subdirectory);
	g_free(dockapp->version);
	g_strfreev(dockapp->needs);
	g_free(dockapp->search);
	g_free(dockapp);
}

static void group_free(gpointer data)
{
	DockappGroup *group = data;
	g_free(group->id);
	g_free(group->name);
	g_free(group);
}

char *catalog_fold(const char *text)
{
	g_autofree char *decomposed = g_utf8_normalize(text, -1, G_NORMALIZE_ALL);
	if (!decomposed)
		return g_strdup("");
	GString *plain = g_string_new(NULL);
	for (const char *p = decomposed; *p; p = g_utf8_next_char(p))
		if (!g_unichar_ismark(g_utf8_get_char(p)))
			g_string_append_unichar(plain, g_utf8_get_char(p));
	char *folded = g_utf8_casefold(plain->str, -1);
	g_string_free(plain, TRUE);
	return folded;
}

gboolean dockapp_matches(const Dockapp *dockapp, char *const *folded_words)
{
	for (; *folded_words; folded_words++)
		if (!strstr(dockapp->search, *folded_words))
			return FALSE;
	return TRUE;
}

static char *get_string(GKeyFile *file, const char *id, const char *key)
{
	return g_key_file_get_string(file, id, key, NULL);
}

static char *get_text(GKeyFile *file, const char *id, const char *key)
{
	return g_key_file_get_locale_string(file, id, key, NULL, NULL);
}

static char **get_list(GKeyFile *file, const char *id, const char *key)
{
	char **list = g_key_file_get_string_list(file, id, key, NULL, NULL);
	if (list && !*list)
		g_clear_pointer(&list, g_strfreev);
	return list;
}

static SessionKinds read_sessions(GKeyFile *file, const char *id)
{
	g_auto(GStrv) names = get_list(file, id, "Sessions");
	SessionKinds sessions = 0;
	for (char **name = names; name && *name; name++) {
		if (g_str_equal(*name, "x11"))
			sessions |= SESSION_X11;
		else if (g_str_equal(*name, "xwayland"))
			sessions |= SESSION_XWAYLAND;
		else if (g_str_equal(*name, "wayland"))
			sessions |= SESSION_WAYLAND;
	}
	return sessions;
}

static PreviewMode read_preview(GKeyFile *file, const char *id)
{
	g_autofree char *mode = get_string(file, id, "Preview");
	if (g_strcmp0(mode, "image") == 0)
		return PREVIEW_IMAGE;
	return g_strcmp0(mode, "demo") == 0 ? PREVIEW_DEMO : PREVIEW_LIVE;
}

/* NULL when the group lacks what a dockapp needs. */
static Dockapp *read_dockapp(GKeyFile *file, const char *id)
{
	Dockapp *dockapp = g_new0(Dockapp, 1);
	dockapp->id = g_strdup(id);
	dockapp->name = get_text(file, id, "Name");
	dockapp->command = get_list(file, id, "Command");
	dockapp->sessions = read_sessions(file, id);
	dockapp->source = get_list(file, id, "Source");
	/* Programs from everywhere, known by what they are called. */
	if (!dockapp->name && dockapp->source && dockapp->command)
		dockapp->name = g_strdup(dockapp->command[0]);
	if (!dockapp->name || !dockapp->command || !dockapp->sessions) {
		dockapp_free(dockapp);
		return NULL;
	}
	dockapp->product = get_string(file, id, "Product") ?: g_strdup(id);
	dockapp->comment = get_text(file, id, "Comment");
	dockapp->group = get_string(file, id, "Group");
	dockapp->package = get_string(file, id, "Package");
	dockapp->license = get_string(file, id, "License");
	dockapp->homepage = get_string(file, id, "Homepage");
	dockapp->authors = get_list(file, id, "Authors");
	dockapp->requires = get_list(file, id, "Requires");
	dockapp->program = get_string(file, id, "Program") ?: g_strdup(dockapp->command[0]);
	dockapp->command_xwayland = get_list(file, id, "CommandXwayland");
	dockapp->command_configured = get_list(file, id, "CommandConfigured");
	dockapp->wayland_reason = get_text(file, id, "WaylandReason");
	dockapp->wm_class = get_string(file, id, "Class");
	dockapp->wm_instance = get_string(file, id, "Instance");
	if (dockapp->wm_class && !dockapp->wm_instance)
		dockapp->wm_instance = g_strndup(dockapp->wm_class, strcspn(dockapp->wm_class, "."));
	dockapp->multiple = g_key_file_get_boolean(file, id, "Multiple", NULL);
	dockapp->essential = g_key_file_get_boolean(file, id, "Essential", NULL);
	for (int i = 0; i < DOCKAPP_OPTIONS; i++) {
		g_autofree char *flag = g_strdup_printf("Option%d", i + 1);
		g_autofree char *name = g_strconcat(flag, "Name", NULL);
		g_autofree char *pattern = g_strconcat(flag, "Pattern", NULL);
		dockapp->options[i].flag = get_string(file, id, flag);
		dockapp->options[i].name = get_text(file, id, name);
		dockapp->options[i].pattern = get_string(file, id, pattern);
	}
	dockapp->config_file = get_string(file, id, "ConfigFile");
	dockapp->config_template = get_string(file, id, "ConfigTemplate");
	dockapp->configure = get_list(file, id, "Configure");
	dockapp->preview = read_preview(file, id);
	dockapp->preview_note = get_text(file, id, "PreviewNote");
	dockapp->preview_demo = get_string(file, id, "PreviewDemo");
	dockapp->preview_home = get_string(file, id, "PreviewHome");
	dockapp->preview_command = get_list(file, id, "PreviewCommand");
	dockapp->icon = get_string(file, id, "Icon");
	/* Nobody tried two of each, and nothing says they cannot be. */
	dockapp->multiple |= dockapp->source && !g_key_file_has_key(file, id, "Multiple", NULL);
	dockapp->sha256 = get_string(file, id, "Sha256");
	dockapp->subdirectory = get_string(file, id, "Subdirectory");
	dockapp->version = get_string(file, id, "Version");
	dockapp->needs = get_list(file, id, "Needs");
	dockapp->autostart = TRUE;

	g_autofree char *keywords = get_text(file, id, "Keywords");
	g_autofree char *words = g_strjoin(" ", dockapp->name, dockapp->comment ?: "", id, dockapp->program,
					   dockapp->package ?: "", keywords ?: "", NULL);
	dockapp->search = catalog_fold(words);
	return dockapp;
}

/* What is known of one of sources.ini once it is built here. */
static void read_installed_source(Dockapp *dockapp, GKeyFile *file)
{
	if (dockapp->command_override)
		g_set_str(&dockapp->program, dockapp->command_override[0]);
	if (dockapp->wm_class)
		return;
	dockapp->wm_class = get_string(file, dockapp->id, "Class");
	dockapp->wm_instance = get_string(file, dockapp->id, "Instance") ?:
			       dockapp->wm_class ? g_strndup(dockapp->wm_class, strcspn(dockapp->wm_class, ".")) :
						   NULL;
}

static void apply_user_file(Catalog *catalog, GKeyFile *file)
{
	g_auto(GStrv) ids = g_key_file_get_groups(file, NULL);
	for (char **id = ids; *id; id++) {
		Dockapp *dockapp = catalog_find(catalog, *id);
		if (!dockapp) {
			dockapp = read_dockapp(file, *id);
			if (!dockapp)
				continue;
			dockapp->local = TRUE;
			dockapp->multiple = TRUE;
			dockapp->trusted = g_key_file_get_boolean(file, *id, "Trusted", NULL);
			g_ptr_array_add(catalog->dockapps, dockapp);
		} else {
			dockapp->command_override = get_list(file, *id, "Command");
			if (dockapp->source)
				read_installed_source(dockapp, file);
		}
		if (g_key_file_has_key(file, *id, "Autostart", NULL))
			dockapp->autostart = g_key_file_get_boolean(file, *id, "Autostart", NULL);
	}
}

static void read_dockapps(Catalog *catalog, GKeyFile *file, const char *path)
{
	g_auto(GStrv) ids = g_key_file_get_groups(file, NULL);
	for (char **id = ids; *id; id++) {
		if (g_str_equal(*id, "Catalog") || g_str_has_prefix(*id, "Group "))
			continue;
		Dockapp *dockapp = read_dockapp(file, *id);
		if (dockapp)
			g_ptr_array_add(catalog->dockapps, dockapp);
		else
			g_warning("%s: [%s] is incomplete", path, *id);
	}
}

/* Without it the packaged ones are all there is. */
static void read_sources(Catalog *catalog, const char *catalog_path)
{
	g_autofree char *directory = g_path_get_dirname(catalog_path);
	g_autofree char *path = g_build_filename(directory, "sources.ini", NULL);
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_autoptr(GError) error = NULL;
	if (g_key_file_load_from_file(file, path, G_KEY_FILE_KEEP_TRANSLATIONS, &error))
		read_dockapps(catalog, file, path);
	else if (!g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
		g_warning("%s: %s", path, error->message);
}

Catalog *catalog_load(const char *path, const char *user_path, char **warning, GError **error)
{
	g_autoptr(GKeyFile) file = g_key_file_new();
	if (!g_key_file_load_from_file(file, path, G_KEY_FILE_KEEP_TRANSLATIONS, error))
		return NULL;

	Catalog *catalog = g_rc_box_new0(Catalog);
	catalog->dockapps = g_ptr_array_new_with_free_func(dockapp_free);
	catalog->groups = g_ptr_array_new_with_free_func(group_free);
	g_auto(GStrv) groups = get_list(file, "Catalog", "Groups");
	for (char **id = groups; id && *id; id++) {
		g_autofree char *section = g_strconcat("Group ", *id, NULL);
		DockappGroup *group = g_new0(DockappGroup, 1);
		group->id = g_strdup(*id);
		group->name = get_text(file, section, "Name") ?: g_strdup(*id);
		g_ptr_array_add(catalog->groups, group);
	}
	read_dockapps(catalog, file, path);
	read_sources(catalog, path);

	g_autoptr(GKeyFile) user = g_key_file_new();
	g_autoptr(GError) user_error = NULL;
	if (g_key_file_load_from_file(user, user_path, G_KEY_FILE_KEEP_TRANSLATIONS, &user_error))
		apply_user_file(catalog, user);
	else if (!g_error_matches(user_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
		*warning = g_strdup_printf("%s: %s", user_path, user_error->message);
	return catalog;
}

Catalog *catalog_ref(Catalog *catalog)
{
	return g_rc_box_acquire(catalog);
}

static void catalog_clear(gpointer data)
{
	Catalog *catalog = data;
	g_ptr_array_unref(catalog->dockapps);
	g_ptr_array_unref(catalog->groups);
}

void catalog_unref(Catalog *catalog)
{
	if (catalog)
		g_rc_box_release_full(catalog, catalog_clear);
}

Dockapp *catalog_find(const Catalog *catalog, const char *id)
{
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		Dockapp *dockapp = catalog->dockapps->pdata[i];
		if (g_str_equal(dockapp->id, id))
			return dockapp;
	}
	return NULL;
}

char **dockapp_command(const Dockapp *dockapp, gboolean wayland)
{
	if (dockapp->command_override)
		return dockapp->command_override;
	if (dockapp->command_configured && dockapp->config_file) {
		g_autofree char *path = g_build_filename(g_get_home_dir(), dockapp->config_file, NULL);
		if (g_file_test(path, G_FILE_TEST_EXISTS))
			return dockapp->command_configured;
	}
	return wayland && dockapp->command_xwayland ? dockapp->command_xwayland : dockapp->command;
}

char *command_text(const char *const *argv)
{
	GString *text = g_string_new(NULL);
	for (; *argv; argv++) {
		g_autofree char *word = strpbrk(*argv, " \t\n\"'\\#") || !**argv ? g_shell_quote(*argv) : g_strdup(*argv);
		g_string_append_printf(text, "%s%s", text->len ? " " : "", word);
	}
	return g_string_free(text, FALSE);
}

char *dockapp_tile_name(const Dockapp *dockapp)
{
	if (dockapp->wm_instance)
		return g_strdup(dockapp->wm_instance);
	return dockapp->sessions & SESSION_WAYLAND ? g_path_get_basename(dockapp->program) : NULL;
}
