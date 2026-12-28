/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a GTK dockapp of 2000 counts on, and GTK 2 does otherwise since. */
#pragma once
#include_next <gdk/gdk.h>
#ifndef GDK_VERSION_3_0
#include <gdk/gdkx.h>
#include <X11/Xutil.h>

/* The icon window is made as a child of the one that the window manager never
 * shows, and nothing is drawn in the child of a window that is not shown (2.18).
 * On its own, GDK follows what happens to it. */
static inline GdkWindow *gdk_icon_window_new(GdkWindow *parent, GdkWindowAttr *attributes, gint mask)
{
	GdkWindowAttr own = *attributes;
	if (parent)
		own.window_type = GDK_WINDOW_TOPLEVEL;
	return gdk_window_new(NULL, &own, mask);
}
#define gdk_window_new gdk_icon_window_new

/* Showing a window writes its hints over the program's own (2.4), and with
 * them goes the icon window. */
static inline void gdk_icon_window_show(GdkWindow *window)
{
	XWMHints *hints = XGetWMHints(GDK_WINDOW_XDISPLAY(window), GDK_WINDOW_XID(window));
	gdk_window_show(window);
	if (hints && hints->flags & IconWindowHint)
		XSetWMHints(GDK_WINDOW_XDISPLAY(window), GDK_WINDOW_XID(window), hints);
	if (hints)
		XFree(hints);
}
#define gdk_window_show gdk_icon_window_show

/* The window manager maps the icon window, so GDK takes it for hidden and
 * draws nothing: the picture goes straight to X. */
static inline void gdk_icon_draw_rgb_image(GdkDrawable *drawable, GdkGC *gc, gint x, gint y, gint width, gint height,
					   GdkRgbDither dither, const guchar *pixels, gint stride)
{
	if (!GDK_IS_WINDOW(drawable) || gdk_window_is_viewable(GDK_WINDOW(drawable))) {
		gdk_draw_rgb_image(drawable, gc, x, y, width, height, dither, pixels, stride);
		return;
	}
	GdkPixmap *picture = gdk_pixmap_new(drawable, width, height, -1);
	gdk_draw_rgb_image(picture, gc, 0, 0, width, height, dither, pixels, stride);
	XCopyArea(GDK_DRAWABLE_XDISPLAY(drawable), GDK_DRAWABLE_XID(picture), GDK_DRAWABLE_XID(drawable),
		  GDK_GC_XGC(gc), 0, 0, width, height, x, y);
	g_object_unref(picture);
}
#define gdk_draw_rgb_image gdk_icon_draw_rgb_image
#endif
