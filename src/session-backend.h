/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What session.c and the two window managers' files share. */
#pragma once

#include "session.h"

typedef struct {
	SessionDone done;
	gpointer data;
	gint64 deadline;
	gpointer backend; /* session-x11.c: the window that asked; session-wayland.c: the program to start */
} SessionRequest;

typedef struct {
	gboolean answers_in_order; /* without saying which request each is for */
	void (*free)(Session *session);
	void (*add)(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot, SessionRequest *request);
	void (*move)(Session *session, const SessionIcon *icon, const SessionSpot *spot, SessionRequest *request);
	void (*remove)(Session *session, const SessionIcon *icon, SessionRequest *request);
	void (*set_autostart)(Session *session, const SessionIcon *icon, gboolean autostart, SessionRequest *request);
	void (*forget)(Session *session, SessionRequest *request);
} SessionBackend;

struct _Session {
	const SessionBackend *backend; /* NULL: no interface */
	gpointer state;
	gboolean wayland;
	gboolean copies; /* each of a dockapp has a place of its own */
	gboolean places[2];
	SessionRoom rooms[2];
	GPtrArray *icons;
	int workspace;
	char *workspace_name;
	GQueue requests; /* SessionRequest, unanswered, oldest first */
	guint timeout;
	/* The dockapp being added, until its tile runs. */
	struct {
		char *name;
		guint before;
		SessionDone done;
		gpointer data;
		guint timeout;
		SessionRequest *request; /* until it is answered */
	} starting;
	void (*changed)(gpointer);
	gpointer data;
};

gboolean session_x11_attach(Session *session, GdkDisplay *display);
gboolean session_wayland_attach(Session *session, GdkDisplay *display);

void session_icon_free(gpointer icon);
/* The backend replaced icons, places or the workspace. */
void session_updated(Session *session);
/* request leaves the queue and its caller hears; the backend already let go. */
void session_answer(Session *session, SessionRequest *request, SessionResult result);
