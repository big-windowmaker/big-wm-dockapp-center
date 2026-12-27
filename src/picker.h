/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A map of the Dock or the Clip: shows where a dockapp is and lets the user
 * point at where it goes. */
#pragma once

#include <gtk/gtk.h>

#include "catalog.h"
#include "session.h"

typedef void (*PickerChosen)(const SessionSpot *spot, gpointer data);

/* current: the icon to show as this one, or NULL. chosen gets a place taken
 * by another icon too: that one moves on. */
GtkWidget *picker_new(const Session *session, const Catalog *catalog, SessionPlace place, int workspace,
		      const SessionIcon *current, PickerChosen chosen, gpointer data);

/* "Clip, position 3" */
char *picker_describe(const Session *session, const SessionIcon *icon);
char *picker_describe_spot(const Session *session, const SessionSpot *spot);
/* The catalog's dockapp an icon belongs to, or NULL. */
const Dockapp *picker_find_dockapp(const Catalog *catalog, const SessionIcon *icon);
