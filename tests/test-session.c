/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Requests to a window manager that answers when the test says, and which
 * dockapp an icon belongs to. */
#include "catalog.h"
#include "picker.h"
#include "session-backend.h"

static SessionRequest *asked;

static void fake_add(Session *session, const SessionDockapp *dockapp, const SessionSpot *spot, SessionRequest *request)
{
	asked = request;
}

static void fake_forget(Session *session, SessionRequest *request)
{
}

static void fake_free(Session *session)
{
}

static const SessionBackend fake = {
	.answers_in_order = TRUE, .free = fake_free, .add = fake_add, .forget = fake_forget};

gboolean session_x11_attach(Session *session, GdkDisplay *display)
{
	session->backend = &fake;
	return TRUE;
}

gboolean session_wayland_attach(Session *session, GdkDisplay *display)
{
	return FALSE;
}

static void on_changed(gpointer data)
{
}

static void on_done(SessionResult result, gpointer data)
{
	*(int *)data = (int)result;
}

static void show_tile(Session *session, const char *name)
{
	SessionIcon *icon = g_new0(SessionIcon, 1);
	icon->name = g_strdup(name);
	icon->dockapp = icon->running = TRUE;
	g_ptr_array_add(session->icons, icon);
	session_updated(session);
}

/* A tile can come up before the answer about it; that answer, or its lack, is
 * then not about the next one added. */
static void test_late_answer(void)
{
	const char *argv[] = {"clock", NULL};
	const SessionDockapp clock = {.id = "clock", .name = "clock", .argv = argv};
	const SessionDockapp moon = {.id = "moon", .name = "moon", .argv = argv};
	const SessionSpot spot = {.place = PLACE_DOCK, .first_free = TRUE};
	int first = -1, second = -1;
	Session *session = session_new(NULL, on_changed, NULL);

	session_add(session, &clock, &spot, on_done, &first);
	SessionRequest *late = asked;
	show_tile(session, "clock");
	g_assert_cmpint(first, ==, SESSION_OK);

	session_add(session, &moon, &spot, on_done, &second);
	session_answer(session, late, SESSION_REFUSED);
	g_assert_cmpint(second, ==, -1);
	session_answer(session, asked, SESSION_FULL);
	g_assert_cmpint(second, ==, SESSION_FULL);
	session_free(session);
}

static void test_own_copies(void)
{
	g_autofree char *path = g_build_filename(g_get_tmp_dir(), "catalog.ini", NULL);
	const char *text = "[Catalog]\nGroups=time;\n[Group time]\nName=Time\n";
	const char *user = "[local-red]\nName=Red\nGroup=time\nCommand=/bin/"
			   "ls;--red;\nSessions=x11;\nClass=clock.Clock\n"
			   "[local-blue]\nName=Blue\nGroup=time\nCommand=/bin/"
			   "ls;--blue;\nSessions=x11;\nClass=clock.Clock\n";
	g_autofree char *user_path = g_build_filename(g_get_tmp_dir(), "user.ini", NULL);
	g_autofree char *warning = NULL;
	g_autoptr(GError) error = NULL;
	g_file_set_contents(path, text, -1, &error);
	g_assert_no_error(error);
	g_file_set_contents(user_path, user, -1, &error);
	g_assert_no_error(error);
	g_autoptr(Catalog) catalog = catalog_load(path, user_path, &warning, &error);
	g_assert_no_error(error);
	g_assert_null(warning);

	SessionIcon icon = {.wm_class = (char *)"clock.Clock", .command = (char *)"/bin/ls --blue"};
	g_assert_cmpstr(picker_find_dockapp(catalog, &icon)->name, ==, "Blue");
	icon.command = (char *)"/bin/ls --red";
	g_assert_cmpstr(picker_find_dockapp(catalog, &icon)->name, ==, "Red");
	icon.command = (char *)"/bin/ls --green";
	g_assert_null(picker_find_dockapp(catalog, &icon));
}

/* wlmaker names each copy; Window Maker tells them apart by their place. */
static void test_copy_names(void)
{
	g_assert_true(session_is_copy("wmclock", "wmclock"));
	g_assert_true(session_is_copy("wmclock:2", "wmclock"));
	g_assert_false(session_is_copy("wmclockmon", "wmclock"));
	g_assert_false(session_is_copy("wmclock:", "wmclock"));
	g_assert_false(session_is_copy("wmclock:2b", "wmclock"));

	Session *session = session_new(NULL, on_changed, NULL);
	session->wayland = session->copies = TRUE;
	show_tile(session, "wmclock");
	show_tile(session, "wmclock:3");
	g_autofree char *second = session_free_name(session, "wmclock");
	g_assert_cmpstr(second, ==, "wmclock:2");
	g_autofree char *other = session_free_name(session, "wmcube");
	g_assert_cmpstr(other, ==, "wmcube");
	session->wayland = FALSE;
	g_autofree char *same = session_free_name(session, "wmclock");
	g_assert_cmpstr(same, ==, "wmclock");
	session_free(session);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/session/late-answer", test_late_answer);
	g_test_add_func("/session/own-copies", test_own_copies);
	g_test_add_func("/session/copy-names", test_copy_names);
	return g_test_run();
}
