/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "picker.h"

#include <glib/gi18n.h>

#include "pictures.h"

#define ICON_SIZE 32
#define MAP_MAX_HEIGHT 260

typedef struct {
	const Session *session;
	SessionPlace place;
	int workspace;
	PickerChosen chosen;
	gpointer data;
} Picker;

const Dockapp *picker_find_dockapp(const Catalog *catalog, const SessionIcon *icon)
{
	const Dockapp *same_class = NULL, *same_program = NULL;
	gboolean ambiguous = FALSE;
	g_auto(GStrv) argv = NULL;
	if (icon->command)
		g_shell_parse_argv(icon->command, NULL, &argv, NULL);
	for (guint i = 0; i < catalog->dockapps->len; i++) {
		const Dockapp *dockapp = catalog->dockapps->pdata[i];
		/* Not built here: what runs is the user's own copy of it. */
		if (dockapp->source && !g_path_is_absolute(dockapp->program))
			continue;
		if (icon->wm_class) {
			if (g_strcmp0(icon->wm_class, dockapp->wm_class) != 0)
				continue;
			/* The user's own copy or wrapper has the class of the
			 * catalog's one: its command tells them apart. */
			if (argv && g_strv_equal((const char *const *)argv,
						 (const char *const *)dockapp_command(dockapp, FALSE)))
				return dockapp;
			if (argv && g_str_equal(argv[0], dockapp->command[0])) {
				ambiguous |= same_program && same_program->local;
				if (!same_program)
					same_program = dockapp;
			}
			if (!same_class)
				same_class = dockapp;
			continue;
		}
		g_autofree char *name = icon->dockapp ? dockapp_tile_name(dockapp) : NULL;
		if (name && session_is_copy(icon->name, name))
			return dockapp;
	}
	/* Two of the user's own that differ in arguments, and it has neither's. */
	if (ambiguous)
		return NULL;
	return same_program ? same_program : same_class;
}

static char *describe(const Session *session, SessionPlace place, int x, int y)
{
	if (place == PLACE_DRAWER)
		return g_strdup(_("In a drawer"));
	if (place == PLACE_DOCK)
		return g_strdup_printf(_("Dock, position %d"), y);
	if (session_is_wayland(session))
		return x ? g_strdup_printf(_("Clip, lane %d, position %d"), x + 1, y) :
			   g_strdup_printf(_("Clip, position %d"), y);
	/* TRANSLATORS: tiles counted from the Clip */
	g_autofree char *across = g_strdup_printf(x < 0 ? _("%d to the left") : _("%d to the right"), ABS(x));
	g_autofree char *down = g_strdup_printf(y < 0 ? _("%d up") : _("%d down"), ABS(y));
	return g_strjoin(", ", _("Clip"), x || !y ? across : down, x && y ? down : NULL, NULL);
}

char *picker_describe(const Session *session, const SessionIcon *icon)
{
	return describe(session, icon->place, icon->x, icon->y);
}

char *picker_describe_spot(const Session *session, const SessionSpot *spot)
{
	return describe(session, spot->place, spot->x, spot->y);
}

static const SessionIcon *icon_at(const Picker *picker, int x, int y)
{
	const GPtrArray *icons = session_icons(picker->session);
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *icon = icons->pdata[i];
		if (icon->place == picker->place && icon->x == x && icon->y == y &&
		    (icon->workspace == ALL_WORKSPACES || icon->workspace == picker->workspace ||
		     picker->workspace == ALL_WORKSPACES))
			return icon;
	}
	return NULL;
}

/* Where an icon can go: beside another one, never on the Clip itself or
 * above the Dock's first icon. */
static gboolean is_free_place(const Picker *picker, int x, int y)
{
	const SessionRoom *room = session_room(picker->session, picker->place);
	if (x < -room->left || x > room->right || y < -room->up || y > room->down)
		return FALSE;
	if (picker->place == PLACE_DOCK)
		return x == 0 && y > 0 && (y == 1 || icon_at(picker, 0, y - 1));
	if (session_is_wayland(picker->session))
		return x >= 0 && y >= 0 && (x || y) &&
		       ((x == 0 && y == 1) || (x == 1 && y == 0) || icon_at(picker, x, y - 1) || icon_at(picker, x - 1, y));
	return (ABS(x) + ABS(y) == 1) || icon_at(picker, x - 1, y) || icon_at(picker, x + 1, y) ||
	       icon_at(picker, x, y - 1) || icon_at(picker, x, y + 1);
}

static void on_tile_clicked(GtkButton *button, gpointer data)
{
	const Picker *picker = data;
	SessionSpot spot = {.place = picker->place, .workspace = picker->workspace};
	spot.x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "x"));
	spot.y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "y"));
	picker->chosen(&spot, picker->data);
}

static void on_first_free_clicked(GtkButton *button, gpointer data)
{
	const Picker *picker = data;
	SessionSpot spot = {.place = picker->place, .workspace = picker->workspace, .first_free = TRUE};
	picker->chosen(&spot, picker->data);
}

static GtkWidget *main_tile(const Picker *picker)
{
	GtkWidget *label = gtk_label_new(picker->place == PLACE_DOCK ? _("Dock") : _("Clip"));
	gtk_style_context_add_class(gtk_widget_get_style_context(label), "dim-label");
	return label;
}

static GtkWidget *tile_button(Picker *picker, const Catalog *catalog, const SessionIcon *icon,
			      const SessionIcon *current, int x, int y, int scale)
{
	GtkWidget *button = gtk_button_new();
	const Dockapp *dockapp = icon ? picker_find_dockapp(catalog, icon) : NULL;
	cairo_surface_t *picture = dockapp ? pictures_get(dockapp, ICON_SIZE, scale) : NULL;
	GtkWidget *child;
	if (picture) {
		child = gtk_image_new_from_surface(picture);
	} else {
		child = gtk_label_new(icon ? icon->name : NULL);
		gtk_label_set_ellipsize(GTK_LABEL(child), PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(child), 5);
	}
	gtk_widget_set_size_request(child, ICON_SIZE, ICON_SIZE);
	gtk_container_add(GTK_CONTAINER(button), child);

	g_autofree char *where = describe(picker->session, picker->place, x, y);
	const char *who = !icon ? _("free") : dockapp ? dockapp->name : icon->name;
	g_autofree char *name = icon && icon == current ? g_strdup_printf(_("%s: %s (this one)"), where, who) :
							 g_strdup_printf("%s: %s", where, who);
	gtk_widget_set_tooltip_text(button, name);
	atk_object_set_name(gtk_widget_get_accessible(button), name);
	if (icon && icon == current) {
		gtk_style_context_add_class(gtk_widget_get_style_context(button), "current-tile");
	}
	g_object_set_data(G_OBJECT(button), "x", GINT_TO_POINTER(x));
	g_object_set_data(G_OBJECT(button), "y", GINT_TO_POINTER(y));
	g_signal_connect(button, "clicked", G_CALLBACK(on_tile_clicked), picker);
	return button;
}

GtkWidget *picker_new(const Session *session, const Catalog *catalog, SessionPlace place, int workspace,
		      const SessionIcon *current, PickerChosen chosen, gpointer data)
{
	Picker *picker = g_new0(Picker, 1);
	*picker = (Picker){session, place, workspace, chosen, data};

	int left = 0, right = 0, top = 0, bottom = 0;
	const GPtrArray *icons = session_icons(session);
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *icon = icons->pdata[i];
		if (icon->place != place || icon_at(picker, icon->x, icon->y) != icon)
			continue;
		left = MIN(left, icon->x);
		right = MAX(right, icon->x);
		top = MIN(top, icon->y);
		bottom = MAX(bottom, icon->y);
	}

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	g_object_set_data_full(G_OBJECT(box), "picker", picker, g_free);
	gtk_container_set_border_width(GTK_CONTAINER(box), 8);
	GtkWidget *hint = gtk_label_new(current ? _("Pick where it moves to. An icon already there moves on.") :
						  _("Pick where it goes. An icon already there moves on."));
	gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(hint), 32);
	gtk_label_set_xalign(GTK_LABEL(hint), 0);
	gtk_container_add(GTK_CONTAINER(box), hint);

	GtkWidget *grid = gtk_grid_new();
	gtk_widget_set_halign(grid, GTK_ALIGN_CENTER);
	/* wlmaker's lanes run along the Clip, as rows do here. */
	gboolean lanes = session_is_wayland(session) && place == PLACE_CLIP;
	int scale = gtk_widget_get_scale_factor(box);
	GtkWidget *initial = NULL;
	for (int y = top - 1; y <= bottom + 1; y++) {
		for (int x = left - 1; x <= right + 1; x++) {
			const SessionIcon *icon = icon_at(picker, x, y);
			GtkWidget *tile = NULL;
			if (x == 0 && y == 0)
				tile = main_tile(picker);
			else if (icon || is_free_place(picker, x, y))
				tile = tile_button(picker, catalog, icon, current, x, y, scale);
			if (tile && GTK_IS_BUTTON(tile) && (!initial || (icon && icon == current)))
				initial = tile;
			if (tile)
				gtk_grid_attach(GTK_GRID(grid), tile, lanes ? y : x, lanes ? x : y, 1, 1);
		}
	}
	GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scrolled), TRUE);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled), TRUE);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scrolled), MAP_MAX_HEIGHT);
	gtk_scrolled_window_set_max_content_width(GTK_SCROLLED_WINDOW(scrolled), 420);
	gtk_container_add(GTK_CONTAINER(scrolled), grid);
	gtk_container_add(GTK_CONTAINER(box), scrolled);

	GtkWidget *first_free = gtk_button_new_with_mnemonic(_("First free _place"));
	g_signal_connect(first_free, "clicked", G_CALLBACK(on_first_free_clicked), picker);
	gtk_container_add(GTK_CONTAINER(box), first_free);
	gtk_widget_show_all(box);
	g_signal_connect_object(box, "map", G_CALLBACK(gtk_widget_grab_focus), initial ?: first_free, G_CONNECT_SWAPPED | G_CONNECT_AFTER);
	return box;
}
