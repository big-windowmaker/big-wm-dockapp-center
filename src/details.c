/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "details.h"

#include <glib/gi18n.h>
#include <string.h>

#include "picker.h"

static const char *or_unknown(const char *text)
{
	return text && *text ? text : _("Not known");
}

char *details_sessions(const Dockapp *dockapp)
{
	const char *names[4] = {NULL};
	int n = 0;
	if (dockapp->sessions & SESSION_X11)
		names[n++] = _("X11");
	if (dockapp->sessions & SESSION_XWAYLAND)
		names[n++] = _("Wayland, through XWayland");
	if (dockapp->sessions & SESSION_WAYLAND)
		names[n++] = _("Wayland");
	return g_strjoinv(", ", (char **)names);
}

static void add_row(GtkGrid *grid, int *row, const char *title, const char *value)
{
	g_autofree char *text = g_strconcat(title, ":", NULL);
	GtkWidget *name = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(name), 1);
	gtk_label_set_yalign(GTK_LABEL(name), 0);
	GtkWidget *label = gtk_label_new(value);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_selectable(GTK_LABEL(label), TRUE);
	gtk_label_set_width_chars(GTK_LABEL(label), 48);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 56);
	atk_object_add_relationship(gtk_widget_get_accessible(label), ATK_RELATION_LABELLED_BY,
				    gtk_widget_get_accessible(name));
	gtk_grid_attach(grid, name, 0, *row, 1, 1);
	gtk_grid_attach(grid, label, 1, *row, 1, 1);
	(*row)++;
}

static const char *requirement_name(const char *id)
{
	const struct {
		const char *id, *name;
	} names[] = {{"battery", _("a battery")},
		     {"cpufreq", _("a processor whose frequency can be read")},
		     {"sensors", _("temperature sensors")},
		     {"wifi", _("a Wi-Fi card")}};
	for (gsize i = 0; i < G_N_ELEMENTS(names); i++)
		if (g_str_equal(id, names[i].id))
			return names[i].name;
	return id;
}

static char *describe_instances(const Catalog *catalog, const Session *session, const Dockapp *dockapp)
{
	GString *text = g_string_new(NULL);
	const GPtrArray *icons = session_icons(session);
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *icon = icons->pdata[i];
		if (picker_find_dockapp(catalog, icon) != dockapp)
			continue;
		g_autofree char *where = picker_describe(session, icon);
		g_string_append_printf(text, "%s%s (%s)", text->len ? "\n" : "", where,
				       icon->running ? _("running") : _("not running"));
	}
	return text->len ? g_string_free(text, FALSE) : (g_string_free(text, TRUE), g_strdup(_("None")));
}

static char *join_command(char *const *argv)
{
	GString *text = g_string_new(NULL);
	for (; *argv; argv++) {
		g_autofree char *word = strpbrk(*argv, " \t\"'\\") || !**argv ? g_shell_quote(*argv) : g_strdup(*argv);
		g_string_append_printf(text, "%s%s", text->len ? " " : "", word);
	}
	return g_string_free(text, FALSE);
}

static char *describe_variants(const Catalog *catalog, const Dockapp *dockapp)
{
	GString *text = g_string_new(NULL);
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *other = catalog->dockapps->pdata[i];
		if (other == dockapp || !g_str_equal(other->product, dockapp->product))
			continue;
		g_autofree char *sessions = details_sessions(other);
		g_string_append_printf(text, "%s%s: %s (%s)", text->len ? "\n" : "", other->program, other->name, sessions);
	}
	return g_string_free(text, FALSE);
}

static GtkWidget *new_dialog(GtkWindow *parent, const char *title)
{
	GtkWidget *dialog = gtk_dialog_new_with_buttons(title, parent, GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
							_("_Close"), GTK_RESPONSE_CLOSE, NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CLOSE);
	g_signal_connect(dialog, "response", G_CALLBACK(gtk_widget_destroy), NULL);
	return dialog;
}

static void show_scrolled(GtkWidget *dialog, GtkWidget *child)
{
	GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled), TRUE);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scrolled), 420);
	gtk_container_set_border_width(GTK_CONTAINER(child), 12);
	gtk_container_add(GTK_CONTAINER(scrolled), child);
	gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), scrolled, TRUE, TRUE, 0);
	gtk_widget_show_all(dialog);
}

void details_show(GtkWindow *parent, const Catalog *catalog, const Session *session, const Dockapp *dockapp,
		  const char *installed_version, const PackageDetails *details)
{
	GtkWidget *dialog = new_dialog(parent, dockapp->name);
	GtkWidget *widget = gtk_grid_new();
	GtkGrid *grid = GTK_GRID(widget);
	gtk_grid_set_column_spacing(grid, 8);
	gtk_grid_set_row_spacing(grid, 4);
	int row = 0;

	g_autofree char *command = join_command(dockapp_command(dockapp, session_is_wayland(session)));
	g_autofree char *sessions = details_sessions(dockapp);
	g_autofree char *variants = describe_variants(catalog, dockapp);
	g_autofree char *instances = describe_instances(catalog, session, dockapp);
	g_autoptr(GString) requires = g_string_new(NULL);
	for (char **id = dockapp->requires; id && *id; id++)
		g_string_append_printf(requires, "%s%s", requires->len ? ", " : "", requirement_name(*id));
	const char *previews[] = {_("Live: the dockapp itself, apart from the session"),
				  _("Demonstration: the dockapp itself, with made-up data"),
				  _("Picture")};

	add_row(grid, &row, _("License"), or_unknown(dockapp->license));
	add_row(grid, &row, _("Home page"), or_unknown(dockapp->homepage));
	add_row(grid, &row, _("Command"), command);
	if (dockapp->local) {
		add_row(grid, &row, _("Origin"), _("Added by you; the file stays where it is"));
	} else {
		add_row(grid, &row, _("Package"), or_unknown(dockapp->package));
		add_row(grid, &row, _("Installed version"), installed_version ? installed_version : _("Not installed"));
	}
	if (details) {
		if (details->repository) {
			add_row(grid, &row, _("Repository"), details->repository);
			add_row(grid, &row, _("Version offered"), or_unknown(details->version));
			add_row(grid, &row, _("Download"), or_unknown(details->download_size));
		}
		add_row(grid, &row, _("Size installed"), or_unknown(details->installed_size));
		add_row(grid, &row, _("Packaged by"), or_unknown(details->packager));
		add_row(grid, &row, _("Needs the packages"), details->depends ? details->depends : _("None"));
		if (installed_version)
			add_row(grid, &row, _("Needed by"), details->required_by ? details->required_by : _("Nothing"));
	}
	add_row(grid, &row, _("Sessions"), sessions);
	add_row(grid, &row, _("Needs the hardware"), requires->len ? requires->str : _("Nothing in particular"));
	if (*variants)
		add_row(grid, &row, _("Same function"), variants);
	add_row(grid, &row, _("Several at once"), dockapp->multiple ? _("Yes, in the X11 session") : _("No"));
	add_row(grid, &row, _("In the Dock and the Clip"), instances);
	add_row(grid, &row, _("Preview"), previews[dockapp->preview]);
	if (dockapp->preview_note)
		add_row(grid, &row, _("Why"), dockapp->preview_note);
	show_scrolled(dialog, widget);
}

void details_show_x11_note(GtkWindow *parent, const Catalog *catalog, gboolean has_xwayland)
{
	GtkWidget *dialog = new_dialog(parent, _("X11 dockapps in this session"));
	GString *text = g_string_new(
		has_xwayland ? _("X11 dockapps run in the Wayland session through XWayland, on the same Dock and Clip. "
				 "These stay in the X11 session:") :
			       _("There is no XWayland in this session, so X11 dockapps stay in the X11 session. "
				 "These do the same here:"));
	g_string_append_c(text, '\n');
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		if (!(dockapp->sessions & SESSION_X11) || (has_xwayland && dockapp->sessions & SESSION_XWAYLAND))
			continue;
		const Dockapp *native = NULL;
		for (guint j = 0; j < catalog->dockapps->len && !native; j++) {
			const Dockapp *other = catalog->dockapps->pdata[j];
			if (other->sessions & SESSION_WAYLAND && g_str_equal(other->product, dockapp->product))
				native = other;
		}
		if (native)
			g_string_append_printf(text, "\n%s \342\206\222 %s (%s)", dockapp->program, native->program, native->name);
		else if (dockapp->wayland_reason)
			g_string_append_printf(text, "\n%s: %s", dockapp->program, dockapp->wayland_reason);
	}
	GtkWidget *label = gtk_label_new(text->str);
	g_string_free(text, TRUE);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_width_chars(GTK_LABEL(label), 48);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 60);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	show_scrolled(dialog, label);
}
