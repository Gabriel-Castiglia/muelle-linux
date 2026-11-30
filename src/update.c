/**
  update.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  New versions that install themselves. "Check for updates" in About Muelle, and once a day by
  itself. When GitHub has a newer release, one question (Update now / What is new / Later), and
  then everything happens alone: the package is downloaded with its signature
  (muelle_<version>_<arch>.deb.sig, made with one of the author's two keys, each kept on one of
  the author's computers); a package without a valid one is deleted and never installed. The
  signature is checked again right before "pkexec apt-get install" (which asks for the
  administrator password); then Muelle closes and the new version starts, and says so. Anyone may
  still download, install and share the package; what the signature stops is an automatic update
  to a release someone else put on the page.
**/

#include "muelle.h"

#include <errno.h>
#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#include <glib/gstdio.h>
#include <sys/utsname.h>
#include <unistd.h>

/* X||Y of the author's P-256 public keys, in base64: the author's PC and the author's Mac, the
 * same keys as in the Windows version */
const char* const RELEASE_KEYS[2] = {
	"A6RpVoY34Wts4tIWkpmbD8BsdZrjb8GXnlS79HO90GfcAPr+dCWy96twq4qxdU8uWPDcJmgyp1UJIc2hLUbEiw==",
	"NE/n9pyImBDUa2NzbD1Yj1H8sVFtEyS4ohI5rWthYucqnl/jJLAin9GpIB6+HC0LCNDGPLx4CF8Crp77+6123g==",
};

#define DAY  (24 * 3600)

static gboolean gUpdating;              /* a check or a download is running */
static gboolean gRelaunch;
static void (*gNote)(const char* text);

/* ------------------------------------------------------------------ signatures */

/* An unsigned big-endian number as ASN.1 wants it: a leading zero when the top bit is set. */
static gnutls_datum_t positive(const guint8* p, unsigned n, guint8* buf)
{
	gnutls_datum_t d;
	unsigned off = p[0] & 0x80 ? 1 : 0;
	buf[0] = 0;
	memcpy(buf + off, p, n);
	d.data = buf;
	d.size = n + off;
	return d;
}

/* ECDSA P-256 with SHA-256; the signature is base64 of r||s (64 bytes), the key base64 of X||Y. */
gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64)
{
	gsize sl = 0, kl = 0;
	guint8 *sig = NULL, *key = NULL;
	guint8 bx[33], by[33], br[33], bs[33];
	gnutls_pubkey_t pk = NULL;
	gnutls_datum_t x, y, r, s, der = { NULL, 0 }, msg;
	gboolean ok = FALSE;
	char* clean;

	if (!data || !sigBase64 || !keyBase64) return FALSE;
	clean = g_strstrip(g_strdup(sigBase64));
	if (*clean) sig = g_base64_decode(clean, &sl);
	g_free(clean);
	key = g_base64_decode(keyBase64, &kl);
	if (sl != 64 || kl != 64) goto out;
	x = positive(key, 32, bx); y = positive(key + 32, 32, by);
	r = positive(sig, 32, br); s = positive(sig + 32, 32, bs);
	if (gnutls_pubkey_init(&pk) < 0) goto out;
	if (gnutls_pubkey_import_ecc_raw(pk, GNUTLS_ECC_CURVE_SECP256R1, &x, &y) < 0) goto out;
	if (gnutls_encode_rs_value(&der, &r, &s) < 0) goto out;
	msg.data = (unsigned char*)data;
	msg.size = len;
	ok = gnutls_pubkey_verify_data2(pk, GNUTLS_SIGN_ECDSA_SHA256, 0, &msg, &der) >= 0;
out:
	if (der.data) gnutls_free(der.data);
	if (pk) gnutls_pubkey_deinit(pk);
	g_free(sig);
	g_free(key);
	return ok;
}

gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64)
{
	for (unsigned i = 0; i < G_N_ELEMENTS(RELEASE_KEYS); i++)
		if (signatureValid(data, len, sigBase64, RELEASE_KEYS[i])) return TRUE;
	return FALSE;
}

/* The package of a version for this computer, as tools/make_deb.sh names it. */
char* debAssetName(const char* version)
{
	struct utsname u;
	const char* arch = uname(&u) == 0 && (!strcmp(u.machine, "aarch64") || !strcmp(u.machine, "arm64")) ? "arm64" : "amd64";
	return g_strdup_printf("muelle_%s_%s.deb", version, arch);
}

static gboolean fileSigned(const char* path, const char* sig)
{
	char* data = NULL;
	gsize len = 0;
	gboolean ok = g_file_get_contents(path, &data, &len, NULL) && releaseSigned((guint8*)data, len, sig);
	g_free(data);
	return ok;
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
	char* pf = pendingFile();
	g_unlink(pf);
	g_free(pf);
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
	else
	{
		char* pf = pendingFile();
		char* msg = TR(S_NOT_INSTALLED, in->version, MUELLE_VERSION_STR);
		g_unlink(pf);
		g_free(pf);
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

	/* checked again right before it is installed: nothing can have changed it since */
	if (!fileSigned(in->deb, in->sig)) { g_free(pf); installFailed(in, T(S_PACKAGE_CHANGED)); return; }
	note(T(S_INSTALLING));
	/* the version it is going to install, so the Muelle that opens next can say whether it worked */
	if (g_mkdir_with_parents(gConfigDir, 0700) == 0) g_file_set_contents(pf, in->version, -1, NULL);
	g_free(pf);
	p = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &err,
	                     "pkexec", "apt-get", "install", "-y", in->deb, NULL);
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
	if (!(sig = netGet(in->sigUrl, &err))) { in->error = g_strdup(err->message); g_error_free(err); }
	else
	{
		in->sig = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
		g_bytes_unref(sig);
		if (!netDownload(in->debUrl, in->deb, progressNote, in, &err)) { in->error = g_strdup(err->message); g_error_free(err); }
		else if (!fileSigned(in->deb, in->sig)) in->error = g_strdup(T(S_BAD_SIGNATURE));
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
		char *deb = debAssetName(tag), *sig = g_strconcat(deb, ".sig", NULL), *text;

		in->version = g_strdup(tag);
		if (releaseAsset(r, deb) && releaseAsset(r, sig))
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
			/* a release without a package for this computer: only its page */
			const char* buttons[] = { T(S_LATER), T(S_WHAT_IS_NEW), NULL };
			text = TR(S_UPDATE_BY_HAND, in->version, MUELLE_VERSION_STR);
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
	if (!interactive && (!gCfg.checkUpdates || !due(gCfg.lastUpdateCheck))) return;
	gUpdating = TRUE;
	gNote = noteFn;
	gCfg.lastUpdateCheck = g_get_real_time() / G_USEC_PER_SEC;   /* even without network: one try a day */
	configSave();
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

gboolean updateRelaunch(void)
{
	char* muelle;

	if (!gRelaunch) return FALSE;
	muelle = g_find_program_in_path("muelle");
	if (muelle) execl(muelle, muelle, (char*)NULL);
	g_free(muelle);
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
