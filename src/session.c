/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "session-backend.h"

#include <string.h>

#define ANSWER_TIMEOUT_US (4 * G_USEC_PER_SEC)
#define START_TIMEOUT_S 12

void session_icon_free(gpointer data)
{
	SessionIcon *icon = data;
	g_free(icon->name);
	g_free(icon->wm_class);
	g_free(icon->command);
	g_free(icon);
}

Session *session_new(GdkDisplay *display, void (*changed)(gpointer), gpointer data)
{
	Session *session = g_new0(Session, 1);
	session->changed = changed;
	session->data = data;
	for (guint i = 0; i < G_N_ELEMENTS(session->rooms); i++)
		session->rooms[i] = (SessionRoom){G_MAXINT, G_MAXINT, G_MAXINT, G_MAXINT};
	session->icons = g_ptr_array_new_with_free_func(session_icon_free);
	g_queue_init(&session->requests);
	if (!session_wayland_attach(session, display))
		session_x11_attach(session, display);
	return session;
}

static void forget_starting(Session *session)
{
	g_clear_handle_id(&session->starting.timeout, g_source_remove);
	g_clear_pointer(&session->starting.name, g_free);
}

void session_free(Session *session)
{
	if (!session)
		return;
	forget_starting(session);
	g_clear_handle_id(&session->timeout, g_source_remove);
	SessionRequest *request;
	while ((request = g_queue_pop_head(&session->requests))) {
		session->backend->forget(session, request);
		g_free(request);
	}
	if (session->backend)
		session->backend->free(session);
	g_ptr_array_unref(session->icons);
	g_free(session->workspace_name);
	g_free(session);
}

gboolean session_is_wayland(const Session *session)
{
	return session->wayland;
}

gboolean session_can_control(const Session *session)
{
	return session->backend != NULL;
}

gboolean session_can_copy(const Session *session)
{
	return session->backend && session->copies;
}

gboolean session_is_copy(const char *icon_name, const char *name)
{
	if (!g_str_has_prefix(icon_name, name))
		return FALSE;
	const char *number = icon_name + strlen(name);
	return !*number || (*number == ':' && number[1] && strspn(number + 1, "0123456789") == strlen(number + 1));
}

char *session_free_name(const Session *session, const char *name)
{
	if (!session->wayland || !session->copies)
		return g_strdup(name);
	for (guint copy = 1;; copy++) {
		g_autofree char *candidate = copy == 1 ? g_strdup(name) : g_strdup_printf("%s:%u", name, copy);
		gboolean taken = FALSE;
		for (guint i = 0; i < session->icons->len && !taken; i++) {
			const SessionIcon *icon = session->icons->pdata[i];
			taken = icon->dockapp && g_strcmp0(icon->name, candidate) == 0;
		}
		if (!taken)
			return g_steal_pointer(&candidate);
	}
}

gboolean session_has_place(const Session *session, SessionPlace place)
{
	return place < G_N_ELEMENTS(session->places) && session->places[place];
}

const SessionRoom *session_room(const Session *session, SessionPlace place)
{
	return &session->rooms[place];
}

const GPtrArray *session_icons(const Session *session)
{
	return session->icons;
}

const char *session_workspace(const Session *session, int *number)
{
	*number = session->workspace;
	return session->workspace_name;
}

static guint count_running(const Session *session, const char *name)
{
	guint count = 0;
	for (guint i = 0; i < session->icons->len; i++) {
		const SessionIcon *icon = session->icons->pdata[i];
		count += icon->dockapp && icon->running && g_strcmp0(icon->name, name) == 0;
	}
	return count;
}

static void arm_timeout(Session *session);

static void finish_starting(Session *session, SessionResult result)
{
	SessionDone done = session->starting.done;
	gpointer data = session->starting.data;
	/* An answer that comes later is not for the next one started. */
	if (session->starting.request) {
		session->starting.request->done = NULL;
		session->starting.request = NULL;
		arm_timeout(session);
	}
	forget_starting(session);
	done(result, data);
}

static gboolean on_start_timeout(gpointer data)
{
	Session *session = data;
	session->starting.timeout = 0;
	finish_starting(session, SESSION_NOT_RUNNING);
	return G_SOURCE_REMOVE;
}

void session_updated(Session *session)
{
	session->changed(session->data);
	if (!session->starting.timeout)
		return;
	guint running = count_running(session, session->starting.name);
	/* One removed just before can still have been in the count. */
	session->starting.before = MIN(session->starting.before, running);
	if (running > session->starting.before)
		finish_starting(session, SESSION_OK);
}

static gboolean on_answer_timeout(gpointer data);

static SessionRequest *oldest_awaited(const Session *session)
{
	for (GList *l = session->requests.head; l; l = l->next)
		if (((SessionRequest *)l->data)->done)
			return l->data;
	return NULL;
}

static void arm_timeout(Session *session)
{
	g_clear_handle_id(&session->timeout, g_source_remove);
	const SessionRequest *oldest = oldest_awaited(session);
	if (oldest) {
		gint64 left = MAX(0, oldest->deadline - g_get_monotonic_time());
		session->timeout = g_timeout_add((guint)(left / 1000) + 1, on_answer_timeout, session);
	}
}

static gboolean on_answer_timeout(gpointer data)
{
	Session *session = data;
	session->timeout = 0;
	SessionRequest *request = oldest_awaited(session);
	if (session->backend->answers_in_order) {
		/* It keeps its turn for the answer that may still come. */
		SessionDone done = g_steal_pointer(&request->done);
		arm_timeout(session);
		done(SESSION_TIMEOUT, request->data);
	} else {
		session->backend->forget(session, request);
		session_answer(session, request, SESSION_TIMEOUT);
	}
	return G_SOURCE_REMOVE;
}

void session_answer(Session *session, SessionRequest *request, SessionResult result)
{
	g_queue_remove(&session->requests, request);
	arm_timeout(session);
	SessionDone done = request->done;
	gpointer data = request->data;
	g_free(request);
	if (done)
		done(result, data);
}

static SessionRequest *new_request(Session *session, SessionDone done, gpointer data)
{
	if (!session->backend) {
		done(SESSION_UNAVAILABLE, data);
		return NULL;
	}
	SessionRequest *request = g_new0(SessionRequest, 1);
	request->done = done;
	request->data = data;
	request->deadline = g_get_monotonic_time() + ANSWER_TIMEOUT_US;
	g_queue_push_tail(&session->requests, request);
	arm_timeout(session);
	return request;
}

/* The window manager took the dockapp: now it has to come up. */
static void on_added(SessionResult result, gpointer data)
{
	Session *session = data;
	session->starting.request = NULL;
	if (result != SESSION_OK && result != SESSION_WAITING)
		finish_starting(session, result);
	else if (count_running(session, session->starting.name) > session->starting.before)
		finish_starting(session, SESSION_OK);
}

void session_add(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot, SessionDone done,
		 gpointer data)
{
	if (session->starting.timeout) {
		done(SESSION_BUSY, data);
		return;
	}
	if (!session->backend) {
		done(SESSION_UNAVAILABLE, data);
		return;
	}
	session->starting.name = g_strdup(dockapp->name);
	session->starting.before = count_running(session, dockapp->name);
	session->starting.done = done;
	session->starting.data = data;
	session->starting.timeout = g_timeout_add_seconds(START_TIMEOUT_S, on_start_timeout, session);
	session->starting.request = new_request(session, on_added, session);
	session->backend->add(session, dockapp, spot, session->starting.request);
}

void session_move(Session *session, const SessionIcon *icon, const SessionSpot *spot, SessionDone done, gpointer data)
{
	SessionRequest *request = new_request(session, done, data);
	if (request)
		session->backend->move(session, icon, spot, request);
}

void session_remove(Session *session, const SessionIcon *icon, SessionDone done, gpointer data)
{
	SessionRequest *request = new_request(session, done, data);
	if (request)
		session->backend->remove(session, icon, request);
}

void session_set_autostart(Session *session, const SessionIcon *icon, gboolean autostart, SessionDone done,
			   gpointer data)
{
	SessionRequest *request = new_request(session, done, data);
	if (request)
		session->backend->set_autostart(session, icon, autostart, request);
}
