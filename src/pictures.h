/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The catalog's pictures: 64 px tiles, one for each dockapp. */
#pragma once

#include <gtk/gtk.h>

#include "catalog.h"

/* The tile at size logical pixels, in whole pixels of a screen of that scale;
 * a local dockapp's own icon, or a generic one. Kept until pictures_forget. */
cairo_surface_t *pictures_get(const Dockapp *dockapp, int size, int scale);
void pictures_forget(void);
