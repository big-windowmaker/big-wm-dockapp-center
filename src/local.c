/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "local.h"

#include <glib/gi18n.h>
#include <string.h>

#include "packages.h"
#include "source.h"
#include "store.h"

typedef enum { FILE_NONE, FILE_PROGRAM, FILE_DESCRIPTOR, FILE_PACKAGE, FILE_SOURCE, FILE_BUILT } FileKind;

typedef struct {
	GtkWidget *dialog, *fields, *file, *about, *name, *arguments, *program, *program_label, *group, *kind, *icon, *problem;
	Catalog *catalog;
	FileKind file_kind;
	char *comment;
	char *command; /* the program, before its arguments */
	char *package; /* "name version", as pacman -Q prints it */
	char *id;      /* of what is built from a source, until it is kept */
	SourceBuild *build;
	GCancellable *building;
	LocalDone done;
	gpointer data;
} LocalDialog;

static void local_dialog_free(gpointer data)
{
	LocalDialog *local = data;
	catalog_unref(local->catalog);
	g_free(local->comment);
	g_free(local->command);
	g_free(local->package);
	/* Built, and not wanted. */
	if (local->id && local->build)
		source_remove(local->id);
	g_free(local->id);
	source_build_free(local->build);
	g_clear_object(&local->building);
	g_free(local);
}

static void set_problem(LocalDialog *local, const char *text)
{
	gtk_label_set_text(GTK_LABEL(local->problem), text ? text : "");
	gtk_dialog_set_response_sensitive(GTK_DIALOG(local->dialog), GTK_RESPONSE_OK,
					  local->file_kind != FILE_NONE && !local->building);
}

/* The words of a command line after the first, for the entry. */
static void set_command(LocalDialog *local, char *const *argv)
{
	g_autofree char *arguments = command_text((const char *const *)argv + 1);
	g_free(local->command);
	local->command = g_strdup(argv[0]);
	gtk_entry_set_text(GTK_ENTRY(local->arguments), arguments);
}

/* Takes the %f, %U... that a menu fills in out of a word, and turns %% into %.
 * FALSE when nothing else was there. */
static gboolean expand_word(char *word)
{
	gboolean has_field = FALSE;
	char *end = word;
	for (const char *from = word; *from; from++) {
		if (*from == '%' && from[1] && *++from != '%')
			has_field = TRUE;
		else
			*end++ = *from;
	}
	*end = '\0';
	return !has_field || end > word;
}

static char **parse_exec(const char *exec)
{
	char **argv = NULL;
	if (!exec || !g_shell_parse_argv(exec, NULL, &argv, NULL))
		return NULL;
	guint kept = 0;
	for (guint i = 0; argv[i]; i++) {
		if (expand_word(argv[i]))
			argv[kept++] = argv[i];
		else
			g_free(argv[i]);
	}
	argv[kept] = NULL;
	if (!kept)
		g_clear_pointer(&argv, g_strfreev);
	return argv;
}

/* An absolute path, or NULL when there is no such program. */
static char *resolve_program(const char *program)
{
	if (g_path_is_absolute(program))
		return g_file_test(program, G_FILE_TEST_IS_EXECUTABLE) && !g_file_test(program, G_FILE_TEST_IS_DIR) ?
			       g_strdup(program) :
			       NULL;
	return g_find_program_in_path(program);
}

static void read_descriptor(LocalDialog *local, const char *path)
{
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_autoptr(GError) error = NULL;
	if (!g_key_file_load_from_file(file, path, G_KEY_FILE_KEEP_TRANSLATIONS, &error)) {
		set_problem(local, error->message);
		return;
	}
	gboolean desktop = g_key_file_has_group(file, G_KEY_FILE_DESKTOP_GROUP);
	g_autofree char *group = desktop ? g_strdup(G_KEY_FILE_DESKTOP_GROUP) : g_key_file_get_start_group(file);
	g_autofree char *exec = desktop ? g_key_file_get_string(file, group, "Exec", NULL) : NULL;
	g_auto(GStrv) argv = desktop ? parse_exec(exec) :
			     group   ? g_key_file_get_string_list(file, group, "Command", NULL, NULL) :
				       NULL;
	g_autofree char *program = argv && *argv ? resolve_program(*argv) : NULL;
	if (!program) {
		g_autofree char *problem =
			argv && *argv ? g_strdup_printf(_("It starts \"%s\", which is not on this computer."), *argv) :
					g_strdup(_("It does not say which program to start."));
		set_problem(local, problem);
		return;
	}
	g_autofree char *name = g_key_file_get_locale_string(file, group, "Name", NULL, NULL);
	g_autofree char *icon = g_key_file_get_string(file, group, "Icon", NULL);
	g_auto(GStrv) categories = g_key_file_get_string_list(file, group, "Categories", NULL, NULL);
	local->comment = g_key_file_get_locale_string(file, group, "Comment", NULL, NULL);
	local->file_kind = FILE_DESCRIPTOR;
	g_free(argv[0]);
	argv[0] = g_strdup(program);
	set_command(local, argv);
	gtk_entry_set_text(GTK_ENTRY(local->name), name ? name : "");
	if (icon)
		gtk_entry_set_text(GTK_ENTRY(local->icon), icon);
	set_problem(local, desktop && !(categories && g_strv_contains((const char *const *)categories, "DockApp")) ?
				   _("This is the launcher of an ordinary program: it may have no tile to show. "
				     "The test in the Center tells.") :
				   NULL);
}

static char *run(const char *const *argv)
{
	g_autoptr(GSubprocess) process =
		g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	char *output = NULL;
	if (!process || !g_subprocess_communicate_utf8(process, NULL, NULL, &output, NULL, NULL))
		return NULL;
	return output;
}

static void read_package(LocalDialog *local, const char *path)
{
	g_autofree char *info = run((const char *[]){"bsdtar", "-xOqf", path, ".PKGINFO", NULL});
	g_autofree char *list = run((const char *[]){"bsdtar", "-tf", path, "usr/bin/*", NULL});
	g_auto(GStrv) lines = g_strsplit(info ?: "", "\n", -1);
	const char *name = NULL, *version = NULL, *packager = NULL;
	for (char **line = lines; *line; line++) {
		if (g_str_has_prefix(*line, "pkgname = "))
			name = *line + strlen("pkgname = ");
		else if (g_str_has_prefix(*line, "pkgver = "))
			version = *line + strlen("pkgver = ");
		else if (g_str_has_prefix(*line, "packager = "))
			packager = *line + strlen("packager = ");
		else if (g_str_has_prefix(*line, "pkgdesc = "))
			g_set_str(&local->comment, *line + strlen("pkgdesc = "));
	}
	g_auto(GStrv) programs = g_strsplit(list ?: "", "\n", -1);
	for (char **line = programs; *line; line++) {
		const char *program = g_str_has_prefix(*line, "usr/bin/") ? *line + strlen("usr/bin/") : "";
		if (*program && !strchr(program, '/'))
			gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(local->program), program);
	}
	gtk_combo_box_set_active(GTK_COMBO_BOX(local->program), 0);
	if (!name || !version || gtk_combo_box_get_active(GTK_COMBO_BOX(local->program)) < 0) {
		set_problem(local, _("This is not a package with a program in it."));
		return;
	}
	local->file_kind = FILE_PACKAGE;
	g_free(local->package);
	local->package = g_strdup_printf("%s %s\n", name, version);
	gtk_entry_set_text(GTK_ENTRY(local->name), name);
	g_autofree char *signature = g_strconcat(path, ".sig", NULL);
	g_autofree char *about = g_strdup_printf(
		_("Package %s %s, by %s. %s It is installed for the whole system, after your confirmation."), name,
		version, packager ? packager : _("unknown"),
		g_file_test(signature, G_FILE_TEST_EXISTS) ? _("It has a signature, which the installer checks.") :
							     _("It has no signature: be sure of where it came from."));
	set_problem(local, about);
	gtk_widget_show(local->program);
	gtk_widget_show(local->program_label);
}

/* The catalog's entry with that very archive, whose tile and arguments are known. */
static const Dockapp *find_known_source(const Catalog *catalog, const char *path)
{
	g_autoptr(GMappedFile) file = g_mapped_file_new(path, FALSE, NULL);
	if (!file)
		return NULL;
	g_autoptr(GBytes) bytes = g_mapped_file_get_bytes(file);
	g_autofree char *sha256 = g_compute_checksum_for_bytes(G_CHECKSUM_SHA256, bytes);
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		if (dockapp->source && !dockapp->subdirectory && g_strcmp0(dockapp->sha256, sha256) == 0)
			return dockapp;
	}
	return NULL;
}

static void forget_build(LocalDialog *local)
{
	if (local->id && local->build)
		source_remove(local->id);
	g_clear_pointer(&local->id, g_free);
	g_clear_pointer(&local->build, source_build_free);
}

/* The archive's name without its version: "wmdl-1.4.1.tar.gz" is wmdl. */
static char *project_name(const char *path)
{
	char *name = g_path_get_basename(path);
	for (char *c = name; *c; c++) {
		gboolean version = (*c == '-' || *c == '_') && (g_ascii_isdigit(c[1]) || (c[1] == 'v' && g_ascii_isdigit(c[2])));
		if (version || g_str_has_prefix(c, ".tar") || g_str_equal(c, ".tgz") || g_str_equal(c, ".zip") ||
		    g_str_has_prefix(c, ".tbz") || g_str_equal(c, ".txz")) {
			*c = '\0';
			break;
		}
	}
	return name;
}

static void set_editable(LocalDialog *local, gboolean editable)
{
	GtkWidget *const fields[] = {local->name, local->arguments, local->icon, local->group, local->kind};
	for (gsize i = 0; i < G_N_ELEMENTS(fields); i++)
		gtk_widget_set_sensitive(fields[i], editable);
}

static void read_source(LocalDialog *local, const char *path)
{
	const Dockapp *known = find_known_source(local->catalog, path);
	g_autofree char *name = known ? g_strdup(known->name) : project_name(path);
	if (known && g_path_is_absolute(known->program)) {
		g_autofree char *problem = g_strdup_printf(_("It is already installed, as %s."), name);
		set_problem(local, problem);
		return;
	}
	local->file_kind = FILE_SOURCE;
	/* The catalog says the rest of it. */
	set_editable(local, !known);
	local->id = known ? g_strdup(known->id) : store_new_id(local->catalog, name, NULL);
	gtk_entry_set_text(GTK_ENTRY(local->name), name);
	if (known && known->group)
		gtk_combo_box_set_active_id(GTK_COMBO_BOX(local->group), known->group);
	set_problem(local, _("This is source code. It is built here, apart from your files and the network, and goes only "
			     "in your home."));
}

static void read_file(LocalDialog *local, const char *path)
{
	local->file_kind = FILE_NONE;
	forget_build(local);
	set_editable(local, TRUE);
	g_clear_pointer(&local->comment, g_free);
	gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(local->program));
	gtk_widget_hide(local->program);
	gtk_widget_hide(local->program_label);
	gtk_entry_set_text(GTK_ENTRY(local->arguments), "");
	gtk_entry_set_text(GTK_ENTRY(local->icon), "");
	gtk_label_set_text(GTK_LABEL(local->about), path ? path : "");
	if (!path) {
		set_problem(local, NULL);
		return;
	}
	if (source_is_archive(path)) {
		read_source(local, path);
	} else if (g_str_has_suffix(path, ".desktop") || g_str_has_suffix(path, ".ini")) {
		read_descriptor(local, path);
	} else if (strstr(path, ".pkg.tar")) {
		read_package(local, path);
	} else if (g_file_test(path, G_FILE_TEST_IS_EXECUTABLE)) {
		g_autofree char *name = g_path_get_basename(path);
		local->file_kind = FILE_PROGRAM;
		set_command(local, (char *[]){(char *)path, NULL});
		gtk_entry_set_text(GTK_ENTRY(local->name), name);
		set_problem(local, NULL);
	} else {
		set_problem(local, _("This file is not a program, a source archive (.tar.gz, .zip), a .desktop file or a "
				     "package."));
	}
}

static void on_file_set(GtkFileChooserButton *button, gpointer data)
{
	g_autofree char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(button));
	read_file(data, path);
}

static const Dockapp *find_same_command(const Catalog *catalog, char *const *argv)
{
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		if (dockapp->local && g_strv_equal((const char *const *)dockapp->command, (const char *const *)argv))
			return dockapp;
	}
	return NULL;
}

static void finish(LocalDialog *local, const char *id)
{
	local->done(id, local->data);
	gtk_widget_destroy(local->dialog);
}

static void save_entry(LocalDialog *local)
{
	g_auto(GStrv) arguments = NULL;
	g_autoptr(GError) error = NULL;
	const char *text = gtk_entry_get_text(GTK_ENTRY(local->arguments));
	if (*text && !g_shell_parse_argv(text, NULL, &arguments, &error) &&
	    !g_error_matches(error, G_SHELL_ERROR, G_SHELL_ERROR_EMPTY_STRING)) {
		set_problem(local, _("The arguments have a quote that does not close."));
		return;
	}
	g_autoptr(GPtrArray) argv = g_ptr_array_new();
	g_ptr_array_add(argv, local->command);
	for (char **word = arguments; word && *word; word++)
		g_ptr_array_add(argv, *word);
	g_ptr_array_add(argv, NULL);

	g_autofree char *name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(local->name))));
	const Dockapp *same = find_same_command(local->catalog, (char **)argv->pdata);
	if (!*name || same) {
		g_autofree char *problem = same ? g_strdup_printf(_("It is already in My dockapps, as %s."), same->name) :
						  g_strdup(_("Give it a name."));
		set_problem(local, problem);
		return;
	}
	const char *icon = gtk_entry_get_text(GTK_ENTRY(local->icon));
	const LocalDockapp entry = {
		.name = name,
		.comment = local->comment,
		.group = gtk_combo_box_get_active_id(GTK_COMBO_BOX(local->group)),
		.icon = *icon ? icon : NULL,
		.argv = (const char *const *)argv->pdata,
		.wayland = gtk_combo_box_get_active(GTK_COMBO_BOX(local->kind)) == 1,
	};
	g_autofree char *id = store_add_local(local->catalog, local->id, &entry, &error);
	if (!id) {
		set_problem(local, error->message);
		return;
	}
	g_clear_pointer(&local->id, g_free);
	finish(local, id);
}

/* What was built, with the program chosen among several. */
static void save_build(LocalDialog *local)
{
	const char *program = local->build->programs[MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(local->program)))];
	const Dockapp *known = catalog_find(local->catalog, local->id);
	if (!known) {
		g_free(local->command);
		local->command = g_strdup(program);
		save_entry(local);
		return;
	}
	g_autoptr(GError) error = NULL;
	if (!store_install_source(known, program, &error)) {
		set_problem(local, error->message);
		return;
	}
	g_autofree char *id = g_steal_pointer(&local->id);
	finish(local, id);
}

static void offer_build(LocalDialog *local)
{
	gtk_widget_set_sensitive(local->dialog, TRUE);
	local->file_kind = FILE_BUILT;
	/* The packages it still lacks, one on each line. */
	g_autoptr(GStrvBuilder) check = g_strv_builder_new();
	g_strv_builder_add_many(check, "pacman", "-T", "--", NULL);
	g_strv_builder_addv(check, (const char **)local->build->packages);
	g_auto(GStrv) argv = g_strv_builder_end(check);
	g_autofree char *lacking = *local->build->packages ? run((const char *const *)argv) : NULL;
	int count = 0;
	for (char **path = local->build->programs; *path; path++, count++) {
		g_autofree char *name = g_path_get_basename(*path);
		gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(local->program), name);
	}
	gtk_combo_box_set_active(GTK_COMBO_BOX(local->program), 0);
	gboolean choice = count > 1 && !catalog_find(local->catalog, local->id);
	gtk_widget_set_visible(local->program, choice);
	gtk_widget_set_visible(local->program_label, choice);
	if (lacking && *lacking) {
		g_strdelimit(g_strchomp(lacking), "\n", ' ');
		g_autofree char *text = g_strdup_printf(
			_("It is built, but does not run without these packages, which were not installed: %s"), lacking);
		set_problem(local, text);
		return;
	}
	if (!choice) {
		save_build(local);
		return;
	}
	set_problem(local, _("It has several programs. Which one is the dockapp? The likeliest is chosen."));
}

static void on_needs_installed(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GtkWidget) dialog = data;
	LocalDialog *local = g_object_get_data(G_OBJECT(dialog), "local");
	g_autofree char *problem = packages_change_finish(result);
	if (!gtk_widget_get_visible(dialog))
		return;
	offer_build(local);
}

static void on_built(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GtkWidget) dialog = data;
	LocalDialog *local = g_object_get_data(G_OBJECT(dialog), "local");
	g_autoptr(GError) error = NULL;
	g_clear_object(&local->building);
	local->build = source_build_finish(result, &error);
	/* Closed meanwhile. */
	if (!gtk_widget_get_visible(dialog))
		return;
	gtk_widget_set_sensitive(local->fields, TRUE);
	if (!local->build && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_FAILED)) {
		set_problem(local, error->message);
	} else if (!local->build) {
		g_autofree char *log = source_log_path();
		g_autofree char *text = g_strdup_printf(_("%s\nWhat the build said is in %s"), error->message, log);
		set_problem(local, text);
	} else if (*local->build->packages) {
		g_autofree char *names = g_strjoinv(", ", local->build->packages);
		g_autofree char *text = g_strdup_printf(_("It is built. To run it needs these packages: %s"), names);
		set_problem(local, text);
		gtk_widget_set_sensitive(dialog, FALSE);
		packages_change_async((const char *const *)local->build->packages, FALSE, NULL, on_needs_installed,
				      g_object_ref(dialog));
	} else {
		offer_build(local);
	}
}

static void on_package_installed(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GtkWidget) dialog = data;
	LocalDialog *local = g_object_get_data(G_OBJECT(dialog), "local");
	g_autofree char *problem = packages_change_finish(result);
	g_autofree char *name = g_strndup(local->package, strcspn(local->package, " "));
	g_autofree char *installed = run((const char *[]){"pacman", "-Q", "--", name, NULL});
	/* Closed meanwhile. */
	if (!gtk_widget_get_visible(dialog))
		return;
	gtk_widget_set_sensitive(dialog, TRUE);
	g_autofree char *file = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(local->program));
	g_autofree char *program = g_build_filename("/usr/bin", file, NULL);
	if (g_strcmp0(installed, local->package) != 0) {
		set_problem(local, problem ?: _("The package was not installed."));
		return;
	}
	g_free(local->command);
	local->command = g_steal_pointer(&program);
	local->file_kind = FILE_PROGRAM;
	save_entry(local);
}

static void on_response(GtkDialog *dialog, int response, gpointer data)
{
	LocalDialog *local = data;
	if (response != GTK_RESPONSE_OK) {
		if (local->building)
			g_cancellable_cancel(local->building);
		finish(local, NULL);
	} else if (local->file_kind == FILE_PACKAGE) {
		g_autofree char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(local->file));
		gtk_widget_set_sensitive(local->dialog, FALSE);
		packages_change_async((const char *[]){path, NULL}, FALSE, NULL, on_package_installed,
				      g_object_ref(local->dialog));
	} else if (local->file_kind == FILE_SOURCE) {
		g_autofree char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(local->file));
		if (!local->id || !path) {
			set_problem(local, _("The list of your own dockapps could not be read."));
			return;
		}
		local->building = g_cancellable_new();
		gtk_widget_set_sensitive(local->fields, FALSE);
		set_problem(local, _("Building it… This can take a minute."));
		source_build_async(local->id, (const char *[]){path, NULL}, NULL, NULL, local->building, on_built,
				   g_object_ref(local->dialog));
	} else if (local->file_kind == FILE_BUILT) {
		save_build(local);
	} else {
		save_entry(local);
	}
}

static GtkWidget *add_row(GtkGrid *grid, int row, const char *title, GtkWidget *widget)
{
	GtkWidget *label = gtk_label_new_with_mnemonic(title);
	gtk_label_set_xalign(GTK_LABEL(label), 1);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), widget);
	gtk_widget_set_hexpand(widget, TRUE);
	gtk_grid_attach(grid, label, 0, row, 1, 1);
	gtk_grid_attach(grid, widget, 1, row, 1, 1);
	return label;
}

static GtkWidget *wrapped_label(void)
{
	GtkWidget *label = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 48);
	return label;
}

/* The dialog belongs to the button. */
static GtkWidget *new_file_button(GtkWindow *parent)
{
	GtkWidget *dialog = gtk_file_chooser_dialog_new(_("Program, source archive, .desktop file or package"), NULL,
							GTK_FILE_CHOOSER_ACTION_OPEN, _("_Cancel"), GTK_RESPONSE_CANCEL,
							_("_Open"), GTK_RESPONSE_ACCEPT, NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
	/* GTK opens it at 1200x900, taller than a small screen. */
	GdkWindow *window = gtk_widget_get_window(GTK_WIDGET(parent));
	GdkRectangle area;
	gdk_monitor_get_workarea(gdk_display_get_monitor_at_window(gdk_window_get_display(window), window), &area);
	GdkGeometry largest = {.max_width = area.width * 4 / 5, .max_height = area.height * 4 / 5};
	gtk_window_set_geometry_hints(GTK_WINDOW(dialog), NULL, &largest, GDK_HINT_MAX_SIZE);
	return gtk_file_chooser_button_new_with_dialog(dialog);
}

void local_show_dialog(GtkWindow *parent, Catalog *catalog, const char *path, LocalDone done, gpointer data)
{
	LocalDialog *local = g_new0(LocalDialog, 1);
	local->catalog = catalog_ref(catalog);
	local->done = done;
	local->data = data;
	local->dialog = gtk_dialog_new_with_buttons(_("Add a local dockapp"), parent,
						    GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT, _("_Cancel"),
						    GTK_RESPONSE_CANCEL, _("A_dd to My dockapps"), GTK_RESPONSE_OK, NULL);
	g_object_set_data_full(G_OBJECT(local->dialog), "local", local, local_dialog_free);

	GtkWidget *widget = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	local->fields = gtk_grid_new();
	GtkGrid *grid = GTK_GRID(local->fields);
	gtk_grid_set_column_spacing(grid, 8);
	gtk_grid_set_row_spacing(grid, 6);
	gtk_container_set_border_width(GTK_CONTAINER(widget), 12);
	int row = 0;
	local->file = new_file_button(parent);
	add_row(grid, row++, _("_File:"), local->file);
	local->about = wrapped_label();
	gtk_grid_attach(grid, local->about, 1, row++, 1, 1);
	local->name = gtk_entry_new();
	add_row(grid, row++, _("_Name:"), local->name);
	local->program = gtk_combo_box_text_new();
	local->program_label = add_row(grid, row++, _("_Program:"), local->program);
	gtk_widget_set_no_show_all(local->program, TRUE);
	gtk_widget_set_no_show_all(local->program_label, TRUE);
	local->arguments = gtk_entry_new();
	add_row(grid, row++, _("A_rguments:"), local->arguments);
	local->icon = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(local->icon), _("Name or path; optional"));
	add_row(grid, row++, _("_Icon:"), local->icon);
	local->group = gtk_combo_box_text_new();
	for (guint i = 0; i < catalog->groups->len; i++) {
		const DockappGroup *group = catalog->groups->pdata[i];
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(local->group), group->id, group->name);
	}
	gtk_combo_box_set_active_id(GTK_COMBO_BOX(local->group), "tools");
	add_row(grid, row++, _("Ca_tegory:"), local->group);
	local->kind = gtk_combo_box_text_new();
	gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(local->kind), _("X11 (both sessions)"));
	gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(local->kind), _("Wayland (wlmaker)"));
	gtk_combo_box_set_active(GTK_COMBO_BOX(local->kind), 0);
	add_row(grid, row++, _("Made f_or:"), local->kind);
	local->problem = wrapped_label();
	/* Apart: it says how the work goes while the fields wait. */
	gtk_box_pack_start(GTK_BOX(widget), local->fields, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(widget), local->problem, FALSE, FALSE, 0);

	gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(local->dialog))), widget);
	g_signal_connect(local->file, "file-set", G_CALLBACK(on_file_set), local);
	g_signal_connect(local->dialog, "response", G_CALLBACK(on_response), local);
	set_problem(local, _("Nothing runs before you test it or add it."));
	gtk_widget_show_all(local->dialog);
	if (path) {
		gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(local->file), path);
		read_file(local, path);
	}
}
