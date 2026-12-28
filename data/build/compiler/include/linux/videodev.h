/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Video4Linux 1 left the kernel in 2011. libv4l still speaks it to programs,
 * and Video4Linux 2 to the camera. */
#pragma once
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <string.h>
#include <unistd.h>
#include <libv4l1-videodev.h>
#include <libv4l1.h>

/* There is a number after the name these days. */
static inline int open_camera(const char *path, int flags)
{
	int numbered = !strcmp(path, "/dev/video") && access(path, F_OK) != 0;
	return v4l1_open(numbered ? "/dev/video0" : path, flags);
}

#define open(path, flags, ...) open_camera(path, flags)
#define close v4l1_close
#define ioctl v4l1_ioctl
#define read v4l1_read
#define mmap v4l1_mmap
#define munmap v4l1_munmap
