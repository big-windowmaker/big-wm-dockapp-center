/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "window.h"

#include <cairo-gobject.h>
#include <glib/gi18n.h>
#include <linux/input-event-codes.h>
#include <string.h>

#include "catalog.h"
#include "details.h"
#include "fetch.h"
#include "files.h"
#include "local.h"
#include "packages.h"
#include "picker.h"
#include "pictures.h"
#include "preview.h"
#include "session.h"
#include "source.h"
#include "store.h"

#define PICTURE_SIZE 64
#define ITEM_WIDTH 104
#define PREVIEW_WIDTH 176
#define PREVIEW_HEIGHT 136

enum { COLUMN_ID, COLUMN_PICTURE, COLUMN_CAPTION, COLUMN_NAME, COLUMN_TOOLTIP, COLUMNS };

typedef enum {
	FILTER_ALL,
	FILTER_INSTALLED,
	FILTER_AVAILABLE,
	FILTER_ACTIVE,
	FILTER_FAVORITES,
	FILTER_LOCAL,
} Filter;

typedef struct _Window Window;

/* What the button of the status line does. */
typedef struct {
	void (*run)(Window *window);
	char *id;
	SessionIcon icon;     /* only place, workspace, x, y, autostart, locked */
	SessionSpot moved_to; /* undo_move: where that one is now */
} Offer;

/* The status line speaks of a dockapp that has this many icons. */
typedef struct {
	char *id;
	guint icons;
	gboolean seen; /* the session's news can come after its answer */
} Claim;

struct _Window {
	GtkWidget *window;
	GtkWidget *category, *filter, *search, *count;
	GtkWidget *gallery, *gallery_stack;
	GtkListStore *items;
	GtkWidget *stage, *test, *zoom, *mode, *version;
	GtkWidget *name, *description, *state, *authors, *package, *sessions, *favorite;
	GtkWidget *instance, *place, *map, *everywhere, *autostart;
	GtkWidget *details_button, *configure, *uninstall, *another, *main_action;
	GtkWidget *status, *offer_button, *spinner;

	Catalog *catalog;
	GFileMonitor *catalog_monitor;
	Packages *packages;
	Session *session;
	Preview *preview;
	GHashTable *favorites;

	char *selected;
	int instance_index; /* of the selected one's icons; -1 for a new one */
	int icon_place;     /* of the selected icon, as last shown; -1 for none */
	SessionSpot spot;   /* for the next one added */
	PackageDetails *package_details;
	gboolean install_when_read;
	GCancellable *query;
	GCancellable *fetching;
	GCancellable *building;
	char *fetched; /* where the packages of the dockapp being tested are unpacked */
	gboolean busy, filling;
	PreviewState last_state;
	Offer offer;
	Claim claim;
};

static void refresh_card(Window *window);
static void load_catalog(Window *window);

/* What is selected */

static Dockapp *selected_dockapp(const Window *window)
{
	return window->selected ? catalog_find(window->catalog, window->selected) : NULL;
}

static gboolean has_xwayland(void)
{
	return g_getenv("DISPLAY") != NULL;
}

static gboolean runs_here(const Window *window, const Dockapp *dockapp)
{
	if (!session_is_wayland(window->session))
		return dockapp->sessions & SESSION_X11;
	return (dockapp->sessions & SESSION_WAYLAND) || (dockapp->sessions & SESSION_XWAYLAND && has_xwayland());
}

static gboolean is_installed(const Window *window, const Dockapp *dockapp)
{
	if (dockapp->package)
		return packages_version(window->packages, dockapp->package) != NULL;
	/* One of the user's own, or built here from its source. */
	return g_path_is_absolute(dockapp->program) && g_file_test(dockapp->program, G_FILE_TEST_IS_EXECUTABLE);
}

/* Of the user's own: its directory has its id. */
static gboolean is_built_here(const Dockapp *dockapp)
{
	g_autofree char *directory = source_directory_of(dockapp->command[0]);
	g_autofree char *own = source_directory(dockapp->id);
	return g_strcmp0(directory, own) == 0;
}

static gboolean can_copy(const Window *window, const Dockapp *dockapp)
{
	return dockapp->multiple && session_can_copy(window->session);
}

/* SessionIcon of the dockapp, borrowed from the session. */
static GPtrArray *icons_of(const Window *window, const Dockapp *dockapp)
{
	GPtrArray *found = g_ptr_array_new();
	const GPtrArray *icons = session_icons(window->session);
	for (guint i = 0; dockapp && i < icons->len; i++)
		if (picker_find_dockapp(window->catalog, icons->pdata[i]) == dockapp)
			g_ptr_array_add(found, icons->pdata[i]);
	return found;
}

/* The icon the buttons act on, or NULL when they add a new one. */
static const SessionIcon *selected_icon(const Window *window)
{
	g_autoptr(GPtrArray) icons = icons_of(window, selected_dockapp(window));
	if (!icons->len || window->instance_index < 0)
		return NULL;
	return icons->pdata[MIN((guint)window->instance_index, icons->len - 1)];
}

static gboolean glob_exists(const char *directory, const char *prefix, const char *inside)
{
	g_autoptr(GDir) dir = g_dir_open(directory, 0, NULL);
	const char *name;
	while (dir && (name = g_dir_read_name(dir))) {
		if (!g_str_has_prefix(name, prefix))
			continue;
		g_autofree char *path = g_build_filename(directory, name, inside, NULL);
		if (g_file_test(path, G_FILE_TEST_EXISTS))
			return TRUE;
	}
	return FALSE;
}

/* Why it has nothing to show on this computer, or NULL. */
static const char *missing_hardware(const Dockapp *dockapp)
{
	for (char **id = dockapp->requires; id && *id; id++) {
		if (g_str_equal(*id, "battery") && !glob_exists("/sys/class/power_supply", "BAT", NULL))
			return _("This computer has no battery.");
		if (g_str_equal(*id, "cpufreq") &&
		    !g_file_test("/sys/devices/system/cpu/cpu0/cpufreq", G_FILE_TEST_IS_DIR))
			return _("This computer does not tell the processor's frequency.");
		if (g_str_equal(*id, "sensors") && !glob_exists("/sys/class/hwmon", "hwmon", "temp1_input"))
			return _("This computer has no temperature sensor.");
		if (g_str_equal(*id, "wifi") && !glob_exists("/sys/class/net", "", "wireless"))
			return _("This computer has no Wi-Fi card.");
		if (g_str_equal(*id, "camera") && !glob_exists("/dev", "video", NULL))
			return _("This computer has no camera.");
	}
	return NULL;
}

/* Why it cannot go to the Dock or the Clip here, or NULL. */
static char *unavailable_reason(const Window *window, const Dockapp *dockapp)
{
	if (!runs_here(window, dockapp)) {
		if (!session_is_wayland(window->session))
			return g_strdup(_("Only for the Wayland session."));
		if (dockapp->sessions & SESSION_XWAYLAND)
			return g_strdup(_("It needs XWayland, which this session does not have."));
		return g_strdup(dockapp->wayland_reason ?: _("Only for the X11 session."));
	}
	const char *hardware = missing_hardware(dockapp);
	if (hardware)
		return g_strdup(hardware);
	if (!session_can_control(window->session))
		return g_strdup(_("Log out and in again: the window manager in use is from before the Center, and does "
				  "not let it change the Dock and the Clip."));
	return NULL;
}

/* Status line */

static void clear_offer(Window *window)
{
	g_clear_pointer(&window->offer.id, g_free);
	window->offer.run = NULL;
	gtk_widget_hide(window->offer_button);
}

static void set_status(Window *window, const char *text)
{
	clear_offer(window);
	g_clear_pointer(&window->claim.id, g_free);
	gtk_label_set_text(GTK_LABEL(window->status), text);
	gtk_widget_set_tooltip_text(window->status, *text ? text : NULL);
	if (*text)
		g_signal_emit_by_name(gtk_widget_get_accessible(window->status), "notification", text, ATK_LIVE_POLITE);
}

static void set_offer(Window *window, const char *label, void (*run)(Window *), const char *id, const SessionIcon *icon)
{
	window->offer.run = run;
	window->offer.id = g_strdup(id);
	if (icon)
		window->offer.icon = (SessionIcon){.place = icon->place,
						   .workspace = icon->workspace,
						   .x = icon->x,
						   .y = icon->y,
						   .autostart = icon->autostart,
						   .locked = icon->locked};
	gtk_button_set_label(GTK_BUTTON(window->offer_button), label);
	gtk_widget_show(window->offer_button);
}

/* Clears the status once the session no longer is as it says. */
static void check_claim(Window *window)
{
	Claim *claim = &window->claim;
	if (!claim->id || window->busy)
		return;
	g_autoptr(GPtrArray) icons = icons_of(window, catalog_find(window->catalog, claim->id));
	if (icons->len == claim->icons)
		claim->seen = TRUE;
	else if (claim->seen)
		set_status(window, "");
}

static void set_busy(Window *window, gboolean busy)
{
	window->busy = busy;
	g_object_set(window->spinner, "active", busy, "visible", busy, NULL);
	refresh_card(window);
	/* Closed meanwhile. */
	if (!busy && !gtk_widget_get_visible(window->window))
		gtk_window_close(GTK_WINDOW(window->window));
}

/* What was asked for ends first: an uninstalled package's icons still leave. */
static gboolean on_delete(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	const Window *window = data;
	if (!window->busy)
		return GDK_EVENT_PROPAGATE;
	gtk_widget_hide(widget);
	return GDK_EVENT_STOP;
}

static const char *result_text(SessionResult result)
{
	switch (result) {
	case SESSION_OK:
	case SESSION_WAITING:
		return "";
	case SESSION_FULL:
		return _("There is no room there. Pick another place.");
	case SESSION_GONE:
		return _("It is not there any more.");
	case SESSION_BUSY:
		return _("Something else is being moved. Try again.");
	case SESSION_NO_PLACE:
		return _("This session has no such place now.");
	case SESSION_REFUSED:
		return _("The window manager refused it.");
	case SESSION_TIMEOUT:
		return _("The window manager did not answer. What you see is what is there now.");
	case SESSION_NOT_RUNNING:
		return _("It was started, but no tile came up.");
	case SESSION_UNAVAILABLE:
		return _("This window manager does not let the Center do that.");
	case SESSION_NOT_SAVED:
		return _("Your choice for the login could not be saved. Nothing was changed.");
	}
	return "";
}

/* Gallery */

static gboolean passes_filter(const Window *window, const Dockapp *dockapp, Filter filter)
{
	switch (filter) {
	case FILTER_ALL:
		return TRUE;
	case FILTER_INSTALLED:
		return is_installed(window, dockapp);
	case FILTER_AVAILABLE:
		return !is_installed(window, dockapp);
	case FILTER_ACTIVE: {
		g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
		return icons->len > 0;
	}
	case FILTER_FAVORITES:
		return g_hash_table_contains(window->favorites, dockapp->id);
	case FILTER_LOCAL:
		return dockapp->local;
	}
	return FALSE;
}

/* A variant for the other session stays out while another one runs here; the
 * search still finds the one shown by the names of all. */
static gboolean is_shown(const Window *window, const Dockapp *dockapp, char *const *words)
{
	gboolean matches = dockapp_matches(dockapp, words);
	gboolean first = TRUE, other_runs = FALSE, before = TRUE;
	for (guint i = 0; i < window->catalog->dockapps->len; i++) {
		const Dockapp *other = window->catalog->dockapps->pdata[i];
		if (other == dockapp) {
			before = FALSE;
			continue;
		}
		if (!g_str_equal(other->product, dockapp->product))
			continue;
		matches |= dockapp_matches(other, words);
		other_runs |= runs_here(window, other);
		first &= !before;
	}
	return matches && (runs_here(window, dockapp) || (first && !other_runs));
}

static void select_path(Window *window, GtkTreeIter *iter)
{
	g_autoptr(GtkTreePath) path = gtk_tree_model_get_path(GTK_TREE_MODEL(window->items), iter);
	GtkIconView *view = GTK_ICON_VIEW(window->gallery);
	gtk_icon_view_select_path(view, path);
	gtk_icon_view_set_cursor(view, path, NULL, FALSE);
	gtk_icon_view_scroll_to_path(view, path, FALSE, 0, 0);
}

static void on_show_all(GtkWidget *widget, gpointer data);

/* Fills the gallery for the filters; the selection stays when it can. After a
 * change that is not in the filters it always can: the selected one is in the
 * gallery, whatever they say, until another is selected. */
static void fill_gallery(Window *window, gboolean filters_changed)
{
	const char *group = gtk_combo_box_get_active_id(GTK_COMBO_BOX(window->category));
	Filter filter = (Filter)MAX(0, gtk_combo_box_get_active(GTK_COMBO_BOX(window->filter)));
	g_autofree char *query = catalog_fold(gtk_entry_get_text(GTK_ENTRY(window->search)));
	g_auto(GStrv) words = g_strsplit(query, " ", -1);
	int scale = gtk_widget_get_scale_factor(window->window);
	GtkTreeIter iter, first, kept;
	gboolean has_first = FALSE, has_kept = FALSE;
	int shown = 0;

	window->filling = TRUE;
	gtk_list_store_clear(window->items);
	for (guint i = 0; i < window->catalog->dockapps->len; i++) {
		const Dockapp *dockapp = window->catalog->dockapps->pdata[i];
		gboolean selected = g_strcmp0(dockapp->id, window->selected) == 0;
		gboolean passes = (!*group || g_strcmp0(group, dockapp->group) == 0) &&
				  is_shown(window, dockapp, words) && passes_filter(window, dockapp, filter);
		if (!passes && (!selected || filters_changed))
			continue;
		g_autofree char *program = g_path_get_basename(dockapp->program);
		g_autofree char *caption = g_markup_printf_escaped("<small>%s</small>", dockapp->name);
		g_autofree char *name = g_strdup_printf("%s (%s)", dockapp->name, program);
		g_autofree char *tooltip = g_markup_escape_text(name, -1);
		gtk_list_store_insert_with_values(window->items, &iter, -1, COLUMN_ID, dockapp->id, COLUMN_PICTURE,
						  pictures_get(dockapp, PICTURE_SIZE, scale), COLUMN_CAPTION, caption,
						  COLUMN_NAME, name, COLUMN_TOOLTIP, tooltip, -1);
		if (!has_first)
			first = iter;
		has_first = TRUE;
		if (selected) {
			kept = iter;
			has_kept = TRUE;
		}
		shown++;
	}
	gtk_icon_view_set_columns(GTK_ICON_VIEW(window->gallery), MAX(shown, 1));
	gtk_stack_set_visible_child_name(GTK_STACK(window->gallery_stack), shown ? "items" : "empty");
	g_autofree char *count = g_strdup_printf(g_dngettext(NULL, "%d dockapp", "%d dockapps", (gulong)shown), shown);
	gtk_label_set_text(GTK_LABEL(window->count), count);
	window->filling = FALSE;
	if (has_first)
		select_path(window, has_kept ? &kept : &first);
	else if (!selected_dockapp(window) && window->catalog->dockapps->len)
		on_show_all(NULL, window);
}

static void refresh_gallery(Window *window)
{
	fill_gallery(window, FALSE);
}

static void on_filter_changed(GtkWidget *widget, gpointer data)
{
	Window *window = data;
	if (!window->filling && window->catalog)
		fill_gallery(window, TRUE);
}

/* A program's whole name selects it, whatever else matches. */
static void on_search_changed(GtkWidget *widget, gpointer data)
{
	Window *window = data;
	GtkTreeModel *model = GTK_TREE_MODEL(window->items);
	GtkTreeIter iter;
	on_filter_changed(widget, data);
	if (window->filling)
		return;
	for (gboolean more = gtk_tree_model_get_iter_first(model, &iter); more;
	     more = gtk_tree_model_iter_next(model, &iter)) {
		g_autofree char *id = NULL;
		gtk_tree_model_get(model, &iter, COLUMN_ID, &id, -1);
		if (g_ascii_strcasecmp(id, gtk_entry_get_text(GTK_ENTRY(widget))) != 0)
			continue;
		select_path(window, &iter);
		return;
	}
}

static void on_show_all(GtkWidget *widget, gpointer data)
{
	Window *window = data;
	window->filling = TRUE;
	gtk_combo_box_set_active(GTK_COMBO_BOX(window->category), 0);
	gtk_combo_box_set_active(GTK_COMBO_BOX(window->filter), FILTER_ALL);
	gtk_entry_set_text(GTK_ENTRY(window->search), "");
	window->filling = FALSE;
	fill_gallery(window, TRUE);
	gtk_widget_grab_focus(window->gallery);
}

static gboolean on_gallery_scroll(GtkWidget *widget, GdkEventScroll *event, gpointer data)
{
	GtkAdjustment *adjustment = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(widget));
	double x = 0, y = 0;
	if (event->direction == GDK_SCROLL_UP || event->direction == GDK_SCROLL_LEFT)
		y = -1;
	else if (event->direction == GDK_SCROLL_DOWN || event->direction == GDK_SCROLL_RIGHT)
		y = 1;
	else
		gdk_event_get_scroll_deltas((GdkEvent *)event, &x, &y);
	gtk_adjustment_set_value(adjustment, gtk_adjustment_get_value(adjustment) + (x + y) * ITEM_WIDTH);
	return GDK_EVENT_STOP;
}

/* Preview */

static double zoom_factor(const Window *window)
{
	return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(window->zoom)) ? 2 : 1;
}

static void stage_origin(Window *window, GtkWidget *widget, double *x, double *y)
{
	double zoom = zoom_factor(window);
	*x = (int)((gtk_widget_get_allocated_width(widget) - STAGE_SIZE * zoom) / 2);
	*y = (int)((gtk_widget_get_allocated_height(widget) - STAGE_SIZE * zoom) / 2);
}

static gboolean on_stage_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
	Window *window = data;
	double x, y;
	stage_origin(window, widget, &x, &y);
	cairo_translate(cr, x, y);
	cairo_scale(cr, zoom_factor(window), zoom_factor(window));
	preview_draw_background(cr);
	Stage *stage = preview_get_stage(window->preview);
	if (stage)
		stage_drawn(stage);
	if (preview_get_state(window->preview) == PREVIEW_RUNNING) {
		stage_draw(stage, cr);
		return GDK_EVENT_STOP;
	}
	const Dockapp *dockapp = selected_dockapp(window);
	cairo_surface_t *picture = dockapp ? pictures_get(dockapp, TILE_SIZE, 1) : NULL;
	if (picture) {
		cairo_set_source_surface(cr, picture, TILE_OFFSET, TILE_OFFSET);
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
		cairo_paint(cr);
	}
	return GDK_EVENT_STOP;
}

static gboolean on_stage_event(GtkWidget *widget, GdkEvent *event, gpointer data)
{
	Window *window = data;
	if (preview_get_state(window->preview) != PREVIEW_RUNNING)
		return GDK_EVENT_PROPAGATE;
	Stage *stage = preview_get_stage(window->preview);
	double x, y, left, top, zoom = zoom_factor(window);
	stage_origin(window, widget, &left, &top);
	if (gdk_event_get_coords(event, &x, &y))
		stage_pointer_motion(stage, (x - left) / zoom, (y - top) / zoom);
	switch (event->type) {
	case GDK_BUTTON_PRESS:
	case GDK_BUTTON_RELEASE: {
		const guint32 buttons[] = {0, BTN_LEFT, BTN_MIDDLE, BTN_RIGHT};
		if (event->button.button < G_N_ELEMENTS(buttons) && event->button.button)
			stage_pointer_button(stage, buttons[event->button.button], event->type == GDK_BUTTON_PRESS);
		return GDK_EVENT_STOP;
	}
	case GDK_SCROLL: {
		double dx = 0, dy = 0;
		if (event->scroll.direction == GDK_SCROLL_SMOOTH)
			gdk_event_get_scroll_deltas(event, &dx, &dy);
		else
			dy = event->scroll.direction == GDK_SCROLL_UP ? -1 : event->scroll.direction == GDK_SCROLL_DOWN;
		if (dy != 0)
			stage_pointer_scroll(stage, dy);
		return GDK_EVENT_STOP;
	}
	case GDK_LEAVE_NOTIFY:
		stage_pointer_leave(stage);
		break;
	default:
		break;
	}
	return GDK_EVENT_PROPAGATE;
}

static void forget_fetched(Window *window)
{
	if (window->fetching)
		g_cancellable_cancel(window->fetching);
	g_clear_object(&window->fetching);
	if (window->fetched)
		files_remove_tree(window->fetched);
	g_clear_pointer(&window->fetched, g_free);
}

/* What the user built has no picture of its own: its tile, as last seen. */
static void keep_picture(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	if (preview_get_state(window->preview) != PREVIEW_RUNNING || !dockapp || dockapp->icon || !is_built_here(dockapp))
		return;
	cairo_surface_t *tile = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, TILE_SIZE, TILE_SIZE);
	cairo_t *cr = cairo_create(tile);
	cairo_translate(cr, -TILE_OFFSET, -TILE_OFFSET);
	preview_draw_background(cr);
	stage_draw(preview_get_stage(window->preview), cr);
	cairo_destroy(cr);
	g_autofree char *path = source_picture(dockapp->id);
	g_autofree char *directory = g_path_get_dirname(path);
	g_mkdir_with_parents(directory, 0755);
	g_autoptr(GError) error = NULL;
	if (cairo_surface_write_to_png(tile, path) != CAIRO_STATUS_SUCCESS ||
	    !store_set_string(dockapp->id, "Icon", path, &error))
		g_warning("%s: %s", path, error ? error->message : "not written");
	cairo_surface_destroy(tile);
	/* The file's monitor reads the catalog again, and the gallery with it. */
}

static void stop_preview(Window *window)
{
	keep_picture(window);
	preview_stop(window->preview);
	forget_fetched(window);
}

static void start_preview(Window *window, const Dockapp *dockapp)
{
	g_autofree char *home = dockapp->preview_home ? preview_demo_home(dockapp->preview_home) : NULL;
	g_autofree char *root = window->fetched ? g_build_filename(window->fetched, "root", NULL) : NULL;
	char **argv = dockapp->preview_command ?: dockapp->command_override ?: dockapp->command;
	/* The program of one built here is not in PATH. */
	g_auto(GStrv) own_argv = NULL;
	if (dockapp->source && !g_path_is_absolute(argv[0])) {
		argv = own_argv = g_strdupv(argv);
		g_set_str(&argv[0], dockapp->program);
	}
	gboolean outside = g_path_is_absolute(argv[0]) && !g_str_has_prefix(argv[0], "/usr/");
	g_autofree char *directory = outside ? source_directory_of(argv[0]) : NULL;
	PreviewSpec spec = {
		.argv = (const char *const *)argv,
		.x11 = !(dockapp->sessions & SESSION_WAYLAND),
		.demo = dockapp->preview_demo,
		.home = home,
		.program = directory ?: outside ? argv[0] : NULL,
		.extra_root = root,
	};
	g_autoptr(GError) error = NULL;
	set_status(window, "");
	if (!preview_start(window->preview, &spec, &error)) {
		forget_fetched(window);
		set_status(window, error->message);
	}
}

static void on_fetched(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GError) error = NULL;
	char *directory = fetch_finish(result, &error);
	if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
		return;
	Window *window = data;
	g_clear_object(&window->fetching);
	if (directory) {
		window->fetched = directory;
		start_preview(window, selected_dockapp(window));
	} else {
		g_autofree char *text = g_strdup_printf(_("It could not be downloaded for the test: %s"), error->message);
		set_status(window, text);
	}
	refresh_card(window);
}

static gboolean confirm(Window *window, const char *title, const char *text, const char *action);

static void on_test_clicked(GtkButton *button, gpointer data)
{
	Window *window = data;
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	const Dockapp *dockapp = selected_dockapp(window);
	PreviewState state = preview_get_state(window->preview);
	if (window->fetching || state == PREVIEW_STARTING || state == PREVIEW_RUNNING) {
		stop_preview(window);
		set_status(window, "");
	} else if (is_installed(window, dockapp)) {
		start_preview(window, dockapp);
	} else {
		const char *size = window->package_details ? window->package_details->download_size : NULL;
		g_autofree char *text = g_strdup_printf(
			_("Package: %s\nDownload: %s, and what it needs that is not here\n\nNothing is installed: the files are "
			  "deleted when the test ends."),
			dockapp->package, size ?: _("not known"));
		if (!confirm(window, _("Download it for a test?"), text, _("_Download and test")))
			return;
		window->fetching = g_cancellable_new();
		set_status(window, _("Downloading it for the test only; nothing is installed."));
		fetch_async(dockapp->package, window->fetching, on_fetched, window);
	}
	refresh_card(window);
}

/* The first test of a local dockapp tells what its tile is called. */
static void learn_class(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	const char *instance;
	const char *wm_class = preview_get_wm_class(window->preview, &instance);
	if (!dockapp || !(dockapp->local || dockapp->source) || dockapp->wm_class || !wm_class)
		return;
	g_autoptr(GError) error = NULL;
	if ((!strchr(instance, '.') || store_set_string(dockapp->id, "Instance", instance, &error)) &&
	    store_set_string(dockapp->id, "Class", wm_class, &error))
		load_catalog(window);
	else
		set_status(window, error->message);
}

static void on_preview_changed(gpointer data)
{
	Window *window = data;
	PreviewState state = preview_get_state(window->preview);
	gtk_widget_queue_draw(window->stage);
	if (state == window->last_state)
		return;
	if (state == PREVIEW_FAILED || (state == PREVIEW_STOPPED && window->last_state == PREVIEW_RUNNING))
		forget_fetched(window);
	window->last_state = state;
	if (state == PREVIEW_RUNNING) {
		learn_class(window);
	} else if (state == PREVIEW_FAILED) {
		const char *message = preview_get_message(window->preview);
		g_autofree char *text =
			preview_is_ordinary(window->preview) ?
				g_strdup(_("It opened an ordinary window: this is a program, not a dockapp.")) :
			message ? g_strdup_printf(_("It showed nothing. It said: %s"), message) :
				  g_strdup(_("It showed nothing."));
		set_status(window, text);
	}
	refresh_card(window);
}

/* Card */

static void install_selected(Window *window);

static void on_details_ready(GObject *source, GAsyncResult *result, gpointer data)
{
	g_autoptr(GError) error = NULL;
	PackageDetails *details = packages_query_finish(result, &error);
	/* Another card is shown by now, or none. */
	if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
		return;
	Window *window = data;
	g_clear_object(&window->query);
	window->package_details = details;
	refresh_card(window);
	if (!window->install_when_read)
		return;
	window->install_when_read = FALSE;
	if (details) {
		install_selected(window);
	} else if (error) {
		g_autofree char *text = g_strdup_printf(_("The package's details could not be read: %s"), error->message);
		set_status(window, text);
	} else {
		set_status(window, _("No repository of this system has its package. If the package list is old or "
				     "missing, update it in Add/Remove Programs."));
	}
}

static void query_package(Window *window)
{
	if (window->query)
		g_cancellable_cancel(window->query);
	g_clear_object(&window->query);
	g_clear_pointer(&window->package_details, package_details_free);
	const Dockapp *dockapp = selected_dockapp(window);
	if (!dockapp || !dockapp->package)
		return;
	window->query = g_cancellable_new();
	packages_query_async(window->packages, dockapp->package, window->query, on_details_ready, window);
}

static int place_of(const SessionIcon *icon)
{
	return icon ? (int)icon->place : -1;
}

/* The controls start with what is there of the dockapp, not with what was
 * chosen for another one. */
static void show_icon_place(Window *window)
{
	const SessionIcon *icon = selected_icon(window);
	window->icon_place = place_of(icon);
	if (!icon || icon->place == PLACE_DRAWER)
		return;
	window->filling = TRUE;
	gtk_combo_box_set_active(GTK_COMBO_BOX(window->place), icon->place == PLACE_DOCK);
	window->filling = FALSE;
}

static void reset_choices(Window *window)
{
	window->instance_index = 0;
	window->spot.first_free = TRUE;
	window->install_when_read = FALSE;
	window->filling = TRUE;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(window->autostart), TRUE);
	window->filling = FALSE;
	show_icon_place(window);
}

/* An icon view gives its items a text but no name, and Orca reads the name. */
static void name_item(Window *window, GtkTreePath *path, GtkTreeIter *iter)
{
	g_autofree char *name = NULL;
	gtk_tree_model_get(GTK_TREE_MODEL(window->items), iter, COLUMN_NAME, &name, -1);
	g_autoptr(AtkObject) item = atk_object_ref_accessible_child(gtk_widget_get_accessible(window->gallery),
								    gtk_tree_path_get_indices(path)[0]);
	if (item)
		atk_object_set_name(item, name);
}

static void on_selection_changed(GtkIconView *view, gpointer data)
{
	Window *window = data;
	if (window->filling)
		return;
	g_autolist(GtkTreePath) paths = gtk_icon_view_get_selected_items(view);
	GtkTreeIter iter;
	if (!paths || !gtk_tree_model_get_iter(GTK_TREE_MODEL(window->items), &iter, paths->data))
		return;
	name_item(window, paths->data, &iter);
	g_autofree char *id = NULL;
	gtk_tree_model_get(GTK_TREE_MODEL(window->items), &iter, COLUMN_ID, &id, -1);
	if (g_strcmp0(id, window->selected) == 0)
		return;
	stop_preview(window);
	g_set_str(&window->selected, id);
	reset_choices(window);
	if (!window->busy)
		set_status(window, "");
	query_package(window);
	refresh_card(window);
	gtk_widget_queue_draw(window->stage);
}

static char *describe_state(const Window *window, const Dockapp *dockapp, const SessionIcon *icon)
{
	g_autofree char *reason = unavailable_reason(window, dockapp);
	if (icon) {
		g_autofree char *where = picker_describe(window->session, icon);
		const char *login = (session_is_wayland(window->session) ? dockapp->autostart : icon->autostart) ?
					    _("starts with the session") :
					    _("does not start with the session");
		return g_strdup_printf("%s: %s, %s", icon->running ? _("Running") : _("Stopped"), where, login);
	}
	if (dockapp->local && !is_installed(window, dockapp))
		return g_strdup_printf(_("Its program is gone: %s"), dockapp->command[0]);
	const char *installed = !is_installed(window, dockapp)	       ? _("Not installed.") :
				session_can_control(window->session) ? _("Installed, not in use.") :
								       _("Installed.");
	return reason ? g_strdup_printf("%s %s", installed, reason) : g_strdup(installed);
}

static void fill_instances(Window *window, const Dockapp *dockapp, const GPtrArray *icons)
{
	GtkComboBoxText *combo = GTK_COMBO_BOX_TEXT(window->instance);
	gboolean several = can_copy(window, dockapp);
	window->filling = TRUE;
	gtk_combo_box_text_remove_all(combo);
	for (guint i = 0; i < icons->len; i++) {
		g_autofree char *where = picker_describe(window->session, icons->pdata[i]);
		gtk_combo_box_text_append_text(combo, where);
	}
	if (several)
		gtk_combo_box_text_append_text(combo, _("Another one"));
	int index = window->instance_index < 0 ? (int)icons->len : MIN(window->instance_index, (int)icons->len - 1);
	gtk_combo_box_set_active(GTK_COMBO_BOX(combo), index);
	window->filling = FALSE;
	gtk_widget_set_visible(window->instance, icons->len > 1 || (icons->len && several));
}

static void set_label(GtkWidget *label, const char *text)
{
	gtk_label_set_text(GTK_LABEL(label), text);
}

/* The whole text, where it does not fit. */
static gboolean on_query_tooltip(GtkWidget *widget, int x, int y, gboolean keyboard, GtkTooltip *tooltip, gpointer data)
{
	GtkLabel *label = GTK_LABEL(widget);
	if (!pango_layout_is_ellipsized(gtk_label_get_layout(label)))
		return FALSE;
	gtk_tooltip_set_text(tooltip, gtk_label_get_text(label));
	return TRUE;
}

static SessionPlace chosen_place(const Window *window)
{
	return gtk_combo_box_get_active(GTK_COMBO_BOX(window->place)) == 1 ? PLACE_DOCK : PLACE_CLIP;
}

static void refresh_preview_box(Window *window, const Dockapp *dockapp)
{
	PreviewState state = preview_get_state(window->preview);
	gboolean active = window->fetching || state == PREVIEW_STARTING || state == PREVIEW_RUNNING;
	const char *modes[] = {_("Live"), _("Demonstration"), _("Picture")};
	const char *mode = window->fetching		    ? _("Downloading…") :
			   state == PREVIEW_STARTING	    ? _("Starting…") :
			   state == PREVIEW_RUNNING	    ? modes[dockapp->preview] :
			   dockapp->preview == PREVIEW_LIVE ? _("Test: live") :
			   dockapp->preview == PREVIEW_DEMO ? _("Test: demonstration") :
							      _("Picture only");
	gtk_button_set_label(GTK_BUTTON(window->test), active ? _("Stop _test") : _("_Test here"));
	gboolean testable = dockapp->preview != PREVIEW_IMAGE && (dockapp->package || is_installed(window, dockapp));
	gtk_widget_set_sensitive(window->test, active || (testable && !window->busy));
	set_label(window->mode, mode);
	gtk_widget_set_tooltip_text(window->test, dockapp->preview_note);
	const char *version = packages_version(window->packages, dockapp->package);
	if (!version)
		version = dockapp->version;
	if (!version && window->package_details)
		version = window->package_details->version;
	set_label(window->version, version ? version : _("Not known"));
}

static void refresh_actions(Window *window, const Dockapp *dockapp, const SessionIcon *icon)
{
	gboolean wayland = session_is_wayland(window->session);
	gboolean installed = is_installed(window, dockapp);
	g_autofree char *reason = unavailable_reason(window, dockapp);
	SessionPlace place = chosen_place(window);
	gboolean place_exists = session_has_place(window->session, place);

	const char *action;
	if (icon)
		action = icon->place == PLACE_DOCK ? _("_Remove from the Dock") :
			 icon->place == PLACE_CLIP ? _("_Remove from the Clip") :
						     _("_Remove from the drawer");
	else if (!installed && !dockapp->local)
		action = _("_Install");
	else
		action = place == PLACE_DOCK ? _("_Add to the Dock") : _("_Add to the Clip");
	gtk_button_set_label(GTK_BUTTON(window->main_action), action);
	gboolean possible = icon || (installed ? !reason && place_exists : !dockapp->local);
	gtk_widget_set_sensitive(window->main_action, !window->busy && possible);
	gtk_widget_set_tooltip_text(window->main_action, !icon && installed ? reason : NULL);

	gtk_widget_set_visible(window->another, icon && can_copy(window, dockapp));
	gtk_widget_set_sensitive(window->another, !window->busy && installed && !reason && place_exists);

	gboolean placeable = !window->busy && installed && !reason && place_exists;
	gtk_widget_set_sensitive(window->map, placeable);
	g_autofree char *spot = NULL;
	if (icon)
		spot = g_strdup(_("F_ind or move…"));
	else if (window->spot.first_free)
		spot = g_strdup(_("First free p_lace"));
	else
		spot = picker_describe_spot(window->session, &window->spot);
	gtk_button_set_label(GTK_BUTTON(window->map), spot);

	int number;
	const char *workspace = session_workspace(window->session, &number);
	gtk_widget_set_visible(window->everywhere, workspace && place == PLACE_CLIP && !icon);

	window->filling = TRUE;
	if (icon)
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(window->autostart),
					     wayland ? dockapp->autostart : icon->autostart);
	window->filling = FALSE;
	gtk_widget_set_sensitive(window->autostart, !window->busy && installed && !reason);

	gtk_widget_set_visible(window->configure,
			       dockapp->configure || dockapp->config_file || dockapp->options[0].flag);
	gtk_widget_set_sensitive(window->configure, !window->busy && installed);

	gtk_button_set_label(GTK_BUTTON(window->uninstall), dockapp->local  ? _("F_orget…") :
							    dockapp->source ? _("U_ninstall…") :
									      _("U_ninstall package…"));
	gtk_widget_set_sensitive(window->uninstall, !window->busy && (dockapp->local || (installed && dockapp->source) ||
								      (installed && window->package_details)));
}

static void refresh_card(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	if (!dockapp)
		return;
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	fill_instances(window, dockapp, icons);
	const SessionIcon *icon = selected_icon(window);

	g_autofree char *program = g_path_get_basename(dockapp->program);
	g_autofree char *title = g_str_equal(program, dockapp->name) ?
					 g_strdup(program) :
					 g_strdup_printf("%s (%s)", dockapp->name, program);
	set_label(window->name, title);
	set_label(window->description, dockapp->comment ?: "");
	g_autofree char *state = describe_state(window, dockapp, icon);
	set_label(window->state, state);
	g_autofree char *authors = dockapp->authors ? g_strjoinv(", ", dockapp->authors) : NULL;
	set_label(window->authors, authors ? authors : _("Not known"));
	const PackageDetails *details = window->package_details;
	g_autofree char *package =
		dockapp->source || is_built_here(dockapp) ? g_strdup(_("None: built here from its source")) :
		dockapp->local ? g_strdup(dockapp->command[0]) :
		details	       ? g_strdup_printf("%s, %s", dockapp->package, details->installed_size ?: _("size not known")) :
				 g_strdup(dockapp->package);
	set_label(window->package, package);
	g_autofree char *sessions = details_sessions(dockapp);
	set_label(window->sessions, sessions);
	window->filling = TRUE;
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(window->favorite),
				     g_hash_table_contains(window->favorites, dockapp->id));
	window->filling = FALSE;
	refresh_preview_box(window, dockapp);
	refresh_actions(window, dockapp, icon);
}

/* Actions on the session */

typedef struct {
	Window *window;
	char *id;
	SessionIcon before;
	char *name; /* of the icon that leaves to come back, or NULL */
	SessionSpot after; /* of a move, for undo_move */
	guint icons;	   /* that it has when this is done */
	char *success;
	void (*undo)(Window *window);
	/* wlmaker: for the login, once the dockapp is in place. */
	gboolean save_autostart, autostart;
	guint removing; /* icons of an uninstalled package */
	gboolean stayed;
} Job;

static void free_job(Job *job)
{
	g_free(job->id);
	g_free(job->name);
	g_free(job->success);
	g_free(job);
}

static Job *new_job(Window *window, const Dockapp *dockapp, const char *success)
{
	Job *job = g_new0(Job, 1);
	job->window = window;
	job->id = g_strdup(dockapp->id);
	job->success = g_strdup(success);
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	job->icons = icons->len;
	return job;
}

static void on_job_done(SessionResult result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	g_autoptr(GError) error = NULL;
	if (result == SESSION_OK && job->save_autostart &&
	    store_set_boolean(job->id, "Autostart", job->autostart, &error))
		load_catalog(window);
	set_status(window, error ? error->message : result == SESSION_OK ? job->success : result_text(result));
	if (result == SESSION_OK && job->undo) {
		set_offer(window, _("_Undo"), job->undo, job->id, &job->before);
		window->offer.moved_to = job->after;
	}
	if (result == SESSION_OK)
		window->claim = (Claim){.id = g_strdup(job->id), .icons = job->icons};
	free_job(job);
	show_icon_place(window);
	set_busy(window, FALSE);
	check_claim(window);
}

static SessionSpot spot_of(const SessionIcon *icon)
{
	return (SessionSpot){.place = icon->place, .workspace = icon->workspace, .x = icon->x, .y = icon->y};
}

static void add_at(Window *window, const Dockapp *dockapp, const SessionSpot *spot, gboolean autostart,
		   gboolean locked, Job *job)
{
	gboolean wayland = session_is_wayland(window->session);
	g_autofree char *first_name = dockapp_tile_name(dockapp);
	g_autofree char *name = job->name ? g_strdup(job->name) : session_free_name(window->session, first_name);
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	guint others = 0;
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *icon = icons->pdata[i];
		/* The one that left may still be listed. */
		if (g_strcmp0(icon->name, name) != 0)
			others++;
	}
	/* Written also when it is the default: the login then starts it whatever
	 * else has the same function. */
	job->save_autostart = wayland;
	job->autostart = autostart;
	const SessionDockapp what = {
		.id = dockapp->id,
		.name = name,
		.wm_class = dockapp->wm_class,
		.argv = (const char *const *)dockapp_command(dockapp, wayland),
		.copies = others + 1,
		.autostart = autostart,
		.locked = locked,
	};
	set_busy(window, TRUE);
	session_add(window->session, &what, spot, on_job_done, job);
}

static gboolean confirm(Window *window, const char *title, const char *text, const char *action)
{
	GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(window->window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
						   GTK_BUTTONS_CANCEL, "%s", title);
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", text);
	gtk_dialog_add_button(GTK_DIALOG(dialog), action, GTK_RESPONSE_OK);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
	int response = gtk_dialog_run(GTK_DIALOG(dialog));
	gtk_widget_destroy(dialog);
	return response == GTK_RESPONSE_OK;
}

/* Whether the user lets a dockapp of their own run outside the preview. */
static gboolean confirm_local(Window *window, const Dockapp *dockapp)
{
	if (!dockapp->local || dockapp->trusted)
		return TRUE;
	g_autofree char *text = g_strdup_printf(
		_("%s\n\nIt did not come from the system's packages. Outside the test it can do all that you can: read "
		  "your files, use the network. Add it only if you know where it came from."),
		dockapp->command[0]);
	if (!confirm(window, _("Let this program run?"), text, _("_Let it run")))
		return FALSE;
	g_autoptr(GError) error = NULL;
	if (!store_set_boolean(dockapp->id, "Trusted", TRUE, &error)) {
		set_status(window, error->message);
		return FALSE;
	}
	return TRUE;
}

/* wlmaker knows a dockapp only by the name of its tile. */
static gboolean is_name_taken(const Window *window, const Dockapp *dockapp, const char *name)
{
	const GPtrArray *icons = session_icons(window->session);
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *icon = icons->pdata[i];
		if (icon->dockapp && g_strcmp0(icon->name, name) == 0 &&
		    picker_find_dockapp(window->catalog, icon) != dockapp)
			return TRUE;
	}
	return FALSE;
}

static void add_selected(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	stop_preview(window);
	g_autofree char *name = dockapp_tile_name(dockapp);
	if (!name) {
		set_status(window, _("Test it once first: the test finds out what its tile is called."));
		return;
	}
	if (session_is_wayland(window->session) && is_name_taken(window, dockapp, name)) {
		g_autofree char *text = g_strdup_printf(
			_("There is already a tile called %s, of another dockapp. Remove that one first."), name);
		set_status(window, text);
		return;
	}
	if (!confirm_local(window, dockapp))
		return;
	SessionSpot spot = window->spot;
	spot.place = chosen_place(window);
	int number;
	gboolean everywhere = !session_workspace(window->session, &number) ||
			      gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(window->everywhere));
	spot.workspace = everywhere ? ALL_WORKSPACES : number;
	g_autofree char *success = g_strdup_printf(
		spot.place == PLACE_DOCK ? _("%s is in the Dock.") : _("%s is in the Clip."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	job->icons++;
	window->instance_index = 0;
	window->spot.first_free = TRUE;
	add_at(window, dockapp, &spot, gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(window->autostart)), FALSE, job);
}

static void undo_remove(Window *window)
{
	g_autofree char *id = g_strdup(window->offer.id);
	const Dockapp *dockapp = catalog_find(window->catalog, id);
	if (!dockapp)
		return;
	SessionSpot spot = spot_of(&window->offer.icon);
	g_autofree char *success = g_strdup_printf(_("%s is back."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	job->icons++;
	add_at(window, dockapp, &spot, window->offer.icon.autostart, window->offer.icon.locked, job);
}

static void remove_selected(Window *window, const SessionIcon *icon)
{
	const Dockapp *dockapp = selected_dockapp(window);
	if (icon->locked) {
		if (!confirm(window, _("This icon is locked. Remove it?"),
			     _("It is locked so that it does not leave by accident. Its package and settings stay."),
			     _("_Remove")))
			return;
		/* The session can have changed meanwhile. */
		icon = selected_icon(window);
		if (!icon)
			return;
	}
	g_autofree char *success = g_strdup_printf(_("%s was removed. Its package and settings stay."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	job->before = *icon;
	if (icon->place == PLACE_DRAWER)
		job->before = (SessionIcon){.place = PLACE_CLIP, .y = 1, .locked = icon->locked};
	job->before.autostart = session_is_wayland(window->session) ? dockapp->autostart : icon->autostart;
	job->icons--;
	job->undo = undo_remove;
	set_busy(window, TRUE);
	session_remove(window->session, icon, on_job_done, job);
}

static void undo_move(Window *window)
{
	const Dockapp *dockapp = catalog_find(window->catalog, window->offer.id);
	if (!dockapp)
		return;
	const SessionSpot *now = &window->offer.moved_to;
	const SessionIcon *icon = NULL;
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	for (guint i = 0; i < icons->len; i++) {
		const SessionIcon *other = icons->pdata[i];
		if (icons->len == 1 || (other->place == now->place && other->workspace == now->workspace &&
					other->x == now->x && other->y == now->y))
			icon = other;
	}
	if (!icon) {
		set_status(window, result_text(SESSION_GONE));
		return;
	}
	SessionSpot spot = spot_of(&window->offer.icon);
	Job *job = new_job(window, dockapp, _("It is back where it was."));
	set_busy(window, TRUE);
	session_move(window->session, icon, &spot, on_job_done, job);
}

static void on_spot_chosen(const SessionSpot *spot, gpointer data)
{
	Window *window = data;
	const SessionIcon *icon = selected_icon(window);
	const Dockapp *dockapp = selected_dockapp(window);
	SessionSpot target = *spot;
	gtk_popover_popdown(gtk_menu_button_get_popover(GTK_MENU_BUTTON(window->map)));
	if (!icon) {
		window->spot = target;
		refresh_card(window);
		return;
	}
	if (target.place == icon->place && !target.first_free && target.x == icon->x && target.y == icon->y)
		return;
	/* What the Dock or a drawer showed everywhere, the Clip does too. */
	target.workspace = icon->place == PLACE_CLIP && target.place == PLACE_CLIP ? icon->workspace : ALL_WORKSPACES;
	g_autofree char *success = g_strdup_printf(_("%s was moved."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	job->before = *icon;
	job->after = target;
	g_autoptr(GPtrArray) copies = icons_of(window, dockapp);
	/* Among several, the first free place does not tell which one moved. */
	job->undo = icon->place == PLACE_DRAWER || (target.first_free && copies->len > 1) ? NULL : undo_move;
	set_busy(window, TRUE);
	session_move(window->session, icon, &target, on_job_done, job);
}

static void on_map_opened(GtkToggleButton *button, gpointer data)
{
	Window *window = data;
	if (!gtk_toggle_button_get_active(button))
		return;
	GtkWidget *popover = GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(button)));
	GtkWidget *old = gtk_bin_get_child(GTK_BIN(popover));
	if (old)
		gtk_widget_destroy(old);
	int workspace;
	if (!session_workspace(window->session, &workspace))
		workspace = ALL_WORKSPACES;
	gtk_container_add(GTK_CONTAINER(popover),
			  picker_new(window->session, window->catalog, chosen_place(window), workspace,
				     selected_icon(window), on_spot_chosen, window));
}

static void on_place_changed(GtkComboBox *combo, gpointer data)
{
	Window *window = data;
	if (window->filling)
		return;
	window->spot.first_free = TRUE;
	refresh_card(window);
}

static void on_instance_changed(GtkComboBox *combo, gpointer data)
{
	Window *window = data;
	if (window->filling)
		return;
	g_autoptr(GPtrArray) icons = icons_of(window, selected_dockapp(window));
	int active = gtk_combo_box_get_active(combo);
	window->instance_index = active >= (int)icons->len ? -1 : active;
	show_icon_place(window);
	refresh_card(window);
}

static void on_autostart_toggled(GtkToggleButton *button, gpointer data)
{
	Window *window = data;
	const SessionIcon *icon = selected_icon(window);
	if (window->filling || !icon)
		return;
	const Dockapp *dockapp = selected_dockapp(window);
	gboolean autostart = gtk_toggle_button_get_active(button);
	g_autofree char *success =
		g_strdup_printf(autostart ? _("%s starts with the session.") : _("%s does not start with the session."),
				dockapp->name);
	if (session_is_wayland(window->session)) {
		g_autoptr(GError) error = NULL;
		gboolean saved = store_set_boolean(dockapp->id, "Autostart", autostart, &error);
		set_status(window, saved ? success : error->message);
		return;
	}
	Job *job = new_job(window, dockapp, success);
	set_busy(window, TRUE);
	session_set_autostart(window->session, icon, autostart, on_job_done, job);
}

/* Packages */

static void on_test_offer(Window *window)
{
	set_status(window, "");
	on_test_clicked(NULL, window);
}

static void on_installed(GObject *source, GAsyncResult *result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	g_autofree char *problem = packages_change_finish(result);
	packages_reload(window->packages);
	const Dockapp *dockapp = catalog_find(window->catalog, job->id);
	if (dockapp && packages_version(window->packages, dockapp->package)) {
		set_status(window, job->success);
		if (dockapp == selected_dockapp(window) && dockapp->preview != PREVIEW_IMAGE)
			set_offer(window, _("_Test here"), on_test_offer, job->id, NULL);
	} else {
		set_status(window, problem ?: _("Nothing was installed."));
	}
	free_job(job);
	set_busy(window, FALSE);
}

static void install_selected(Window *window)
{
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	const Dockapp *dockapp = selected_dockapp(window);
	const PackageDetails *details = window->package_details;
	if (!details) {
		/* The package list may be newer than the last reading. */
		if (!window->query)
			query_package(window);
		window->install_when_read = TRUE;
		set_status(window, _("Reading the package's details…"));
		return;
	}
	g_autofree char *text = g_strdup_printf(
		_("Package: %s %s\nRepository: %s\nDownload: %s\nSize installed: %s\nNeeds: %s\n\nThe system's "
		  "installer asks for authorization. Installing does not add it to the Dock or the Clip."),
		dockapp->package, details->version, details->repository ?: _("not known"),
		details->download_size ?: _("not known"), details->installed_size ?: _("not known"),
		details->depends ?: _("nothing else"));
	if (!confirm(window, _("Install this dockapp?"), text, _("_Install")))
		return;
	stop_preview(window);
	g_autofree char *success = g_strdup_printf(_("%s is installed. Test it or add it."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	set_status(window, _("Installing…"));
	set_busy(window, TRUE);
	packages_change_async((const char *[]){dockapp->package, NULL}, FALSE, NULL, on_installed, job);
}

/* Dockapps that no package has */

/* A job that is not about icons. */
static void end_job(Job *job, const char *status)
{
	Window *window = job->window;
	set_status(window, status);
	free_job(job);
	set_busy(window, FALSE);
}

static void show_build_log(Window *window)
{
	g_autofree char *path = source_log_path();
	g_autofree char *uri = g_filename_to_uri(path, NULL, NULL);
	g_autoptr(GError) error = NULL;
	if (!gtk_show_uri_on_window(GTK_WINDOW(window->window), uri, GDK_CURRENT_TIME, &error))
		set_status(window, error->message);
}

/* Those of packages that are not installed, or NULL. */
static char **lacking(const Window *window, char *const *packages)
{
	g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
	for (; packages && *packages; packages++)
		if (!packages_version(window->packages, *packages))
			g_strv_builder_add(builder, *packages);
	char **names = g_strv_builder_end(builder);
	if (!*names)
		g_clear_pointer(&names, g_strfreev);
	return names;
}

static void on_source_built(GObject *source, GAsyncResult *result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	g_autoptr(GError) error = NULL;
	g_autoptr(SourceBuild) build = source_build_finish(result, &error);
	g_clear_object(&window->building);
	const Dockapp *dockapp = catalog_find(window->catalog, job->id);
	if (!build || !dockapp) {
		g_autofree char *id = g_strdup(job->id);
		gboolean log = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_FAILED) ||
			       g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);
		end_job(job, error ? error->message : "");
		if (log)
			set_offer(window, _("What it _said"), show_build_log, id, NULL);
		return;
	}
	/* The catalog says which program, and with what arguments. */
	const char *program = build->programs[0];
	for (char **path = build->programs; *path; path++) {
		g_autofree char *name = g_path_get_basename(*path);
		if (g_str_equal(name, dockapp->command[0]))
			program = *path;
	}
	if (!store_install_source(dockapp, program, &error)) {
		end_job(job, error->message);
		return;
	}
	load_catalog(window);
	dockapp = catalog_find(window->catalog, job->id);
	g_auto(GStrv) missing = lacking(window, build->packages);
	g_autofree char *names = missing ? g_strjoinv(", ", missing) : NULL;
	g_autofree char *status = missing ? g_strdup_printf(_("It is built, and needs these packages to run: %s"), names) :
					    g_strdup(job->success);
	g_autofree char *id = g_strdup(job->id);
	end_job(job, status);
	/* What its tile is called is seen in the test. */
	if (!missing && !dockapp->wm_class && dockapp == selected_dockapp(window))
		start_preview(window, dockapp);
	else if (!missing && dockapp == selected_dockapp(window) && dockapp->preview != PREVIEW_IMAGE)
		set_offer(window, _("_Test here"), on_test_offer, id, NULL);
}

static void cancel_build(Window *window)
{
	set_status(window, _("Cancelling…"));
	g_cancellable_cancel(window->building);
}

static void build_source(Job *job)
{
	Window *window = job->window;
	const Dockapp *dockapp = catalog_find(window->catalog, job->id);
	set_status(window, _("Downloading and building it…"));
	set_offer(window, _("_Cancel"), cancel_build, job->id, NULL);
	window->building = g_cancellable_new();
	source_build_async(dockapp->id, (const char *const *)dockapp->source, dockapp->sha256, dockapp->subdirectory,
			   window->building, on_source_built, job);
}

static void on_needs_installed(GObject *source, GAsyncResult *result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	g_autofree char *problem = packages_change_finish(result);
	packages_reload(window->packages);
	const Dockapp *dockapp = catalog_find(window->catalog, job->id);
	g_auto(GStrv) missing = dockapp ? lacking(window, dockapp->needs) : NULL;
	if (!dockapp || missing)
		end_job(job, problem ?: _("Nothing was installed."));
	else
		build_source(job);
}

static void install_source(Window *window, const Dockapp *dockapp)
{
	g_auto(GStrv) missing = lacking(window, dockapp->needs);
	g_autofree char *names = missing ? g_strjoinv(", ", missing) : NULL;
	g_autoptr(GUri) uri = g_uri_parse(dockapp->source[0], G_URI_FLAGS_NONE, NULL);
	g_autoptr(GString) text = g_string_new(NULL);
	g_string_printf(text,
			_("No package of this system has it. Its source comes from %s and is built here, apart from your "
			  "files and the network. It goes only in your home, and leaves with Uninstall.\n\nIt is an old "
			  "program of other people: in the Dock it can do all that you can."),
			uri ? g_uri_get_host(uri) : dockapp->source[0]);
	if (missing)
		g_string_append_printf(text, _("\n\nIt also needs these packages, for the whole system: %s"), names);
	if (!confirm(window, _("Install this dockapp from its source?"), text->str, _("_Install")))
		return;
	stop_preview(window);
	g_autofree char *success = g_strdup_printf(_("%s is installed. Test it or add it."), dockapp->name);
	Job *job = new_job(window, dockapp, success);
	set_busy(window, TRUE);
	if (missing) {
		set_status(window, _("Installing…"));
		packages_change_async((const char *const *)missing, FALSE, NULL, on_needs_installed, job);
	} else {
		build_source(job);
	}
}

static void uninstall_source(Window *window, const Dockapp *dockapp)
{
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	if (icons->len) {
		set_status(window, _("Remove it from the Dock or the Clip first."));
		return;
	}
	if (!confirm(window, _("Uninstall this dockapp?"),
		     _("What was built from its source is deleted. Its settings in your home stay."), _("_Uninstall")))
		return;
	stop_preview(window);
	g_autofree char *success = g_strdup_printf(_("%s was uninstalled."), dockapp->name);
	g_autofree char *id = g_strdup(dockapp->id);
	g_autoptr(GError) error = NULL;
	if (!store_forget_local(id, &error)) {
		set_status(window, error->message);
		return;
	}
	source_remove(id);
	load_catalog(window);
	set_status(window, success);
}

static void on_orphan_removed(SessionResult result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	job->stayed |= result != SESSION_OK && result != SESSION_GONE;
	if (--job->removing)
		return;
	g_autofree char *stayed = g_strdup_printf(
		_("%s was uninstalled, but an icon of it is still there. Remove it with the mouse."), job->id);
	set_status(window, job->stayed ? stayed : job->success);
	free_job(job);
	set_busy(window, FALSE);
}

/* The package is gone; so go the icons that would start nothing. */
static void remove_icons_of_package(Job *job)
{
	Window *window = job->window;
	job->removing = 1;
	for (guint i = 0; i < window->catalog->dockapps->len; i++) {
		const Dockapp *dockapp = window->catalog->dockapps->pdata[i];
		if (g_strcmp0(dockapp->package, job->id) != 0)
			continue;
		g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
		for (guint j = 0; j < icons->len; j++) {
			job->removing++;
			session_remove(window->session, icons->pdata[j], on_orphan_removed, job);
		}
	}
	on_orphan_removed(SESSION_OK, job);
}

static void on_uninstalled(GObject *source, GAsyncResult *result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	g_autofree char *problem = packages_change_finish(result);
	packages_reload(window->packages);
	if (!packages_version(window->packages, job->id)) {
		remove_icons_of_package(job);
		return;
	}
	set_status(window, problem ?: _("Nothing was uninstalled; the Dock and the Clip are as they were."));
	free_job(job);
	set_busy(window, FALSE);
}

static void uninstall_selected(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	const PackageDetails *details = window->package_details;
	if (details->required_by || dockapp->essential) {
		g_autofree char *text = g_strdup_printf(
			_("The package %s is part of the session or needed by other packages (%s). You can remove just "
			  "the icon from the Dock or the Clip."),
			dockapp->package, details->required_by ?: _("Big WindowMaker"));
		set_status(window, text);
		return;
	}
	g_autoptr(GString) text = g_string_new(NULL);
	g_string_printf(text, _("The package %s leaves the system, for every user. Settings in your home stay."),
			dockapp->package);
	for (guint i = 0; i < window->catalog->dockapps->len; i++) {
		const Dockapp *other = window->catalog->dockapps->pdata[i];
		if (g_strcmp0(other->package, dockapp->package) != 0)
			continue;
		g_autoptr(GPtrArray) icons = icons_of(window, other);
		if (other != dockapp)
			g_string_append_printf(text, _("\nIt also has: %s."), other->name);
		if (icons->len)
			g_string_append_printf(text, _("\nIn use now, and removed too: %s."), other->name);
	}
	if (!confirm(window, _("Uninstall this package?"), text->str, _("_Uninstall")))
		return;
	stop_preview(window);
	g_autofree char *success = g_strdup_printf(_("%s was uninstalled."), dockapp->package);
	Job *job = new_job(window, dockapp, success);
	g_set_str(&job->id, dockapp->package);
	set_status(window, _("Uninstalling…"));
	set_busy(window, TRUE);
	packages_change_async((const char *[]){dockapp->package, NULL}, TRUE, NULL, on_uninstalled, job);
}

static void forget_selected(Window *window)
{
	const Dockapp *dockapp = selected_dockapp(window);
	g_autoptr(GPtrArray) icons = icons_of(window, dockapp);
	if (icons->len) {
		set_status(window, _("Remove it from the Dock or the Clip first."));
		return;
	}
	/* Built here from an archive: the archive is what the user has. */
	gboolean built = is_built_here(dockapp);
	g_autofree char *text =
		built ? g_strdup(_("It leaves My dockapps, and what was built from its source is deleted.")) :
			g_strdup_printf(_("It leaves My dockapps. The file stays: %s"), dockapp->command[0]);
	if (!confirm(window, _("Forget this dockapp?"), text, _("_Forget")))
		return;
	stop_preview(window);
	g_autofree char *id = g_strdup(dockapp->id);
	g_autoptr(GError) error = NULL;
	if (!store_forget_local(id, &error)) {
		set_status(window, error->message);
		return;
	}
	if (built)
		source_remove(id);
	load_catalog(window);
}

static void on_main_action(GtkButton *button, gpointer data)
{
	Window *window = data;
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	const Dockapp *dockapp = selected_dockapp(window);
	const SessionIcon *icon = selected_icon(window);
	if (window->busy || !dockapp)
		return;
	if (icon)
		remove_selected(window, icon);
	else if (is_installed(window, dockapp))
		add_selected(window);
	else if (dockapp->source)
		install_source(window, dockapp);
	else
		install_selected(window);
}

/* One more of what is there already, at the first free place. */
static void on_another(GtkButton *button, gpointer data)
{
	Window *window = data;
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	if (window->busy || !selected_icon(window))
		return;
	window->spot.first_free = TRUE;
	add_selected(window);
}

static void on_uninstall(GtkButton *button, gpointer data)
{
	Window *window = data;
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	const Dockapp *dockapp = selected_dockapp(window);
	if (window->busy || !dockapp)
		return;
	if (dockapp->local)
		forget_selected(window);
	else if (dockapp->source)
		uninstall_source(window, dockapp);
	else
		uninstall_selected(window);
}

/* Settings of a dockapp */

static void restart_at(SessionResult result, gpointer data)
{
	Job *job = data;
	Window *window = job->window;
	const Dockapp *dockapp = catalog_find(window->catalog, job->id);
	if (result != SESSION_OK || !dockapp) {
		on_job_done(result, job);
		return;
	}
	SessionSpot spot = spot_of(&job->before);
	add_at(window, dockapp, &spot, job->before.autostart, job->before.locked, job);
}

/* The running one keeps its old arguments: it leaves and comes back. */
static void apply_command(Window *window, const char *const *command)
{
	const Dockapp *dockapp = selected_dockapp(window);
	g_autofree char *id = g_strdup(dockapp->id);
	g_autoptr(GError) error = NULL;
	/* Of one built here the user's file is what says where it is. */
	g_auto(GStrv) defaults = NULL;
	if (!command && dockapp->source) {
		defaults = g_strdupv(dockapp->command);
		g_set_str(&defaults[0], dockapp->program);
		command = (const char *const *)defaults;
	}
	if (!store_set_list(id, "Command", command, &error)) {
		set_status(window, error->message);
		return;
	}
	/* Before the new arguments: they are what tells two copies apart. */
	const SessionIcon *icon = selected_icon(window);
	load_catalog(window);
	dockapp = catalog_find(window->catalog, id);
	set_status(window, _("Saved."));
	if (!icon || icon->place == PLACE_DRAWER)
		return;
	Job *job = new_job(window, dockapp, _("Saved; it started again with the new settings."));
	job->before = *icon;
	job->name = g_strdup(icon->name);
	job->before.autostart = session_is_wayland(window->session) ? dockapp->autostart : icon->autostart;
	set_busy(window, TRUE);
	session_remove(window->session, icon, restart_at, job);
}

/* Without a template the file starts empty, as the program itself creates it. */
static gboolean create_config_file(GFile *file, const Dockapp *dockapp, GError **error)
{
	if (!dockapp->config_template) {
		g_autoptr(GFileOutputStream) empty = g_file_create(file, G_FILE_CREATE_NONE, NULL, error);
		return empty != NULL;
	}
	g_autofree char *directory = dockapp->source ? source_directory(dockapp->id) : g_strdup("/");
	g_autofree char *path = g_build_filename(directory, dockapp->config_template, NULL);
	g_autoptr(GFile) template = g_file_new_for_path(path);
	g_autoptr(GFile) parent = g_file_get_parent(file);
	g_file_make_directory_with_parents(parent, NULL, NULL);
	return g_file_copy(template, file, G_FILE_COPY_TARGET_DEFAULT_PERMS, NULL, NULL, NULL, error);
}

static void open_config_file(Window *window, const Dockapp *dockapp)
{
	g_autofree char *path = g_build_filename(g_get_home_dir(), dockapp->config_file, NULL);
	g_autoptr(GFile) file = g_file_new_for_path(path);
	g_autoptr(GError) error = NULL;
	if (!g_file_query_exists(file, NULL) && !create_config_file(file, dockapp, &error)) {
		set_status(window, error->message);
		return;
	}
	/* What was saved in the Center would go on hiding the file. */
	if (dockapp->command_override && !dockapp->source)
		apply_command(window, NULL);
	g_autofree char *uri = g_file_get_uri(file);
	if (!gtk_show_uri_on_window(GTK_WINDOW(window->window), uri, GDK_CURRENT_TIME, &error)) {
		set_status(window, error->message);
		return;
	}
	g_autofree char *text = g_strdup_printf(
		_("%s is open in the editor. It applies to every copy, the next time each one starts."), path);
	set_status(window, text);
}

/* The value after flag in argv, or "". */
static const char *option_value(char *const *argv, const char *flag)
{
	for (; *argv; argv++)
		if (g_str_equal(*argv, flag) && argv[1])
			return argv[1];
	return "";
}

static void ask_options(Window *window, const Dockapp *dockapp)
{
	enum { EDIT_FILE = 1, DEFAULTS };
	GtkWidget *dialog = gtk_dialog_new_with_buttons(dockapp->name, GTK_WINDOW(window->window), GTK_DIALOG_MODAL,
							_("_Defaults"), DEFAULTS, _("_Cancel"), GTK_RESPONSE_CANCEL,
							_("_Save"), GTK_RESPONSE_OK, NULL);
	if (dockapp->config_file)
		gtk_dialog_add_button(GTK_DIALOG(dialog), _("_Edit its file"), EDIT_FILE);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);
	GtkWidget *grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
	gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
	char **argv = dockapp_command(dockapp, session_is_wayland(window->session));
	GtkWidget *entries[DOCKAPP_OPTIONS] = {NULL};
	for (int i = 0; i < DOCKAPP_OPTIONS && dockapp->options[i].flag; i++) {
		GtkWidget *label = gtk_label_new(dockapp->options[i].name);
		entries[i] = gtk_entry_new();
		gtk_label_set_xalign(GTK_LABEL(label), 1);
		gtk_label_set_mnemonic_widget(GTK_LABEL(label), entries[i]);
		gtk_entry_set_text(GTK_ENTRY(entries[i]), option_value(argv, dockapp->options[i].flag));
		gtk_entry_set_activates_default(GTK_ENTRY(entries[i]), TRUE);
		gtk_widget_set_hexpand(entries[i], TRUE);
		gtk_grid_attach(GTK_GRID(grid), label, 0, i, 1, 1);
		gtk_grid_attach(GTK_GRID(grid), entries[i], 1, i, 1, 1);
	}
	GtkWidget *problem = gtk_label_new(NULL);
	gtk_grid_attach(GTK_GRID(grid), problem, 0, DOCKAPP_OPTIONS, 2, 1);
	gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), grid);
	gtk_widget_show_all(dialog);

	for (;;) {
		int response = gtk_dialog_run(GTK_DIALOG(dialog));
		if (response != GTK_RESPONSE_OK) {
			gtk_widget_destroy(dialog);
			if (response == EDIT_FILE)
				open_config_file(window, dockapp);
			else if (response == DEFAULTS)
				apply_command(window, NULL);
			return;
		}
		g_autoptr(GPtrArray) command = g_ptr_array_new_null_terminated(8, g_free, TRUE);
		g_ptr_array_add(command, g_strdup(dockapp->source ? dockapp->program : dockapp->command[0]));
		for (char **word = dockapp->command + 1; *word; word++)
			g_ptr_array_add(command, g_strdup(*word));
		const char *wrong = NULL;
		for (int i = 0; i < DOCKAPP_OPTIONS && entries[i] && !wrong; i++) {
			const DockappOption *option = &dockapp->options[i];
			const char *value = gtk_entry_get_text(GTK_ENTRY(entries[i]));
			guint flag;
			gboolean usual = g_ptr_array_find_with_equal_func(command, option->flag, g_str_equal, &flag) &&
					 flag + 1 < command->len;
			/* One that it does without can stay empty. */
			if (!usual && !*value)
				continue;
			g_autofree char *whole = g_strdup_printf("^(?:%s)$", option->pattern);
			if (!g_regex_match_simple(whole, value, 0, 0)) {
				wrong = option->name;
			} else if (usual) {
				g_set_str((char **)&command->pdata[flag + 1], value);
			} else {
				g_ptr_array_add(command, g_strdup(option->flag));
				g_ptr_array_add(command, g_strdup(value));
			}
		}
		if (!wrong) {
			gtk_widget_destroy(dialog);
			apply_command(window, (const char *const *)command->pdata);
			return;
		}
		g_autofree char *text = g_strdup_printf(_("This value is not valid: %s"), wrong);
		gtk_label_set_text(GTK_LABEL(problem), text);
	}
}

static void on_configure(GtkButton *button, gpointer data)
{
	Window *window = data;
	g_autoptr(Catalog) asked = catalog_ref(window->catalog);
	const Dockapp *dockapp = selected_dockapp(window);
	g_autoptr(GError) error = NULL;
	if (dockapp->options[0].flag) {
		ask_options(window, dockapp);
	} else if (dockapp->configure) {
		if (!g_spawn_async(NULL, dockapp->configure, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error))
			set_status(window, error->message);
	} else {
		open_config_file(window, dockapp);
	}
}

static void on_favorite_toggled(GtkToggleButton *button, gpointer data)
{
	Window *window = data;
	if (window->filling || !window->selected)
		return;
	gboolean favorite = gtk_toggle_button_get_active(button);
	g_autoptr(GError) error = NULL;
	if (!store_set_favorite(window->selected, favorite, &error)) {
		set_status(window, error->message);
		refresh_card(window);
	} else if (favorite) {
		g_hash_table_add(window->favorites, g_strdup(window->selected));
	} else {
		g_hash_table_remove(window->favorites, window->selected);
	}
}

static void on_details_clicked(GtkButton *button, gpointer data)
{
	Window *window = data;
	const Dockapp *dockapp = selected_dockapp(window);
	if (dockapp)
		details_show(GTK_WINDOW(window->window), window->catalog, window->session, dockapp,
			     packages_version(window->packages, dockapp->package), window->package_details);
}

static void on_offer_clicked(GtkButton *button, gpointer data)
{
	Window *window = data;
	if (window->offer.run && (!window->busy || window->offer.run == cancel_build))
		window->offer.run(window);
}

/* Menu */

static void on_local_added(const char *id, gpointer data)
{
	Window *window = data;
	if (!id)
		return;
	stop_preview(window);
	g_set_str(&window->selected, id);
	load_catalog(window);
	reset_choices(window);
	on_show_all(NULL, window);
	query_package(window);
	refresh_card(window);
	/* It runs apart from everything, and tells what its tile is called. */
	const Dockapp *dockapp = selected_dockapp(window);
	if (dockapp && is_built_here(dockapp))
		start_preview(window, dockapp);
	set_status(window, _("It is in My dockapps. Test it here before you add it."));
}

static void on_add_local(GtkMenuItem *item, gpointer data)
{
	Window *window = data;
	local_show_dialog(GTK_WINDOW(window->window), window->catalog, NULL, on_local_added, window);
}

void window_add_file(GtkWidget *widget, const char *path)
{
	Window *window = g_object_get_data(G_OBJECT(widget), "window");
	if (!window->busy)
		local_show_dialog(GTK_WINDOW(widget), window->catalog, path, on_local_added, window);
}

void window_show_dockapp(GtkWidget *widget, const char *id)
{
	Window *window = g_object_get_data(G_OBJECT(widget), "window");
	if (!catalog_find(window->catalog, id)) {
		set_status(window, _("This version of the Center does not know that dockapp."));
		return;
	}
	stop_preview(window);
	g_set_str(&window->selected, id);
	reset_choices(window);
	on_show_all(NULL, window);
	query_package(window);
	refresh_card(window);
	gtk_widget_queue_draw(window->stage);
}

static void on_restore_audio(GtkMenuItem *item, gpointer data)
{
	Window *window = data;
	char *argv[] = {DOCK_AUDIO, "--restore", NULL};
	g_autoptr(GError) error = NULL;
	if (g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, &error))
		set_status(window, _("Volume and music go back to their places in the Dock at the next login."));
	else
		set_status(window, error->message);
}

static void on_x11_note(GtkMenuItem *item, gpointer data)
{
	Window *window = data;
	details_show_x11_note(GTK_WINDOW(window->window), window->catalog, has_xwayland());
}

static void on_about(GtkMenuItem *item, gpointer data)
{
	static const char *const authors[] = {"Rafael Ruscher <rruscher@gmail.com>", NULL};
	Window *window = data;
	/* GTK makes a title of its own from the program's name. */
	gtk_show_about_dialog(GTK_WINDOW(window->window), "program-name", _("DockApp Center"), "title",
			      _("About DockApp Center"), "version", VERSION, "logo-icon-name", "big-wm-dockapp-center",
			      "license-type", GTK_LICENSE_GPL_2_0, "website",
			      "https://github.com/big-windowmaker/big-wm-dockapp-center", "comments",
			      _("Find, try and place the dockapps of Big WindowMaker."), "copyright",
			      "© 2026 Rafael Ruscher", "authors", authors, "translator-credits",
			      _("translator-credits"), NULL);
}

static GtkWidget *add_menu_item(GtkWidget *menu, const char *label, GCallback callback, Window *window)
{
	GtkWidget *item = gtk_menu_item_new_with_mnemonic(label);
	g_signal_connect(item, "activate", callback, window);
	gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
	return item;
}

static GtkWidget *new_menu_button(Window *window)
{
	GtkWidget *menu = gtk_menu_new();
	add_menu_item(menu, _("Add a _local dockapp…"), G_CALLBACK(on_add_local), window);
	if (g_file_test(DOCK_AUDIO, G_FILE_TEST_IS_EXECUTABLE))
		add_menu_item(menu, _("_Restore volume and music in the Dock"), G_CALLBACK(on_restore_audio), window);
	if (session_is_wayland(window->session))
		add_menu_item(menu, _("About _X11 dockapps"), G_CALLBACK(on_x11_note), window);
	add_menu_item(menu, _("_About"), G_CALLBACK(on_about), window);
	gtk_widget_show_all(menu);
	GtkWidget *button = gtk_menu_button_new();
	gtk_button_set_label(GTK_BUTTON(button), _("Mor_e"));
	gtk_button_set_use_underline(GTK_BUTTON(button), TRUE);
	gtk_menu_button_set_popup(GTK_MENU_BUTTON(button), menu);
	return button;
}

/* Changes from outside */

static void on_packages_changed(gpointer data)
{
	Window *window = data;
	refresh_gallery(window);
	query_package(window);
	refresh_card(window);
}

static void on_session_changed(gpointer data)
{
	Window *window = data;
	/* Called once while the session is still being set up. */
	if (!window->session || !window->catalog)
		return;
	check_claim(window);
	if (gtk_combo_box_get_active(GTK_COMBO_BOX(window->filter)) == FILTER_ACTIVE && !window->busy)
		refresh_gallery(window);
	if (place_of(selected_icon(window)) != window->icon_place)
		show_icon_place(window);
	refresh_card(window);
}

static void on_catalog_file_changed(GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event,
				    gpointer data)
{
	if (event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || event == G_FILE_MONITOR_EVENT_DELETED ||
	    event == G_FILE_MONITOR_EVENT_RENAMED || event == G_FILE_MONITOR_EVENT_MOVED_IN ||
	    event == G_FILE_MONITOR_EVENT_MOVED_OUT)
		load_catalog(data);
}

static void show_warning(Window *window, const char *warning)
{
	if (!warning)
		return;
	g_autofree char *text = g_strdup_printf(_("Your own dockapps' file was not used or changed. %s"), warning);
	set_status(window, text);
}

static const char *catalog_path(void)
{
	return g_getenv("DOCKAPP_CENTER_CATALOG") ?: CATALOG_PATH;
}

static void load_catalog(Window *window)
{
	g_autofree char *user_path = store_catalog_path();
	g_autofree char *warning = NULL;
	g_autoptr(GError) error = NULL;
	Catalog *catalog = catalog_load(catalog_path(), user_path, &warning, &error);
	if (!catalog) {
		g_warning("%s", error->message);
		return;
	}
	g_clear_pointer(&window->catalog, catalog_unref);
	window->catalog = catalog;
	refresh_gallery(window);
	refresh_card(window);
	show_warning(window, warning);
}

/* Construction */

static GtkWidget *framed(const char *title, GtkWidget *child)
{
	GtkWidget *frame = gtk_frame_new(title);
	gtk_frame_set_label_align(GTK_FRAME(frame), 0.5, 0.5);
	gtk_style_context_add_class(gtk_widget_get_style_context(frame), "titled");
	gtk_container_add(GTK_CONTAINER(frame), child);
	return frame;
}

static GtkWidget *text_label(const char *accessible_name)
{
	GtkWidget *label = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_has_tooltip(label, TRUE);
	g_signal_connect(label, "query-tooltip", G_CALLBACK(on_query_tooltip), NULL);
	if (accessible_name)
		atk_object_set_description(gtk_widget_get_accessible(label), accessible_name);
	return label;
}

/* A sunken field, as the reference has for what cannot be typed in. */
static GtkWidget *sunken(GtkWidget *child)
{
	GtkWidget *box = gtk_event_box_new();
	gtk_style_context_add_class(gtk_widget_get_style_context(box), "field");
	gtk_container_add(GTK_CONTAINER(box), child);
	gtk_widget_set_hexpand(box, TRUE);
	return box;
}

static GtkWidget *button_new(const char *label, GCallback callback, Window *window)
{
	GtkWidget *button = gtk_button_new_with_mnemonic(label);
	g_signal_connect(button, "clicked", callback, window);
	return button;
}

/* The longest item does not set the least width of the window. */
static GtkWidget *combo_text_new(void)
{
	GtkWidget *combo = gtk_combo_box_text_new();
	g_autoptr(GList) cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(combo));
	g_object_set(cells->data, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
	return combo;
}

static GtkWidget *combo_new(const char *const *items, const char *accessible_name)
{
	GtkWidget *combo = combo_text_new();
	for (; *items; items++)
		gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), _(*items));
	gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
	atk_object_set_name(gtk_widget_get_accessible(combo), accessible_name);
	gtk_widget_set_tooltip_text(combo, accessible_name);
	return combo;
}

static GtkWidget *build_top(Window *window)
{
	const char *const filters[] = {N_("All"),    N_("Installed"), N_("Not installed"), N_("In use"),
				       N_("Favorites"), N_("My dockapps"), NULL};
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *show_all = button_new(_("Sho_w all"), G_CALLBACK(on_show_all), window);
	gtk_box_pack_start(GTK_BOX(box), show_all, FALSE, FALSE, 0);

	window->category = combo_text_new();
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(window->category), "", _("Every category"));
	for (guint i = 0; i < window->catalog->groups->len; i++) {
		const DockappGroup *group = window->catalog->groups->pdata[i];
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(window->category), group->id, group->name);
	}
	gtk_combo_box_set_active(GTK_COMBO_BOX(window->category), 0);
	atk_object_set_name(gtk_widget_get_accessible(window->category), _("Category"));
	gtk_widget_set_tooltip_text(window->category, _("Category"));
	window->filter = combo_new(filters, _("Which dockapps"));
	window->count = gtk_label_new(NULL);
	window->search = gtk_search_entry_new();
	gtk_entry_set_width_chars(GTK_ENTRY(window->search), 16);
	gtk_entry_set_placeholder_text(GTK_ENTRY(window->search), _("Search"));
	gtk_widget_set_tooltip_text(window->search, _("Search by name, use or package (Ctrl+F)"));
	atk_object_set_name(gtk_widget_get_accessible(window->search), _("Search"));
	gtk_box_pack_start(GTK_BOX(box), window->category, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), window->filter, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), window->count, FALSE, FALSE, 6);
	gtk_box_pack_end(GTK_BOX(box), new_menu_button(window), FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(box), window->search, FALSE, FALSE, 0);
	g_signal_connect(window->category, "changed", G_CALLBACK(on_filter_changed), window);
	g_signal_connect(window->filter, "changed", G_CALLBACK(on_filter_changed), window);
	g_signal_connect(window->search, "changed", G_CALLBACK(on_search_changed), window);
	return box;
}

/* Room for three lines, so that the height is the same whatever a search leaves. */
static void on_gallery_style(GtkWidget *view, gpointer caption)
{
	g_autoptr(PangoLayout) layout = gtk_widget_create_pango_layout(view, NULL);
	pango_layout_set_markup(layout, "<small>X\nX\nX</small>", -1);
	int height, padding;
	pango_layout_get_pixel_size(layout, NULL, &height);
	gtk_cell_renderer_get_padding(caption, NULL, &padding);
	gtk_cell_renderer_set_fixed_size(caption, -1, height + 2 * padding);
}

static GtkWidget *build_gallery(Window *window)
{
	window->items = gtk_list_store_new(COLUMNS, G_TYPE_STRING, CAIRO_GOBJECT_TYPE_SURFACE, G_TYPE_STRING,
					   G_TYPE_STRING, G_TYPE_STRING);
	window->gallery = gtk_icon_view_new_with_model(GTK_TREE_MODEL(window->items));
	g_object_unref(window->items);
	GtkIconView *view = GTK_ICON_VIEW(window->gallery);
	GtkCellLayout *layout = GTK_CELL_LAYOUT(window->gallery);
	GtkCellRenderer *picture = gtk_cell_renderer_pixbuf_new();
	gtk_cell_layout_pack_start(layout, picture, FALSE);
	gtk_cell_layout_add_attribute(layout, picture, "surface", COLUMN_PICTURE);
	GtkCellRenderer *caption = gtk_cell_renderer_text_new();
	g_object_set(caption, "alignment", PANGO_ALIGN_CENTER, "xalign", 0.5, "yalign", 0.0, "wrap-mode",
		     PANGO_WRAP_WORD_CHAR, "wrap-width", ITEM_WIDTH - 8, NULL);
	gtk_cell_layout_pack_start(layout, caption, FALSE);
	gtk_cell_layout_add_attribute(layout, caption, "markup", COLUMN_CAPTION);
	gtk_icon_view_set_tooltip_column(view, COLUMN_TOOLTIP);
	gtk_icon_view_set_selection_mode(view, GTK_SELECTION_BROWSE);
	gtk_icon_view_set_item_width(view, ITEM_WIDTH - 8);
	gtk_icon_view_set_item_padding(view, 2);
	gtk_icon_view_set_column_spacing(view, 4);
	gtk_icon_view_set_margin(view, 2);
	gtk_icon_view_set_row_spacing(view, 0);
	atk_object_set_name(gtk_widget_get_accessible(window->gallery), _("Dockapps"));
	g_signal_connect(view, "selection-changed", G_CALLBACK(on_selection_changed), window);
	g_signal_connect(view, "style-updated", G_CALLBACK(on_gallery_style), caption);
	on_gallery_style(window->gallery, caption);

	GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_ALWAYS, GTK_POLICY_NEVER);
	gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scrolled), FALSE);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scrolled), GTK_SHADOW_IN);
	gtk_style_context_add_class(gtk_widget_get_style_context(scrolled), "gallery");
	gtk_widget_add_events(scrolled, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
	g_signal_connect(scrolled, "scroll-event", G_CALLBACK(on_gallery_scroll), window);
	gtk_container_add(GTK_CONTAINER(scrolled), window->gallery);

	GtkWidget *empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
	gtk_container_add(GTK_CONTAINER(empty), gtk_label_new(_("No dockapp matches.")));
	GtkWidget *clear = button_new(_("_Clear the filters"), G_CALLBACK(on_show_all), window);
	gtk_widget_set_halign(clear, GTK_ALIGN_CENTER);
	gtk_container_add(GTK_CONTAINER(empty), clear);

	window->gallery_stack = gtk_stack_new();
	gtk_stack_add_named(GTK_STACK(window->gallery_stack), scrolled, "items");
	gtk_stack_add_named(GTK_STACK(window->gallery_stack), empty, "empty");
	return window->gallery_stack;
}

static void on_zoom_toggled(GtkToggleButton *button, gpointer data)
{
	Window *window = data;
	gtk_widget_queue_draw(window->stage);
}

static GtkWidget *build_preview(Window *window)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	window->stage = gtk_drawing_area_new();
	gtk_widget_set_size_request(window->stage, PREVIEW_WIDTH, PREVIEW_HEIGHT);
	gtk_widget_add_events(window->stage, GDK_POINTER_MOTION_MASK | GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
						     GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_LEAVE_NOTIFY_MASK);
	atk_object_set_name(gtk_widget_get_accessible(window->stage), _("Preview"));
	g_signal_connect(window->stage, "draw", G_CALLBACK(on_stage_draw), window);
	g_signal_connect(window->stage, "event", G_CALLBACK(on_stage_event), window);
	gtk_box_pack_start(GTK_BOX(box), sunken(window->stage), TRUE, TRUE, 0);

	GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	window->test = button_new(_("_Test here"), G_CALLBACK(on_test_clicked), window);
	window->zoom = gtk_toggle_button_new_with_label("2×");
	gtk_widget_set_tooltip_text(window->zoom, _("Twice the size"));
	atk_object_set_name(gtk_widget_get_accessible(window->zoom), _("Twice the size"));
	g_signal_connect(window->zoom, "toggled", G_CALLBACK(on_zoom_toggled), window);
	gtk_box_pack_start(GTK_BOX(buttons), window->test, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(buttons), window->zoom, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), buttons, FALSE, FALSE, 0);

	window->mode = text_label(_("Kind of preview"));
	gtk_label_set_max_width_chars(GTK_LABEL(window->mode), 1);
	gtk_box_pack_start(GTK_BOX(box), window->mode, FALSE, FALSE, 0);
	GtkWidget *version = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	window->version = text_label(_("Version"));
	gtk_label_set_max_width_chars(GTK_LABEL(window->version), 1);
	gtk_box_pack_start(GTK_BOX(version), gtk_label_new(_("Version")), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(version), sunken(window->version), TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(box), version, FALSE, FALSE, 0);
	GtkWidget *frame = framed(_("Preview"), box);
	/* The room left over is the description's. */
	gtk_widget_set_hexpand(frame, FALSE);
	return frame;
}

static void add_field(GtkGrid *grid, int row, const char *title, GtkWidget **label)
{
	GtkWidget *name = gtk_label_new(title);
	gtk_label_set_xalign(GTK_LABEL(name), 0);
	*label = text_label(title);
	gtk_grid_attach(grid, name, 0, row, 1, 1);
	gtk_grid_attach(grid, sunken(*label), 1, row, 1, 1);
}

static GtkWidget *build_description(Window *window)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	GtkWidget *title = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	window->name = text_label(NULL);
	gtk_style_context_add_class(gtk_widget_get_style_context(window->name), "name");
	window->description = text_label(NULL);
	gtk_label_set_line_wrap(GTK_LABEL(window->description), TRUE);
	gtk_label_set_lines(GTK_LABEL(window->description), 2);
	gtk_label_set_yalign(GTK_LABEL(window->description), 0);
	window->state = text_label(_("State"));
	gtk_label_set_line_wrap(GTK_LABEL(window->state), TRUE);
	gtk_label_set_lines(GTK_LABEL(window->state), 2);
	gtk_box_pack_start(GTK_BOX(title), window->name, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(text), title, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(text), window->description, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(text), window->state, FALSE, FALSE, 0);
	gtk_container_set_border_width(GTK_CONTAINER(text), 4);
	gtk_box_pack_start(GTK_BOX(box), sunken(text), TRUE, TRUE, 0);

	GtkWidget *fields = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(fields), 6);
	gtk_grid_set_row_spacing(GTK_GRID(fields), 3);
	add_field(GTK_GRID(fields), 0, _("Authors"), &window->authors);
	add_field(GTK_GRID(fields), 1, _("Package"), &window->package);
	add_field(GTK_GRID(fields), 2, _("Works on"), &window->sessions);

	GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
	window->details_button = button_new(_("_Details…"), G_CALLBACK(on_details_clicked), window);
	window->configure = button_new(_("Confi_gure…"), G_CALLBACK(on_configure), window);
	gtk_widget_set_no_show_all(window->configure, TRUE);
	window->favorite = gtk_check_button_new_with_mnemonic(_("_Favorite"));
	g_signal_connect(window->favorite, "toggled", G_CALLBACK(on_favorite_toggled), window);
	gtk_box_pack_start(GTK_BOX(side), window->favorite, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(side), window->details_button, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(side), window->configure, FALSE, FALSE, 0);
	gtk_grid_attach(GTK_GRID(fields), side, 2, 0, 1, 3);
	gtk_box_pack_start(GTK_BOX(box), fields, FALSE, FALSE, 0);
	return framed(_("Description"), box);
}

static GtkWidget *build_actions(Window *window)
{
	const char *const places[] = {N_("Clip"), N_("Dock"), NULL};
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget *where = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

	window->instance = gtk_combo_box_text_new();
	g_autoptr(GList) cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(window->instance));
	g_object_set(cells->data, "ellipsize", PANGO_ELLIPSIZE_END, "width-chars", 9, NULL);
	gtk_widget_set_tooltip_text(window->instance, _("Which one of them"));
	atk_object_set_name(gtk_widget_get_accessible(window->instance), _("Which one of them"));
	gtk_widget_set_no_show_all(window->instance, TRUE);
	g_signal_connect(window->instance, "changed", G_CALLBACK(on_instance_changed), window);

	window->place = combo_new(places, _("Where it goes"));
	g_signal_connect(window->place, "changed", G_CALLBACK(on_place_changed), window);
	window->map = gtk_menu_button_new();
	gtk_button_set_use_underline(GTK_BUTTON(window->map), TRUE);
	gtk_widget_set_tooltip_text(window->map, _("Shows the Dock or the Clip and lets you pick a place"));
	gtk_menu_button_set_popover(GTK_MENU_BUTTON(window->map), gtk_popover_new(window->map));
	gtk_menu_button_set_direction(GTK_MENU_BUTTON(window->map), GTK_ARROW_UP);
	g_signal_connect(window->map, "toggled", G_CALLBACK(on_map_opened), window);
	window->everywhere = gtk_check_button_new_with_mnemonic(_("In every wor_kspace"));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(window->everywhere), TRUE);
	gtk_widget_set_no_show_all(window->everywhere, TRUE);
	window->autostart = gtk_check_button_new_with_mnemonic(_("Start with the _session"));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(window->autostart), TRUE);
	g_signal_connect(window->autostart, "toggled", G_CALLBACK(on_autostart_toggled), window);
	gtk_box_pack_start(GTK_BOX(where), window->instance, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(where), window->place, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(where), window->map, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(where), window->everywhere, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(where), window->autostart, FALSE, FALSE, 0);

	window->main_action = button_new(_("_Add to the Clip"), G_CALLBACK(on_main_action), window);
	gtk_style_context_add_class(gtk_widget_get_style_context(window->main_action), "suggested-action");
	gtk_box_pack_end(GTK_BOX(where), window->main_action, FALSE, FALSE, 0);
	window->another = button_new(_("Add anothe_r"), G_CALLBACK(on_another), window);
	gtk_widget_set_no_show_all(window->another, TRUE);
	gtk_box_pack_end(GTK_BOX(where), window->another, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(box), where);

	GtkWidget *bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	window->spinner = gtk_spinner_new();
	gtk_widget_set_no_show_all(window->spinner, TRUE);
	window->status = text_label(NULL);
	gtk_label_set_line_wrap(GTK_LABEL(window->status), TRUE);
	gtk_label_set_lines(GTK_LABEL(window->status), 2);
	atk_object_set_role(gtk_widget_get_accessible(window->status), ATK_ROLE_STATUSBAR);
	window->offer_button = button_new("", G_CALLBACK(on_offer_clicked), window);
	gtk_widget_set_no_show_all(window->offer_button, TRUE);
	window->uninstall = button_new(_("U_ninstall package…"), G_CALLBACK(on_uninstall), window);
	gtk_box_pack_start(GTK_BOX(bottom), window->spinner, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(bottom), window->status, TRUE, TRUE, 0);
	gtk_box_pack_end(GTK_BOX(bottom), window->uninstall, FALSE, FALSE, 0);
	gtk_box_pack_end(GTK_BOX(bottom), window->offer_button, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(box), bottom);
	return box;
}

/* What the theme does not say: bevels take its own colors. */
static void load_style(void)
{
	g_autoptr(GtkCssProvider) css = gtk_css_provider_new();
	gtk_css_provider_load_from_resource(css, "/org/big-windowmaker/dockapp-center/style.css");
	gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
						  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
	Window *window = data;
	guint modifiers = event->state & gtk_accelerator_get_default_mod_mask();
	guint key = gdk_keyval_to_lower(event->keyval);
	if (modifiers == GDK_CONTROL_MASK && key == GDK_KEY_f) {
		gtk_widget_grab_focus(window->search);
		return GDK_EVENT_STOP;
	}
	if (modifiers == GDK_CONTROL_MASK && (key == GDK_KEY_w || key == GDK_KEY_q)) {
		gtk_window_close(GTK_WINDOW(widget));
		return GDK_EVENT_STOP;
	}
	/* From the search to what it found. */
	if (!modifiers && event->keyval == GDK_KEY_Down && gtk_widget_has_focus(window->search)) {
		gtk_widget_grab_focus(window->gallery);
		return GDK_EVENT_STOP;
	}
	return GDK_EVENT_PROPAGATE;
}

static void on_scale_changed(GtkWidget *widget, GParamSpec *spec, gpointer data)
{
	pictures_forget();
	refresh_gallery(data);
}

static void window_free(gpointer data)
{
	Window *window = data;
	if (window->query)
		g_cancellable_cancel(window->query);
	g_clear_object(&window->query);
	g_clear_object(&window->catalog_monitor);
	g_clear_pointer(&window->package_details, package_details_free);
	catalog_unref(window->catalog);
	packages_free(window->packages);
	g_hash_table_unref(window->favorites);
	g_free(window->offer.id);
	g_free(window->claim.id);
	g_free(window->selected);
	g_free(window);
}

static void on_destroy(GtkWidget *widget, gpointer data)
{
	Window *window = data;
	g_clear_pointer(&window->preview, preview_free);
	forget_fetched(window);
	g_clear_pointer(&window->session, session_free);
}

GtkWidget *window_new(GtkApplication *application)
{
	g_autofree char *user_path = store_catalog_path();
	g_autofree char *warning = NULL;
	g_autoptr(GError) error = NULL;
	Catalog *catalog = catalog_load(catalog_path(), user_path, &warning, &error);
	if (!catalog) {
		GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s",
							   _("The list of dockapps is missing."));
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
		gtk_dialog_run(GTK_DIALOG(dialog));
		gtk_widget_destroy(dialog);
		return NULL;
	}

	Window *window = g_new0(Window, 1);
	window->catalog = catalog;
	window->filling = TRUE;
	window->spot.first_free = TRUE;
	g_autoptr(GError) favorites_error = NULL;
	window->favorites = store_load_favorites(&favorites_error) ?:
				    g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	window->packages = packages_new(on_packages_changed, window);
	window->preview = preview_new(on_preview_changed, window);
	window->session = session_new(gdk_display_get_default(), on_session_changed, window);
	load_style();
	/* An animated scroll goes on after a search shortened the gallery, and
	 * leaves its few icons out of sight. */
	g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, NULL);

	window->window = gtk_application_window_new(application);
	gtk_window_set_title(GTK_WINDOW(window->window), _("DockApp Center"));
	gtk_window_set_icon_name(GTK_WINDOW(window->window), "big-wm-dockapp-center");
	gtk_window_set_default_size(GTK_WINDOW(window->window), 786, 525);
	g_object_set_data_full(G_OBJECT(window->window), "window", window, window_free);

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 8);
	gtk_box_pack_start(GTK_BOX(box), build_top(window), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), build_gallery(window), FALSE, FALSE, 0);
	GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_pack_start(GTK_BOX(card), build_preview(window), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(card), build_description(window), TRUE, TRUE, 0);
	GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scrolled), FALSE);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled), TRUE);
	gtk_container_add(GTK_CONTAINER(scrolled), card);
	gtk_box_pack_start(GTK_BOX(box), scrolled, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(box), build_actions(window), FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(window->window), box);

	g_autoptr(GFile) user_file = g_file_new_for_path(user_path);
	window->catalog_monitor = g_file_monitor_file(user_file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
	if (window->catalog_monitor)
		g_signal_connect(window->catalog_monitor, "changed", G_CALLBACK(on_catalog_file_changed), window);
	g_signal_connect(window->window, "key-press-event", G_CALLBACK(on_key_press), window);
	g_signal_connect(window->window, "notify::scale-factor", G_CALLBACK(on_scale_changed), window);
	g_signal_connect(window->window, "delete-event", G_CALLBACK(on_delete), window);
	g_signal_connect(window->window, "destroy", G_CALLBACK(on_destroy), window);
	gtk_widget_show_all(box);
	window->filling = FALSE;
	refresh_gallery(window);
	show_warning(window, warning);
	if (favorites_error)
		set_status(window, favorites_error->message);
	gtk_widget_grab_focus(window->gallery);
	return window->window;
}
