/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib/gi18n.h>
#include <locale.h>

#include "window.h"

static void on_activate(GtkApplication *application, gpointer data)
{
	GtkWindow *window = gtk_application_get_active_window(application);
	if (!window) {
		GtkWidget *created = window_new(application);
		if (!created)
			return;
		window = GTK_WINDOW(created);
	}
	gtk_window_present(window);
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
		gtk_application_new("io.github.big_windowmaker.DockappCenter", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(application, "activate", G_CALLBACK(on_activate), NULL);
	return g_application_run(G_APPLICATION(application), argc, argv);
}
