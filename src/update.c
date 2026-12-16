/**
  update.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  New versions that install themselves. "Check for updates" in About Muelle, and once a day by
  itself. When GitHub has a newer release, one question (Update now / What is new / Later), and
  then everything happens alone: the package is downloaded with its signature
  (muelle_<version>_<arch>.deb.sigv2, which also covers the program and the version: signature.c);
  a package without a valid one is deleted and never installed. A copy that the package would not
  replace (built and installed by hand, or run from its folder) is only offered the page of the
  release, and so is any copy when the release lacks that signature. Then pkexec (which asks for
  the administrator password) runs install-update as root: it copies the package where only root
  can write, checks the signature again on that copy and installs the copy with apt-get, so a
  package changed in the meantime is refused. Then Muelle closes and the new version starts, and
  says so. Anyone may still download, install and share the package; what the signature stops is
  an automatic update to a release someone else put on the page.
**/

#include "muelle.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <unistd.h>

#define DAY  (24 * 3600)

static gboolean gUpdating;              /* a check or a download is running */
static gboolean gRelaunch;
static void (*gNote)(const char* text);

/* ------------------------------------------------------------------ packages */

/* The package of a version, as tools/make_deb.sh names it: Muelle is published for amd64 only. */
char* debAssetName(const char* version)
{
	return g_strdup_printf("muelle_%s_amd64.deb", version);
}

/* The signature of that package (signature.c). */
char* sigAssetName(const char* version)
{
	char* deb = debAssetName(version);
	char* sig = g_strconcat(deb, ".sigv2", NULL);
	g_free(deb);
	return sig;
}

/* What installs a package: install-update (installed beside the program) as root, by pkexec. */
char** installCommand(const char* deb, const char* version, const char* sigBase64)
{
	char** argv = g_new0(char*, 6);
	argv[0] = g_strdup("pkexec");
	argv[1] = programFile("libexec/muelle/install-update");
	argv[2] = g_strdup(deb);
	argv[3] = g_strdup(version);
	argv[4] = g_strstrip(g_strdup(sigBase64));
	return argv;
}

/* ------------------------------------------------------------------ notes */

static void note(const char* text)
{
	if (gNote) gNote(text);
}

typedef struct { char* version; int pct; } Note;

static gboolean showNote(gpointer data)
{
	Note* n = data;
	char* t = TR(S_DOWNLOADING, n->version, itos(n->pct));
	note(t);
	g_free(t);
	g_free(n->version);
	g_free(n);
	return G_SOURCE_REMOVE;
}

static gboolean due(gint64 last)
{
	gint64 now = g_get_real_time() / G_USEC_PER_SEC;
	return now - last >= DAY || last > now;
}

static char* pendingFile(void)
{
	return g_build_filename(gConfigDir, "update-pending.txt", NULL);
}

static void forgetPending(void)
{
	char* pf = pendingFile();
	g_unlink(pf);
	g_free(pf);
}

/* Whether the package would replace this very Muelle: only the one it installs, where dpkg is. */
static gboolean fromPackage(void)
{
	char* me = programFile("bin/muelle");
	gboolean yes = !strcmp(me, "/usr/bin/muelle") && g_file_test("/usr/bin/dpkg-deb", G_FILE_TEST_IS_EXECUTABLE);
	g_free(me);
	return yes;
}

/* ------------------------------------------------------------------ installing */

typedef struct {
	char* version;
	char* debUrl;
	char* sigUrl;
	char* page;
	char* dir;                          /* a private folder for the package */
	char* deb;
	char* sig;
	char* error;
} Install;

static void installFree(Install* in)
{
	if (in->deb) g_unlink(in->deb);
	if (in->dir) g_rmdir(in->dir);
	g_free(in->version); g_free(in->debUrl); g_free(in->sigUrl); g_free(in->page);
	g_free(in->dir); g_free(in->deb); g_free(in->sig); g_free(in->error);
	g_free(in);
}

static void finish(const char* error)
{
	gUpdating = FALSE;
	note(NULL);
	if (error) showMessage(NULL, error);
}

static void installFailed(Install* in, const char* why)
{
	char* msg = TR(S_COULD_NOT_UPDATE, why);
	forgetPending();
	finish(msg);
	g_free(msg);
	installFree(in);
}

static void aptDone(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;
	GSubprocess* p = G_SUBPROCESS(src);

	if (g_subprocess_wait_finish(p, res, NULL) && g_subprocess_get_successful(p))
	{
		/* the new Muelle starts once this one has closed (main) */
		gRelaunch = TRUE;
		installFree(in);
		quitMuelle();
	}
	else if (g_subprocess_get_if_exited(p) && g_subprocess_get_exit_status(p) == PACKAGE_REFUSED)
		installFailed(in, T(S_PACKAGE_CHANGED));
	else
	{
		char* msg = TR(S_NOT_INSTALLED, in->version, MUELLE_VERSION_STR);
		forgetPending();
		finish(msg);
		g_free(msg);
		installFree(in);
	}
	g_object_unref(p);
}

static void runInstaller(Install* in)
{
	GError* err = NULL;
	GSubprocess* p;
	char* pf = pendingFile();
	char** argv = installCommand(in->deb, in->version, in->sig);

	note(T(S_INSTALLING));
	/* the version it is going to install, so the Muelle that opens next can say whether it worked */
	if (g_mkdir_with_parents(gConfigDir, 0700) == 0) g_file_set_contents(pf, in->version, -1, NULL);
	g_free(pf);
	/* the package may still change here, while the password is asked for: install-update checks
	 * its own copy as root and refuses it then (PACKAGE_REFUSED) */
	p = g_subprocess_newv((const char* const*)argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &err);
	g_strfreev(argv);
	if (!p) { installFailed(in, err->message); g_error_free(err); return; }
	g_subprocess_wait_async(p, NULL, aptDone, in);
}

static void progressNote(int pct, gpointer data)
{
	Install* in = data;
	Note* n = g_new0(Note, 1);
	n->version = g_strdup(in->version);
	n->pct = pct;
	g_idle_add(showNote, n);
}

static void downloadPackage(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Install* in = data;
	GError* err = NULL;
	GBytes* sig;

	(void)src; (void)c;
	/* the signature first: without a valid one, nothing is installed */
	if (!(sig = netGet(in->sigUrl, &err)))
	{
		in->error = g_strdup(g_error_matches(err, G_IO_ERROR, G_IO_ERROR_NOT_FOUND) ? T(S_BAD_SIGNATURE) : err->message);
		g_error_free(err);
	}
	else
	{
		in->sig = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
		g_bytes_unref(sig);
		if (!netDownload(in->debUrl, in->deb, progressNote, in, &err)) { in->error = g_strdup(err->message); g_error_free(err); }
		else if (!fileSigned(in->deb, in->version, in->sig)) in->error = g_strdup(T(S_BAD_SIGNATURE));
	}
	g_task_return_boolean(task, TRUE);
}

static void packageReady(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;

	(void)src; (void)res;
	if (in->error) { char* e = g_strdup(in->error); installFailed(in, e); g_free(e); return; }
	runInstaller(in);
}

static void onNewVersion(int choice, gpointer data)
{
	Install* in = data;
	GTask* t;

	if (choice == 1) openUri(in->page ? in->page : "https://" MUELLE_REPO_STR "/releases/latest");
	if (choice != 2 || !in->debUrl) { finish(NULL); installFree(in); return; }
	in->dir = g_dir_make_tmp("muelle-update-XXXXXX", NULL);
	if (!in->dir) { installFailed(in, g_strerror(errno)); return; }
	{
		char* name = debAssetName(in->version);
		in->deb = g_build_filename(in->dir, name, NULL);
		g_free(name);
	}
	t = g_task_new(NULL, NULL, packageReady, in);
	g_task_set_task_data(t, in, NULL);
	g_task_run_in_thread(t, downloadPackage);
	g_object_unref(t);
}

/* ------------------------------------------------------------------ asking GitHub */

typedef struct { gboolean interactive; Release* r; char* error; } Check;

static void askGitHub(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Check* ch = data;
	GError* err = NULL;

	(void)src; (void)c;
	ch->r = releaseLatest(MUELLE_REPO, &err);
	if (!ch->r) { ch->error = g_strdup(err->message); g_error_free(err); }
	g_task_return_boolean(task, TRUE);
}

static void checked(GObject* src, GAsyncResult* res, gpointer data)
{
	Check* ch = data;
	Release* r = ch->r;

	(void)src; (void)res;
	note(NULL);
	/* only a daily check that reached GitHub counts for the day: without a network yet (a laptop
	 * just started) it is tried again the next hour, instead of the day being lost */
	if (r && !ch->interactive)
	{
		gCfg.lastUpdateCheck = g_get_real_time() / G_USEC_PER_SEC;
		configSave();
	}
	if (!r)
	{
		char* m = ch->interactive ? TR(S_GITHUB_UNREACHABLE, ch->error) : NULL;
		finish(NULL);
		note(m);
		g_free(m);
	}
	else if (!versionNewer(r->tag, MUELLE_VERSION_STR))
	{
		char* m = ch->interactive ? TR(S_LATEST, MUELLE_VERSION_STR) : NULL;
		finish(NULL);
		note(m);
		g_free(m);
	}
	else
	{
		Install* in = g_new0(Install, 1);
		const char* tag = r->tag[0] == 'v' || r->tag[0] == 'V' ? r->tag + 1 : r->tag;
		char *deb = debAssetName(tag), *sig = sigAssetName(tag), *text;

		in->version = g_strdup(tag);
		if (releaseAsset(r, deb) && releaseAsset(r, sig) && fromPackage())
		{
			in->debUrl = g_strdup(releaseAsset(r, deb));
			in->sigUrl = g_strdup(releaseAsset(r, sig));
		}
		in->page = g_strdup(r->page);
		if (in->debUrl)
		{
			const char* buttons[] = { T(S_LATER), T(S_WHAT_IS_NEW), T(S_UPDATE_NOW), NULL };
			text = TR(S_UPDATE_OFFER, in->version, MUELLE_VERSION_STR);
			ask(NULL, text, buttons, 2, onNewVersion, in);
		}
		else
		{
			/* no signed package for this computer, or a copy it would not replace: only the page */
			const char* buttons[] = { T(S_LATER), T(S_WHAT_IS_NEW), NULL };
			text = TR(fromPackage() ? S_UPDATE_BY_HAND : S_UPDATE_NOT_PACKAGE, in->version, MUELLE_VERSION_STR);
			ask(NULL, text, buttons, 1, onNewVersion, in);
		}
		g_free(text);
		g_free(deb);
		g_free(sig);
	}
	releaseFree(r);
	g_free(ch->error);
	g_free(ch);
}

/* note shows how the check goes (in About Muelle); NULL for the daily check, which only speaks
 * when there is a new version. */
void updateCheck(gboolean interactive, void (*noteFn)(const char* text))
{
	Check* ch;
	GTask* t;

	if (gUpdating)
	{
		if (interactive && noteFn) noteFn(T(S_UPDATE_UNDER_WAY));
		return;
	}
	/* the question would come up over a game or a video: the next hour, then */
	if (!interactive && (!gCfg.checkUpdates || !due(gCfg.lastUpdateCheck) || docksAside())) return;
	gUpdating = TRUE;
	gNote = noteFn;
	note(interactive ? T(S_ASKING_GITHUB) : NULL);
	ch = g_new0(Check, 1);
	ch->interactive = interactive;
	t = g_task_new(NULL, NULL, checked, ch);
	g_task_set_task_data(t, ch, NULL);
	g_task_run_in_thread(t, askGitHub);
	g_object_unref(t);
}

/* The Muelle started after an update says whether the version it was going to install runs now. */
static void afterUpdate(void)
{
	char* pf = pendingFile();
	char* want = NULL;

	if (g_file_get_contents(pf, &want, NULL, NULL))
	{
		g_strstrip(want);
		g_unlink(pf);
		if (versionValid(want))
		{
			char* m = versionCmp(MUELLE_VERSION_STR, want) >= 0 ? TR(S_UPDATED_TO, MUELLE_VERSION_STR)
			                                                    : TR(S_NOT_INSTALLED, want, MUELLE_VERSION_STR);
			showMessage(NULL, m);
			g_free(m);
		}
		g_free(want);
	}
	g_free(pf);
}

/* Starts the new version in place of this one, with the arguments this one had; by its own path,
 * since another muelle may come first in the PATH. Returns only when there was nothing to start
 * (FALSE) or it could not be started (TRUE). */
gboolean updateRelaunch(char** argv)
{
	if (!gRelaunch) return FALSE;
	argv[0] = programFile("bin/muelle");
	execv(argv[0], argv);
	g_free(argv[0]);
	return TRUE;
}

static void firstCheck(gpointer data)
{
	(void)data;
	updateCheck(FALSE, NULL);
}

static gboolean daily(gpointer data)
{
	firstCheck(data);
	return G_SOURCE_CONTINUE;
}

void updateInit(void)
{
	afterUpdate();
	/* a minute after the start, then every hour: the check itself runs once a day */
	g_timeout_add_seconds_once(60, firstCheck, NULL);
	g_timeout_add_seconds(3600, daily, NULL);
}
