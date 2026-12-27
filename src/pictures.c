/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pictures.h"

static GHashTable *cache; /* "ID SIZE SCALE ICON": surface */

static const char *directory(void)
{
	return g_getenv("DOCKAPP_CENTER_PICTURES") ?: PICTURE_DIR;
}

/* The catalog's own, pixel by pixel. gdk-pixbuf would start a process to
 * read it. */
static cairo_surface_t *load_tile(const Dockapp *dockapp, int size, int scale)
{
	g_autofree char *name = g_strconcat(dockapp->id, ".png", NULL);
	g_autofree char *path = g_build_filename(directory(), name, NULL);
	cairo_surface_t *tile = cairo_image_surface_create_from_png(path);
	if (cairo_surface_status(tile) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(tile);
		return NULL;
	}
	int pixels = size * scale, width = cairo_image_surface_get_width(tile);
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixels, pixels);
	cairo_t *cr = cairo_create(surface);
	cairo_scale(cr, (double)pixels / width, (double)pixels / width);
	cairo_set_source_surface(cr, tile, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), pixels % width ? CAIRO_FILTER_GOOD : CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(tile);
	cairo_surface_set_device_scale(surface, scale, scale);
	return surface;
}

static cairo_surface_t *load_icon(const char *icon, int size, int scale)
{
	int pixels = size * scale;
	g_autoptr(GdkPixbuf) pixbuf = NULL;
	if (icon && g_path_is_absolute(icon))
		pixbuf = gdk_pixbuf_new_from_file_at_scale(icon, pixels, pixels, TRUE, NULL);
	if (!pixbuf && icon && !g_path_is_absolute(icon))
		pixbuf = gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), icon, pixels,
						  GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
	if (!pixbuf)
		pixbuf = gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), "application-x-executable", pixels,
						  GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
	return pixbuf ? gdk_cairo_surface_create_from_pixbuf(pixbuf, scale, NULL) : NULL;
}

cairo_surface_t *pictures_get(const Dockapp *dockapp, int size, int scale)
{
	if (!cache)
		cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)cairo_surface_destroy);
	g_autofree char *key = g_strdup_printf("%s %d %d %s", dockapp->id, size, scale, dockapp->icon ?: "");
	cairo_surface_t *surface = g_hash_table_lookup(cache, key);
	if (surface)
		return surface;
	if (!dockapp->local)
		surface = load_tile(dockapp, size, scale);
	if (!surface)
		surface = load_icon(dockapp->icon, size, scale);
	if (surface)
		g_hash_table_insert(cache, g_steal_pointer(&key), surface);
	return surface;
}

void pictures_forget(void)
{
	g_clear_pointer(&cache, g_hash_table_unref);
}
