#ifndef LINUWU_SENSE_BACKEND_H
#define LINUWU_SENSE_BACKEND_H

#include "hwmon.h"
#include "validate.h"

#include <stdbool.h>
#include <stdio.h>

#define LS_MAX_PROFILES 16
#define LS_PATH_MAX     320

typedef enum {
    LS_MODEL_NONE = 0,
    LS_MODEL_PREDATOR,
    LS_MODEL_NITRO
} ls_model_t;

typedef enum {
    LS_WRITE_OK = 0,
    LS_WRITE_NEED_AUTH,
    LS_WRITE_CANCELLED,
    LS_WRITE_ERR_INVALID,
    LS_WRITE_ERR_UNSUPPORTED,
    LS_WRITE_ERR_IO
} ls_write_res_t;

typedef struct {
    bool exists;
    bool readable;
    bool writable;
    char path[LS_PATH_MAX];
} ls_feat_info_t;

typedef struct {
    char platform_profile[40];
    int profile_count;
    char profile_choices[LS_MAX_PROFILES][40];

    int cpu_fan_pct;
    int gpu_fan_pct;

    int battery_limiter;
    int battery_calibration;
    int usb_charging;
    int lcd_override;
    int boot_animation_sound;
    int backlight_timeout;

    ls_four_zone_t four_zone;
    ls_per_zone_t per_zone;
    bool rgb_is_per_zone;

    int turbo_state;
} ls_state_t;

typedef struct {
    char sysfs_root[128];
    bool demo_mode;

    bool module_loaded;
    bool acer_wmi_conflict;
    bool in_linuwu_group;
    bool has_enek5130;

    ls_model_t model;
    char platform_base[LS_PATH_MAX];
    char sense_dir[LS_PATH_MAX];

    bool has_profile_choices;
    char profile_choices_path[LS_PATH_MAX];

    bool has_turbo_state;
    char turbo_state_path[LS_PATH_MAX];

    ls_feat_info_t features[LS_FEAT_COUNT];

    ls_hwmon_ctx_t hwmon;
    ls_state_t state;
    unsigned int demo_tick;
} ls_backend_t;

/* Initialize backend (sysfs_root may be NULL for "/sys"). Runs hardware detection & reads initial state. */
void ls_backend_init(ls_backend_t *ctx, const char *sysfs_root, bool demo_mode);

/* Re-run hardware detection and state read (preserves sysfs_root and demo_mode). */
void ls_backend_rescan(ls_backend_t *ctx);

/* Toggle demo mode on/off and re-initialize state accordingly. */
void ls_backend_set_demo(ls_backend_t *ctx, bool demo_mode);

/* Read all current sysfs feature states into ctx->state. */
void ls_backend_refresh_state(ls_backend_t *ctx);

/* Read current turbo_state (0 or 1, or -1 on error). */
int ls_backend_read_turbo_state(ls_backend_t *ctx);

/* Read current telemetry (real hwmon or simulated demo telemetry). */
void ls_backend_read_telemetry(ls_backend_t *ctx, ls_telemetry_t *out);

/* Attempt direct write to sysfs (instant, no subprocess). Returns LS_WRITE_NEED_AUTH on EACCES/EPERM. */
ls_write_res_t ls_backend_write_direct(ls_backend_t *ctx, ls_feature_id_t feat, const char *val);

/* Synchronous write with automatic pkexec fallback on EACCES/EPERM. */
ls_write_res_t ls_backend_write_sync(ls_backend_t *ctx, ls_feature_id_t feat, const char *val);

/* Update cached ctx->state after an external/async write (e.g. async pkexec) succeeded. */
void ls_backend_apply_cached(ls_backend_t *ctx, ls_feature_id_t feat, const char *val);

/* Convenience check: is a feature available (in real hardware or demo mode)? */
bool ls_backend_has_feature(const ls_backend_t *ctx, ls_feature_id_t feat);

/* Human-readable model name ("Predator", "Nitro", "Demo (Predator)", "None"). */
const char *ls_backend_model_name(const ls_backend_t *ctx);

/* Print concise hardware/driver status summary (for CLI --status). */
void ls_backend_print_status(const ls_backend_t *ctx, FILE *out);

#endif /* LINUWU_SENSE_BACKEND_H */
