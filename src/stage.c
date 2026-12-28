/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "stage.h"

#include <errno.h>
#include <glib-unix.h>
#include <linux/input-event-codes.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-server.h>

#include "ext-input-observation-v1-server-protocol.h"
#include "wlmaker-icon-unstable-v1-server-protocol.h"
#include "xdg-shell-server-protocol.h"

/* Room a native dockapp gets inside the tile's bevel, as on wlmaker. */
#define DOCKAPP_SIZE (TILE_SIZE - 6)
/* Between the frames a dockapp is asked for, at least. */
#define FRAME_MS 40
/* What the stage takes from its clients: more than any dockapp needs. */
#define MAX_CLIENTS 16
#define MAX_SURFACES 64
#define MAX_BUFFER_SIZE 1024

typedef enum { ROLE_NONE, ROLE_ICON, ROLE_TOPLEVEL, ROLE_POPUP } Role;

typedef struct {
	Stage *stage;
	struct wl_resource *resource;
	struct wl_list link; /* Stage.surfaces, bottom to top */
	Role role;
	struct wl_resource *role_resource; /* xdg_toplevel, xdg_popup or the icon */
	struct wl_resource *xdg_surface;
	gboolean configured;

	struct wl_resource *pending_buffer;
	struct wl_listener pending_buffer_destroyed;
	gboolean pending_attach;
	struct wl_list pending_callbacks;
	struct wl_list frame_callbacks;

	cairo_surface_t *image; /* what the client drew last, or NULL */
	int x, y;               /* in the stage */
} Surface;

typedef struct {
	int width, height;
	int anchor_x, anchor_y, anchor_width, anchor_height;
	int offset_x, offset_y;
} Positioner;

typedef struct {
	struct wl_resource *resource;
	struct wl_list link;
	struct wl_resource *surface; /* NULL once the surface is gone */
} Observer;

struct _Stage {
	struct wl_display *display;
	int socket;
	struct wl_event_source *connections;
	guint event_source;
	guint frame_source;
	struct wl_list surfaces;
	struct wl_list pointers;  /* wl_pointer resources */
	struct wl_list observers; /* Observer */
	Surface *pointed;
	double pointer_x, pointer_y;
	guint buttons; /* held: a bit for each, from BTN_LEFT */
	void (*changed)(gpointer);
	gpointer data;
};

static guint32 now_ms(void)
{
	return (guint32)(g_get_monotonic_time() / 1000);
}

static void destroy_resource(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

/* Frames */

static gboolean waits_for_frame(const Stage *stage)
{
	Surface *surface;
	wl_list_for_each(surface, &stage->surfaces, link)
		if (!wl_list_empty(&surface->frame_callbacks))
			return TRUE;
	return FALSE;
}

static gboolean send_frames(gpointer data)
{
	Stage *stage = data;
	stage->frame_source = 0;
	Surface *surface;
	wl_list_for_each(surface, &stage->surfaces, link) {
		struct wl_resource *callback, *next;
		wl_resource_for_each_safe(callback, next, &surface->frame_callbacks) {
			wl_callback_send_done(callback, now_ms());
			wl_resource_destroy(callback);
		}
	}
	wl_display_flush_clients(stage->display);
	return G_SOURCE_REMOVE;
}

/* wl_surface */

static void set_pending_buffer(Surface *surface, struct wl_resource *buffer)
{
	if (surface->pending_buffer)
		wl_list_remove(&surface->pending_buffer_destroyed.link);
	surface->pending_buffer = buffer;
	if (buffer)
		wl_resource_add_destroy_listener(buffer, &surface->pending_buffer_destroyed);
}

static void on_pending_buffer_destroyed(struct wl_listener *listener, void *data)
{
	Surface *surface = wl_container_of(listener, surface, pending_buffer_destroyed);
	set_pending_buffer(surface, NULL);
}

static void surface_attach(struct wl_client *client, struct wl_resource *resource,
			   struct wl_resource *buffer, int32_t x, int32_t y)
{
	Surface *surface = wl_resource_get_user_data(resource);
	set_pending_buffer(surface, buffer);
	surface->pending_attach = TRUE;
}

static void surface_damage(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y,
			   int32_t width, int32_t height)
{
}

static void callback_unlink(struct wl_resource *resource)
{
	wl_list_remove(wl_resource_get_link(resource));
}

static void surface_frame(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	Surface *surface = wl_resource_get_user_data(resource);
	struct wl_resource *callback = wl_resource_create(client, &wl_callback_interface, 1, id);
	if (!callback) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(callback, NULL, NULL, callback_unlink);
	wl_list_insert(surface->pending_callbacks.prev, wl_resource_get_link(callback));
}

static void surface_set_region(struct wl_client *client, struct wl_resource *resource,
			       struct wl_resource *region)
{
}

static void surface_set_value(struct wl_client *client, struct wl_resource *resource, int32_t value)
{
}

/* The size the next configure tells the surface. */
static void configure(Surface *surface)
{
	struct wl_display *display = surface->stage->display;
	surface->configured = TRUE;
	if (surface->role == ROLE_ICON) {
		zwlmaker_toplevel_icon_v1_send_configure(surface->role_resource, DOCKAPP_SIZE, DOCKAPP_SIZE,
							 wl_display_next_serial(display));
		return;
	}
	if (surface->role == ROLE_TOPLEVEL) {
		struct wl_array states;
		wl_array_init(&states);
		xdg_toplevel_send_configure(surface->role_resource, 0, 0, &states);
		wl_array_release(&states);
	}
	xdg_surface_send_configure(surface->xdg_surface, wl_display_next_serial(display));
}

static void take_buffer(Surface *surface)
{
	struct wl_shm_buffer *shm = wl_shm_buffer_get(surface->pending_buffer);
	int width = shm ? wl_shm_buffer_get_width(shm) : 0;
	int height = shm ? wl_shm_buffer_get_height(shm) : 0;
	int stride = shm ? wl_shm_buffer_get_stride(shm) : 0;
	guint32 format = shm ? wl_shm_buffer_get_format(shm) : 0;
	/* libwayland leaves a stride shorter than a row to the compositor. */
	if (!shm || width > MAX_BUFFER_SIZE || height > MAX_BUFFER_SIZE || stride < width * 4 ||
	    (format != WL_SHM_FORMAT_ARGB8888 && format != WL_SHM_FORMAT_XRGB8888)) {
		wl_buffer_send_release(surface->pending_buffer);
		return;
	}
	cairo_format_t cairo_format =
		format == WL_SHM_FORMAT_ARGB8888 ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_RGB24;
	if (!surface->image || cairo_image_surface_get_width(surface->image) != width ||
	    cairo_image_surface_get_height(surface->image) != height ||
	    cairo_image_surface_get_format(surface->image) != cairo_format) {
		g_clear_pointer(&surface->image, cairo_surface_destroy);
		surface->image = cairo_image_surface_create(cairo_format, width, height);
	}
	cairo_surface_flush(surface->image);
	guchar *to = cairo_image_surface_get_data(surface->image);
	int to_stride = cairo_image_surface_get_stride(surface->image);
	wl_shm_buffer_begin_access(shm);
	const guchar *from = wl_shm_buffer_get_data(shm);
	for (int row = 0; row < height; row++)
		memcpy(to + (gsize)row * to_stride, from + (gsize)row * stride, (gsize)width * 4);
	wl_shm_buffer_end_access(shm);
	cairo_surface_mark_dirty(surface->image);
	wl_buffer_send_release(surface->pending_buffer);
	/* As wlmaker does: one that covers the bevel is as large as the tile. */
	if (surface->role == ROLE_ICON) {
		surface->x = TILE_OFFSET + (TILE_SIZE - width) / 2;
		surface->y = TILE_OFFSET + (TILE_SIZE - height) / 2;
	}
}

static void surface_commit(struct wl_client *client, struct wl_resource *resource)
{
	Surface *surface = wl_resource_get_user_data(resource);
	Stage *stage = surface->stage;
	gboolean changed = !wl_list_empty(&surface->pending_callbacks);

	if (surface->pending_attach) {
		if (surface->pending_buffer)
			take_buffer(surface);
		else
			g_clear_pointer(&surface->image, cairo_surface_destroy);
		set_pending_buffer(surface, NULL);
		surface->pending_attach = FALSE;
		changed |= surface->role != ROLE_NONE;
	}
	wl_list_insert_list(surface->frame_callbacks.prev, &surface->pending_callbacks);
	wl_list_init(&surface->pending_callbacks);
	if (surface->role_resource && !surface->configured)
		configure(surface);
	if (changed)
		stage->changed(stage->data);
}

static void surface_damage_buffer(struct wl_client *client, struct wl_resource *resource, int32_t x,
				  int32_t y, int32_t width, int32_t height)
{
}

static void surface_offset(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y)
{
}

static const struct wl_surface_interface surface_implementation = {
	.destroy = destroy_resource,
	.attach = surface_attach,
	.damage = surface_damage,
	.frame = surface_frame,
	.set_opaque_region = surface_set_region,
	.set_input_region = surface_set_region,
	.commit = surface_commit,
	.set_buffer_transform = surface_set_value,
	.set_buffer_scale = surface_set_value,
	.damage_buffer = surface_damage_buffer,
	.offset = surface_offset,
};

static void destroy_callbacks(struct wl_list *callbacks)
{
	struct wl_resource *callback, *next;
	wl_resource_for_each_safe(callback, next, callbacks)
		wl_resource_destroy(callback);
}

static void surface_destroyed(struct wl_resource *resource)
{
	Surface *surface = wl_resource_get_user_data(resource);
	Stage *stage = surface->stage;
	destroy_callbacks(&surface->pending_callbacks);
	destroy_callbacks(&surface->frame_callbacks);
	set_pending_buffer(surface, NULL);
	/* The role objects may outlive the surface when a client dies. */
	if (surface->role_resource)
		wl_resource_set_user_data(surface->role_resource, NULL);
	if (surface->xdg_surface)
		wl_resource_set_user_data(surface->xdg_surface, NULL);
	Observer *observer;
	wl_list_for_each(observer, &stage->observers, link)
		if (observer->surface == resource)
			observer->surface = NULL;
	if (stage->pointed == surface) {
		stage->pointed = NULL;
		stage->buttons = 0;
	}
	wl_list_remove(&surface->link);
	gboolean shown = surface->image && surface->role != ROLE_NONE;
	g_clear_pointer(&surface->image, cairo_surface_destroy);
	g_free(surface);
	if (shown)
		stage->changed(stage->data);
}

/* wl_compositor */

static void region_rectangle(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y,
			     int32_t width, int32_t height)
{
}

static const struct wl_region_interface region_implementation = {
	.destroy = destroy_resource,
	.add = region_rectangle,
	.subtract = region_rectangle,
};

static void compositor_create_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	Stage *stage = wl_resource_get_user_data(resource);
	if (wl_list_length(&stage->surfaces) >= MAX_SURFACES) {
		wl_client_post_no_memory(client);
		return;
	}
	struct wl_resource *created =
		wl_resource_create(client, &wl_surface_interface, wl_resource_get_version(resource), id);
	if (!created) {
		wl_client_post_no_memory(client);
		return;
	}
	Surface *surface = g_new0(Surface, 1);
	surface->stage = stage;
	surface->resource = created;
	surface->pending_buffer_destroyed.notify = on_pending_buffer_destroyed;
	wl_list_init(&surface->pending_callbacks);
	wl_list_init(&surface->frame_callbacks);
	wl_list_insert(stage->surfaces.prev, &surface->link);
	wl_resource_set_implementation(created, &surface_implementation, surface, surface_destroyed);
}

static void compositor_create_region(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	struct wl_resource *region = wl_resource_create(client, &wl_region_interface, 1, id);
	if (region)
		wl_resource_set_implementation(region, &region_implementation, NULL, NULL);
	else
		wl_client_post_no_memory(client);
}

static const struct wl_compositor_interface compositor_implementation = {
	.create_surface = compositor_create_surface,
	.create_region = compositor_create_region,
};

/* xdg_shell */

static void role_destroyed(struct wl_resource *resource)
{
	Surface *surface = wl_resource_get_user_data(resource);
	if (!surface)
		return;
	surface->role_resource = NULL;
	surface->role = ROLE_NONE;
	surface->configured = FALSE;
	surface->stage->changed(surface->stage->data);
}

/* A surface has one role object at a time; the client that asks for another
 * has a protocol error, and ends. */
static gboolean can_construct(const Surface *surface, struct wl_resource *xdg_surface)
{
	if (!surface || !surface->role_resource)
		return TRUE;
	wl_resource_post_error(xdg_surface, XDG_SURFACE_ERROR_ALREADY_CONSTRUCTED, "the surface has a role");
	return FALSE;
}

static void give_role(Surface *surface, Role role, struct wl_resource *resource)
{
	surface->role = role;
	surface->role_resource = resource;
	surface->configured = FALSE;
}

static void toplevel_set_parent(struct wl_client *client, struct wl_resource *resource,
				struct wl_resource *parent)
{
}

static void toplevel_set_string(struct wl_client *client, struct wl_resource *resource, const char *value)
{
}

static void toplevel_show_window_menu(struct wl_client *client, struct wl_resource *resource,
				      struct wl_resource *seat, uint32_t serial, int32_t x, int32_t y)
{
}

static void toplevel_move(struct wl_client *client, struct wl_resource *resource, struct wl_resource *seat,
			  uint32_t serial)
{
}

static void toplevel_resize(struct wl_client *client, struct wl_resource *resource, struct wl_resource *seat,
			    uint32_t serial, uint32_t edges)
{
}

static void toplevel_set_size(struct wl_client *client, struct wl_resource *resource, int32_t width,
			      int32_t height)
{
}

static void toplevel_set_state(struct wl_client *client, struct wl_resource *resource)
{
}

static const struct xdg_toplevel_interface toplevel_implementation = {
	.destroy = destroy_resource,
	.set_parent = toplevel_set_parent,
	.set_title = toplevel_set_string,
	.set_app_id = toplevel_set_string,
	.show_window_menu = toplevel_show_window_menu,
	.move = toplevel_move,
	.resize = toplevel_resize,
	.set_max_size = toplevel_set_size,
	.set_min_size = toplevel_set_size,
	.set_maximized = toplevel_set_state,
	.unset_maximized = toplevel_set_state,
	.set_fullscreen = toplevel_set_parent,
	.unset_fullscreen = toplevel_set_state,
	.set_minimized = toplevel_set_state,
};

static void popup_grab(struct wl_client *client, struct wl_resource *resource, struct wl_resource *seat,
		       uint32_t serial)
{
}

static void popup_reposition(struct wl_client *client, struct wl_resource *resource,
			     struct wl_resource *positioner, uint32_t token)
{
}

static const struct xdg_popup_interface popup_implementation = {
	.destroy = destroy_resource,
	.grab = popup_grab,
	.reposition = popup_reposition,
};

static void xdg_surface_get_toplevel_request(struct wl_client *client, struct wl_resource *resource,
					     uint32_t id)
{
	Surface *surface = wl_resource_get_user_data(resource);
	if (!can_construct(surface, resource))
		return;
	struct wl_resource *toplevel =
		wl_resource_create(client, &xdg_toplevel_interface, wl_resource_get_version(resource), id);
	if (!toplevel) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(toplevel, &toplevel_implementation, surface, role_destroyed);
	if (surface)
		give_role(surface, ROLE_TOPLEVEL, toplevel);
}

static void xdg_surface_get_popup_request(struct wl_client *client, struct wl_resource *resource, uint32_t id,
					  struct wl_resource *parent, struct wl_resource *positioner_resource)
{
	Surface *surface = wl_resource_get_user_data(resource);
	if (!can_construct(surface, resource))
		return;
	struct wl_resource *popup =
		wl_resource_create(client, &xdg_popup_interface, wl_resource_get_version(resource), id);
	if (!popup) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(popup, &popup_implementation, surface, role_destroyed);
	Surface *above = parent ? wl_resource_get_user_data(parent) : NULL;
	if (!surface)
		return;
	const Positioner *positioner = wl_resource_get_user_data(positioner_resource);
	int from_x = above ? above->x : 0, from_y = above ? above->y : 0;
	gint64 x = (gint64)from_x + positioner->anchor_x + positioner->offset_x;
	gint64 y = (gint64)from_y + positioner->anchor_y + positioner->anchor_height + positioner->offset_y;
	surface->x = (int)CLAMP(x, 0, MAX(0, STAGE_SIZE - positioner->width));
	surface->y = (int)CLAMP(y, 0, MAX(0, STAGE_SIZE - positioner->height));
	give_role(surface, ROLE_POPUP, popup);
	xdg_popup_send_configure(popup, surface->x - from_x, surface->y - from_y, positioner->width,
				 positioner->height);
}

static void xdg_surface_set_geometry(struct wl_client *client, struct wl_resource *resource, int32_t x,
				     int32_t y, int32_t width, int32_t height)
{
}

static void ack_configure(struct wl_client *client, struct wl_resource *resource, uint32_t serial)
{
}

static void xdg_surface_destroy_request(struct wl_client *client, struct wl_resource *resource)
{
	const Surface *surface = wl_resource_get_user_data(resource);
	if (surface && surface->role_resource)
		wl_resource_post_error(resource, XDG_SURFACE_ERROR_DEFUNCT_ROLE_OBJECT,
				       "destroyed before its role object");
	else
		wl_resource_destroy(resource);
}

static const struct xdg_surface_interface xdg_surface_implementation = {
	.destroy = xdg_surface_destroy_request,
	.get_toplevel = xdg_surface_get_toplevel_request,
	.get_popup = xdg_surface_get_popup_request,
	.set_window_geometry = xdg_surface_set_geometry,
	.ack_configure = ack_configure,
};

static void xdg_surface_destroyed(struct wl_resource *resource)
{
	Surface *surface = wl_resource_get_user_data(resource);
	if (surface)
		surface->xdg_surface = NULL;
}

static void positioner_set_size(struct wl_client *client, struct wl_resource *resource, int32_t width,
				int32_t height)
{
	Positioner *positioner = wl_resource_get_user_data(resource);
	if (width <= 0 || height <= 0) {
		wl_resource_post_error(resource, XDG_POSITIONER_ERROR_INVALID_INPUT, "an empty size");
		return;
	}
	positioner->width = width;
	positioner->height = height;
}

static void positioner_set_anchor_rect(struct wl_client *client, struct wl_resource *resource, int32_t x,
				       int32_t y, int32_t width, int32_t height)
{
	Positioner *positioner = wl_resource_get_user_data(resource);
	positioner->anchor_x = x;
	positioner->anchor_y = y;
	positioner->anchor_width = width;
	positioner->anchor_height = height;
}

static void positioner_set_flags(struct wl_client *client, struct wl_resource *resource, uint32_t flags)
{
}

static void positioner_set_offset(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y)
{
	Positioner *positioner = wl_resource_get_user_data(resource);
	positioner->offset_x = x;
	positioner->offset_y = y;
}

static void positioner_set_reactive(struct wl_client *client, struct wl_resource *resource)
{
}

static void positioner_set_parent_size(struct wl_client *client, struct wl_resource *resource, int32_t width,
				       int32_t height)
{
}

static const struct xdg_positioner_interface positioner_implementation = {
	.destroy = destroy_resource,
	.set_size = positioner_set_size,
	.set_anchor_rect = positioner_set_anchor_rect,
	.set_anchor = positioner_set_flags,
	.set_gravity = positioner_set_flags,
	.set_constraint_adjustment = positioner_set_flags,
	.set_offset = positioner_set_offset,
	.set_reactive = positioner_set_reactive,
	.set_parent_size = positioner_set_parent_size,
	.set_parent_configure = positioner_set_flags,
};

static void positioner_destroyed(struct wl_resource *resource)
{
	g_free(wl_resource_get_user_data(resource));
}

static void wm_base_create_positioner(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	struct wl_resource *positioner =
		wl_resource_create(client, &xdg_positioner_interface, wl_resource_get_version(resource), id);
	if (positioner)
		wl_resource_set_implementation(positioner, &positioner_implementation, g_new0(Positioner, 1),
					       positioner_destroyed);
	else
		wl_client_post_no_memory(client);
}

static void wm_base_get_xdg_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id,
				    struct wl_resource *surface_resource)
{
	Surface *surface = wl_resource_get_user_data(surface_resource);
	if (surface->xdg_surface || surface->role_resource) {
		wl_resource_post_error(resource, XDG_WM_BASE_ERROR_ROLE, "the surface has a role");
		return;
	}
	struct wl_resource *xdg_surface =
		wl_resource_create(client, &xdg_surface_interface, wl_resource_get_version(resource), id);
	if (!xdg_surface) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(xdg_surface, &xdg_surface_implementation, surface,
				       xdg_surface_destroyed);
	surface->xdg_surface = xdg_surface;
}

static void wm_base_pong(struct wl_client *client, struct wl_resource *resource, uint32_t serial)
{
}

static const struct xdg_wm_base_interface wm_base_implementation = {
	.destroy = destroy_resource,
	.create_positioner = wm_base_create_positioner,
	.get_xdg_surface = wm_base_get_xdg_surface,
	.pong = wm_base_pong,
};

/* zwlmaker_icon_manager_v1 */

static const struct zwlmaker_toplevel_icon_v1_interface icon_implementation = {
	.destroy = destroy_resource,
	.ack_configure = ack_configure,
};

static void icon_manager_get_icon(struct wl_client *client, struct wl_resource *resource, uint32_t id,
				  struct wl_resource *toplevel, struct wl_resource *surface_resource)
{
	Surface *surface = wl_resource_get_user_data(surface_resource);
	if (surface->xdg_surface || surface->role_resource) {
		/* The protocol has no error of its own. */
		wl_client_post_implementation_error(client, "the icon's surface has a role");
		return;
	}
	struct wl_resource *icon = wl_resource_create(client, &zwlmaker_toplevel_icon_v1_interface, 1, id);
	if (!icon) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(icon, &icon_implementation, surface, role_destroyed);
	give_role(surface, ROLE_ICON, icon);
}

static const struct zwlmaker_icon_manager_v1_interface icon_manager_implementation = {
	.destroy = destroy_resource,
	.get_toplevel_icon = icon_manager_get_icon,
};

/* ext_input_observation_manager_v1: where the pointer is, also outside the
 * dockapp's own surface (the eyes follow it over the whole stage). */

static const struct ext_input_position_observer_v1_interface observer_implementation = {
	.destroy = destroy_resource,
};

static void observer_destroyed(struct wl_resource *resource)
{
	Observer *observer = wl_resource_get_user_data(resource);
	wl_list_remove(&observer->link);
	g_free(observer);
}

static void observation_create_observer(struct wl_client *client, struct wl_resource *resource, uint32_t id,
					struct wl_resource *pointer, struct wl_resource *surface)
{
	Stage *stage = wl_resource_get_user_data(resource);
	struct wl_resource *created =
		wl_resource_create(client, &ext_input_position_observer_v1_interface, 1, id);
	if (!created) {
		wl_client_post_no_memory(client);
		return;
	}
	Observer *observer = g_new0(Observer, 1);
	observer->resource = created;
	observer->surface = surface;
	wl_list_insert(&stage->observers, &observer->link);
	wl_resource_set_implementation(created, &observer_implementation, observer, observer_destroyed);
}

static const struct ext_input_observation_manager_v1_interface observation_implementation = {
	.destroy = destroy_resource,
	.create_pointer_observer = observation_create_observer,
};

/* wl_seat */

static void pointer_set_cursor(struct wl_client *client, struct wl_resource *resource, uint32_t serial,
			       struct wl_resource *surface, int32_t x, int32_t y)
{
}

static const struct wl_pointer_interface pointer_implementation = {
	.set_cursor = pointer_set_cursor,
	.release = destroy_resource,
};

static void seat_get_pointer(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	Stage *stage = wl_resource_get_user_data(resource);
	struct wl_resource *pointer =
		wl_resource_create(client, &wl_pointer_interface, wl_resource_get_version(resource), id);
	if (!pointer) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(pointer, &pointer_implementation, stage, callback_unlink);
	wl_list_insert(&stage->pointers, wl_resource_get_link(pointer));
}

static void seat_no_capability(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	wl_resource_post_error(resource, WL_SEAT_ERROR_MISSING_CAPABILITY, "only a pointer here");
}

static const struct wl_seat_interface seat_implementation = {
	.get_pointer = seat_get_pointer,
	.get_keyboard = seat_no_capability,
	.get_touch = seat_no_capability,
	.release = destroy_resource,
};

/* wl_output */

static const struct wl_output_interface output_implementation = {
	.release = destroy_resource,
};

/* Globals */

static struct wl_resource *bind_global(struct wl_client *client, const struct wl_interface *interface, uint32_t version,
				uint32_t id, const void *implementation, void *data)
{
	struct wl_resource *resource = wl_resource_create(client, interface, version, id);
	if (resource)
		wl_resource_set_implementation(resource, implementation, data, NULL);
	else
		wl_client_post_no_memory(client);
	return resource;
}

static void bind_compositor(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	bind_global(client, &wl_compositor_interface, version, id, &compositor_implementation, data);
}

static void bind_wm_base(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	bind_global(client, &xdg_wm_base_interface, version, id, &wm_base_implementation, data);
}

static void bind_icon_manager(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	bind_global(client, &zwlmaker_icon_manager_v1_interface, version, id, &icon_manager_implementation, data);
}

static void bind_observation(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	bind_global(client, &ext_input_observation_manager_v1_interface, version, id, &observation_implementation,
	     data);
}

static void bind_seat(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *seat = bind_global(client, &wl_seat_interface, version, id, &seat_implementation, data);
	if (!seat)
		return;
	wl_seat_send_capabilities(seat, WL_SEAT_CAPABILITY_POINTER);
	if (version >= WL_SEAT_NAME_SINCE_VERSION)
		wl_seat_send_name(seat, "preview");
}

static void bind_output(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *output =
		bind_global(client, &wl_output_interface, version, id, &output_implementation, data);
	if (!output)
		return;
	wl_output_send_geometry(output, 0, 0, 0, 0, WL_OUTPUT_SUBPIXEL_UNKNOWN, "preview", "preview",
				WL_OUTPUT_TRANSFORM_NORMAL);
	wl_output_send_mode(output, WL_OUTPUT_MODE_CURRENT, STAGE_SIZE, STAGE_SIZE, 60000);
	if (version >= WL_OUTPUT_SCALE_SINCE_VERSION)
		wl_output_send_scale(output, 1);
	if (version >= WL_OUTPUT_NAME_SINCE_VERSION)
		wl_output_send_name(output, "preview");
	if (version >= WL_OUTPUT_DONE_SINCE_VERSION)
		wl_output_send_done(output);
}

/* Pointer */

/* A toplevel of a native dockapp is the window behind its icon: not shown.
 * Without an icon, the toplevel is Xwayland's screen. */
static gboolean is_shown(Surface *surface)
{
	if (!surface->image || surface->role == ROLE_NONE)
		return FALSE;
	if (surface->role != ROLE_TOPLEVEL)
		return TRUE;
	Surface *other;
	wl_list_for_each(other, &surface->stage->surfaces, link)
		if (other->role == ROLE_ICON)
			return FALSE;
	return TRUE;
}

static Surface *surface_at(Stage *stage, double x, double y)
{
	Surface *surface;
	wl_list_for_each_reverse(surface, &stage->surfaces, link) {
		if (is_shown(surface) && x >= surface->x && y >= surface->y &&
		    x < surface->x + cairo_image_surface_get_width(surface->image) &&
		    y < surface->y + cairo_image_surface_get_height(surface->image))
			return surface;
	}
	return NULL;
}

/* Calls code for each wl_pointer of the client owning surface. */
#define FOR_EACH_POINTER(stage, surface, pointer) \
	wl_resource_for_each(pointer, &(stage)->pointers) \
		if (wl_resource_get_client(pointer) == wl_resource_get_client((surface)->resource))

static void send_pointer_frame(struct wl_resource *pointer)
{
	if (wl_resource_get_version(pointer) >= WL_POINTER_FRAME_SINCE_VERSION)
		wl_pointer_send_frame(pointer);
}

static void set_pointed(Stage *stage, Surface *surface)
{
	struct wl_resource *pointer;
	if (stage->pointed == surface)
		return;
	guint32 serial = wl_display_next_serial(stage->display);
	if (stage->pointed)
		FOR_EACH_POINTER(stage, stage->pointed, pointer) {
			wl_pointer_send_leave(pointer, serial, stage->pointed->resource);
			send_pointer_frame(pointer);
		}
	stage->pointed = surface;
	if (surface)
		FOR_EACH_POINTER(stage, surface, pointer) {
			wl_pointer_send_enter(pointer, serial, surface->resource,
					      wl_fixed_from_double(stage->pointer_x - surface->x),
					      wl_fixed_from_double(stage->pointer_y - surface->y));
			send_pointer_frame(pointer);
		}
}

void stage_pointer_motion(Stage *stage, double x, double y)
{
	stage->pointer_x = x;
	stage->pointer_y = y;
	/* While a button is held, the surface it went down on keeps the pointer. */
	if (!stage->buttons)
		set_pointed(stage, surface_at(stage, x, y));
	Surface *surface = stage->pointed;
	struct wl_resource *pointer;
	if (surface)
		FOR_EACH_POINTER(stage, surface, pointer) {
			wl_pointer_send_motion(pointer, now_ms(), wl_fixed_from_double(x - surface->x),
					       wl_fixed_from_double(y - surface->y));
			send_pointer_frame(pointer);
		}
	Observer *observer;
	wl_list_for_each(observer, &stage->observers, link) {
		if (!observer->surface)
			continue;
		const Surface *own = wl_resource_get_user_data(observer->surface);
		int width = own->image ? cairo_image_surface_get_width(own->image) : DOCKAPP_SIZE;
		int height = own->image ? cairo_image_surface_get_height(own->image) : DOCKAPP_SIZE;
		/* 16.16 fractions of the surface's size, also outside of it. */
		ext_input_position_observer_v1_send_position(observer->resource, observer->surface, 0,
							     (int32_t)((x - own->x) * 65536 / width),
							     (int32_t)((y - own->y) * 65536 / height));
	}
	wl_display_flush_clients(stage->display);
}

void stage_pointer_leave(Stage *stage)
{
	/* A drag goes on outside; the release tells where it ended. */
	if (stage->buttons)
		return;
	set_pointed(stage, NULL);
	wl_display_flush_clients(stage->display);
}

void stage_pointer_button(Stage *stage, guint32 button, gboolean pressed)
{
	struct wl_resource *pointer;
	if (!stage->pointed)
		return;
	guint bit = 1u << (button - BTN_LEFT);
	stage->buttons = pressed ? stage->buttons | bit : stage->buttons & ~bit;
	guint32 serial = wl_display_next_serial(stage->display);
	FOR_EACH_POINTER(stage, stage->pointed, pointer) {
		wl_pointer_send_button(pointer, serial, now_ms(), button,
				       pressed ? WL_POINTER_BUTTON_STATE_PRESSED
					       : WL_POINTER_BUTTON_STATE_RELEASED);
		send_pointer_frame(pointer);
	}
	if (!stage->buttons)
		set_pointed(stage, surface_at(stage, stage->pointer_x, stage->pointer_y));
	wl_display_flush_clients(stage->display);
}

void stage_pointer_scroll(Stage *stage, double steps)
{
	struct wl_resource *pointer;
	if (!stage->pointed)
		return;
	FOR_EACH_POINTER(stage, stage->pointed, pointer) {
		int version = wl_resource_get_version(pointer);
		if (version >= WL_POINTER_AXIS_SOURCE_SINCE_VERSION)
			wl_pointer_send_axis_source(pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
		if (version >= WL_POINTER_AXIS_VALUE120_SINCE_VERSION)
			wl_pointer_send_axis_value120(pointer, WL_POINTER_AXIS_VERTICAL_SCROLL,
						      (int32_t)(steps * 120));
		else if (version >= WL_POINTER_AXIS_DISCRETE_SINCE_VERSION)
			wl_pointer_send_axis_discrete(pointer, WL_POINTER_AXIS_VERTICAL_SCROLL,
						      steps > 0 ? 1 : -1);
		wl_pointer_send_axis(pointer, now_ms(), WL_POINTER_AXIS_VERTICAL_SCROLL,
				     wl_fixed_from_double(steps * 15));
		send_pointer_frame(pointer);
	}
	wl_display_flush_clients(stage->display);
}

/* Stage */

static gboolean on_event(gint fd, GIOCondition condition, gpointer data)
{
	Stage *stage = data;
	wl_event_loop_dispatch(wl_display_get_event_loop(stage->display), 0);
	wl_display_flush_clients(stage->display);
	return G_SOURCE_CONTINUE;
}

/* Accepts by itself, as libwayland does not limit how many it takes: each one
 * is a file descriptor of the whole program. */
static int on_connection(int fd, uint32_t mask, void *data)
{
	Stage *stage = data;
	int client = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
	if (client >= 0 && (wl_list_length(wl_display_get_client_list(stage->display)) >= MAX_CLIENTS ||
			    !wl_client_create(stage->display, client)))
		close(client);
	return 0;
}

static int listen_at(const char *path, GError **error)
{
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	if (g_strlcpy(address.sun_path, path, sizeof address.sun_path) >= sizeof address.sun_path) {
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NAMETOOLONG, "%s", path);
		return -1;
	}
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0 || bind(fd, (struct sockaddr *)&address, sizeof address) < 0 || listen(fd, 8) < 0) {
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno), "%s: %s", path,
			    g_strerror(errno));
		if (fd >= 0)
			close(fd);
		return -1;
	}
	return fd;
}

Stage *stage_new(const char *socket_path, void (*changed)(gpointer), gpointer data, GError **error)
{
	int fd = listen_at(socket_path, error);
	if (fd < 0)
		return NULL;
	Stage *stage = g_new0(Stage, 1);
	stage->changed = changed;
	stage->data = data;
	stage->display = wl_display_create();
	wl_list_init(&stage->surfaces);
	wl_list_init(&stage->pointers);
	wl_list_init(&stage->observers);
	stage->socket = fd;
	stage->connections = wl_event_loop_add_fd(wl_display_get_event_loop(stage->display), fd, WL_EVENT_READABLE,
						  on_connection, stage);
	if (!stage->connections) {
		g_set_error_literal(error, G_FILE_ERROR, g_file_error_from_errno(errno), g_strerror(errno));
		wl_display_destroy(stage->display);
		close(fd);
		g_free(stage);
		return NULL;
	}
	wl_display_init_shm(stage->display);
	wl_global_create(stage->display, &wl_compositor_interface, 5, stage, bind_compositor);
	wl_global_create(stage->display, &xdg_wm_base_interface, 3, stage, bind_wm_base);
	wl_global_create(stage->display, &wl_seat_interface, 8, stage, bind_seat);
	wl_global_create(stage->display, &wl_output_interface, 4, stage, bind_output);
	wl_global_create(stage->display, &zwlmaker_icon_manager_v1_interface, 1, stage, bind_icon_manager);
	wl_global_create(stage->display, &ext_input_observation_manager_v1_interface, 1, stage,
			 bind_observation);
	/* After GTK's own work: a client that floods it does not stop the window. */
	stage->event_source = g_unix_fd_add_full(G_PRIORITY_DEFAULT_IDLE,
						 wl_event_loop_get_fd(wl_display_get_event_loop(stage->display)),
						 G_IO_IN, on_event, stage, NULL);
	return stage;
}

static void ignore_change(gpointer data)
{
}

void stage_free(Stage *stage)
{
	if (!stage)
		return;
	stage->changed = ignore_change;
	g_clear_handle_id(&stage->event_source, g_source_remove);
	wl_display_destroy_clients(stage->display);
	g_clear_handle_id(&stage->frame_source, g_source_remove);
	wl_event_source_remove(stage->connections);
	wl_display_destroy(stage->display);
	close(stage->socket);
	g_free(stage);
}

gboolean stage_has_content(Stage *stage)
{
	Surface *surface;
	wl_list_for_each(surface, &stage->surfaces, link)
		if (is_shown(surface))
			return TRUE;
	return FALSE;
}

void stage_drawn(Stage *stage)
{
	if (!stage->frame_source && waits_for_frame(stage))
		stage->frame_source = g_timeout_add(FRAME_MS, send_frames, stage);
}

void stage_draw(Stage *stage, cairo_t *cr)
{
	Surface *surface;
	wl_list_for_each(surface, &stage->surfaces, link) {
		if (!is_shown(surface))
			continue;
		cairo_set_source_surface(cr, surface->image, surface->x, surface->y);
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
		cairo_paint(cr);
	}
}
