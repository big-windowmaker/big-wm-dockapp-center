/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Dock and the Clip of the running session, through the window manager's
 * own interface: Window Maker's root properties or wlmaker's
 * zwlmaker_dock_control_v1. What is shown always comes from it. */
#pragma once

#include <gdk/gdk.h>
#include <glib.h>

typedef struct _Session Session;

typedef enum { PLACE_CLIP, PLACE_DOCK, PLACE_DRAWER } SessionPlace;

#define ALL_WORKSPACES -1

typedef struct {
	SessionPlace place;
	int workspace; /* Window Maker's Clip; ALL_WORKSPACES elsewhere */
	/* Window Maker: tiles from the Clip or the Dock's top, right and down.
	 * wlmaker: lane and slot. */
	int x, y;
	char *name;     /* WM_CLASS instance, dockapp name or launcher title */
	char *wm_class; /* "instance.Class"; NULL on wlmaker */
	char *command;  /* NULL on wlmaker */
	gboolean dockapp, running, autostart, locked;
} SessionIcon;

typedef struct {
	SessionPlace place;
	int workspace;
	gboolean first_free; /* x and y do not matter */
	int x, y;
} SessionSpot;

typedef enum {
	SESSION_OK,
	SESSION_WAITING, /* there once it starts */
	SESSION_FULL,
	SESSION_GONE,
	SESSION_BUSY,
	SESSION_NO_PLACE,
	SESSION_REFUSED,
	SESSION_TIMEOUT,     /* no answer: what the session shows is the truth */
	SESSION_NOT_RUNNING, /* placed, but no tile came up */
	SESSION_UNAVAILABLE, /* this window manager has no such interface */
	SESSION_NOT_SAVED,   /* nothing was asked: the choice for the login was not written */
} SessionResult;

/* The tiles that fit on each side of a place's first one. */
typedef struct {
	int left, right, up, down;
} SessionRoom;

typedef void (*SessionDone)(SessionResult result, gpointer data);

/* changed: places or icons changed, by anyone. */
Session *session_new(GdkDisplay *display, void (*changed)(gpointer), gpointer data);
void session_free(Session *session);

gboolean session_is_wayland(const Session *session);
/* Whether the window manager lets a program move its icons. */
gboolean session_can_control(const Session *session);
/* Whether each copy of a dockapp has a place of its own. */
gboolean session_can_copy(const Session *session);
gboolean session_has_place(const Session *session, SessionPlace place);
/* Unlimited where the window manager does not say. */
const SessionRoom *session_room(const Session *session, SessionPlace place);
/* SessionIcon, in the window manager's order. */
const GPtrArray *session_icons(const Session *session);
/* The workspace shown, for whose Clip a spot can be; NULL on wlmaker, which
 * has one Clip for all. */
const char *session_workspace(const Session *session, int *number);

typedef struct {
	const char *id;       /* in the catalog, for big-wm-dockapps --start */
	const char *name;     /* what its icon is called */
	const char *wm_class; /* Window Maker only */
	const char *const *argv;
	guint copies;		    /* that run once this one does */
	gboolean autostart, locked; /* Window Maker only */
} SessionDockapp;

/* The name for one more tile of a dockapp whose first one is called name:
 * wlmaker's are "name", "name:2", "name:3"... */
char *session_free_name(const Session *session, const char *name);
/* Whether a tile called icon_name is a copy of that dockapp. */
gboolean session_is_copy(const char *icon_name, const char *name);

/* Starts a dockapp there; done once its tile runs, or will not. */
void session_add(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot, SessionDone done,
		 gpointer data);
void session_move(Session *session, const SessionIcon *icon, const SessionSpot *spot, SessionDone done,
		  gpointer data);
/* Ends that dockapp and forgets its place, locked or not. */
void session_remove(Session *session, const SessionIcon *icon, SessionDone done, gpointer data);
/* Window Maker only: wlmaker's session reads it from the user's catalog. */
void session_set_autostart(Session *session, const SessionIcon *icon, gboolean autostart, SessionDone done,
			   gpointer data);
