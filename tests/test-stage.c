/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The preview's compositor against its clients, the programs under test: one
 * that behaves gets its picture on the stage; one that breaks the protocol is
 * disconnected, and the stage goes on. */
#define _GNU_SOURCE
#include "files.h"
#include "stage.h"

#include <glib-unix.h>
#include <glib/gstdio.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wayland-client.h>

#include "xdg-shell-client-protocol.h"

typedef struct {
	struct wl_display *display;
	struct wl_compositor *compositor;
	struct wl_shm *shm;
	struct xdg_wm_base *shell;
	struct wl_surface *surface;
	struct xdg_surface *xdg_surface;
	struct xdg_toplevel *toplevel;
} Client;

/* Runs in a process of its own; returns when done with what it came to do. */
typedef void (*ClientRun)(Client *client);

static void on_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface,
		      uint32_t version)
{
	Client *client = data;
	if (g_str_equal(interface, wl_compositor_interface.name))
		client->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 1);
	else if (g_str_equal(interface, wl_shm_interface.name))
		client->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	else if (g_str_equal(interface, xdg_wm_base_interface.name))
		client->shell = wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
}

static void on_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
}

static void on_configure(void *data, struct xdg_surface *surface, uint32_t serial)
{
	xdg_surface_ack_configure(surface, serial);
}

static void on_toplevel_configure(void *data, struct xdg_toplevel *toplevel, int32_t width, int32_t height,
				  struct wl_array *states)
{
}

static void on_toplevel_close(void *data, struct xdg_toplevel *toplevel)
{
}

static void make_toplevel(Client *client)
{
	static const struct xdg_surface_listener surface_listener = {on_configure};
	static const struct xdg_toplevel_listener toplevel_listener = {.configure = on_toplevel_configure,
								       .close = on_toplevel_close};
	client->surface = wl_compositor_create_surface(client->compositor);
	client->xdg_surface = xdg_wm_base_get_xdg_surface(client->shell, client->surface);
	xdg_surface_add_listener(client->xdg_surface, &surface_listener, NULL);
	client->toplevel = xdg_surface_get_toplevel(client->xdg_surface);
	xdg_toplevel_add_listener(client->toplevel, &toplevel_listener, NULL);
	wl_surface_commit(client->surface);
	wl_display_roundtrip(client->display);
}

/* A red buffer of a file with room for it; the file is then cut to size. */
static void draw(Client *client, int width, int height, int stride, off_t cut)
{
	off_t size = (off_t)stride * height;
	int fd = memfd_create("picture", MFD_CLOEXEC);
	g_assert_cmpint(ftruncate(fd, size), ==, 0);
	guint32 *pixels = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	g_assert_true(pixels != MAP_FAILED);
	for (off_t i = 0; i < size / 4; i++)
		pixels[i] = 0xffff0000;
	struct wl_shm_pool *pool = wl_shm_create_pool(client->shm, fd, size);
	struct wl_buffer *buffer =
		wl_shm_pool_create_buffer(pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
	wl_display_roundtrip(client->display);
	if (cut < size)
		g_assert_cmpint(ftruncate(fd, cut), ==, 0);
	wl_surface_attach(client->surface, buffer, 0, 0);
	wl_surface_damage(client->surface, 0, 0, width, height);
	wl_surface_commit(client->surface);
}

static void run_well_behaved(Client *client)
{
	make_toplevel(client);
	draw(client, 32, 32, 32 * 4, 32 * 32 * 4);
}

static void run_second_role(Client *client)
{
	make_toplevel(client);
	xdg_surface_get_toplevel(client->xdg_surface);
}

static void run_second_xdg_surface(Client *client)
{
	make_toplevel(client);
	xdg_wm_base_get_xdg_surface(client->shell, client->surface);
}

static void run_defunct_role(Client *client)
{
	make_toplevel(client);
	xdg_surface_destroy(client->xdg_surface);
}

static void run_short_file(Client *client)
{
	make_toplevel(client);
	draw(client, 64, 64, 64 * 4, 0);
}

static void run_many_surfaces(Client *client)
{
	for (int i = 0; i < 1000; i++)
		wl_compositor_create_surface(client->compositor);
}

/* The stage's program has 1024 descriptors for everything it opens. */
static void run_many_connections(Client *client)
{
	const char *socket = g_getenv("WAYLAND_DISPLAY");
	guint refused = 0;
	struct wl_display *others[200];
	for (guint i = 0; i < G_N_ELEMENTS(others); i++)
		others[i] = wl_display_connect(socket);
	for (guint i = 0; i < G_N_ELEMENTS(others); i++)
		refused += !others[i] || wl_display_roundtrip(others[i]) < 0;
	g_assert_cmpint(refused, >, G_N_ELEMENTS(others) / 2);
	for (guint i = 0; i < G_N_ELEMENTS(others); i++)
		if (others[i])
			wl_display_disconnect(others[i]);
}

static void run_huge_buffer(Client *client)
{
	make_toplevel(client);
	draw(client, 4000, 100, 4000 * 4, 4000 * 4 * 100);
}

static void run_surface_first(Client *client)
{
	make_toplevel(client);
	draw(client, 32, 32, 32 * 4, 32 * 32 * 4);
	wl_surface_destroy(client->surface);
	xdg_toplevel_set_title(client->toplevel, "no surface");
	xdg_toplevel_destroy(client->toplevel);
	xdg_surface_destroy(client->xdg_surface);
}

static const struct {
	const char *name;
	ClientRun run;
	gboolean disconnected;
	gboolean content;
} clients[] = {
	{"/stage/well-behaved", run_well_behaved, FALSE, TRUE},
	{"/stage/second-role", run_second_role, TRUE, FALSE},
	{"/stage/second-xdg-surface", run_second_xdg_surface, TRUE, FALSE},
	{"/stage/defunct-role", run_defunct_role, TRUE, FALSE},
	{"/stage/short-file", run_short_file, TRUE, FALSE},
	{"/stage/many-surfaces", run_many_surfaces, TRUE, FALSE},
	{"/stage/many-connections", run_many_connections, FALSE, FALSE},
	{"/stage/huge-buffer", run_huge_buffer, FALSE, FALSE},
	{"/stage/surface-first", run_surface_first, FALSE, FALSE},
};

/* Tells over the pipe whether it was disconnected, then stays until the other
 * end closes: its picture is looked at before it goes. */
static G_NORETURN void run_client(const char *socket, ClientRun run, int pipe)
{
	static const struct wl_registry_listener listener = {on_global, on_global_remove};
	g_setenv("WAYLAND_DISPLAY", socket, TRUE);
	Client client = {.display = wl_display_connect(socket)};
	g_assert_nonnull(client.display);
	wl_registry_add_listener(wl_display_get_registry(client.display), &listener, &client);
	wl_display_roundtrip(client.display);
	g_assert_true(client.compositor && client.shm && client.shell);
	run(&client);
	char disconnected = wl_display_roundtrip(client.display) < 0;
	g_assert_cmpint(write(pipe, &disconnected, 1), ==, 1);
	g_assert_cmpint(read(pipe, &disconnected, 1), ==, 0);
	_exit(0);
}

static gboolean on_answer(int fd, GIOCondition condition, gpointer data)
{
	*(gboolean *)data = TRUE;
	return G_SOURCE_REMOVE;
}

static void on_changed(gpointer data)
{
	*(gboolean *)data = TRUE;
}

/* The color of the stage's corner, where a window goes. */
static guint32 corner(Stage *stage)
{
	cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, STAGE_SIZE, STAGE_SIZE);
	cairo_t *cr = cairo_create(image);
	stage_draw(stage, cr);
	cairo_destroy(cr);
	cairo_surface_flush(image);
	guint32 color = *(const guint32 *)cairo_image_surface_get_data(image);
	cairo_surface_destroy(image);
	return color;
}

static gboolean run_against(Stage *stage, const char *socket, ClientRun run, gboolean *content)
{
	int pipe[2];
	g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pipe), ==, 0);
	pid_t pid = fork();
	g_assert_cmpint(pid, >=, 0);
	if (pid == 0) {
		close(pipe[0]);
		run_client(socket, run, pipe[1]);
	}
	close(pipe[1]);

	gboolean answered = FALSE;
	g_unix_fd_add(pipe[0], G_IO_IN | G_IO_HUP, on_answer, &answered);
	while (!answered)
		g_main_context_iteration(NULL, TRUE);
	char disconnected;
	g_assert_cmpint(read(pipe[0], &disconnected, 1), ==, 1);
	*content = stage_has_content(stage);
	if (*content)
		g_assert_cmphex(corner(stage), ==, 0xffff0000);
	stage_drawn(stage);

	close(pipe[0]);
	int status;
	g_assert_cmpint(waitpid(pid, &status, 0), ==, pid);
	g_assert_true(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	return disconnected;
}

static void test_client(gconstpointer data)
{
	const guint i = GPOINTER_TO_UINT(data);
	g_autofree char *directory = g_dir_make_tmp("stage-XXXXXX", NULL);
	g_autofree char *socket = g_build_filename(directory, "wayland", NULL);
	gboolean changed = FALSE;
	g_autoptr(GError) error = NULL;
	Stage *stage = stage_new(socket, on_changed, &changed, &error);
	g_assert_no_error(error);

	gboolean content;
	g_assert_cmpint(run_against(stage, socket, clients[i].run, &content), ==, clients[i].disconnected);
	g_assert_cmpint(content, ==, clients[i].content);

	/* The next program finds the stage working. */
	changed = FALSE;
	g_assert_false(run_against(stage, socket, run_well_behaved, &content));
	g_assert_true(content);
	g_assert_true(changed);

	stage_free(stage);
	unlink(socket);
	rmdir(directory);
}

/* A package can bring a directory that denies its own owner. */
static void test_remove_tree(void)
{
	g_autofree char *root = g_dir_make_tmp("stage-XXXXXX", NULL);
	g_autofree char *closed = g_build_filename(root, "closed", NULL);
	g_autofree char *file = g_build_filename(closed, "file", NULL);
	g_assert_cmpint(g_mkdir(closed, 0700), ==, 0);
	g_assert_true(g_file_set_contents(file, "", 0, NULL));
	g_assert_cmpint(g_chmod(closed, 0), ==, 0);
	files_remove_tree(root);
	g_assert_false(g_file_test(root, G_FILE_TEST_EXISTS));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	for (guint i = 0; i < G_N_ELEMENTS(clients); i++)
		g_test_add_data_func(clients[i].name, GUINT_TO_POINTER(i), test_client);
	g_test_add_func("/files/remove-tree", test_remove_tree);
	return g_test_run();
}
