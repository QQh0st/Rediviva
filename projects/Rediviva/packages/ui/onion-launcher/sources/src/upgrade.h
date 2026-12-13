#ifndef ONION_UPGRADE_H
#define ONION_UPGRADE_H

#include <stddef.h>

/* A staged image is Rediviva-H700.aarch64-YYYYMMDD.tar from the latest
   GitHub release. The date in the file name is the version. */

#define UPGRADE_NAME_LEN 80
#define UPGRADE_URL_LEN 512
#define UPGRADE_DATE_LEN 16
#define UPGRADE_DIGEST_LEN 65

typedef struct UpgradeRelease {
    char name[UPGRADE_NAME_LEN];
    char url[UPGRADE_URL_LEN];
    char sha_url[UPGRADE_URL_LEN];
    char ymd[UPGRADE_DATE_LEN];
    char display[UPGRADE_DATE_LEN];
    long long size;
    int has_sha;
} UpgradeRelease;

/* YYYYMMDD to MM-DD-YYYY. A missing or impossible date becomes "Unknown".
   Returns 0 when dst holds a real date. */
int upgrade_format_version(const char *ymd, char *dst, size_t dst_len);

/* Read OS_VERSION from an os-release document. ymd is the raw 8 digits
   on success and empty otherwise. display is MM-DD-YYYY or "Unknown". */
int upgrade_installed_version(const char *os_release, char *ymd, size_t ymd_len,
                              char *display, size_t display_len);

/* 1 when name is exactly Rediviva-H700.aarch64-YYYYMMDD.tar and the
   date is a real calendar day. ymd may be NULL. */
int upgrade_is_image_tar(const char *name, char *ymd, size_t ymd_len);

/* Parse a releases/latest document.
   0: an image tar was found (has_sha may still be 0).
   -1: the text is not JSON, or it has no assets array.
   -2: JSON parsed, but no matching https tar asset. */
int upgrade_parse_latest(const char *text, UpgradeRelease *out);

/* First 64 hex digits of a checksum file or a sha256sum line.
   The digest is written in lowercase. */
int upgrade_parse_digest(const char *text, char *dst, size_t dst_len);

/* 1 when both sides are 64 hex digits and they match, ignoring case. */
int upgrade_digests_match(const char *expected, const char *actual);

/* 1 when remote YYYYMMDD is a real date and is strictly newer than
   the installed date. An unreadable installed date is treated as older
   so a device with a missing OS_VERSION can still stage an image. */
int upgrade_is_newer(const char *installed_ymd, const char *remote_ymd);

/* asset_size plus 256 MiB. When the release did not give a size, 1.2 GiB. */
long long upgrade_bytes_required(long long asset_size);

#endif
