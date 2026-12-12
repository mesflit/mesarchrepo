#define _GNU_SOURCE
#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool mkdir_p(const char *dir) {
    if (!dir || !*dir)
        return false;
    char tmp[512];
    int n = snprintf(tmp, sizeof(tmp), "%s", dir);
    if (n <= 0 || (size_t)n >= sizeof(tmp))
        return false;

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return false;
            *p = '/';
        }
    }
    return (mkdir(tmp, 0755) == 0 || errno == EEXIST);
}

bool ls_config_default_dir(char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return false;
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) {
        int n = snprintf(out, out_sz, "%s", xdg);
        return n > 0 && (size_t)n < out_sz;
    }
    const char *home = getenv("HOME");
    if (home && *home) {
        int n = snprintf(out, out_sz, "%s/.config", home);
        return n > 0 && (size_t)n < out_sz;
    }
    return false;
}

static bool resolve_base(const char *config_base, char *out, size_t out_sz) {
    if (config_base && *config_base) {
        int n = snprintf(out, out_sz, "%s", config_base);
        return n > 0 && (size_t)n < out_sz;
    }
    return ls_config_default_dir(out, out_sz);
}

void ls_config_defaults(ls_config_t *cfg) {
    if (!cfg)
        return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->cpu_fan_pct = 0;
    cfg->gpu_fan_pct = 0;
    cfg->rgb_is_per_zone = true;
    cfg->per_zone.zones[0] = 0x00D4FF;
    cfg->per_zone.zones[1] = 0x00D4FF;
    cfg->per_zone.zones[2] = 0x00D4FF;
    cfg->per_zone.zones[3] = 0x00D4FF;
    cfg->per_zone.brightness = 100;
    cfg->four_zone.mode = 0;
    cfg->four_zone.speed = 3;
    cfg->four_zone.brightness = 100;
    cfg->four_zone.direction = 2;
    cfg->four_zone.r = 0;
    cfg->four_zone.g = 212;
    cfg->four_zone.b = 255;

    cfg->battery_limiter = -1;
    cfg->usb_charging = -1;
    cfg->lcd_override = -1;
    cfg->boot_animation_sound = -1;
    cfg->backlight_timeout = -1;
}

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

bool ls_config_load(ls_config_t *cfg, const char *config_base) {
    if (!cfg)
        return false;
    ls_config_defaults(cfg);

    char base[320];
    if (!resolve_base(config_base, base, sizeof(base)))
        return false;

    char path[384];
    snprintf(path, sizeof(path), "%s/linuwu-sense-gui/config.ini", base);

    FILE *fp = fopen(path, "r");
    if (!fp)
        return false;

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';' || *s == '[')
            continue;
        char *eq = strchr(s, '=');
        if (!eq)
            continue;
        *eq = '\0';
        char *key = trim(s);
        char *val = trim(eq + 1);

        if (strcmp(key, "language") == 0) {
            snprintf(cfg->lang, sizeof(cfg->lang), "%s", val);
        } else if (strcmp(key, "restore_on_login") == 0) {
            cfg->restore_on_login = (strcmp(val, "1") == 0 || strcmp(val, "true") == 0);
        } else if (strcmp(key, "has_saved_profile") == 0) {
            cfg->has_saved_profile = (strcmp(val, "1") == 0 || strcmp(val, "true") == 0);
        } else if (strcmp(key, "platform_profile") == 0) {
            if (ls_validate_platform_profile(val))
                snprintf(cfg->platform_profile, sizeof(cfg->platform_profile), "%s", val);
        } else if (strcmp(key, "fan_speed") == 0) {
            ls_validate_fan_speed(val, &cfg->cpu_fan_pct, &cfg->gpu_fan_pct);
        } else if (strcmp(key, "rgb_mode") == 0) {
            cfg->rgb_is_per_zone = (strcmp(val, "per_zone") == 0);
        } else if (strcmp(key, "per_zone_mode") == 0) {
            ls_validate_per_zone(val, &cfg->per_zone);
        } else if (strcmp(key, "four_zone_mode") == 0) {
            ls_validate_four_zone(val, &cfg->four_zone);
        } else if (strcmp(key, "battery_limiter") == 0) {
            ls_validate_bool01(val, &cfg->battery_limiter);
        } else if (strcmp(key, "usb_charging") == 0) {
            ls_validate_usb_charging(val, &cfg->usb_charging);
        } else if (strcmp(key, "lcd_override") == 0) {
            ls_validate_bool01(val, &cfg->lcd_override);
        } else if (strcmp(key, "boot_animation_sound") == 0) {
            ls_validate_bool01(val, &cfg->boot_animation_sound);
        } else if (strcmp(key, "backlight_timeout") == 0) {
            ls_validate_bool01(val, &cfg->backlight_timeout);
        }
    }

    fclose(fp);
    return true;
}

bool ls_config_save(const ls_config_t *cfg, const char *config_base) {
    if (!cfg)
        return false;

    char base[320];
    if (!resolve_base(config_base, base, sizeof(base)))
        return false;

    char dir[360];
    snprintf(dir, sizeof(dir), "%s/linuwu-sense-gui", base);
    if (!mkdir_p(dir))
        return false;

    char path[400];
    snprintf(path, sizeof(path), "%s/config.ini", dir);

    FILE *fp = fopen(path, "w");
    if (!fp)
        return false;

    fprintf(fp, "# Linuwu Sense Control configuration\n\n");
    fprintf(fp, "[general]\n");
    fprintf(fp, "language=%s\n", cfg->lang[0] ? cfg->lang : ls_i18n_lang_code(ls_i18n_get_lang()));
    fprintf(fp, "restore_on_login=%d\n", cfg->restore_on_login ? 1 : 0);
    fprintf(fp, "has_saved_profile=%d\n\n", cfg->has_saved_profile ? 1 : 0);

    fprintf(fp, "[thermal]\n");
    if (cfg->platform_profile[0])
        fprintf(fp, "platform_profile=%s\n", cfg->platform_profile);
    fprintf(fp, "fan_speed=%d,%d\n\n", cfg->cpu_fan_pct, cfg->gpu_fan_pct);

    fprintf(fp, "[rgb]\n");
    fprintf(fp, "rgb_mode=%s\n", cfg->rgb_is_per_zone ? "per_zone" : "four_zone");
    fprintf(fp, "per_zone_mode=%06x,%06x,%06x,%06x,%d\n",
            cfg->per_zone.zones[0] & 0xFFFFFFu,
            cfg->per_zone.zones[1] & 0xFFFFFFu,
            cfg->per_zone.zones[2] & 0xFFFFFFu,
            cfg->per_zone.zones[3] & 0xFFFFFFu,
            cfg->per_zone.brightness);
    int dir_val = cfg->four_zone.direction;
    if ((cfg->four_zone.mode == 3 || cfg->four_zone.mode == 4) && dir_val == 0)
        dir_val = 2;
    fprintf(fp, "four_zone_mode=%d,%d,%d,%d,%d,%d,%d\n\n",
            cfg->four_zone.mode,
            cfg->four_zone.speed,
            cfg->four_zone.brightness,
            dir_val,
            cfg->four_zone.r,
            cfg->four_zone.g,
            cfg->four_zone.b);

    fprintf(fp, "[hardware]\n");
    if (cfg->battery_limiter >= 0)
        fprintf(fp, "battery_limiter=%d\n", cfg->battery_limiter);
    if (cfg->usb_charging >= 0)
        fprintf(fp, "usb_charging=%d\n", cfg->usb_charging);
    if (cfg->lcd_override >= 0)
        fprintf(fp, "lcd_override=%d\n", cfg->lcd_override);
    if (cfg->boot_animation_sound >= 0)
        fprintf(fp, "boot_animation_sound=%d\n", cfg->boot_animation_sound);
    if (cfg->backlight_timeout >= 0)
        fprintf(fp, "backlight_timeout=%d\n", cfg->backlight_timeout);

    bool ok = (ferror(fp) == 0);
    if (fclose(fp) != 0)
        ok = false;
    return ok;
}

void ls_config_capture_from_backend(ls_config_t *cfg, const ls_backend_t *backend) {
    if (!cfg || !backend)
        return;

    cfg->has_saved_profile = true;
    snprintf(cfg->lang, sizeof(cfg->lang), "%s", ls_i18n_lang_code(ls_i18n_get_lang()));

    if (ls_backend_has_feature(backend, LS_FEAT_PLATFORM_PROFILE) &&
        backend->state.platform_profile[0]) {
        snprintf(cfg->platform_profile, sizeof(cfg->platform_profile),
                 "%s", backend->state.platform_profile);
    }

    if (ls_backend_has_feature(backend, LS_FEAT_FAN_SPEED)) {
        cfg->cpu_fan_pct = backend->state.cpu_fan_pct;
        cfg->gpu_fan_pct = backend->state.gpu_fan_pct;
    }

    cfg->rgb_is_per_zone = backend->state.rgb_is_per_zone;
    cfg->per_zone = backend->state.per_zone;
    cfg->four_zone = backend->state.four_zone;

    cfg->battery_limiter = ls_backend_has_feature(backend, LS_FEAT_BATTERY_LIMITER)
        ? backend->state.battery_limiter : -1;
    cfg->usb_charging = ls_backend_has_feature(backend, LS_FEAT_USB_CHARGING)
        ? backend->state.usb_charging : -1;
    cfg->lcd_override = ls_backend_has_feature(backend, LS_FEAT_LCD_OVERRIDE)
        ? backend->state.lcd_override : -1;
    cfg->boot_animation_sound = ls_backend_has_feature(backend, LS_FEAT_BOOT_ANIMATION_SOUND)
        ? backend->state.boot_animation_sound : -1;
    cfg->backlight_timeout = ls_backend_has_feature(backend, LS_FEAT_BACKLIGHT_TIMEOUT)
        ? backend->state.backlight_timeout : -1;
}

int ls_config_apply_saved(const ls_config_t *cfg, ls_backend_t *backend) {
    if (!cfg || !backend || !cfg->has_saved_profile)
        return 0;

    int failures = 0;
    char val[64];

    /* 1. Thermal profile first (driver resets fans to auto when switching profile) */
    if (cfg->platform_profile[0] && ls_backend_has_feature(backend, LS_FEAT_PLATFORM_PROFILE)) {
        if (ls_backend_write_sync(backend, LS_FEAT_PLATFORM_PROFILE, cfg->platform_profile) != LS_WRITE_OK)
            failures++;
    }

    /* 2. Fan speeds */
    if (ls_backend_has_feature(backend, LS_FEAT_FAN_SPEED)) {
        snprintf(val, sizeof(val), "%d,%d", cfg->cpu_fan_pct, cfg->gpu_fan_pct);
        if (ls_backend_write_sync(backend, LS_FEAT_FAN_SPEED, val) != LS_WRITE_OK)
            failures++;
    }

    /* 3. RGB */
    if (cfg->rgb_is_per_zone && ls_backend_has_feature(backend, LS_FEAT_PER_ZONE_MODE)) {
        snprintf(val, sizeof(val), "%06x,%06x,%06x,%06x,%d",
                 cfg->per_zone.zones[0] & 0xFFFFFFu,
                 cfg->per_zone.zones[1] & 0xFFFFFFu,
                 cfg->per_zone.zones[2] & 0xFFFFFFu,
                 cfg->per_zone.zones[3] & 0xFFFFFFu,
                 cfg->per_zone.brightness);
        if (ls_backend_write_sync(backend, LS_FEAT_PER_ZONE_MODE, val) != LS_WRITE_OK)
            failures++;
    } else if (!cfg->rgb_is_per_zone && ls_backend_has_feature(backend, LS_FEAT_FOUR_ZONE_MODE)) {
        int dir_val = cfg->four_zone.direction;
        if ((cfg->four_zone.mode == 3 || cfg->four_zone.mode == 4) && dir_val == 0)
            dir_val = 2;
        snprintf(val, sizeof(val), "%d,%d,%d,%d,%d,%d,%d",
                 cfg->four_zone.mode,
                 cfg->four_zone.speed,
                 cfg->four_zone.brightness,
                 dir_val,
                 cfg->four_zone.r,
                 cfg->four_zone.g,
                 cfg->four_zone.b);
        if (ls_backend_write_sync(backend, LS_FEAT_FOUR_ZONE_MODE, val) != LS_WRITE_OK)
            failures++;
    }

    /* 4. Hardware toggles (never auto-trigger battery_calibration!) */
    if (cfg->battery_limiter >= 0 && ls_backend_has_feature(backend, LS_FEAT_BATTERY_LIMITER)) {
        snprintf(val, sizeof(val), "%d", cfg->battery_limiter);
        if (ls_backend_write_sync(backend, LS_FEAT_BATTERY_LIMITER, val) != LS_WRITE_OK)
            failures++;
    }
    if (cfg->usb_charging >= 0 && ls_backend_has_feature(backend, LS_FEAT_USB_CHARGING)) {
        snprintf(val, sizeof(val), "%d", cfg->usb_charging);
        if (ls_backend_write_sync(backend, LS_FEAT_USB_CHARGING, val) != LS_WRITE_OK)
            failures++;
    }
    if (cfg->lcd_override >= 0 && ls_backend_has_feature(backend, LS_FEAT_LCD_OVERRIDE)) {
        snprintf(val, sizeof(val), "%d", cfg->lcd_override);
        if (ls_backend_write_sync(backend, LS_FEAT_LCD_OVERRIDE, val) != LS_WRITE_OK)
            failures++;
    }
    if (cfg->boot_animation_sound >= 0 && ls_backend_has_feature(backend, LS_FEAT_BOOT_ANIMATION_SOUND)) {
        snprintf(val, sizeof(val), "%d", cfg->boot_animation_sound);
        if (ls_backend_write_sync(backend, LS_FEAT_BOOT_ANIMATION_SOUND, val) != LS_WRITE_OK)
            failures++;
    }
    if (cfg->backlight_timeout >= 0 && ls_backend_has_feature(backend, LS_FEAT_BACKLIGHT_TIMEOUT)) {
        snprintf(val, sizeof(val), "%d", cfg->backlight_timeout);
        if (ls_backend_write_sync(backend, LS_FEAT_BACKLIGHT_TIMEOUT, val) != LS_WRITE_OK)
            failures++;
    }

    return failures;
}

static bool autostart_path(const char *config_base, char *out, size_t out_sz) {
    char base[320];
    if (!resolve_base(config_base, base, sizeof(base)))
        return false;
    int n = snprintf(out, out_sz, "%s/autostart/linuwu-sense-gui-restore.desktop", base);
    return n > 0 && (size_t)n < out_sz;
}

bool ls_config_is_autostart_enabled(const char *config_base) {
    char path[400];
    if (!autostart_path(config_base, path, sizeof(path)))
        return false;
    return access(path, F_OK) == 0;
}

bool ls_config_set_autostart(bool enabled, const char *config_base) {
    char base[320];
    if (!resolve_base(config_base, base, sizeof(base)))
        return false;

    char path[400];
    if (!autostart_path(config_base, path, sizeof(path)))
        return false;

    if (!enabled) {
        if (unlink(path) == 0 || errno == ENOENT)
            return true;
        return false;
    }

    char dir[360];
    snprintf(dir, sizeof(dir), "%s/autostart", base);
    if (!mkdir_p(dir))
        return false;

    FILE *fp = fopen(path, "w");
    if (!fp)
        return false;

    fprintf(fp,
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Linuwu Sense Profile Restore\n"
            "Comment=Restore saved Acer Predator/Nitro hardware profile\n"
            "Exec=linuwu-sense-gui --apply-saved\n"
            "Terminal=false\n"
            "NoDisplay=true\n"
            "X-GNOME-Autostart-enabled=true\n");

    bool ok = (ferror(fp) == 0);
    if (fclose(fp) != 0)
        ok = false;
    return ok;
}
