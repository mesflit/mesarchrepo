#define _GNU_SOURCE
#include "backend.h"
#include "version.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool is_file(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool read_file_str(const char *path, char *buf, size_t buf_sz) {
    if (!path || !*path || buf_sz == 0)
        return false;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    ssize_t n = read(fd, buf, buf_sz - 1);
    close(fd);
    if (n <= 0)
        return false;
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' ||
                     buf[n - 1] == ' '  || buf[n - 1] == '\t')) {
        buf[--n] = '\0';
    }
    return n > 0;
}

static bool check_linuwu_group(void) {
    if (geteuid() == 0)
        return true;

    struct group *gr = getgrnam("linuwu_sense");
    if (!gr)
        return false;

    if (getegid() == gr->gr_gid)
        return true;

    int ngroups = getgroups(0, NULL);
    if (ngroups <= 0)
        return false;

    gid_t *groups = malloc((size_t)ngroups * sizeof(gid_t));
    if (!groups)
        return false;

    bool found = false;
    int n = getgroups(ngroups, groups);
    for (int i = 0; i < n; i++) {
        if (groups[i] == gr->gr_gid) {
            found = true;
            break;
        }
    }
    free(groups);
    return found;
}

static bool detect_enek5130(const char *sysfs_root) {
    char hid_dir[LS_PATH_MAX];
    snprintf(hid_dir, sizeof(hid_dir), "%s/class/hidraw", sysfs_root);
    DIR *d = opendir(hid_dir);
    if (!d)
        return false;

    bool found = false;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.')
            continue;
        char uevent_path[640];
        int plen = snprintf(uevent_path, sizeof(uevent_path), "%s/%s/device/uevent", hid_dir, ent->d_name);
        if (plen <= 0 || (size_t)plen >= sizeof(uevent_path))
            continue;
        char buf[1024];
        int fd = open(uevent_path, O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            continue;
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            buf[n] = '\0';
            if (strstr(buf, "ENEK5130") != NULL ||
                strstr(buf, "0CF2:5130") != NULL ||
                strstr(buf, "0cf2:5130") != NULL) {
                found = true;
                break;
            }
        }
    }
    closedir(d);
    return found;
}

static void probe_feature_file(ls_feat_info_t *info, const char *path) {
    memset(info, 0, sizeof(*info));
    if (!path || !*path || !is_file(path))
        return;
    snprintf(info->path, sizeof(info->path), "%s", path);
    info->exists = true;
    info->readable = (access(path, R_OK) == 0);
    info->writable = (access(path, W_OK) == 0);
}

static void init_demo_state(ls_backend_t *ctx) {
    memset(&ctx->state, 0, sizeof(ctx->state));

    ctx->model = LS_MODEL_PREDATOR;
    snprintf(ctx->platform_base, sizeof(ctx->platform_base), "/sys/demo/acer-wmi");
    snprintf(ctx->sense_dir, sizeof(ctx->sense_dir), "/sys/demo/acer-wmi/predator_sense");

    for (int i = 0; i < LS_FEAT_COUNT; i++) {
        ctx->features[i].exists = true;
        ctx->features[i].readable = true;
        ctx->features[i].writable = true;
        snprintf(ctx->features[i].path, sizeof(ctx->features[i].path),
                 "/sys/demo/%s", ls_feature_to_key((ls_feature_id_t)i));
    }
    ctx->has_profile_choices = true;
    ctx->has_turbo_state = true;
    snprintf(ctx->turbo_state_path, sizeof(ctx->turbo_state_path), "/sys/demo/turbo_state");

    static const char *const demo_profiles[] = {
        "low-power", "quiet", "balanced", "performance", "turbo"
    };
    ctx->state.profile_count = 5;
    for (int i = 0; i < 5; i++) {
        snprintf(ctx->state.profile_choices[i], sizeof(ctx->state.profile_choices[i]),
                 "%s", demo_profiles[i]);
    }
    snprintf(ctx->state.platform_profile, sizeof(ctx->state.platform_profile), "balanced");

    ctx->state.cpu_fan_pct = 0;
    ctx->state.gpu_fan_pct = 0;
    ctx->state.battery_limiter = 1;
    ctx->state.battery_calibration = 0;
    ctx->state.usb_charging = 20;
    ctx->state.lcd_override = 1;
    ctx->state.boot_animation_sound = 1;
    ctx->state.backlight_timeout = 1;

    ctx->state.per_zone.zones[0] = 0x00D4FF;
    ctx->state.per_zone.zones[1] = 0x0099FF;
    ctx->state.per_zone.zones[2] = 0x7A2BFF;
    ctx->state.per_zone.zones[3] = 0xFF2A6D;
    ctx->state.per_zone.brightness = 85;
    ctx->state.rgb_is_per_zone = true;

    ctx->state.four_zone.mode = 3;
    ctx->state.four_zone.speed = 4;
    ctx->state.four_zone.brightness = 85;
    ctx->state.four_zone.direction = 2;
    ctx->state.four_zone.r = 0;
    ctx->state.four_zone.g = 212;
    ctx->state.four_zone.b = 255;

    ctx->state.turbo_state = 0;
}

static void parse_profile_choices(ls_state_t *st, const char *buf) {
    st->profile_count = 0;
    if (!buf)
        return;
    const char *p = buf;
    while (*p && st->profile_count < LS_MAX_PROFILES) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t len = (size_t)(p - start);
        if (len > 0 && len < sizeof(st->profile_choices[0])) {
            memcpy(st->profile_choices[st->profile_count], start, len);
            st->profile_choices[st->profile_count][len] = '\0';
            st->profile_count++;
        }
    }
}

void ls_backend_refresh_state(ls_backend_t *ctx) {
    if (!ctx || ctx->demo_mode)
        return;

    char buf[256];

    /* Platform profile choices & current */
    if (ctx->has_profile_choices && read_file_str(ctx->profile_choices_path, buf, sizeof(buf))) {
        parse_profile_choices(&ctx->state, buf);
    }
    if (ctx->features[LS_FEAT_PLATFORM_PROFILE].readable &&
        read_file_str(ctx->features[LS_FEAT_PLATFORM_PROFILE].path, buf, sizeof(buf)) &&
        ls_validate_platform_profile(buf)) {
        snprintf(ctx->state.platform_profile, sizeof(ctx->state.platform_profile), "%.39s", buf);
    }

    /* Fan speed */
    if (ctx->features[LS_FEAT_FAN_SPEED].readable &&
        read_file_str(ctx->features[LS_FEAT_FAN_SPEED].path, buf, sizeof(buf))) {
        int c = 0, g = 0;
        if (ls_validate_fan_speed(buf, &c, &g)) {
            ctx->state.cpu_fan_pct = c;
            ctx->state.gpu_fan_pct = g;
        }
    }

    /* Boolean toggles */
    int v = 0;
    if (ctx->features[LS_FEAT_BATTERY_LIMITER].readable &&
        read_file_str(ctx->features[LS_FEAT_BATTERY_LIMITER].path, buf, sizeof(buf)) &&
        ls_validate_bool01(buf, &v)) {
        ctx->state.battery_limiter = v;
    }
    if (ctx->features[LS_FEAT_BATTERY_CALIBRATION].readable &&
        read_file_str(ctx->features[LS_FEAT_BATTERY_CALIBRATION].path, buf, sizeof(buf)) &&
        ls_validate_bool01(buf, &v)) {
        ctx->state.battery_calibration = v;
    }
    if (ctx->features[LS_FEAT_USB_CHARGING].readable &&
        read_file_str(ctx->features[LS_FEAT_USB_CHARGING].path, buf, sizeof(buf)) &&
        ls_validate_usb_charging(buf, &v)) {
        ctx->state.usb_charging = v;
    }
    if (ctx->features[LS_FEAT_LCD_OVERRIDE].readable &&
        read_file_str(ctx->features[LS_FEAT_LCD_OVERRIDE].path, buf, sizeof(buf)) &&
        ls_validate_bool01(buf, &v)) {
        ctx->state.lcd_override = v;
    }
    if (ctx->features[LS_FEAT_BOOT_ANIMATION_SOUND].readable &&
        read_file_str(ctx->features[LS_FEAT_BOOT_ANIMATION_SOUND].path, buf, sizeof(buf)) &&
        ls_validate_bool01(buf, &v)) {
        ctx->state.boot_animation_sound = v;
    }
    if (ctx->features[LS_FEAT_BACKLIGHT_TIMEOUT].readable &&
        read_file_str(ctx->features[LS_FEAT_BACKLIGHT_TIMEOUT].path, buf, sizeof(buf)) &&
        ls_validate_bool01(buf, &v)) {
        ctx->state.backlight_timeout = v;
    }

    /* RGB keyboard */
    if (ctx->features[LS_FEAT_FOUR_ZONE_MODE].readable &&
        read_file_str(ctx->features[LS_FEAT_FOUR_ZONE_MODE].path, buf, sizeof(buf))) {
        ls_four_zone_t fz;
        if (ls_validate_four_zone(buf, &fz)) {
            ctx->state.four_zone = fz;
        }
    }
    if (ctx->features[LS_FEAT_PER_ZONE_MODE].readable &&
        read_file_str(ctx->features[LS_FEAT_PER_ZONE_MODE].path, buf, sizeof(buf))) {
        ls_per_zone_t pz;
        if (ls_validate_per_zone(buf, &pz)) {
            ctx->state.per_zone = pz;
        }
    }

    /* Turbo state */
    if (ctx->has_turbo_state) {
        int ts = ls_backend_read_turbo_state(ctx);
        if (ts >= 0)
            ctx->state.turbo_state = ts;
    }
}

void ls_backend_rescan(ls_backend_t *ctx) {
    if (!ctx)
        return;

    char root[128];
    bool demo = ctx->demo_mode;
    snprintf(root, sizeof(root), "%s", ctx->sysfs_root[0] ? ctx->sysfs_root : "/sys");

    memset(ctx, 0, sizeof(*ctx));
    snprintf(ctx->sysfs_root, sizeof(ctx->sysfs_root), "%s", root);
    ctx->demo_mode = demo;

    /* Always inspect real host environment diagnostics */
    char p[LS_PATH_MAX + 64];

    snprintf(p, sizeof(p), "%s/module/linuwu_sense", root);
    ctx->module_loaded = is_dir(p);

    snprintf(p, sizeof(p), "%s/module/acer_wmi", root);
    ctx->acer_wmi_conflict = is_dir(p);

    ctx->in_linuwu_group = check_linuwu_group();
    ctx->has_enek5130 = detect_enek5130(root);

    ls_hwmon_init(&ctx->hwmon, root);

    if (demo) {
        init_demo_state(ctx);
        return;
    }

    /* Locate platform base directory */
    const char *bases[2];
    char b0[LS_PATH_MAX], b1[LS_PATH_MAX];
    snprintf(b0, sizeof(b0), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi", root);
    snprintf(b1, sizeof(b1), "%s/devices/platform/acer-wmi", root);
    bases[0] = b0;
    bases[1] = b1;

    for (int i = 0; i < 2; i++) {
        if (is_dir(bases[i])) {
            snprintf(ctx->platform_base, sizeof(ctx->platform_base), "%s", bases[i]);
            break;
        }
    }

    /* Check predator_sense / nitro_sense directory */
    if (ctx->platform_base[0]) {
        char pred[LS_PATH_MAX], nitro[LS_PATH_MAX];
        int np = snprintf(pred, sizeof(pred), "%s/predator_sense", ctx->platform_base);
        int nn = snprintf(nitro, sizeof(nitro), "%s/nitro_sense", ctx->platform_base);

        if (np > 0 && (size_t)np < sizeof(pred) && is_dir(pred)) {
            ctx->model = LS_MODEL_PREDATOR;
            memcpy(ctx->sense_dir, pred, (size_t)np + 1);
        } else if (nn > 0 && (size_t)nn < sizeof(nitro) && is_dir(nitro)) {
            ctx->model = LS_MODEL_NITRO;
            memcpy(ctx->sense_dir, nitro, (size_t)nn + 1);
        }
    }

    /* Platform profile (ACPI) */
    snprintf(p, sizeof(p), "%s/firmware/acpi/platform_profile", root);
    probe_feature_file(&ctx->features[LS_FEAT_PLATFORM_PROFILE], p);

    int nc = snprintf(p, sizeof(p), "%s/firmware/acpi/platform_profile_choices", root);
    if (nc > 0 && (size_t)nc < sizeof(ctx->profile_choices_path) && is_file(p) && access(p, R_OK) == 0) {
        ctx->has_profile_choices = true;
        memcpy(ctx->profile_choices_path, p, (size_t)nc + 1);
    }

    /* Predator/Nitro sense features */
    if (ctx->sense_dir[0]) {
        static const ls_feature_id_t sense_feats[] = {
            LS_FEAT_FAN_SPEED,
            LS_FEAT_BATTERY_LIMITER,
            LS_FEAT_BATTERY_CALIBRATION,
            LS_FEAT_USB_CHARGING,
            LS_FEAT_LCD_OVERRIDE,
            LS_FEAT_BOOT_ANIMATION_SOUND,
            LS_FEAT_BACKLIGHT_TIMEOUT,
        };
        for (size_t i = 0; i < sizeof(sense_feats) / sizeof(sense_feats[0]); i++) {
            ls_feature_id_t f = sense_feats[i];
            snprintf(p, sizeof(p), "%s/%s", ctx->sense_dir, ls_feature_to_key(f));
            probe_feature_file(&ctx->features[f], p);
        }
    }

    /* Four-zoned keyboard */
    if (ctx->platform_base[0]) {
        snprintf(p, sizeof(p), "%s/four_zoned_kb/four_zone_mode", ctx->platform_base);
        probe_feature_file(&ctx->features[LS_FEAT_FOUR_ZONE_MODE], p);

        snprintf(p, sizeof(p), "%s/four_zoned_kb/per_zone_mode", ctx->platform_base);
        probe_feature_file(&ctx->features[LS_FEAT_PER_ZONE_MODE], p);

        int nt = snprintf(p, sizeof(p), "%s/turbo_sense/turbo_state", ctx->platform_base);
        if (nt > 0 && (size_t)nt < sizeof(ctx->turbo_state_path) && is_file(p) && access(p, R_OK) == 0) {
            ctx->has_turbo_state = true;
            memcpy(ctx->turbo_state_path, p, (size_t)nt + 1);
        }
    }

    /* Sensible default RGB state before reading */
    ctx->state.per_zone.zones[0] = 0x00D4FF;
    ctx->state.per_zone.zones[1] = 0x00D4FF;
    ctx->state.per_zone.zones[2] = 0x00D4FF;
    ctx->state.per_zone.zones[3] = 0x00D4FF;
    ctx->state.per_zone.brightness = 100;
    ctx->state.four_zone.direction = 2;
    ctx->state.four_zone.brightness = 100;
    ctx->state.four_zone.speed = 3;
    ctx->state.four_zone.r = 0;
    ctx->state.four_zone.g = 212;
    ctx->state.four_zone.b = 255;

    ls_backend_refresh_state(ctx);
}

void ls_backend_init(ls_backend_t *ctx, const char *sysfs_root, bool demo_mode) {
    if (!ctx)
        return;
    memset(ctx, 0, sizeof(*ctx));
    snprintf(ctx->sysfs_root, sizeof(ctx->sysfs_root), "%s",
             (sysfs_root && *sysfs_root) ? sysfs_root : "/sys");
    ctx->demo_mode = demo_mode;
    ls_backend_rescan(ctx);
}

void ls_backend_set_demo(ls_backend_t *ctx, bool demo_mode) {
    if (!ctx)
        return;
    ctx->demo_mode = demo_mode;
    ls_backend_rescan(ctx);
}

int ls_backend_read_turbo_state(ls_backend_t *ctx) {
    if (!ctx || !ctx->has_turbo_state)
        return -1;
    if (ctx->demo_mode)
        return ctx->state.turbo_state;
    char buf[16];
    int v = 0;
    if (read_file_str(ctx->turbo_state_path, buf, sizeof(buf)) && ls_validate_bool01(buf, &v)) {
        ctx->state.turbo_state = v;
        return v;
    }
    return -1;
}

void ls_backend_read_telemetry(ls_backend_t *ctx, ls_telemetry_t *out) {
    if (!ctx || !out)
        return;
    if (ctx->demo_mode) {
        ctx->demo_tick++;
        ls_hwmon_sample_demo(out, ctx->state.platform_profile,
                             ctx->state.cpu_fan_pct, ctx->state.gpu_fan_pct,
                             ctx->demo_tick);
        return;
    }
    ls_hwmon_read(&ctx->hwmon, out);
}

void ls_backend_apply_cached(ls_backend_t *ctx, ls_feature_id_t feat, const char *val) {
    if (!ctx || !val)
        return;
    switch (feat) {
    case LS_FEAT_PLATFORM_PROFILE:
        snprintf(ctx->state.platform_profile, sizeof(ctx->state.platform_profile), "%s", val);
        if (ctx->demo_mode) {
            ctx->state.turbo_state = (strcmp(val, "turbo") == 0) ? 1 : 0;
            /* Match driver behavior: switching profile resets fans to auto */
            ctx->state.cpu_fan_pct = 0;
            ctx->state.gpu_fan_pct = 0;
        }
        break;
    case LS_FEAT_FAN_SPEED: {
        int c = 0, g = 0;
        if (ls_validate_fan_speed(val, &c, &g)) {
            ctx->state.cpu_fan_pct = c;
            ctx->state.gpu_fan_pct = g;
        }
        break;
    }
    case LS_FEAT_BATTERY_LIMITER:
        ls_validate_bool01(val, &ctx->state.battery_limiter);
        break;
    case LS_FEAT_BATTERY_CALIBRATION:
        ls_validate_bool01(val, &ctx->state.battery_calibration);
        break;
    case LS_FEAT_USB_CHARGING:
        ls_validate_usb_charging(val, &ctx->state.usb_charging);
        break;
    case LS_FEAT_LCD_OVERRIDE:
        ls_validate_bool01(val, &ctx->state.lcd_override);
        break;
    case LS_FEAT_BOOT_ANIMATION_SOUND:
        ls_validate_bool01(val, &ctx->state.boot_animation_sound);
        break;
    case LS_FEAT_BACKLIGHT_TIMEOUT:
        ls_validate_bool01(val, &ctx->state.backlight_timeout);
        break;
    case LS_FEAT_FOUR_ZONE_MODE:
        if (ls_validate_four_zone(val, &ctx->state.four_zone))
            ctx->state.rgb_is_per_zone = false;
        break;
    case LS_FEAT_PER_ZONE_MODE:
        if (ls_validate_per_zone(val, &ctx->state.per_zone))
            ctx->state.rgb_is_per_zone = true;
        break;
    default:
        break;
    }
}

ls_write_res_t ls_backend_write_direct(ls_backend_t *ctx, ls_feature_id_t feat, const char *val) {
    if (!ctx || feat < 0 || feat >= LS_FEAT_COUNT || !val)
        return LS_WRITE_ERR_INVALID;

    if (!ls_validate_feature_value(feat, val))
        return LS_WRITE_ERR_INVALID;

    if (ctx->demo_mode) {
        ls_backend_apply_cached(ctx, feat, val);
        return LS_WRITE_OK;
    }

    const ls_feat_info_t *fi = &ctx->features[feat];
    if (!fi->exists || !fi->path[0])
        return LS_WRITE_ERR_UNSUPPORTED;

    int fd = open(fi->path, O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        if (errno == EACCES || errno == EPERM)
            return LS_WRITE_NEED_AUTH;
        return LS_WRITE_ERR_IO;
    }

    char buf[128];
    int n = snprintf(buf, sizeof(buf), "%s\n", val);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        close(fd);
        return LS_WRITE_ERR_INVALID;
    }

    ssize_t wr = write(fd, buf, (size_t)n);
    int saved_err = (wr < 0) ? errno : 0;
    if (close(fd) < 0 && saved_err == 0)
        saved_err = errno;

    if (wr < 0) {
        if (saved_err == EACCES || saved_err == EPERM)
            return LS_WRITE_NEED_AUTH;
        return LS_WRITE_ERR_IO;
    }
    if (wr != n)
        return LS_WRITE_ERR_IO;

    ls_backend_apply_cached(ctx, feat, val);
    return LS_WRITE_OK;
}

ls_write_res_t ls_backend_write_sync(ls_backend_t *ctx, ls_feature_id_t feat, const char *val) {
    ls_write_res_t res = ls_backend_write_direct(ctx, feat, val);
    if (res != LS_WRITE_NEED_AUTH)
        return res;

    const char *key = ls_feature_to_key(feat);
    if (!key)
        return LS_WRITE_ERR_INVALID;

    pid_t pid = fork();
    if (pid < 0)
        return LS_WRITE_ERR_IO;

    if (pid == 0) {
        /* Child process: exec pkexec helper */
        execlp("pkexec", "pkexec", LS_HELPER_PATH, key, val, (char *)NULL);
        _exit(127);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return LS_WRITE_ERR_IO;
    }

    if (WIFEXITED(status)) {
        int code = WEXITSTATUS(status);
        if (code == 0) {
            ls_backend_apply_cached(ctx, feat, val);
            return LS_WRITE_OK;
        }
        if (code == 126 || code == 127)
            return LS_WRITE_CANCELLED;
    }
    return LS_WRITE_ERR_IO;
}

bool ls_backend_has_feature(const ls_backend_t *ctx, ls_feature_id_t feat) {
    if (!ctx || feat < 0 || feat >= LS_FEAT_COUNT)
        return false;
    return ctx->demo_mode || ctx->features[feat].exists;
}

const char *ls_backend_model_name(const ls_backend_t *ctx) {
    if (!ctx)
        return "None";
    if (ctx->demo_mode)
        return "Demo (Predator)";
    switch (ctx->model) {
    case LS_MODEL_PREDATOR: return "Predator";
    case LS_MODEL_NITRO:    return "Nitro";
    default:                return "None";
    }
}

void ls_backend_print_status(const ls_backend_t *ctx, FILE *out) {
    if (!ctx || !out)
        return;

    struct utsname uts;
    const char *kernel = (uname(&uts) == 0) ? uts.release : "unknown";

    fprintf(out, "%s v%s\n", LS_APP_NAME, LS_APP_VERSION);
    fprintf(out, "Kernel:           %s\n", kernel);
    fprintf(out, "Mode:             %s\n", ctx->demo_mode ? "Demo" : "Live");
    fprintf(out, "linuwu_sense:     %s\n", ctx->module_loaded ? "loaded" : "not loaded");
    fprintf(out, "acer_wmi:         %s\n", ctx->acer_wmi_conflict ? "CONFLICT (loaded)" : "not loaded");
    fprintf(out, "Model Interface:  %s\n", ls_backend_model_name(ctx));
    fprintf(out, "Group Access:     %s\n", ctx->in_linuwu_group ? "yes (linuwu_sense)" : "no (polkit fallback)");
    fprintf(out, "ENEK5130 HID KB:  %s\n", ctx->has_enek5130 ? "detected" : "not detected");
    fprintf(out, "Acer hwmon:       %s\n", ctx->hwmon.has_acer_hwmon ? ctx->hwmon.acer_hwmon_dir : "not detected");

    if (ls_backend_has_feature(ctx, LS_FEAT_PLATFORM_PROFILE)) {
        fprintf(out, "Thermal Profile:  %s",
                ctx->state.platform_profile[0] ? ctx->state.platform_profile : "unknown");
        if (ctx->state.profile_count > 0) {
            fprintf(out, " [");
            for (int i = 0; i < ctx->state.profile_count; i++) {
                fprintf(out, "%s%s", i ? " " : "", ctx->state.profile_choices[i]);
            }
            fprintf(out, "]");
        }
        fprintf(out, "\n");
    }

    if (ls_backend_has_feature(ctx, LS_FEAT_FAN_SPEED)) {
        fprintf(out, "Fan Speed:        CPU=%d%% GPU=%d%%\n",
                ctx->state.cpu_fan_pct, ctx->state.gpu_fan_pct);
    }

    ls_telemetry_t tel;
    ls_backend_t *mut = (ls_backend_t *)ctx;
    ls_backend_read_telemetry(mut, &tel);
    if (tel.has_cpu_temp || tel.has_gpu_temp || tel.has_cpu_fan || tel.has_battery) {
        fprintf(out, "Telemetry:       ");
        if (tel.has_cpu_temp) fprintf(out, " CPU=%.0fC", tel.cpu_temp_c);
        if (tel.has_gpu_temp) fprintf(out, " GPU=%.0fC", tel.gpu_temp_c);
        if (tel.has_sys_temp) fprintf(out, " SYS=%.0fC", tel.sys_temp_c);
        if (tel.has_cpu_fan)  fprintf(out, " Fan1=%dRPM", tel.cpu_fan_rpm);
        if (tel.has_gpu_fan)  fprintf(out, " Fan2=%dRPM", tel.gpu_fan_rpm);
        if (tel.has_battery)  fprintf(out, " BAT=%d%%(%s)", tel.battery_percent,
                                      tel.battery_status[0] ? tel.battery_status : "?");
        if (tel.has_ac)       fprintf(out, " AC=%s", tel.ac_online ? "online" : "offline");
        fprintf(out, "\n");
    }

    fprintf(out, "Features:\n");
    for (int i = 0; i < LS_FEAT_COUNT; i++) {
        const ls_feat_info_t *fi = &ctx->features[i];
        fprintf(out, "  %-22s %s\n", ls_feature_to_key((ls_feature_id_t)i),
                !fi->exists ? "unavailable" : (fi->writable ? "rw" : "ro"));
    }
}
