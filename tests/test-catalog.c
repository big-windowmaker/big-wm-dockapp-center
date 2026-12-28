/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The catalog that is installed, and the user's file over it.
 * Arguments: the built dockapps.ini, the directory of pictures and the one of
 * demonstrations. */
#include <glib/gstdio.h>

#include "catalog.h"
#include "store.h"

static const char *catalog_path, *picture_dir, *demo_dir;

static Catalog *load(void)
{
	g_autofree char *user = store_catalog_path();
	g_autofree char *warning = NULL;
	g_autoptr(GError) error = NULL;
	Catalog *catalog = catalog_load(catalog_path, user, &warning, &error);
	g_assert_no_error(error);
	g_assert_null(warning);
	return catalog;
}

static void clear_user_file(void)
{
	g_autofree char *path = store_catalog_path();
	g_unlink(path);
}

static gboolean has_group(const Catalog *catalog, const char *id)
{
	for (guint i = 0; i < catalog->groups->len; i++)
		if (g_strcmp0(((DockappGroup *)catalog->groups->pdata[i])->id, id) == 0)
			return TRUE;
	return FALSE;
}

static gboolean product_runs_on_wlmaker(const Catalog *catalog, const char *product)
{
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		if (g_str_equal(dockapp->product, product) && dockapp->sessions & (SESSION_XWAYLAND | SESSION_WAYLAND))
			return TRUE;
	}
	return FALSE;
}

/* An address that names its content, or the content's checksum. */
static void check_source(const Dockapp *dockapp)
{
	for (char **address = dockapp->source; *address; address++) {
		g_assert_true(g_str_has_prefix(*address, "https://") || g_str_has_prefix(*address, "http://"));
		if (!dockapp->sha256)
			g_assert_true(g_regex_match_simple("^https://github\\.com/.+/archive/[0-9a-f]{40}\\.tar\\.gz$",
							   *address, 0, 0));
	}
	if (dockapp->sha256)
		g_assert_true(g_regex_match_simple("^[0-9a-f]{64}$", dockapp->sha256, 0, 0));
	/* A name in PATH, never a place of the machine that made the list. */
	g_assert_null(strchr(dockapp->command[0], '/'));
}

static void test_entries(void)
{
	const char *demos[] = {"audio", "clipboard", "programs", "session", "traffic", "tray", NULL};
	const char *hardware[] = {"battery", "cpufreq", "sensors", "wifi", "camera", NULL};
	clear_user_file();
	Catalog *catalog = load();
	g_assert_cmpuint(catalog->dockapps->len, >, 40);
	g_autoptr(GHashTable) classes = g_hash_table_new(g_str_hash, g_str_equal);
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		g_test_message("%s", dockapp->id);
		g_assert_nonnull(dockapp->comment);
		g_assert_true(!dockapp->package != !dockapp->source);
		if (dockapp->source)
			check_source(dockapp);
		else
			g_assert_nonnull(dockapp->license);
		g_assert_nonnull(dockapp->homepage);
		g_assert_true(has_group(catalog, dockapp->group));
		g_assert_nonnull(catalog_find(catalog, dockapp->product));
		/* What is on the Dock is found by this name. */
		g_autofree char *tile = dockapp_tile_name(dockapp);
		/* Or, of a source, by what its first test says. */
		g_assert_true(tile || dockapp->source);
		if (dockapp->wm_class)
			g_assert_true(g_hash_table_add(classes, dockapp->wm_class));
		if (dockapp->sessions & SESSION_X11 && !dockapp->source)
			g_assert_nonnull(dockapp->wm_class);
		if (!product_runs_on_wlmaker(catalog, dockapp->product))
			g_assert_nonnull(dockapp->wayland_reason);
		if (dockapp->preview != PREVIEW_LIVE)
			g_assert_nonnull(dockapp->preview_note);
		if (dockapp->preview_demo)
			g_assert_true(g_strv_contains(demos, dockapp->preview_demo));
		for (char **name = dockapp->requires; name && *name; name++)
			g_assert_true(g_strv_contains(hardware, *name));
		if (dockapp->preview_home) {
			g_autofree char *home = g_build_filename(demo_dir, "home", dockapp->preview_home, NULL);
			g_assert_true(g_file_test(home, G_FILE_TEST_IS_DIR));
		}
		for (int option = 0; option < DOCKAPP_OPTIONS; option++) {
			const DockappOption *o = &dockapp->options[option];
			if (!o->flag)
				continue;
			g_autoptr(GRegex) pattern = g_regex_new(o->pattern, 0, 0, NULL);
			g_assert_nonnull(pattern);
			g_assert_nonnull(o->name);
		}
		g_autofree char *file = g_strconcat(dockapp->id, ".png", NULL);
		g_autofree char *picture = g_build_filename(picture_dir, file, NULL);
		g_assert_true(g_file_test(picture, G_FILE_TEST_IS_REGULAR));
	}
	catalog_unref(catalog);
}

static gboolean finds(const Dockapp *dockapp, const char *text)
{
	g_autofree char *folded = catalog_fold(text);
	g_auto(GStrv) words = g_strsplit(folded, " ", -1);
	return dockapp_matches(dockapp, words);
}

static void test_search(void)
{
	clear_user_file();
	Catalog *catalog = load();
	const Dockapp *cube = catalog_find(catalog, "wmcube");
	g_assert_true(finds(cube, "CÚBE"));
	g_assert_true(finds(cube, "processor cube"));
	g_assert_true(finds(cube, ""));
	g_assert_false(finds(cube, "cube clipboard"));
	catalog_unref(catalog);
}

static void test_user_settings(void)
{
	g_autoptr(GError) error = NULL;
	clear_user_file();
	const char *command[] = {"wmcube", "-o", "a b;c", NULL};
	g_assert_true(store_set_list("wmcube", "Command", command, &error));
	g_assert_true(store_set_boolean("wmcube", "Autostart", FALSE, &error));
	g_assert_no_error(error);

	Catalog *catalog = load();
	const Dockapp *cube = catalog_find(catalog, "wmcube");
	g_assert_cmpstrv(dockapp_command(cube, FALSE), command);
	g_assert_false(cube->autostart);
	g_assert_false(cube->local);
	catalog_unref(catalog);

	g_assert_true(store_set_list("wmcube", "Command", NULL, &error));
	catalog = load();
	cube = catalog_find(catalog, "wmcube");
	const char *original[] = {"wmcube", NULL};
	g_assert_cmpstrv(dockapp_command(cube, FALSE), original);
	g_assert_false(cube->autostart);
	catalog_unref(catalog);
}

static void test_local(void)
{
	g_autoptr(GError) error = NULL;
	clear_user_file();
	Catalog *catalog = load();
	const char *argv[] = {"/home/me/meu dock", "--x", NULL};
	const LocalDockapp local = {.name = "Meu", .group = "system", .argv = argv};
	g_autofree char *first = store_add_local(catalog, NULL, &local, &error);
	g_autofree char *second = store_add_local(catalog, NULL, &local, &error);
	g_assert_no_error(error);
	g_assert_cmpstr(first, ==, "local-meu-dock");
	g_assert_cmpstr(second, ==, "local-meu-dock-2");
	catalog_unref(catalog);

	catalog = load();
	const Dockapp *dockapp = catalog_find(catalog, first);
	g_assert_true(dockapp->local);
	g_assert_false(dockapp->trusted);
	g_assert_cmpstrv(dockapp->command, argv);
	catalog_unref(catalog);

	g_assert_true(store_forget_local(first, &error));
	catalog = load();
	g_assert_null(catalog_find(catalog, first));
	g_assert_nonnull(catalog_find(catalog, second));
	catalog_unref(catalog);
}

/* Built from its source, it is what the user's file says; without that file it
 * is there to be installed. */
static void test_source(void)
{
	g_autoptr(GError) error = NULL;
	clear_user_file();
	Catalog *catalog = load();
	const Dockapp *doom = catalog_find(catalog, "wmdl");
	g_assert_cmpstr(doom->program, ==, "wmdl");
	g_assert_true(store_install_source(doom, "/home/me/x/start/wmdl", &error));
	g_assert_no_error(error);
	catalog_unref(catalog);

	catalog = load();
	doom = catalog_find(catalog, "wmdl");
	g_assert_false(doom->local);
	g_assert_cmpstr(doom->program, ==, "/home/me/x/start/wmdl");
	g_assert_cmpstr(dockapp_command(doom, TRUE)[0], ==, "/home/me/x/start/wmdl");
	catalog_unref(catalog);

	g_assert_true(store_forget_local("wmdl", &error));
	catalog = load();
	g_assert_cmpstr(catalog_find(catalog, "wmdl")->program, ==, "wmdl");
	catalog_unref(catalog);
}

static void test_command_text(void)
{
	const char *argv[] = {"/bin/x", "#ff0000", "a\nb", "it's", "", "c d", NULL};
	g_autofree char *text = command_text(argv);
	g_auto(GStrv) parsed = NULL;
	g_assert_true(g_shell_parse_argv(text, NULL, &parsed, NULL));
	g_assert_cmpstrv(parsed, argv);
}

/* A file the user broke by hand is reported, and never written over. */
static void test_broken_user_file(void)
{
	const char *broken = "[wmcube\nAutostart=false\n";
	g_autofree char *user = store_catalog_path();
	g_autofree char *directory = g_path_get_dirname(user);
	g_mkdir_with_parents(directory, 0700);
	g_assert_true(g_file_set_contents(user, broken, -1, NULL));

	g_autofree char *warning = NULL;
	Catalog *catalog = catalog_load(catalog_path, user, &warning, NULL);
	g_assert_nonnull(catalog);
	g_assert_nonnull(warning);
	catalog_unref(catalog);

	g_autoptr(GError) error = NULL;
	g_assert_false(store_set_boolean("wmcube", "Autostart", TRUE, &error));
	g_assert_nonnull(error);
	g_autofree char *after = NULL;
	g_assert_true(g_file_get_contents(user, &after, NULL, NULL));
	g_assert_cmpstr(after, ==, broken);
	clear_user_file();
}

static void test_favorites(void)
{
	g_autoptr(GHashTable) favorites = store_load_favorites(NULL);
	g_assert_cmpuint(g_hash_table_size(favorites), ==, 0);
	g_assert_true(store_set_favorite("wmcube", TRUE, NULL));
	g_autoptr(GHashTable) again = store_load_favorites(NULL);
	g_assert_true(g_hash_table_contains(again, "wmcube"));
	g_assert_cmpuint(g_hash_table_size(again), ==, 1);
}

static void test_keep_autostart(void)
{
	g_autofree char *path = g_build_filename(g_get_user_config_dir(), "big-wm", "dockapps-autolaunch", NULL);
	g_autofree char *directory = g_path_get_dirname(path);
	g_assert_cmpint(g_mkdir_with_parents(directory, 0700), ==, 0);
	g_assert_true(g_file_set_contents(path, "wmix.DockApp", -1, NULL));
	g_assert_true(store_keep_autostart("wmcube.DockApp", NULL));
	g_assert_true(store_keep_autostart("wmcube.DockApp", NULL));
	g_autofree char *tiles = NULL;
	g_assert_true(g_file_get_contents(path, &tiles, NULL, NULL));
	g_assert_cmpstr(tiles, ==, "wmix.DockApp\nwmcube.DockApp\n");
}

int main(int argc, char **argv)
{
	g_setenv("LC_ALL", "C.UTF-8", TRUE);
	g_unsetenv("LANGUAGE");
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_assert_cmpint(argc, ==, 4);
	catalog_path = argv[1];
	picture_dir = argv[2];
	demo_dir = argv[3];
	g_test_add_func("/catalog/entries", test_entries);
	g_test_add_func("/catalog/search", test_search);
	g_test_add_func("/user/settings", test_user_settings);
	g_test_add_func("/user/local", test_local);
	g_test_add_func("/user/source", test_source);
	g_test_add_func("/user/command-text", test_command_text);
	g_test_add_func("/user/broken-file", test_broken_user_file);
	g_test_add_func("/user/favorites", test_favorites);
	g_test_add_func("/user/keep-autostart", test_keep_autostart);
	return g_test_run();
}
