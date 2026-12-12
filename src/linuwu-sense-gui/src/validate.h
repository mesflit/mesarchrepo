#ifndef LINUWU_SENSE_VALIDATE_H
#define LINUWU_SENSE_VALIDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LS_FEAT_UNKNOWN = -1,
    LS_FEAT_PLATFORM_PROFILE = 0,
    LS_FEAT_FAN_SPEED,
    LS_FEAT_BATTERY_LIMITER,
    LS_FEAT_BATTERY_CALIBRATION,
    LS_FEAT_USB_CHARGING,
    LS_FEAT_LCD_OVERRIDE,
    LS_FEAT_BOOT_ANIMATION_SOUND,
    LS_FEAT_BACKLIGHT_TIMEOUT,
    LS_FEAT_FOUR_ZONE_MODE,
    LS_FEAT_PER_ZONE_MODE,
    LS_FEAT_COUNT
} ls_feature_id_t;

typedef struct {
    int mode;       /* 0..7 */
    int speed;      /* 0..9 */
    int brightness; /* 0..100 */
    int direction;  /* 0..2 (1..2 required for mode 3,4) */
    int r;          /* 0..255 */
    int g;          /* 0..255 */
    int b;          /* 0..255 */
} ls_four_zone_t;

typedef struct {
    uint32_t zones[4]; /* 0xRRGGBB each */
    int brightness;    /* 0..100 */
} ls_per_zone_t;

/* Map feature key string to enum (returns LS_FEAT_UNKNOWN if invalid). */
ls_feature_id_t ls_feature_from_key(const char *key);

/* Map feature enum to canonical key string (NULL if invalid). */
const char *ls_feature_to_key(ls_feature_id_t feat);

/* Strict validation for each feature's value string. */
bool ls_validate_platform_profile(const char *val);
bool ls_validate_fan_speed(const char *val, int *cpu_out, int *gpu_out);
bool ls_validate_bool01(const char *val, int *out);
bool ls_validate_usb_charging(const char *val, int *out);
bool ls_validate_four_zone(const char *val, ls_four_zone_t *out);
bool ls_validate_per_zone(const char *val, ls_per_zone_t *out);

/* Unified validator dispatching by feature ID. */
bool ls_validate_feature_value(ls_feature_id_t feat, const char *val);

#endif /* LINUWU_SENSE_VALIDATE_H */
