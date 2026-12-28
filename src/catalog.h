/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dockapps the Center knows: catalog/dockapps.desktop.in, installed as
 * dockapps.ini; beside it sources.ini, those that no package has and that are
 * built from their source; and over them the user's dockapps.ini. The session's
 * scripts read the first and the last.
 *
 * [Catalog] has Groups; [Group ID] its Name. Every other group is a dockapp:
 *   Product            the entry it is a variant of (its own id by default)
 *   Name, Comment, Keywords, Authors, License, Homepage, Group, Package
 *   Command            argument list; CommandXwayland replaces it on wlmaker,
 *                      CommandConfigured once ConfigFile exists
 *   Program            what is looked for in PATH, when not Command's first
 *   Sessions           x11, xwayland (an X11 program on wlmaker), wayland
 *   WaylandReason      why there is no variant for the Wayland session
 *   Class              WM_CLASS of the tile, "instance.Class"
 *   Instance           its instance, when that has a dot
 *   Requires           hardware: battery, cpufreq, sensors, wifi, camera
 *   Gtk                draws with GTK (the session sets its scale apart)
 *   Essential          its package is part of the session: never uninstalled here
 *   Multiple           more than one can run
 *   OptionN, OptionNName, OptionNPattern
 *                      an argument the user fills in, and the whole pattern; it can
 *                      stay empty when Command does without it
 *   ConfigFile, ConfigTemplate
 *                      a file in the home directory, and what it starts from; of a
 *                      source, that is below where it was built
 *   Configure          command that opens its preferences
 *   Preview            live, demo or image; PreviewNote says why not live
 *   PreviewCommand, PreviewDemo, PreviewHome
 *                      what to run instead, preview-init's DEMO, data/demo/home
 * Only in sources.ini:
 *   Source, Sha256     where to download it from, in order of preference
 *   Subdirectory       where it is in that archive
 *   Version            of that source
 *   Needs              packages it needs to run
 * Only in the user's file:
 *   Command            of one of sources.ini: it is installed, and this is it
 *   Autostart          whether a login starts it (the Wayland session)
 *   Icon               picture of a local dockapp
 *   Trusted            the user let this local dockapp run outside the preview */
#pragma once

#include <glib.h>

typedef enum {
	SESSION_X11 = 1 << 0,
	SESSION_XWAYLAND = 1 << 1,
	SESSION_WAYLAND = 1 << 2,
} SessionKinds;

typedef enum { PREVIEW_LIVE, PREVIEW_DEMO, PREVIEW_IMAGE } PreviewMode;

#define DOCKAPP_OPTIONS 2

typedef struct {
	char *flag, *name, *pattern;
} DockappOption;

typedef struct {
	char *id, *product;
	char *name, *comment, *group, *package, *license, *homepage;
	char **authors, **requires;
	char *program;
	char **command, **command_xwayland, **command_configured, **command_override;
	SessionKinds sessions;
	char *wayland_reason, *wm_class, *wm_instance;
	gboolean multiple, essential, local, trusted, autostart;
	DockappOption options[DOCKAPP_OPTIONS];
	char *config_file, *config_template, **configure;
	PreviewMode preview;
	char *preview_note, *preview_demo, *preview_home, **preview_command;
	char *icon;
	char **source, *sha256, *subdirectory, *version, **needs; /* source: of no package */
	char *search; /* folded name, program, keywords and package */
} Dockapp;

typedef struct {
	char *id, *name;
} DockappGroup;

typedef struct {
	GPtrArray *dockapps; /* Dockapp, in the catalog's order, local ones last */
	GPtrArray *groups;   /* DockappGroup */
} Catalog;

/* path: the installed catalog. A broken user file is reported in warning and
 * left alone; without the catalog itself there is nothing to show. */
Catalog *catalog_load(const char *path, const char *user_path, char **warning, GError **error);
/* The window loads it again whenever the user's file changes: whoever waits
 * for an answer (a dialog) keeps a reference of the one it asked about. */
Catalog *catalog_ref(Catalog *catalog);
void catalog_unref(Catalog *catalog);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(Catalog, catalog_unref)

Dockapp *catalog_find(const Catalog *catalog, const char *id);

/* text without case or accents, as Dockapp.search holds it. */
char *catalog_fold(const char *text);
/* Every word of query, folded, is somewhere in the dockapp. */
gboolean dockapp_matches(const Dockapp *dockapp, char *const *folded_words);

/* The command for a session, with the user's changes; owned by dockapp. */
char **dockapp_command(const Dockapp *dockapp, gboolean wayland);
/* The words as one line, quoted where g_shell_parse_argv and Window Maker need
 * it; no shell reads it. */
char *command_text(const char *const *argv);
/* What the window manager calls the tile: the WM_CLASS instance, or the
 * program of a native Wayland dockapp. NULL while unknown (local ones). */
char *dockapp_tile_name(const Dockapp *dockapp);
