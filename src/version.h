/**
  version.h
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The version, its date and the project page, written here only. The program, the Makefile,
  tools/make_deb.sh and tools/make_guide.py read them from this file.
**/

#ifndef MUELLE_VERSION_H
#define MUELLE_VERSION_H

#define MUELLE_VERSION_STR  "2.6.8"
#define MUELLE_DATE_STR     "2026-12-16"
#define MUELLE_REPO_STR     "github.com/Gabriel-Castiglia/muelle-linux"
#define MUELLE_REPO         (MUELLE_REPO_STR + sizeof "github.com")     /* without the site: owner/name */

#endif
