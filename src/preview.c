/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "preview.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <unistd.h>

/* A dockapp that showed nothing by then is not going to. */
#define START_TIMEOUT_S 8
#define MESSAGE_MAX 400
/* Each of the sandbox's own directories in memory: 64 MiB. */
#define TMPFS_SIZE "67108864"

struct _Preview {
	PreviewState state;
	Stage *stage;
	GSubprocess *process;
	GCancellable *cancellable;
	char *directory;
	char *message;
	char *instance, *wm_class;
	gboolean tile, ordinary;
	guint open_streams;
	guint timeout;
	void (*changed)(gpointer);
	gpointer data;
};

/* A bevelled square, as Window Maker draws a tile. */
void preview_draw_background(cairo_t *cr)
{
	cairo_set_source_rgb(cr, 0.55, 0.55, 0.59);
	cairo_paint(cr);
	cairo_translate(cr, TILE_OFFSET, TILE_OFFSET);
	cairo_pattern_t *face = cairo_pattern_create_linear(0, 0, TILE_SIZE, TILE_SIZE);
	cairo_pattern_add_color_stop_rgb(face, 0, 0.65, 0.65, 0.71);
	cairo_pattern_add_color_stop_rgb(face, 1, 0.32, 0.33, 0.36);
	cairo_set_source(cr, face);
	cairo_rectangle(cr, 0, 0, TILE_SIZE, TILE_SIZE);
	cairo_fill(cr);
	cairo_pattern_destroy(face);
	cairo_set_line_width(cr, 1);
	cairo_set_source_rgb(cr, 0.85, 0.85, 0.88);
	cairo_move_to(cr, 0.5, TILE_SIZE - 0.5);
	cairo_line_to(cr, 0.5, 0.5);
	cairo_line_to(cr, TILE_SIZE - 0.5, 0.5);
	cairo_stroke(cr);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_move_to(cr, TILE_SIZE - 0.5, 0.5);
	cairo_line_to(cr, TILE_SIZE - 0.5, TILE_SIZE - 0.5);
	cairo_line_to(cr, 0.5, TILE_SIZE - 0.5);
	cairo_stroke(cr);
	cairo_translate(cr, -TILE_OFFSET, -TILE_OFFSET);
}

static gboolean write_background(const char *directory, GError **error)
{
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, STAGE_SIZE, STAGE_SIZE);
	cairo_t *cr = cairo_create(surface);
	preview_draw_background(cr);
	cairo_destroy(cr);
	cairo_surface_flush(surface);
	g_autofree char *path = g_build_filename(directory, "background", NULL);
	gboolean written = g_file_set_contents(path, (const char *)cairo_image_surface_get_data(surface),
					       STAGE_SIZE * STAGE_SIZE * 4, error);
	cairo_surface_destroy(surface);
	return written;
}

/* Programs look up who runs them; nobody's name goes in. */
static gboolean write_passwd(const char *directory, GError **error)
{
	g_autofree char *path = g_build_filename(directory, "passwd", NULL);
	g_autofree char *line = g_strdup_printf("demo:x:%u:%u:Demo:/home/demo:/usr/bin/sh\n", getuid(), getgid());
	return g_file_set_contents(path, line, -1, error);
}

/* What the sandbox gets from here, in a directory that it only reads. */
static const char *const shared_files[] = {"wayland", "passwd", "background"};

static void remove_directory(const char *directory)
{
	for (gsize i = 0; i < G_N_ELEMENTS(shared_files); i++) {
		g_autofree char *path = g_build_filename(directory, shared_files[i], NULL);
		g_unlink(path);
	}
	g_rmdir(directory);
}

static char *make_directory(GError **error)
{
	g_autofree char *parent = g_build_filename(g_get_user_runtime_dir(), "big-wm-dockapp-center", NULL);
	g_autofree char *directory = g_build_filename(parent, "XXXXXX", NULL);
	g_mkdir_with_parents(parent, 0700);
	if (!g_mkdtemp(directory)) {
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno), "%s: %s", parent,
			    g_strerror(errno));
		return NULL;
	}
	return g_steal_pointer(&directory);
}

static void add(GPtrArray *argv, ...) G_GNUC_NULL_TERMINATED;

static void add(GPtrArray *argv, ...)
{
	va_list list;
	va_start(list, argv);
	const char *argument;
	while ((argument = va_arg(list, const char *)))
		g_ptr_array_add(argv, g_strdup(argument));
	va_end(list);
}

static const char *helper_path(void)
{
	const char *path = g_getenv("DOCKAPP_CENTER_PREVIEW_INIT");
	return path ? path : PREVIEW_INIT;
}

static const char *demo_path(void)
{
	const char *path = g_getenv("DOCKAPP_CENTER_DEMO_DIR");
	return path ? path : DEMO_DIR;
}

char *preview_demo_home(const char *name)
{
	return g_build_filename(demo_path(), "home", name, NULL);
}

/* The sandbox: the system read-only, no network but its own loopback, no
 * bus, no display but the stage, and a home that goes away with it. */
static GPtrArray *sandbox_command(const PreviewSpec *spec, const char *directory)
{
	GPtrArray *argv = g_ptr_array_new_with_free_func(g_free);

	add(argv, "bwrap", "--unshare-all", "--hostname", "demo", "--die-with-parent", "--new-session", "--clearenv", NULL);
	if (spec->extra_root) {
		g_autofree char *usr = g_build_filename(spec->extra_root, "usr", NULL);
		add(argv, "--overlay-src", "/usr", "--overlay-src", usr, "--ro-overlay", "/usr", NULL);
	} else {
		add(argv, "--ro-bind", "/usr", "/usr", NULL);
	}
	add(argv, "--symlink", "usr/bin", "/bin", "--symlink", "usr/bin", "/sbin", "--symlink", "usr/lib", "/lib",
	    "--symlink", "usr/lib", "/lib64", "--proc", "/proc", "--dev", "/dev", NULL);
	const char *writable[] = {"/dev/shm", "/tmp", "/home/demo", "/run/user/1000"};
	for (gsize i = 0; i < G_N_ELEMENTS(writable); i++)
		add(argv, "--perms", "0700", "--size", TMPFS_SIZE, "--tmpfs", writable[i], NULL);
	const char *etc[] = {"/etc/alsa",      "/etc/fonts",	 "/etc/gtk-3.0",       "/etc/ld.so.cache", "/etc/minidock",
			     "/etc/sensors3.conf", "/etc/wmcalc.conf", "/etc/wmtzrc"};
	for (gsize i = 0; i < G_N_ELEMENTS(etc); i++) {
		g_autofree char *extra = spec->extra_root ? g_build_filename(spec->extra_root, etc[i], NULL) : NULL;
		const char *source = extra && g_file_test(extra, G_FILE_TEST_EXISTS) ? extra : etc[i];
		add(argv, "--ro-bind-try", source, etc[i], NULL);
	}
	/* GLib learns the time zone from where the link points. */
	g_autofree char *zone = g_file_read_link("/etc/localtime", NULL);
	add(argv, zone ? "--symlink" : "--ro-bind-try", zone ?: "/etc/localtime", "/etc/localtime", NULL);
	g_autofree char *fstab = g_build_filename(demo_path(), "etc/fstab", NULL);
	add(argv, "--ro-bind", fstab, "/etc/fstab", "--ro-bind", "/sys", "/sys", NULL);
	/* A battery and a sensor, which not every machine has. libsensors only
	 * reads them where a real sysfs is. */
	const char *classes[] = {"hwmon", "power_supply"};
	for (gsize i = 0; i < G_N_ELEMENTS(classes); i++) {
		g_autofree char *source = g_build_filename(demo_path(), "sys", classes[i], NULL);
		g_autofree char *target = g_build_filename("/sys/class", classes[i], NULL);
		if (g_file_test(target, G_FILE_TEST_IS_DIR))
			add(argv, "--ro-bind", source, target, NULL);
	}
	g_autofree char *passwd = g_build_filename(directory, "passwd", NULL);
	add(argv, "--ro-bind", demo_path(), "/run/demo", "--ro-bind", passwd, "/etc/passwd", NULL);
	add(argv, "--ro-bind", directory, "/run/preview", "--ro-bind", helper_path(), "/run/preview-init", NULL);
	if (spec->home)
		add(argv, "--ro-bind", spec->home, "/run/home", NULL);
	if (spec->program)
		add(argv, "--ro-bind", spec->program, spec->argv[0], NULL);
	add(argv, "--remount-ro", "/dev", "--remount-ro", "/", NULL);
	add(argv, "--chdir", "/home/demo", "--setenv", "HOME", "/home/demo", "--setenv", "USER", "demo", "--setenv",
	    "PATH", "/usr/bin", "--setenv", "XDG_RUNTIME_DIR", "/run/user/1000", "--setenv", "WAYLAND_DISPLAY",
	    "/run/preview/wayland", "--setenv", "DBUS_SESSION_BUS_ADDRESS", "unix:path=/run/user/1000/bus",
	    "--setenv", "DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/run/user/1000/bus", "--setenv", "GSETTINGS_BACKEND",
	    "memory", "--setenv", "NO_AT_BRIDGE", "1", "--setenv", "LANG", g_getenv("LANG") ?: "C.UTF-8", NULL);
	if (g_getenv("LANGUAGE"))
		add(argv, "--setenv", "LANGUAGE", g_getenv("LANGUAGE"), NULL);
	add(argv, "/run/preview-init", spec->x11 ? "x11" : "wayland", spec->demo ?: "none", "--", NULL);
	for (const char *const *argument = spec->argv; *argument; argument++)
		add(argv, *argument, NULL);
	g_ptr_array_add(argv, NULL);
	return argv;
}

static void set_state(Preview *preview, PreviewState state)
{
	preview->state = state;
	preview->changed(preview->data);
}

/* Ends every process of the sandbox; its files were in memory. */
static void tear_down(Preview *preview)
{
	g_clear_handle_id(&preview->timeout, g_source_remove);
	if (preview->cancellable)
		g_cancellable_cancel(preview->cancellable);
	g_clear_object(&preview->cancellable);
	if (preview->process)
		g_subprocess_force_exit(preview->process);
	g_clear_object(&preview->process);
	g_clear_pointer(&preview->stage, stage_free);
	if (preview->directory)
		remove_directory(preview->directory);
	g_clear_pointer(&preview->directory, g_free);
	preview->open_streams = 0;
}

static gboolean on_timeout(gpointer data)
{
	Preview *preview = data;
	preview->timeout = 0;
	tear_down(preview);
	set_state(preview, PREVIEW_FAILED);
	return G_SOURCE_REMOVE;
}

static void on_stage_changed(gpointer data)
{
	Preview *preview = data;
	/* Xwayland draws its empty screen first; an X11 dockapp is there once
	 * preview-init found its tile. */
	if (preview->state == PREVIEW_STARTING && stage_has_content(preview->stage) && preview->tile) {
		g_clear_handle_id(&preview->timeout, g_source_remove);
		preview->state = PREVIEW_RUNNING;
	}
	preview->changed(preview->data);
}

static void ended(Preview *preview)
{
	gboolean failed = preview->state == PREVIEW_STARTING;
	tear_down(preview);
	set_state(preview, failed ? PREVIEW_FAILED : PREVIEW_STOPPED);
}

/* What preview-init reports. */
static void on_report(Preview *preview, const char *line)
{
	g_auto(GStrv) fields = g_strsplit(line, "\t", 3);
	guint n = g_strv_length(fields);
	if (n == 3 && g_str_equal(fields[0], "tile")) {
		g_free(preview->instance);
		g_free(preview->wm_class);
		preview->instance = g_strdup(fields[1]);
		preview->wm_class = g_strdup_printf("%s.%s", fields[1], fields[2]);
		preview->tile = TRUE;
		on_stage_changed(preview);
	} else if (n && g_str_equal(fields[0], "window")) {
		preview->ordinary = TRUE;
	}
}

static void on_error(Preview *preview, const char *line)
{
	g_set_str(&preview->message, line);
}

/* Reads what a program of the sandbox writes, line by line: however much that
 * is, the start of each line is all that is kept. */
typedef struct {
	Preview *preview;
	GInputStream *stream;
	void (*on_line)(Preview *preview, const char *line);
	gsize length;
	char line[MESSAGE_MAX];
	char chunk[1024];
} Reader;

static void end_line(Reader *reader)
{
	if (reader->length) {
		g_autofree char *line = g_utf8_make_valid(reader->line, (gssize)reader->length);
		g_debug("%s", line);
		reader->on_line(reader->preview, line);
	}
	reader->length = 0;
}

static void read_chunk(Reader *reader);

static void on_chunk(GObject *source, GAsyncResult *result, gpointer data)
{
	Reader *reader = data;
	g_autoptr(GError) error = NULL;
	gssize length = g_input_stream_read_finish(G_INPUT_STREAM(source), result, &error);
	gboolean cancelled = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
	if (length > 0) {
		for (gssize i = 0; i < length; i++) {
			if (reader->chunk[i] == '\n')
				end_line(reader);
			else if (reader->length < sizeof reader->line)
				reader->line[reader->length++] = reader->chunk[i];
		}
		read_chunk(reader);
		return;
	}
	Preview *preview = reader->preview;
	if (!cancelled)
		end_line(reader);
	g_object_unref(reader->stream);
	g_free(reader);
	/* Both end with the last process of the sandbox: all was read by then. */
	if (!cancelled && --preview->open_streams == 0)
		ended(preview);
}

/* After GTK's own work: a dockapp that floods it does not stop the window. */
static void read_chunk(Reader *reader)
{
	g_input_stream_read_async(reader->stream, reader->chunk, sizeof reader->chunk, G_PRIORITY_DEFAULT_IDLE,
				  reader->preview->cancellable, on_chunk, reader);
}

static void read_lines(Preview *preview, GInputStream *stream, void (*on_line)(Preview *, const char *))
{
	Reader *reader = g_new0(Reader, 1);
	reader->preview = preview;
	reader->stream = g_object_ref(stream);
	reader->on_line = on_line;
	preview->open_streams++;
	read_chunk(reader);
}

gboolean preview_start(Preview *preview, const PreviewSpec *spec, GError **error)
{
	preview_stop(preview);
	g_clear_pointer(&preview->message, g_free);
	g_clear_pointer(&preview->instance, g_free);
	g_clear_pointer(&preview->wm_class, g_free);
	preview->ordinary = FALSE;
	preview->tile = !spec->x11;

	preview->directory = make_directory(error);
	if (!preview->directory)
		return FALSE;
	g_autofree char *socket = g_build_filename(preview->directory, "wayland", NULL);
	preview->stage = stage_new(socket, on_stage_changed, preview, error);
	if (!preview->stage || !write_passwd(preview->directory, error) ||
	    (spec->x11 && !write_background(preview->directory, error))) {
		tear_down(preview);
		return FALSE;
	}

	g_autoptr(GPtrArray) argv = sandbox_command(spec, preview->directory);
	preview->process = g_subprocess_newv((const char *const *)argv->pdata,
					     G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, error);
	if (!preview->process) {
		tear_down(preview);
		return FALSE;
	}
	preview->cancellable = g_cancellable_new();
	read_lines(preview, g_subprocess_get_stdout_pipe(preview->process), on_report);
	read_lines(preview, g_subprocess_get_stderr_pipe(preview->process), on_error);
	preview->timeout = g_timeout_add_seconds(START_TIMEOUT_S, on_timeout, preview);
	set_state(preview, PREVIEW_STARTING);
	return TRUE;
}

void preview_stop(Preview *preview)
{
	tear_down(preview);
	if (preview->state != PREVIEW_STOPPED)
		set_state(preview, PREVIEW_STOPPED);
}

Preview *preview_new(void (*changed)(gpointer), gpointer data)
{
	Preview *preview = g_new0(Preview, 1);
	preview->changed = changed;
	preview->data = data;
	return preview;
}

void preview_free(Preview *preview)
{
	if (!preview)
		return;
	tear_down(preview);
	g_free(preview->message);
	g_free(preview->instance);
	g_free(preview->wm_class);
	g_free(preview);
}

PreviewState preview_get_state(Preview *preview)
{
	return preview->state;
}

const char *preview_get_message(Preview *preview)
{
	return preview->message;
}

const char *preview_get_wm_class(Preview *preview, const char **instance)
{
	*instance = preview->instance;
	return preview->wm_class;
}

gboolean preview_is_ordinary(Preview *preview)
{
	return preview->ordinary;
}

Stage *preview_get_stage(Preview *preview)
{
	return preview->stage;
}
