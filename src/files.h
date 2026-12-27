/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/* Deletes path and all in it; links are deleted, never followed. */
void files_remove_tree(const char *path);
