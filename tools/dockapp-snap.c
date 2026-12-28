/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Runs a dockapp in the preview, without a window, and saves what it shows:
 * makes the catalog's pictures and drives the preview's tests.
 *
 *   dockapp-snap [OPTION...] -- PROGRAM [ARGUMENT...]
 *
 * Prints WM_CLASS ("name\tinstance.Class") of an X11 dockapp. */
#include <stdlib.h>
#include <linux/input-event-codes.h>

#include "preview.h"

static GMainLoop *loop;
static Preview *preview;
static char **steps;
static guint next_step;
static char *output;
static gboolean whole_stage;
static int status = 1;

static void save(const char *path)
{
	int size = whole_stage ? STAGE_SIZE : TILE_SIZE;
	int offset = whole_stage ? 0 : TILE_OFFSET;
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
	cairo_t *cr = cairo_create(surface);
	cairo_translate(cr, -offset, -offset);
	preview_draw_background(cr);
	stage_draw(preview_get_stage(preview), cr);
	cairo_destroy(cr);
	if (cairo_surface_write_to_png(surface, path) != CAIRO_STATUS_SUCCESS)
		g_printerr("%s: not written\n", path);
	cairo_surface_destroy(surface);
}

/* Steps: "wait MS", "move X Y", "click X Y", "right X Y", "scroll N",
 * "save FILE". Coordinates in the tile. */
static gboolean run_step(gpointer data)
{
	const char *step = steps ? steps[next_step] : NULL;
	if (!step) {
		if (output)
			save(output);
		status = 0;
		g_main_loop_quit(loop);
		return G_SOURCE_REMOVE;
	}
	next_step++;
	g_auto(GStrv) words = g_strsplit(step, " ", 3);
	guint n = g_strv_length(words);
	Stage *stage = preview_get_stage(preview);
	guint delay = 150;
	if (!stage) {
		g_printerr("the dockapp ended before \"%s\"\n", step);
		g_main_loop_quit(loop);
		return G_SOURCE_REMOVE;
	}
	if (g_str_equal(words[0], "wait") && n == 2) {
		delay = (guint)atoi(words[1]);
	} else if (g_str_equal(words[0], "save") && n == 2) {
		save(words[1]);
	} else if (g_str_equal(words[0], "scroll") && n == 2) {
		stage_pointer_scroll(stage, atoi(words[1]));
	} else if (n == 3) {
		stage_pointer_motion(stage, TILE_OFFSET + atoi(words[1]), TILE_OFFSET + atoi(words[2]));
		if (!g_str_equal(words[0], "move")) {
			guint32 button = g_str_equal(words[0], "right") ? BTN_RIGHT : BTN_LEFT;
			stage_pointer_button(stage, button, TRUE);
			stage_pointer_button(stage, button, FALSE);
		}
	}
	g_timeout_add(delay, run_step, NULL);
	return G_SOURCE_REMOVE;
}

static void on_changed(gpointer data)
{
	static gboolean started;
	if (preview_get_stage(preview))
		stage_drawn(preview_get_stage(preview));
	switch (preview_get_state(preview)) {
	case PREVIEW_RUNNING:
		if (!started) {
			started = TRUE;
			const char *instance;
			g_print("name\t%s\n", preview_get_wm_class(preview, &instance) ?: "");
			g_timeout_add(100, run_step, NULL);
		}
		break;
	case PREVIEW_FAILED:
		g_printerr("nothing shown: %s\n", preview_get_message(preview) ?: "no message");
		g_main_loop_quit(loop);
		break;
	case PREVIEW_STOPPED:
		g_printerr("the dockapp ended: %s\n", preview_get_message(preview) ?: "no message");
		g_main_loop_quit(loop);
		break;
	case PREVIEW_STARTING:
		break;
	}
}

int main(int argc, char **argv)
{
	gboolean x11 = FALSE;
	char *demo = NULL, *home = NULL, *extra_root = NULL, *program = NULL;
	GOptionEntry entries[] = {
		{"x11", 0, 0, G_OPTION_ARG_NONE, &x11, "An X11 dockapp", NULL},
		{"demo", 0, 0, G_OPTION_ARG_STRING, &demo, "Pretend services (preview-init)", "NAME"},
		{"home", 0, 0, G_OPTION_ARG_FILENAME, &home, "Files of the pretend home", "DIR"},
		{"extra-root", 0, 0, G_OPTION_ARG_FILENAME, &extra_root, "Unpacked package to add", "DIR"},
		{"show", 0, 0, G_OPTION_ARG_FILENAME, &program, "Where a program outside /usr is", "PATH"},
		{"step", 's', 0, G_OPTION_ARG_STRING_ARRAY, &steps, "What to do, in order", "STEP"},
		{"stage", 0, 0, G_OPTION_ARG_NONE, &whole_stage, "Save the whole stage, not the tile", NULL},
		{"output", 'o', 0, G_OPTION_ARG_FILENAME, &output, "Save the last picture", "FILE"},
		{0},
	};
	g_autoptr(GError) error = NULL;
	g_autoptr(GOptionContext) context = g_option_context_new("-- PROGRAM [ARGUMENT...]");
	g_option_context_add_main_entries(context, entries, NULL);
	if (!g_option_context_parse(context, &argc, &argv, &error)) {
		g_printerr("%s\n", error->message);
		return 2;
	}
	if (argc > 1 && g_str_equal(argv[1], "--"))
		argv++, argc--;
	if (argc < 2) {
		g_printerr("no program given\n");
		return 2;
	}
	loop = g_main_loop_new(NULL, FALSE);
	preview = preview_new(on_changed, NULL);
	PreviewSpec spec = {.argv = (const char *const *)argv + 1, .x11 = x11, .demo = demo, .home = home,
			    .program = program, .extra_root = extra_root};
	if (!preview_start(preview, &spec, &error)) {
		g_printerr("%s\n", error->message);
		return 1;
	}
	g_main_loop_run(loop);
	preview_free(preview);
	return status;
}
