/*
 * linuwu-sense-helper - Minimal, audited privileged sysfs writer for Linuwu Sense
 *
 * Security properties:
 *  - Accepts strictly 2 arguments: <feature_key> <value>
 *  - Never accepts filesystem paths from the caller
 *  - Whitelists feature keys and strictly validates value syntax and ranges
 *  - Resolves target sysfs paths internally under /sys
 *  - Opens target with O_WRONLY | O_NOFOLLOW | O_CLOEXEC
 *  - Zero GUI or third-party library dependencies
 */

#define _GNU_SOURCE
#include "../src/validate.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool is_reg_file(const char *path) {
    struct stat st;
    return lstat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* Locate the active acer-wmi platform directory in sysfs. */
static const char *find_platform_base(void) {
    static const char *const candidates[] = {
        "/sys/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi",
        "/sys/devices/platform/acer-wmi",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (is_dir(candidates[i]))
            return candidates[i];
    }
    return NULL;
}

/* Resolve the exact sysfs path for a whitelisted feature. */
static bool resolve_sysfs_path(ls_feature_id_t feat, char *out, size_t out_sz) {
    if (feat == LS_FEAT_PLATFORM_PROFILE) {
        const char *p = "/sys/firmware/acpi/platform_profile";
        if (!is_reg_file(p))
            return false;
        if (strlen(p) + 1 > out_sz)
            return false;
        strcpy(out, p);
        return true;
    }

    const char *base = find_platform_base();
    if (!base)
        return false;

    if (feat == LS_FEAT_FOUR_ZONE_MODE || feat == LS_FEAT_PER_ZONE_MODE) {
        const char *file = (feat == LS_FEAT_FOUR_ZONE_MODE) ? "four_zone_mode" : "per_zone_mode";
        int n = snprintf(out, out_sz, "%s/four_zoned_kb/%s", base, file);
        if (n < 0 || (size_t)n >= out_sz)
            return false;
        return is_reg_file(out);
    }

    const char *key = ls_feature_to_key(feat);
    if (!key)
        return false;

    static const char *const subdirs[] = { "predator_sense", "nitro_sense" };
    for (size_t i = 0; i < sizeof(subdirs) / sizeof(subdirs[0]); i++) {
        int n = snprintf(out, out_sz, "%s/%s/%s", base, subdirs[i], key);
        if (n > 0 && (size_t)n < out_sz && is_reg_file(out))
            return true;
    }

    return false;
}

static int write_sysfs_value(const char *path, const char *value) {
    int fd = open(path, O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return -errno;

    char buf[128];
    int n = snprintf(buf, sizeof(buf), "%s\n", value);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        close(fd);
        return -EINVAL;
    }

    ssize_t wr = write(fd, buf, (size_t)n);
    int saved_err = (wr < 0) ? errno : 0;
    if (close(fd) < 0 && saved_err == 0)
        saved_err = errno;

    if (wr < 0)
        return -saved_err;
    if (wr != n)
        return -EIO;
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: linuwu-sense-helper <feature_key> <value>\n");
        return 2;
    }

    ls_feature_id_t feat = ls_feature_from_key(argv[1]);
    if (feat == LS_FEAT_UNKNOWN) {
        fprintf(stderr, "linuwu-sense-helper: unknown feature '%s'\n", argv[1]);
        return 2;
    }

    if (!ls_validate_feature_value(feat, argv[2])) {
        fprintf(stderr, "linuwu-sense-helper: invalid value for '%s'\n", argv[1]);
        return 2;
    }

    char path[256];
    if (!resolve_sysfs_path(feat, path, sizeof(path))) {
        fprintf(stderr, "linuwu-sense-helper: sysfs attribute for '%s' not available\n", argv[1]);
        return 3;
    }

    int rc = write_sysfs_value(path, argv[2]);
    if (rc < 0) {
        fprintf(stderr, "linuwu-sense-helper: write to '%s' failed: %s\n",
                path, strerror(-rc));
        return 1;
    }

    return 0;
}
