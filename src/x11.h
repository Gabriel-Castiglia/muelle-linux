/**
  x11.h
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 16, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the dock windows (dock.c) and the windows of other programs (wins.c) share about X11.
**/

#ifndef MUELLE_X11_H
#define MUELLE_X11_H

#include "muelle.h"

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>

/* A few X requests whose errors are dropped: the window they name may have just closed. */
#define X11_QUIETLY(display, ...) \
	do { \
		gdk_x11_display_error_trap_push(display); \
		__VA_ARGS__; \
		gdk_x11_display_error_trap_pop_ignored(display); \
	} while (0)

unsigned long* prop32(Display* x, Window w, Atom name, Atom type, unsigned long* count);
void x11ActivateWindow(Display* x, Window w);
#endif

#endif
