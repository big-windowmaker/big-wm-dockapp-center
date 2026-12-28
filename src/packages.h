/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What pacman knows, read without privileges. Changes go through the
 * distribution's own installer (pamac-installer). */
#pragma once

#include <gio/gio.h>

typedef struct _Packages Packages;

/* changed: a package was installed, updated or removed, by anyone. */
Packages *packages_new(void (*changed)(gpointer), gpointer data);
void packages_free(Packages *packages);

/* Reads again what is installed, now: what a finished transaction really did,
 * whatever the installer's exit status says. */
void packages_reload(Packages *packages);
/* "version-release" of an installed package, or NULL. */
const char *packages_version(const Packages *packages, const char *name);

typedef struct {
	char *version, *repository, *installed_size, *download_size, *packager;
	char *depends, *required_by; /* names split by two spaces, or NULL for none */
} PackageDetails;

void package_details_free(PackageDetails *details);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PackageDetails, package_details_free)

/* The installed package, or the one the repositories offer. */
void packages_query_async(const Packages *packages, const char *name, GCancellable *cancellable,
			  GAsyncReadyCallback callback, gpointer data);
/* NULL without an error: no repository has it. */
PackageDetails *packages_query_finish(GAsyncResult *result, GError **error);

/* The transaction, reviewed and authorized in the installer's own window.
 * targets: packages, or paths of package files (never with remove). */
void packages_change_async(const char *const *targets, gboolean remove, GCancellable *cancellable,
			   GAsyncReadyCallback callback, gpointer data);
/* Why it could not even start, or NULL: what it did, packages_reload tells. */
char *packages_change_finish(GAsyncResult *result);
