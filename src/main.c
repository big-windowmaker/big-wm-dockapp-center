/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib/gi18n.h>
#include <locale.h>
#include <string.h>

#include "window.h"

/* The address the web page of dockapps opens: "big-wm-dockapp:ID". */
#define SCHEME "big-wm-dockapp"

/* A question of the Center that waits for its answer, or NULL: what it is about
 * must not change meanwhile. */
static GtkWindow *open_dialog(void)
{
	/* The application's own list has only its main window. */
	g_autoptr(GList) windows = gtk_window_list_toplevels();
	for (GList *item = windows; item; item = item->next)
		if (gtk_window_get_modal(item->data) && gtk_widget_get_visible(item->data))
			return item->data;
	return NULL;
}

/* NULL when it could not be made, and the user was told, or a dialog is open. */
static GtkWidget *present_window(GtkApplication *application)
{
	GtkWindow *dialog = open_dialog();
	if (dialog) {
		gtk_window_present(dialog);
		return NULL;
	}
	GList *windows = gtk_application_get_windows(application);
	GtkWidget *window = windows ? windows->data : window_new(application);
	if (window)
		gtk_window_present(GTK_WINDOW(window));
	return window;
}

static void on_activate(GtkApplication *application, gpointer data)
{
	present_window(application);
}

static void on_open(GtkApplication *application, GFile **files, int n, const char *hint, gpointer data)
{
	GtkWidget *window = present_window(application);
	if (!window)
		return;
	if (g_file_has_uri_scheme(files[0], SCHEME)) {
		/* GIO writes it as SCHEME:///ID. */
		g_autofree char *uri = g_file_get_uri(files[0]);
		const char *id = uri + strlen(SCHEME ":");
		g_autofree char *name = g_uri_unescape_string(id + strspn(id, "/"), "/");
		window_show_dockapp(window, name ?: "");
		return;
	}
	g_autofree char *path = g_file_get_path(files[0]);
	if (path)
		window_add_file(window, path);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "");
	bindtextdomain(GETTEXT_PACKAGE, LOCALEDIR);
	bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8");
	textdomain(GETTEXT_PACKAGE);
	/* WM_CLASS and app id, which the .desktop file names. */
	g_set_prgname("big-wm-dockapp-center");
	g_set_application_name(_("DockApp Center"));

	g_autoptr(GtkApplication) application =
		gtk_application_new("io.github.big_windowmaker.DockappCenter", G_APPLICATION_HANDLES_OPEN);
	g_signal_connect(application, "activate", G_CALLBACK(on_activate), NULL);
	g_signal_connect(application, "open", G_CALLBACK(on_open), NULL);
	return g_application_run(G_APPLICATION(application), argc, argv);
}
