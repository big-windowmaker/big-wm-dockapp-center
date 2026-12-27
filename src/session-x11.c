/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Window Maker's _WINDOWMAKER_DOCK_STATE and _WINDOWMAKER_DOCK_REQUEST. */
#include "session-backend.h"
#include "store.h"

#include <X11/Xatom.h>
#include <gdk/gdkx.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	Display *display;
	Window root;
	GdkWindow *root_window;
	Atom state, request, reply, utf8;
} X11State;

static char *read_text(X11State *x11, Window window, Atom property)
{
	Atom type;
	int format;
	unsigned long length, left;
	unsigned char *value = NULL;
	char *text = NULL;
	if (XGetWindowProperty(x11->display, window, property, 0, 1 << 20, False, x11->utf8, &type, &format, &length,
			       &left, &value) == Success &&
	    type == x11->utf8 && format == 8)
		text = g_utf8_make_valid((const char *)value, (gssize)length);
	if (value)
		XFree(value);
	return text;
}

static SessionPlace read_place(const char *name)
{
	return g_str_equal(name, "clip") ? PLACE_CLIP : g_str_equal(name, "dock") ? PLACE_DOCK : PLACE_DRAWER;
}

static const char *place_name(SessionPlace place)
{
	const char *names[] = {"clip", "dock", "drawer"};
	return names[place];
}

static void read_state(Session *session)
{
	X11State *x11 = session->state;
	g_ptr_array_set_size(session->icons, 0);
	g_clear_pointer(&session->workspace_name, g_free);
	session->places[PLACE_CLIP] = session->places[PLACE_DOCK] = FALSE;
	gdk_x11_display_error_trap_push(gdk_window_get_display(x11->root_window));
	g_autofree char *text = read_text(x11, x11->root, x11->state);
	gdk_x11_display_error_trap_pop_ignored(gdk_window_get_display(x11->root_window));
	g_auto(GStrv) lines = g_strsplit(text ?: "", "\n", -1);
	for (char **line = lines; *line; line++) {
		g_auto(GStrv) f = g_strsplit(*line, "\t", 11);
		guint n = g_strv_length(f);
		if (n >= 3 && g_str_equal(f[0], "workspace")) {
			session->workspace = atoi(f[1]);
			g_free(session->workspace_name);
			session->workspace_name = g_strdup(f[2]);
		} else if (n >= 2 && g_str_equal(f[0], "place")) {
			SessionPlace place = read_place(f[1]);
			if (place != PLACE_DRAWER)
				session->places[place] = TRUE;
			if (place != PLACE_DRAWER && n >= 6)
				session->rooms[place] = (SessionRoom){atoi(f[2]), atoi(f[3]), atoi(f[4]), atoi(f[5])};
		} else if (n == 11 && g_str_equal(f[0], "icon")) {
			SessionIcon *icon = g_new0(SessionIcon, 1);
			icon->place = read_place(f[1]);
			icon->workspace = atoi(f[2]);
			icon->x = atoi(f[3]);
			icon->y = atoi(f[4]);
			icon->name = g_strdup(f[5]);
			icon->wm_class = g_strconcat(f[5], ".", f[6], NULL);
			icon->autostart = f[7][0] == '1';
			icon->running = f[8][0] == '1';
			icon->locked = f[9][0] == '1';
			icon->command = g_strdup(f[10]);
			icon->dockapp = TRUE;
			g_ptr_array_add(session->icons, icon);
		}
	}
}

static GdkFilterReturn on_root_event(GdkXEvent *gdk_event, GdkEvent *event, gpointer data)
{
	Session *session = data;
	X11State *x11 = session->state;
	const XPropertyEvent *property = &((XEvent *)gdk_event)->xproperty;
	if (property->type == PropertyNotify && property->window == x11->root && property->atom == x11->state) {
		read_state(session);
		session_updated(session);
	}
	return GDK_FILTER_CONTINUE;
}

static SessionResult read_reply(const char *reply)
{
	const struct {
		const char *text;
		SessionResult result;
	} known[] = {
		{"ok", SESSION_OK},		      {"error\tfull", SESSION_FULL}, {"error\tgone", SESSION_GONE},
		{"error\tbusy", SESSION_BUSY},	      {"error\tno-place", SESSION_NO_PLACE},
	};
	for (gsize i = 0; i < G_N_ELEMENTS(known); i++)
		if (g_str_equal(reply, known[i].text))
			return known[i].result;
	return SESSION_REFUSED;
}

static GdkFilterReturn on_reply_event(GdkXEvent *gdk_event, GdkEvent *event, gpointer data)
{
	Session *session = data;
	X11State *x11 = session->state;
	const XPropertyEvent *property = &((XEvent *)gdk_event)->xproperty;
	if (property->type != PropertyNotify || property->atom != x11->reply || property->state != PropertyNewValue)
		return GDK_FILTER_CONTINUE;
	for (GList *l = session->requests.head; l; l = l->next) {
		SessionRequest *request = l->data;
		if (!request->backend || gdk_x11_window_get_xid(request->backend) != property->window)
			continue;
		g_autofree char *reply = read_text(x11, property->window, x11->reply);
		session->backend->forget(session, request);
		session_answer(session, request, read_reply(reply ?: ""));
		break;
	}
	return GDK_FILTER_REMOVE;
}

static void send_request(Session *session, SessionRequest *request, const char *text)
{
	X11State *x11 = session->state;
	GdkWindowAttr attributes = {.window_type = GDK_WINDOW_TOPLEVEL,
				    .wclass = GDK_INPUT_ONLY,
				    .width = 1,
				    .height = 1,
				    .event_mask = GDK_PROPERTY_CHANGE_MASK,
				    .override_redirect = TRUE};
	GdkWindow *window = gdk_window_new(x11->root_window, &attributes, GDK_WA_NOREDIR);
	gdk_window_add_filter(window, on_reply_event, session);
	request->backend = window;
	Window id = gdk_x11_window_get_xid(window);
	XChangeProperty(x11->display, id, x11->request, x11->utf8, 8, PropModeReplace, (const unsigned char *)text,
			(int)strlen(text));
	XEvent event = {.xclient = {.type = ClientMessage,
				    .window = x11->root,
				    .message_type = x11->request,
				    .format = 32,
				    .data.l = {(long)id}}};
	XSendEvent(x11->display, x11->root, False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
	XFlush(x11->display);
}

static void x11_forget(Session *session, SessionRequest *request)
{
	GdkWindow *window = g_steal_pointer(&request->backend);
	if (!window)
		return;
	gdk_window_remove_filter(window, on_reply_event, session);
	gdk_window_destroy(window);
}

/* PLACE WS X Y, with "-" for the first free tile. */
static char *format_spot(const SessionSpot *spot)
{
	int workspace = spot->place == PLACE_CLIP ? spot->workspace : ALL_WORKSPACES;
	if (spot->first_free)
		return g_strdup_printf("%s\t%d\t-\t-", place_name(spot->place), workspace);
	return g_strdup_printf("%s\t%d\t%d\t%d", place_name(spot->place), workspace, spot->x, spot->y);
}

static char *format_class(const char *wm_class)
{
	char *fields = g_strdup(wm_class);
	char *dot = strchr(fields, '.');
	if (dot)
		*dot = '\t';
	return fields;
}

static char *format_icon(const SessionIcon *icon)
{
	g_autofree char *class = format_class(icon->wm_class);
	return g_strdup_printf("%s\t%d\t%d\t%d\t%s", place_name(icon->place), icon->workspace, icon->x, icon->y,
			       class);
}

/* Window Maker splits a command into words by itself, quotes included; no
 * shell reads it. */
static char *format_command(const char *const *argv)
{
	GString *command = g_string_new(NULL);
	for (; *argv; argv++) {
		g_autofree char *word = strpbrk(*argv, " \t\"'\\") || !**argv ? g_shell_quote(*argv) : g_strdup(*argv);
		g_string_append_printf(command, "%s%s", command->len ? " " : "", word);
	}
	return g_string_free(command, FALSE);
}

static void keep_autostart(const char *tile)
{
	g_autoptr(GError) error = NULL;
	if (!store_keep_autostart(tile, &error))
		g_warning("dockapps-autolaunch: %s", error->message);
}

static void x11_add(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot, SessionRequest *request)
{
	keep_autostart(dockapp->wm_class);
	g_autofree char *place = format_spot(spot);
	g_autofree char *class = format_class(dockapp->wm_class);
	g_autofree char *command = format_command(dockapp->argv);
	g_autofree char *text =
		g_strdup_printf("add\t%s\t%s\t%d\t%d\t%s", place, class, dockapp->autostart ? 1 : 0,
				dockapp->locked ? 1 : 0, command);
	send_request(session, request, text);
}

static void x11_move(Session *session, const SessionIcon *icon, const SessionSpot *spot, SessionRequest *request)
{
	g_autofree char *from = format_icon(icon);
	g_autofree char *to = format_spot(spot);
	g_autofree char *text = g_strdup_printf("move\t%s\t%s", from, to);
	send_request(session, request, text);
}

static void x11_remove(Session *session, const SessionIcon *icon, SessionRequest *request)
{
	g_autofree char *from = format_icon(icon);
	g_autofree char *text = g_strdup_printf("remove\t%s", from);
	send_request(session, request, text);
}

static void x11_set_autostart(Session *session, const SessionIcon *icon, gboolean autostart, SessionRequest *request)
{
	keep_autostart(icon->wm_class);
	g_autofree char *from = format_icon(icon);
	g_autofree char *text = g_strdup_printf("autolaunch\t%s\t%d", from, autostart ? 1 : 0);
	send_request(session, request, text);
}

static void x11_free(Session *session)
{
	X11State *x11 = session->state;
	gdk_window_remove_filter(x11->root_window, on_root_event, session);
	g_free(x11);
}

static const SessionBackend backend = {
	.free = x11_free,
	.add = x11_add,
	.move = x11_move,
	.remove = x11_remove,
	.set_autostart = x11_set_autostart,
	.forget = x11_forget,
};

gboolean session_x11_attach(Session *session, GdkDisplay *display)
{
	if (!GDK_IS_X11_DISPLAY(display))
		return FALSE;
	X11State *x11 = g_new0(X11State, 1);
	x11->display = gdk_x11_display_get_xdisplay(display);
	x11->root_window = gdk_screen_get_root_window(gdk_display_get_default_screen(display));
	x11->root = gdk_x11_window_get_xid(x11->root_window);
	x11->state = XInternAtom(x11->display, "_WINDOWMAKER_DOCK_STATE", False);
	x11->request = XInternAtom(x11->display, "_WINDOWMAKER_DOCK_REQUEST", False);
	x11->reply = XInternAtom(x11->display, "_WINDOWMAKER_DOCK_REPLY", False);
	x11->utf8 = XInternAtom(x11->display, "UTF8_STRING", False);
	g_autofree char *text = read_text(x11, x11->root, x11->state);
	if (!text) {
		g_free(x11);
		return FALSE;
	}
	session->state = x11;
	session->backend = &backend;
	gdk_window_set_events(x11->root_window, gdk_window_get_events(x11->root_window) | GDK_PROPERTY_CHANGE_MASK);
	gdk_window_add_filter(x11->root_window, on_root_event, session);
	read_state(session);
	return TRUE;
}
