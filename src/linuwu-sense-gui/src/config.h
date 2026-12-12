#ifndef LINUWU_SENSE_CONFIG_H
#define LINUWU_SENSE_CONFIG_H

#include "backend.h"
#include "i18n.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char lang[8];           /* "en", "tr", or "" (auto) */
    bool restore_on_login;
    bool has_saved_profile;

    char platform_profile[40];
    int cpu_fan_pct;
    int gpu_fan_pct;

    bool rgb_is_per_zone;
    ls_per_zone_t per_zone;
    ls_four_zone_t four_zone;

    int battery_limiter;      /* -1 = unset, 0/1 */
    int usb_charging;         /* -1 = unset, 0/10/20/30 */
    int lcd_override;         /* -1 = unset, 0/1 */
    int boot_animation_sound; /* -1 = unset, 0/1 */
    int backlight_timeout;    /* -1 = unset, 0/1 */
} ls_config_t;

/* Resolve default config directory (XDG_CONFIG_HOME or ~/.config). */
bool ls_config_default_dir(char *out, size_t out_sz);

/* Initialize config struct with sensible defaults. */
void ls_config_defaults(ls_config_t *cfg);

/* Load config.ini (config_base may be NULL for default ~/.config). Returns true if file existed and parsed. */
bool ls_config_load(ls_config_t *cfg, const char *config_base);

/* Save config.ini (config_base may be NULL for default ~/.config). */
bool ls_config_save(const ls_config_t *cfg, const char *config_base);

/* Copy current hardware state from backend into config struct (marks has_saved_profile = true). */
void ls_config_capture_from_backend(ls_config_t *cfg, const ls_backend_t *backend);

/* Apply saved settings from cfg to backend. Returns count of failed writes (0 = all applied or skipped). */
int ls_config_apply_saved(const ls_config_t *cfg, ls_backend_t *backend);

/* Manage ~/.config/autostart/linuwu-sense-gui-restore.desktop */
bool ls_config_is_autostart_enabled(const char *config_base);
bool ls_config_set_autostart(bool enabled, const char *config_base);

#endif /* LINUWU_SENSE_CONFIG_H */
