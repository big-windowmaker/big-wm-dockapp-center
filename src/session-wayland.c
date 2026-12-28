/* SPDX-License-Identifier: GPL-2.0-or-later */
/* wlmaker's zwlmaker_dock_control_v1. The compositor places the tiles; the
 * session's big-wm-dockapps starts the programs, as it does at login. */
#include "session-backend.h"

#include <gdk/gdkwayland.h>

#include "wlmaker-dock-control-unstable-v1-client-protocol.h"

typedef struct {
	struct wl_registry *registry;
	struct zwlmaker_dock_control_v1 *control;
	/* What the compositor sent since the last done. */
	GPtrArray *icons;
	gboolean places[2];
} WaylandState;

/* Of a request: the program to start once its tile has a place. */
typedef struct {
	char *id;
	guint copies;
} Program;

static void on_place(void *data, struct zwlmaker_dock_control_v1 *control, uint32_t place)
{
	WaylandState *wayland = ((Session *)data)->state;
	if (place < G_N_ELEMENTS(wayland->places))
		wayland->places[place] = TRUE;
}

static void on_icon(void *data, struct zwlmaker_dock_control_v1 *control, uint32_t place, int32_t lane, int32_t slot,
		    uint32_t kind, const char *name, uint32_t pid)
{
	WaylandState *wayland = ((Session *)data)->state;
	SessionIcon *icon = g_new0(SessionIcon, 1);
	icon->place = MIN(place, PLACE_DRAWER);
	icon->workspace = ALL_WORKSPACES;
	icon->x = lane;
	icon->y = slot;
	icon->name = g_strdup(name);
	icon->dockapp = kind == ZWLMAKER_DOCK_CONTROL_V1_KIND_DOCKAPP;
	icon->running = icon->dockapp;
	g_ptr_array_add(wayland->icons, icon);
}

static void on_done(void *data, struct zwlmaker_dock_control_v1 *control)
{
	Session *session = data;
	WaylandState *wayland = session->state;
	g_ptr_array_unref(session->icons);
	session->icons = wayland->icons;
	wayland->icons = g_ptr_array_new_with_free_func(session_icon_free);
	for (gsize i = 0; i < G_N_ELEMENTS(wayland->places); i++) {
		session->places[i] = wayland->places[i];
		wayland->places[i] = FALSE;
	}
	session_updated(session);
}

static SessionResult start_program(const Program *program)
{
	const char *starter = g_getenv("DOCKAPP_CENTER_STARTER") ?: "big-wm-dockapps";
	g_autofree char *copies = g_strdup_printf("%u", program->copies);
	const char *argv[] = {starter, "--start", program->id, copies, NULL};
	g_autoptr(GError) error = NULL;
	if (g_spawn_async(NULL, (char **)argv, NULL,
			  G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL,
			  NULL, &error))
		return SESSION_WAITING;
	g_warning("%s", error->message);
	return SESSION_REFUSED;
}

static void on_result(void *data, struct zwlmaker_dock_control_v1 *control, uint32_t code)
{
	Session *session = data;
	SessionRequest *request = g_queue_peek_head(&session->requests);
	if (!request)
		return;
	const SessionResult results[] = {
		[ZWLMAKER_DOCK_CONTROL_V1_CODE_OK] = SESSION_OK,
		[ZWLMAKER_DOCK_CONTROL_V1_CODE_WAITING] = SESSION_WAITING,
		[ZWLMAKER_DOCK_CONTROL_V1_CODE_GONE] = SESSION_GONE,
		[ZWLMAKER_DOCK_CONTROL_V1_CODE_FULL] = SESSION_FULL,
		[ZWLMAKER_DOCK_CONTROL_V1_CODE_BUSY] = SESSION_BUSY,
	};
	SessionResult result = code < G_N_ELEMENTS(results) ? results[code] : SESSION_REFUSED;
	/* Not for an answer that came too late: its caller gave up. */
	if (request->backend && request->done && result == SESSION_WAITING)
		result = start_program(request->backend);
	session->backend->forget(session, request);
	session_answer(session, request, result);
}

static const struct zwlmaker_dock_control_v1_listener control_listener = {
	.place = on_place,
	.icon = on_icon,
	.done = on_done,
	.result = on_result,
};

static void on_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface,
		      uint32_t version)
{
	Session *session = data;
	WaylandState *wayland = session->state;
	if (!g_str_equal(interface, zwlmaker_dock_control_v1_interface.name) || wayland->control)
		return;
	wayland->control = wl_registry_bind(registry, name, &zwlmaker_dock_control_v1_interface, MIN(version, 2));
	session->copies = version >= 2;
	zwlmaker_dock_control_v1_add_listener(wayland->control, &control_listener, session);
}

static void on_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
}

static const struct wl_registry_listener registry_listener = {on_global, on_global_remove};

static void put(Session *session, const char *name, const SessionSpot *spot)
{
	WaylandState *wayland = session->state;
	zwlmaker_dock_control_v1_put(wayland->control, name, spot->place, spot->first_free ? 0 : spot->x,
				     spot->first_free ? -1 : spot->y);
}

static void wayland_add(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot,
			SessionRequest *request)
{
	Program *program = g_new(Program, 1);
	program->id = g_strdup(dockapp->id);
	program->copies = dockapp->copies;
	request->backend = program;
	put(session, dockapp->name, spot);
}

static void wayland_move(Session *session, const SessionIcon *icon, const SessionSpot *spot, SessionRequest *request)
{
	put(session, icon->name, spot);
}

static void wayland_remove(Session *session, const SessionIcon *icon, SessionRequest *request)
{
	WaylandState *wayland = session->state;
	zwlmaker_dock_control_v1_remove(wayland->control, icon->name);
}

static void wayland_set_autostart(Session *session, const SessionIcon *icon, gboolean autostart,
				  SessionRequest *request)
{
	session_answer(session, request, SESSION_UNAVAILABLE);
}

static void wayland_forget(Session *session, SessionRequest *request)
{
	Program *program = g_steal_pointer(&request->backend);
	if (!program)
		return;
	g_free(program->id);
	g_free(program);
}

static void wayland_free(Session *session)
{
	WaylandState *wayland = session->state;
	if (wayland->control)
		zwlmaker_dock_control_v1_destroy(wayland->control);
	wl_registry_destroy(wayland->registry);
	g_ptr_array_unref(wayland->icons);
	g_free(wayland);
}

static const SessionBackend backend = {
	.answers_in_order = TRUE,
	.free = wayland_free,
	.add = wayland_add,
	.move = wayland_move,
	.remove = wayland_remove,
	.set_autostart = wayland_set_autostart,
	.forget = wayland_forget,
};

gboolean session_wayland_attach(Session *session, GdkDisplay *display)
{
	if (!GDK_IS_WAYLAND_DISPLAY(display))
		return FALSE;
	WaylandState *wayland = g_new0(WaylandState, 1);
	struct wl_display *connection = gdk_wayland_display_get_wl_display(display);
	wayland->icons = g_ptr_array_new_with_free_func(session_icon_free);
	session->wayland = TRUE;
	session->state = wayland;
	wayland->registry = wl_display_get_registry(connection);
	wl_registry_add_listener(wayland->registry, &registry_listener, session);
	wl_display_roundtrip(connection);
	if (wayland->control)
		session->backend = &backend;
	else
		wayland_free(session);
	return TRUE;
}
