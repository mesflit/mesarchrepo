#include "validate.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static const char *const FEATURE_KEYS[LS_FEAT_COUNT] = {
    [LS_FEAT_PLATFORM_PROFILE]     = "platform_profile",
    [LS_FEAT_FAN_SPEED]            = "fan_speed",
    [LS_FEAT_BATTERY_LIMITER]      = "battery_limiter",
    [LS_FEAT_BATTERY_CALIBRATION]  = "battery_calibration",
    [LS_FEAT_USB_CHARGING]         = "usb_charging",
    [LS_FEAT_LCD_OVERRIDE]         = "lcd_override",
    [LS_FEAT_BOOT_ANIMATION_SOUND] = "boot_animation_sound",
    [LS_FEAT_BACKLIGHT_TIMEOUT]    = "backlight_timeout",
    [LS_FEAT_FOUR_ZONE_MODE]       = "four_zone_mode",
    [LS_FEAT_PER_ZONE_MODE]        = "per_zone_mode",
};

ls_feature_id_t ls_feature_from_key(const char *key) {
    if (!key || !*key)
        return LS_FEAT_UNKNOWN;
    for (int i = 0; i < LS_FEAT_COUNT; i++) {
        if (strcmp(key, FEATURE_KEYS[i]) == 0)
            return (ls_feature_id_t)i;
    }
    return LS_FEAT_UNKNOWN;
}

const char *ls_feature_to_key(ls_feature_id_t feat) {
    if (feat < 0 || feat >= LS_FEAT_COUNT)
        return NULL;
    return FEATURE_KEYS[feat];
}

/* Parse a strictly non-negative decimal integer in [min_val, max_val] from token [s, end). */
static bool parse_strict_int(const char *s, size_t len, int min_val, int max_val, int *out) {
    if (!s || len == 0 || len > 10)
        return false;
    long v = 0;
    for (size_t i = 0; i < len; i++) {
        if (!isdigit((unsigned char)s[i]))
            return false;
        v = v * 10 + (s[i] - '0');
        if (v > max_val)
            return false;
    }
    if (v < min_val || v > max_val)
        return false;
    if (out)
        *out = (int)v;
    return true;
}

/* Parse exactly 6 hex characters into 24-bit RGB value. */
static bool parse_hex6(const char *s, size_t len, uint32_t *out) {
    if (!s || len != 6)
        return false;
    uint32_t v = 0;
    for (size_t i = 0; i < 6; i++) {
        unsigned char c = (unsigned char)s[i];
        uint32_t nibble;
        if (c >= '0' && c <= '9')
            nibble = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nibble = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nibble = (uint32_t)(c - 'A' + 10);
        else
            return false;
        v = (v << 4) | nibble;
    }
    if (out)
        *out = v;
    return true;
}

bool ls_validate_platform_profile(const char *val) {
    if (!val)
        return false;
    size_t len = strlen(val);
    if (len == 0 || len > 32)
        return false;
    /* Must start and end with alphanumeric, only lowercase/uppercase alphanumeric and '-' */
    if (!isalnum((unsigned char)val[0]) || !isalnum((unsigned char)val[len - 1]))
        return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)val[i];
        if (!isalnum(c) && c != '-')
            return false;
    }
    return true;
}

bool ls_validate_fan_speed(const char *val, int *cpu_out, int *gpu_out) {
    if (!val)
        return false;
    const char *comma = strchr(val, ',');
    if (!comma)
        return false;
    /* Reject second comma */
    if (strchr(comma + 1, ',') != NULL)
        return false;

    int cpu = 0, gpu = 0;
    if (!parse_strict_int(val, (size_t)(comma - val), 0, 100, &cpu))
        return false;
    if (!parse_strict_int(comma + 1, strlen(comma + 1), 0, 100, &gpu))
        return false;

    if (cpu_out) *cpu_out = cpu;
    if (gpu_out) *gpu_out = gpu;
    return true;
}

bool ls_validate_bool01(const char *val, int *out) {
    if (!val)
        return false;
    if (strcmp(val, "0") == 0) {
        if (out) *out = 0;
        return true;
    }
    if (strcmp(val, "1") == 0) {
        if (out) *out = 1;
        return true;
    }
    return false;
}

bool ls_validate_usb_charging(const char *val, int *out) {
    if (!val)
        return false;
    int v = -1;
    if (strcmp(val, "0") == 0)       v = 0;
    else if (strcmp(val, "10") == 0) v = 10;
    else if (strcmp(val, "20") == 0) v = 20;
    else if (strcmp(val, "30") == 0) v = 30;
    else return false;

    if (out) *out = v;
    return true;
}

bool ls_validate_four_zone(const char *val, ls_four_zone_t *out) {
    if (!val)
        return false;
    const char *p = val;
    const char *tokens[7];
    size_t lens[7];

    for (int i = 0; i < 7; i++) {
        tokens[i] = p;
        const char *c = strchr(p, ',');
        if (i < 6) {
            if (!c)
                return false;
            lens[i] = (size_t)(c - p);
            p = c + 1;
        } else {
            if (c != NULL)
                return false;
            lens[i] = strlen(p);
        }
    }

    ls_four_zone_t fz = {0};
    if (!parse_strict_int(tokens[0], lens[0], 0, 7, &fz.mode))
        return false;
    if (!parse_strict_int(tokens[1], lens[1], 0, 9, &fz.speed))
        return false;
    if (!parse_strict_int(tokens[2], lens[2], 0, 100, &fz.brightness))
        return false;
    if (!parse_strict_int(tokens[3], lens[3], 0, 2, &fz.direction))
        return false;
    if ((fz.mode == 3 || fz.mode == 4) && fz.direction == 0)
        return false;
    if (!parse_strict_int(tokens[4], lens[4], 0, 255, &fz.r))
        return false;
    if (!parse_strict_int(tokens[5], lens[5], 0, 255, &fz.g))
        return false;
    if (!parse_strict_int(tokens[6], lens[6], 0, 255, &fz.b))
        return false;

    if (out)
        *out = fz;
    return true;
}

bool ls_validate_per_zone(const char *val, ls_per_zone_t *out) {
    if (!val)
        return false;
    const char *p = val;
    const char *tokens[5];
    size_t lens[5];

    for (int i = 0; i < 5; i++) {
        tokens[i] = p;
        const char *c = strchr(p, ',');
        if (i < 4) {
            if (!c)
                return false;
            lens[i] = (size_t)(c - p);
            p = c + 1;
        } else {
            if (c != NULL)
                return false;
            lens[i] = strlen(p);
        }
    }

    ls_per_zone_t pz = {0};
    for (int i = 0; i < 4; i++) {
        if (!parse_hex6(tokens[i], lens[i], &pz.zones[i]))
            return false;
    }
    if (!parse_strict_int(tokens[4], lens[4], 0, 100, &pz.brightness))
        return false;

    if (out)
        *out = pz;
    return true;
}

bool ls_validate_feature_value(ls_feature_id_t feat, const char *val) {
    switch (feat) {
    case LS_FEAT_PLATFORM_PROFILE:
        return ls_validate_platform_profile(val);
    case LS_FEAT_FAN_SPEED:
        return ls_validate_fan_speed(val, NULL, NULL);
    case LS_FEAT_BATTERY_LIMITER:
    case LS_FEAT_BATTERY_CALIBRATION:
    case LS_FEAT_LCD_OVERRIDE:
    case LS_FEAT_BOOT_ANIMATION_SOUND:
    case LS_FEAT_BACKLIGHT_TIMEOUT:
        return ls_validate_bool01(val, NULL);
    case LS_FEAT_USB_CHARGING:
        return ls_validate_usb_charging(val, NULL);
    case LS_FEAT_FOUR_ZONE_MODE:
        return ls_validate_four_zone(val, NULL);
    case LS_FEAT_PER_ZONE_MODE:
        return ls_validate_per_zone(val, NULL);
    default:
        return false;
    }
}
