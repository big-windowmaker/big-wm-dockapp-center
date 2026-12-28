/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A GTK dockapp makes its icon window as a child of the window that the window
 * manager never shows. Since GTK 2.18 nothing is drawn in the child of a window
 * that is not shown: on its own, GDK follows what happens to it. */
#pragma once
#include_next <gdk/gdk.h>

static inline GdkWindow *gdk_icon_window_new(GdkWindow *parent, GdkWindowAttr *attributes, gint mask)
{
	GdkWindowAttr own = *attributes;
	if (own.window_type == GDK_WINDOW_CHILD) {
		own.window_type = GDK_WINDOW_TOPLEVEL;
		parent = NULL;
	}
	return gdk_window_new(parent, &own, mask);
}
#define gdk_window_new gdk_icon_window_new
