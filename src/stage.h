/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A private Wayland compositor for one dockapp: it shows nothing by itself,
 * the preview draws its surfaces inside the window and hands it the pointer.
 * Xwayland (rootful) is one more client, so X11 dockapps go the same way. */
#pragma once

#include <cairo.h>
#include <glib.h>

/* The stage, in the dockapp's own pixels: the 64 px tile in the middle and
 * room around it for the menus and dialogs a dockapp opens. */
#define STAGE_SIZE 192
#define TILE_SIZE 64
#define TILE_OFFSET ((STAGE_SIZE - TILE_SIZE) / 2)

typedef struct _Stage Stage;

/* changed: there is something to draw; stage_drawn answers it. */
Stage *stage_new(const char *socket_path, void (*changed)(gpointer), gpointer data, GError **error);
void stage_free(Stage *stage);

/* Whether a client has drawn anything yet. */
gboolean stage_has_content(Stage *stage);
void stage_draw(Stage *stage, cairo_t *cr);
/* The picture was shown: the clients may draw the next one. While nobody
 * looks, they wait. */
void stage_drawn(Stage *stage);

/* Coordinates in the stage; button is BTN_LEFT, BTN_RIGHT or BTN_MIDDLE. */
void stage_pointer_motion(Stage *stage, double x, double y);
void stage_pointer_leave(Stage *stage);
void stage_pointer_button(Stage *stage, guint32 button, gboolean pressed);
void stage_pointer_scroll(Stage *stage, double steps);
