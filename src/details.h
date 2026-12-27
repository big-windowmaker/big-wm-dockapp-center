/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <gtk/gtk.h>

#include "catalog.h"
#include "packages.h"
#include "session.h"

/* "x11", "wayland" and so on, as text. */
char *details_sessions(const Dockapp *dockapp);

/* License, origin, requirements, instances. details may be NULL. */
void details_show(GtkWindow *parent, const Catalog *catalog, const Session *session, const Dockapp *dockapp,
		  const char *installed_version, const PackageDetails *details);
/* Which X11 dockapps do not run in the Wayland session, and why. */
void details_show_x11_note(GtkWindow *parent, const Catalog *catalog, gboolean has_xwayland);
