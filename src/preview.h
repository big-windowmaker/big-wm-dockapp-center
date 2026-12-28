/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Runs one dockapp in a sandbox and shows it on a stage of our own: it never
 * reaches the session, its files, its services or its network. */
#pragma once

#include <cairo.h>
#include <glib.h>

#include "stage.h"

typedef struct _Preview Preview;

typedef enum {
	PREVIEW_STOPPED,
	PREVIEW_STARTING,
	PREVIEW_RUNNING,
	PREVIEW_FAILED,
} PreviewState;

typedef struct {
	const char *const *argv;
	gboolean x11;
	const char *demo;       /* preview-init's DEMO, or NULL */
	const char *home;       /* directory whose files the pretend home starts with, or NULL */
	const char *program;    /* what to show it from outside /usr: the executable or its directory; or NULL */
	const char *extra_root; /* unpacked packages laid over /usr, or NULL */
} PreviewSpec;

/* changed: the state or the picture changed. */
Preview *preview_new(void (*changed)(gpointer), gpointer data);
void preview_free(Preview *preview);

/* PreviewSpec.home for the catalog's PreviewHome. */
char *preview_demo_home(const char *name);

/* Stops what is running first. */
gboolean preview_start(Preview *preview, const PreviewSpec *spec, GError **error);
void preview_stop(Preview *preview);

PreviewState preview_get_state(Preview *preview);
/* Why it failed: what the dockapp wrote last, or NULL. */
const char *preview_get_message(Preview *preview);
/* "instance.Class" of an X11 dockapp once its tile is up, or NULL. */
const char *preview_get_wm_class(Preview *preview, const char **instance);
/* It opened a window and no tile: a program, not a dockapp. */
gboolean preview_is_ordinary(Preview *preview);
/* NULL while nothing runs. */
Stage *preview_get_stage(Preview *preview);

/* The stage without a dockapp: the empty tile of the Dock. */
void preview_draw_background(cairo_t *cr);
