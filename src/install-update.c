/**
  install-update.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  install-update PACKAGE VERSION SIGNATURE: what Muelle runs through pkexec, as root, to install
  a new version (SIGNATURE is the base64 text of the package's .sigv2). The package Muelle
  downloaded and checked lies in the user's own folder, where any program of the user could
  replace it while the administrator password is asked for; apt-get opening it there would
  install what the signature never covered. So it is read once, without following a symbolic
  link, into a new folder of root's under /var/cache, where no one else can write or rename
  anything; the signature is checked on that copy, for that VERSION (an older package, signed as
  well, is refused), the copy must say it is Muelle's own package of that VERSION, and only then
  apt-get installs it. The folder is deleted at the end, whatever happened. dpkg-deb and apt-get
  are the system's own, by their full paths, and nothing in the environment changes where the copy
  goes or which keys are trusted.
  Exit status: 0 installed; 2 called wrongly (the arguments, or not by root); 3
  (PACKAGE_REFUSED) when the package is refused; 1 when installing fails, or anything else.
**/

#include "muelle.h"

#include <fcntl.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>

/* make check builds a copy of its own (never installed) with TEST_ROOT naming a folder that
 * stands in for /, so the self-test can run it without being root; the installed helper has none */
#ifndef TEST_ROOT
#define TEST_ROOT ""
#endif
#define COPY_DIR TEST_ROOT "/var/cache/muelle-update-XXXXXX"
#define DPKG_DEB TEST_ROOT "/usr/bin/dpkg-deb"
#define APT_GET  TEST_ROOT "/usr/bin/apt-get"

#define MAX_PACKAGE (64 * 1024 * 1024)

/* The plain file at path (not a symbolic link) copied into dir; NULL when it cannot be.
 * O_NONBLOCK: a pipe or a device put there is not waited on, only refused. */
static char* copyPackage(const char* path, const char* dir)
{
	char* copy = g_build_filename(dir, "muelle.deb", NULL);
	int in = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), out = -1;
	struct stat st;
	char buf[65536];
	gssize n = 0;
	gsize total = 0;
	gboolean ok = in >= 0 && fstat(in, &st) == 0 && S_ISREG(st.st_mode)
	              && (out = open(copy, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600)) >= 0;

	while (ok && (n = read(in, buf, sizeof buf)) > 0)
		ok = (total += n) <= MAX_PACKAGE && write(out, buf, n) == n;
	ok = ok && n == 0;
	if (in >= 0) close(in);
	if (out >= 0 && close(out) != 0) ok = FALSE;
	if (!ok)
	{
		if (out >= 0) g_unlink(copy);
		g_free(copy);
		return NULL;
	}
	return copy;
}

/* Whether a package says it is Muelle's, of that version (its Package and Version fields). */
static gboolean isMuelle(const char* deb, const char* version)
{
	const char* argv[] = { DPKG_DEB, "--field", deb, "Package", "Version", NULL };
	char* want = g_strdup_printf("Package: muelle\nVersion: %s", version);
	char* out = NULL;
	int status = 0;
	gboolean ok = g_spawn_sync(NULL, (char**)argv, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &out, NULL, &status, NULL)
	              && g_spawn_check_wait_status(status, NULL) && !strcmp(g_strstrip(out), want);
	g_free(want);
	g_free(out);
	return ok;
}

static gboolean aptInstall(const char* deb)
{
	const char* argv[] = { APT_GET, "install", "-y", deb, NULL };
	int status = 0;
	return g_spawn_sync(NULL, (char**)argv, NULL, 0, NULL, NULL, NULL, NULL, &status, NULL)
	       && g_spawn_check_wait_status(status, NULL);
}

int main(int argc, char** argv)
{
	char dir[] = COPY_DIR, *copy = NULL;
	int rc = PACKAGE_REFUSED;

	if (argc != 4 || (geteuid() != 0 && !*TEST_ROOT))
	{
		fprintf(stderr, "Usage, as root: install-update PACKAGE VERSION SIGNATURE\n");
		return 2;
	}
	umask(077);
	if (!mkdtemp(dir)) { perror("install-update"); return 1; }
	if (!(copy = copyPackage(argv[1], dir)))
		fprintf(stderr, "install-update: %s is not a plain file that can be read\n", argv[1]);
	else if (!fileSigned(copy, argv[2], argv[3]))
		fprintf(stderr, "install-update: the signature does not match the package and version\n");
	else if (!isMuelle(copy, argv[2]))
		fprintf(stderr, "install-update: the package is not Muelle %s\n", argv[2]);
	else
		rc = aptInstall(copy) ? 0 : 1;
	if (copy) g_unlink(copy);
	g_rmdir(dir);
	g_free(copy);
	return rc;
}
