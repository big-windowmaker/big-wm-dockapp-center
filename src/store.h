/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the user keeps: favorites, and the user's part of the catalog
 * (~/.config/big-wm/dockapps.ini, which the session's scripts also read). */
#pragma once

#include "catalog.h"

char *store_catalog_path(void);

/* A set of catalog ids, or NULL when the file is there and cannot be read:
 * then it is not replaced either. */
GHashTable *store_load_favorites(GError **error);
gboolean store_set_favorite(const char *id, gboolean favorite, GError **error);

/* One key of one entry; the rest of the file stays as it is. */
gboolean store_set_boolean(const char *id, const char *key, gboolean value, GError **error);
gboolean store_set_string(const char *id, const char *key, const char *value, GError **error);
/* value NULL: back to the catalog's own. */
gboolean store_set_list(const char *id, const char *key, const char *const *value, GError **error);

/* The login starts every dockapp it sees docked for the first time; a tile
 * ("instance.Class") in this list keeps the choice made here. */
gboolean store_keep_autostart(const char *tile, GError **error);

typedef struct {
	const char *name, *comment, *group, *icon;
	const char *const *argv;
	gboolean wayland;
} LocalDockapp;

/* The id an entry of that program would have. */
char *store_new_id(const Catalog *catalog, const char *program, GError **error);
/* The new entry's id: id, or NULL for the program's own. */
char *store_add_local(const Catalog *catalog, const char *id, const LocalDockapp *local, GError **error);
/* One of sources.ini, built: all that the session's scripts need to start it. */
gboolean store_install_source(const Dockapp *dockapp, const char *program, GError **error);
gboolean store_forget_local(const char *id, GError **error);
