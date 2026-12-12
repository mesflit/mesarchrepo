#ifndef LINUWU_SENSE_HWMON_H
#define LINUWU_SENSE_HWMON_H

#include <stdbool.h>

typedef struct {
    bool has_acer_hwmon;
    char acer_hwmon_dir[256];

    bool has_fallback_cpu;
    char fallback_cpu_path[256];

    bool has_fallback_gpu;
    char fallback_gpu_path[256];

    bool has_ac;
    char ac_online_path[256];

    bool has_battery;
    char bat_dir[256];
} ls_hwmon_ctx_t;

typedef struct {
    bool has_cpu_temp;
    double cpu_temp_c;

    bool has_gpu_temp;
    double gpu_temp_c;

    bool has_sys_temp;
    double sys_temp_c;

    bool has_cpu_fan;
    int cpu_fan_rpm;

    bool has_gpu_fan;
    int gpu_fan_rpm;

    bool has_ac;
    bool ac_online;

    bool has_battery;
    int battery_percent;
    char battery_status[32];

    bool has_power_w;
    double power_watts;
} ls_telemetry_t;

/* Scan sysfs for hwmon sensors and power supplies (sysfs_root may be NULL for "/sys"). */
void ls_hwmon_init(ls_hwmon_ctx_t *ctx, const char *sysfs_root);

/* Read a fresh telemetry snapshot using pure open/read syscalls. */
void ls_hwmon_read(const ls_hwmon_ctx_t *ctx, ls_telemetry_t *out);

/* Generate realistic simulated telemetry for Demo Mode. */
void ls_hwmon_sample_demo(ls_telemetry_t *out, const char *profile, int cpu_fan_pct, int gpu_fan_pct, unsigned int tick);

#endif /* LINUWU_SENSE_HWMON_H */
