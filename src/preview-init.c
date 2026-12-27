/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Runs inside the preview's sandbox (src/preview.c): starts what the dockapp
 * needs, then the dockapp, and plays the window manager of an X11 one.
 *
 *   preview-init x11|wayland DEMO -- PROGRAM [ARGUMENT...]
 *
 * DEMO names the pretend services to start first ("none", "audio",
 * "traffic", "programs", "clipboard", "session", "tray"). Reports to stdout,
 * one line each:
 *
 *   tile <TAB> WM_CLASS instance <TAB> WM_CLASS class
 *   window <TAB> instance <TAB> class   an ordinary window, no tile so far
 *
 * It ends with the dockapp, and everything here with it: the sandbox has a
 * process namespace of its own. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <xcb/xcb.h>

#include "stage.h"

#define RUN "/run/preview/"
#define DEMO "/run/demo/"
/* Of the whole sandbox, threads included. */
#define MAX_PROCESSES 256
/* Of each process: 1 GiB. */
#define MAX_DATA (1UL << 30)

static xcb_connection_t *x;
static xcb_screen_t *screen;
static xcb_window_t tile;
static xcb_atom_t current_desktop;

static void die(const char *what)
{
	fprintf(stderr, "preview-init: %s: %s\n", what, strerror(errno));
	exit(1);
}

static pid_t start(char *const argv[], bool quiet)
{
	pid_t pid = fork();
	if (pid < 0)
		die("fork");
	if (pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		int null = quiet ? open("/dev/null", O_WRONLY | O_CLOEXEC) : -1;
		if (null >= 0)
			dup2(null, STDERR_FILENO);
		/* What goes to stdout is preview-init's to say. */
		dup2(STDERR_FILENO, STDOUT_FILENO);
		execvp(argv[0], argv);
		fprintf(stderr, "%s: %s\n", argv[0], strerror(errno));
		_exit(127);
	}
	return pid;
}

/* What a program under test can take from the session outside: a process that
 * wants more fails, and the kernel looks for memory here before there. */
static void limit_resources(void)
{
	setrlimit(RLIMIT_NPROC, &(struct rlimit){MAX_PROCESSES, MAX_PROCESSES});
	setrlimit(RLIMIT_DATA, &(struct rlimit){MAX_DATA, MAX_DATA});
	int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
	if (fd < 0 || write(fd, "1000", 4) != 4)
		die("oom_score_adj");
	close(fd);
}

/* The files a demonstration's home starts with. */
static void fill_home(void)
{
	if (access("/run/home", F_OK) != 0)
		return;
	pid_t pid = start((char *[]){"cp", "-rT", "--no-preserve=all", "/run/home", "/home/demo", NULL}, false);
	waitpid(pid, NULL, 0);
}

/* Window manager */

static xcb_atom_t atom(const char *name)
{
	xcb_intern_atom_reply_t *reply =
		xcb_intern_atom_reply(x, xcb_intern_atom(x, 0, strlen(name), name), NULL);
	xcb_atom_t value = reply ? reply->atom : XCB_ATOM_NONE;
	free(reply);
	return value;
}

/* The window whose WM_CLASS names the dockapp for the window managers: of GTK
 * programs, the leader of the group and not the one with the tile. */
static xcb_window_t leader_of(xcb_window_t window)
{
	enum { GROUP_HINT = 1 << 6 };
	xcb_get_property_reply_t *reply = xcb_get_property_reply(
		x, xcb_get_property(x, 0, window, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 0, 9), NULL);
	xcb_window_t leader = window;
	if (reply && xcb_get_property_value_length(reply) >= 9 * 4) {
		const uint32_t *hints = xcb_get_property_value(reply);
		if ((hints[0] & GROUP_HINT) && hints[8])
			leader = hints[8];
	}
	free(reply);
	return leader;
}

static xcb_get_property_reply_t *get_class(xcb_window_t window)
{
	xcb_get_property_reply_t *reply = xcb_get_property_reply(
		x, xcb_get_property(x, 0, window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, 64), NULL);
	if (reply && xcb_get_property_value_length(reply) > 0)
		return reply;
	free(reply);
	return NULL;
}

static void report(const char *what, xcb_window_t window)
{
	xcb_get_property_reply_t *reply = get_class(leader_of(window));
	if (!reply)
		reply = get_class(window);
	int length = reply ? xcb_get_property_value_length(reply) : 0;
	char value[257] = "";
	if (length > 0)
		memcpy(value, xcb_get_property_value(reply), length < 256 ? length : 256);
	free(reply);
	for (char *c = value; *c; c++)
		if (*c == '\t' || *c == '\n')
			*c = ' ';
	size_t instance = strlen(value);
	const char *class = (int)instance + 1 < length ? value + instance + 1 : "";
	printf("%s\t%s\t%s\n", what, value, class);
}

static void center(xcb_window_t window)
{
	xcb_get_geometry_reply_t *size = xcb_get_geometry_reply(x, xcb_get_geometry(x, window), NULL);
	if (!size)
		return;
	uint32_t values[] = {(uint32_t)((STAGE_SIZE - size->width) / 2),
			     (uint32_t)((STAGE_SIZE - size->height) / 2), 0};
	xcb_configure_window(x, window,
			     XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_BORDER_WIDTH, values);
	free(size);
}

/* The window a dockapp shows as its tile, as Window Maker finds it: the icon
 * window of WM_HINTS, or the window itself when it starts withdrawn. */
static xcb_window_t tile_of(xcb_window_t window)
{
	enum { STATE_HINT = 1 << 1, ICON_WINDOW_HINT = 1 << 3, WITHDRAWN = 0 };
	xcb_get_property_reply_t *reply = xcb_get_property_reply(
		x, xcb_get_property(x, 0, window, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 0, 9), NULL);
	xcb_window_t found = XCB_NONE;
	if (reply && xcb_get_property_value_length(reply) >= 5 * 4) {
		const uint32_t *hints = xcb_get_property_value(reply);
		if (hints[0] & ICON_WINDOW_HINT)
			found = hints[4];
		else if ((hints[0] & STATE_HINT) && hints[2] == WITHDRAWN)
			found = window;
	}
	free(reply);
	return found;
}

static void on_map_request(xcb_window_t window)
{
	xcb_window_t found = tile ? XCB_NONE : tile_of(window);
	if (found) {
		tile = found;
		xcb_reparent_window(x, tile, screen->root, 0, 0);
		report("tile", window);
	} else if (!tile) {
		report("window", window);
	}
	center(found ? found : window);
	xcb_map_window(x, found ? found : window);
}

static void on_configure_request(const xcb_configure_request_event_t *event)
{
	uint32_t values[7];
	int n = 0;
	uint16_t mask = event->value_mask;
	if (mask & XCB_CONFIG_WINDOW_X)
		values[n++] = (uint32_t)event->x;
	if (mask & XCB_CONFIG_WINDOW_Y)
		values[n++] = (uint32_t)event->y;
	if (mask & XCB_CONFIG_WINDOW_WIDTH)
		values[n++] = event->width;
	if (mask & XCB_CONFIG_WINDOW_HEIGHT)
		values[n++] = event->height;
	mask &= XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT;
	xcb_configure_window(x, event->window, mask, values);
	if (event->window == tile)
		center(tile);
}

static void set_background(void)
{
	size_t size = STAGE_SIZE * STAGE_SIZE * 4;
	uint8_t *pixels = malloc(size);
	int fd = open(RUN "background", O_RDONLY | O_CLOEXEC);
	if (pixels && fd >= 0 && read(fd, pixels, size) == (ssize_t)size) {
		xcb_pixmap_t pixmap = xcb_generate_id(x);
		xcb_gcontext_t gc = xcb_generate_id(x);
		xcb_create_pixmap(x, screen->root_depth, pixmap, screen->root, STAGE_SIZE, STAGE_SIZE);
		xcb_create_gc(x, gc, pixmap, 0, NULL);
		xcb_put_image(x, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, gc, STAGE_SIZE, STAGE_SIZE, 0, 0, 0,
			      screen->root_depth, size, pixels);
		xcb_change_window_attributes(x, screen->root, XCB_CW_BACK_PIXMAP, &pixmap);
		xcb_clear_area(x, 0, screen->root, 0, 0, 0, 0);
	}
	if (fd >= 0)
		close(fd);
	free(pixels);
}

static void set_cardinal(xcb_atom_t property, uint32_t value)
{
	xcb_change_property(x, XCB_PROP_MODE_REPLACE, screen->root, property, XCB_ATOM_CARDINAL, 32, 1, &value);
}

static pid_t start_x(void)
{
	int ready[2];
	if (pipe(ready) < 0)
		die("pipe");
	mkdir("/tmp/.X11-unix", 01777);
	fcntl(ready[0], F_SETFD, FD_CLOEXEC);
	char number[12], geometry[24];
	snprintf(number, sizeof number, "%d", ready[1]);
	snprintf(geometry, sizeof geometry, "%dx%d", STAGE_SIZE, STAGE_SIZE);
	char *argv[] = {"Xwayland", ":0", "-shm", "-geometry", geometry, "-displayfd", number, "-nolisten", "tcp",
			"-noreset", NULL};
	pid_t pid = start(argv, true);
	close(ready[1]);
	char reply[8];
	bool started = read(ready[0], reply, sizeof reply) > 0;
	close(ready[0]);
	x = started ? xcb_connect(":0", NULL) : NULL;
	if (!x || xcb_connection_has_error(x)) {
		fputs("preview-init: Xwayland did not start\n", stderr);
		exit(1);
	}
	screen = xcb_setup_roots_iterator(xcb_get_setup(x)).data;
	uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY;
	xcb_change_window_attributes(x, screen->root, XCB_CW_EVENT_MASK, &mask);
	set_background();
	/* GTK waits for a window manager that says so before some requests. */
	xcb_window_t check = xcb_generate_id(x);
	xcb_create_window(x, 0, check, screen->root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, 0, 0, NULL);
	xcb_atom_t supporting = atom("_NET_SUPPORTING_WM_CHECK");
	xcb_change_property(x, XCB_PROP_MODE_REPLACE, screen->root, supporting, XCB_ATOM_WINDOW, 32, 1, &check);
	xcb_change_property(x, XCB_PROP_MODE_REPLACE, check, supporting, XCB_ATOM_WINDOW, 32, 1, &check);
	/* Four workspaces, for the pager. */
	set_cardinal(atom("_NET_NUMBER_OF_DESKTOPS"), 4);
	current_desktop = atom("_NET_CURRENT_DESKTOP");
	set_cardinal(current_desktop, 0);
	xcb_flush(x);
	return pid;
}

/* false when the dockapp's tile or the server is gone. */
static bool handle_x_events(void)
{
	bool gone = false;
	for (;;) {
		xcb_generic_event_t *event = xcb_poll_for_event(x);
		if (!event) {
			/* Writing also reads, and poll() does not see what was read. */
			xcb_flush(x);
			event = xcb_poll_for_queued_event(x);
		}
		if (!event)
			break;
		switch (event->response_type & 0x7f) {
		case XCB_MAP_REQUEST:
			on_map_request(((xcb_map_request_event_t *)event)->window);
			break;
		case XCB_CONFIGURE_REQUEST:
			on_configure_request((xcb_configure_request_event_t *)event);
			break;
		case XCB_CLIENT_MESSAGE: {
			const xcb_client_message_event_t *message = (xcb_client_message_event_t *)event;
			if (message->type == current_desktop && message->format == 32)
				set_cardinal(current_desktop, message->data.data32[0]);
			break;
		}
		case XCB_DESTROY_NOTIFY:
			gone |= ((xcb_destroy_notify_event_t *)event)->window == tile;
			break;
		}
		free(event);
	}
	return !gone && !xcb_connection_has_error(x);
}

/* Demonstrations */

/* What a clipboard history shows: nobody's copies. */
static void store_copy(const char *text)
{
	FILE *helper = popen("big-wm-clipboard --store", "w");
	if (!helper)
		return;
	fputs(text, helper);
	pclose(helper);
}

static void wait_for_file(const char *path)
{
	for (int i = 0; i < 100 && access(path, F_OK) != 0; i++)
		usleep(20000);
}

/* Programs that take a little of the processor, for what lists them. */
static void pretend_programs(void)
{
	const struct {
		const char *name;
		useconds_t rest;
	} programs[] = {{"editor", 150000}, {"music", 250000}, {"backup", 400000}};
	for (size_t i = 0; i < sizeof programs / sizeof *programs; i++) {
		if (fork() != 0)
			continue;
		prctl(PR_SET_NAME, programs[i].name);
		for (;;) {
			clock_t start = clock();
			while (clock() - start < CLOCKS_PER_SEC / 100)
				;
			usleep(programs[i].rest);
		}
	}
}

/* Traffic on the sandbox's own loopback, the only network it has. */
static void pretend_traffic(void)
{
	if (fork() != 0)
		return;
	static char data[32000];
	struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(9)};
	to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	for (unsigned step = 0;; step++) {
		unsigned wave = step % 40 < 20 ? step % 20 : 20 - step % 20;
		for (unsigned i = 0; i < wave; i++)
			sendto(fd, data, sizeof data, 0, (struct sockaddr *)&to, sizeof to);
		usleep(150000);
	}
}

static void start_demo(const char *demo)
{
	if (strcmp(demo, "audio") == 0) {
		start((char *[]){"pipewire", "-c", DEMO "pipewire.conf", NULL}, true);
		wait_for_file("/run/user/1000/pulse/native");
	} else if (strcmp(demo, "traffic") == 0) {
		pretend_traffic();
	} else if (strcmp(demo, "programs") == 0) {
		pretend_programs();
	} else if (strcmp(demo, "clipboard") == 0) {
		store_copy("Big WindowMaker");
		store_copy("https://example.org/");
		store_copy("Lorem ipsum dolor sit amet");
	} else if (strcmp(demo, "session") == 0) {
		start((char *[]){"dbus-daemon", "--nofork", "--config-file=" DEMO "session.conf", NULL}, true);
		wait_for_file("/run/user/1000/bus");
		start((char *[]){"python3", "-I", DEMO "services.py", NULL}, true);
		wait_for_file("/run/user/1000/services-ready");
	} else if (strcmp(demo, "tray") == 0) {
		start((char *[]){"env", "DISPLAY=:0", "GDK_BACKEND=x11", "python3", "-I", DEMO "tray.py", NULL}, true);
	}
}

int main(int argc, char **argv)
{
	if (argc < 5 || strcmp(argv[3], "--") != 0) {
		fputs("usage: preview-init x11|wayland DEMO -- PROGRAM [ARGUMENT...]\n", stderr);
		return 2;
	}
	bool x11 = strcmp(argv[1], "x11") == 0;
	setvbuf(stdout, NULL, _IOLBF, 0);

	sigset_t child;
	sigemptyset(&child);
	sigaddset(&child, SIGCHLD);
	sigprocmask(SIG_BLOCK, &child, NULL);
	int signals = signalfd(-1, &child, SFD_CLOEXEC | SFD_NONBLOCK);

	limit_resources();
	fill_home();
	pid_t server = x11 ? start_x() : 0;
	start_demo(argv[2]);
	if (x11) {
		setenv("DISPLAY", ":0", 1);
		setenv("GDK_BACKEND", "x11", 1);
		unsetenv("WAYLAND_DISPLAY");
	}
	pid_t dockapp = start(argv + 4, false);

	struct pollfd fds[] = {{.fd = signals, .events = POLLIN},
			       {.fd = x11 ? xcb_get_file_descriptor(x) : -1, .events = POLLIN}};
	for (;;) {
		if (x11 && !handle_x_events())
			return 0;
		if (poll(fds, 2, -1) < 0 && errno != EINTR)
			die("poll");
		struct signalfd_siginfo info;
		while (read(signals, &info, sizeof info) == sizeof info)
			;
		int status;
		pid_t pid;
		while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
			if (pid == server)
				return 1;
			/* wmeyes goes on in the background: its tile tells. */
			if (pid == dockapp && !(x11 && WIFEXITED(status) && WEXITSTATUS(status) == 0))
				return 0;
		}
	}
}
