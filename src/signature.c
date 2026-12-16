/**
  signature.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The signature of a release package: ECDSA P-256 with SHA-256, by one of the keys in RELEASE_KEYS,
  of its manifest: the program, the version and the SHA-256 of the package. So a package of
  another program or of another version is refused too, although the author signed it.
  Shared by Muelle, which checks a package as soon as it is downloaded, and by install-update,
  which checks it again as root on its own copy right before it is installed.
**/

#include "muelle.h"

#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>

/* X||Y of the accepted P-256 public keys, in base64; the same as in the Windows version */
const char* const RELEASE_KEYS[2] = {
	"A6RpVoY34Wts4tIWkpmbD8BsdZrjb8GXnlS79HO90GfcAPr+dCWy96twq4qxdU8uWPDcJmgyp1UJIc2hLUbEiw==",
	"NE/n9pyImBDUa2NzbD1Yj1H8sVFtEyS4ohI5rWthYucqnl/jJLAin9GpIB6+HC0LCNDGPLx4CF8Crp77+6123g==",
};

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
static gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64)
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

/* Whether the signature is of exactly these bytes, by either key. */
gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64)
{
	for (unsigned i = 0; i < G_N_ELEMENTS(RELEASE_KEYS); i++)
		if (signatureValid(data, len, sigBase64, RELEASE_KEYS[i])) return TRUE;
	return FALSE;
}

/* What is signed of a package, in one line without a line end: "<RELEASE_ID> <version> <sha256>",
 * the version without its "v" and the hash in lowercase hexadecimal. */
char* releaseManifest(const char* version, const guint8* data, gsize len)
{
	char* hash = g_compute_checksum_for_data(G_CHECKSUM_SHA256, data, len);
	char* manifest = g_strdup_printf(RELEASE_ID " %s %s", version, hash);
	g_free(hash);
	return manifest;
}

/* Whether these bytes are the package of that version of Muelle, by its signature. */
gboolean packageSigned(const char* version, const guint8* data, gsize len, const char* sigBase64)
{
	char* manifest = releaseManifest(version, data, len);
	gboolean ok = releaseSigned((const guint8*)manifest, strlen(manifest), sigBase64);
	g_free(manifest);
	return ok;
}

gboolean fileSigned(const char* path, const char* version, const char* sigBase64)
{
	char* data = NULL;
	gsize len = 0;
	gboolean ok = g_file_get_contents(path, &data, &len, NULL) && packageSigned(version, (guint8*)data, len, sigBase64);
	g_free(data);
	return ok;
}
