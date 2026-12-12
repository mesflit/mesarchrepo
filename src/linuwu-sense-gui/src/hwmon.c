#define _GNU_SOURCE
#include "hwmon.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool read_small_file(const char *path, char *buf, size_t buf_sz) {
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
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ' || buf[n - 1] == '\t')) {
        buf[--n] = '\0';
    }
    return n > 0;
}

static bool read_long_file(const char *path, long *out) {
    char buf[64];
    if (!read_small_file(path, buf, sizeof(buf)))
        return false;
    char *end = NULL;
    long v = strtol(buf, &end, 10);
    if (end == buf || *end != '\0')
        return false;
    if (out)
        *out = v;
    return true;
}

static bool path_readable(const char *path) {
    return access(path, R_OK) == 0;
}

static bool find_temp_input_in_dir(const char *dir, char *out, size_t out_sz) {
    for (int i = 1; i <= 4; i++) {
        int n = snprintf(out, out_sz, "%s/temp%d_input", dir, i);
        if (n > 0 && (size_t)n < out_sz && path_readable(out))
            return true;
    }
    return false;
}

void ls_hwmon_init(ls_hwmon_ctx_t *ctx, const char *sysfs_root) {
    if (!ctx)
        return;
    memset(ctx, 0, sizeof(*ctx));
    const char *root = (sysfs_root && *sysfs_root) ? sysfs_root : "/sys";

    /* 1. Scan <root>/class/hwmon */
    char hwmon_base[256];
    snprintf(hwmon_base, sizeof(hwmon_base), "%s/class/hwmon", root);
    DIR *d = opendir(hwmon_base);
    if (d) {
        int best_cpu_prio = 0;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.')
                continue;
            char dir_path[300];
            char name_path[320];
            char name[64];
            int n = snprintf(dir_path, sizeof(dir_path), "%s/%s", hwmon_base, ent->d_name);
            if (n <= 0 || (size_t)n >= sizeof(dir_path))
                continue;
            snprintf(name_path, sizeof(name_path), "%s/name", dir_path);
            if (!read_small_file(name_path, name, sizeof(name)))
                continue;

            if (strcmp(name, "acer") == 0) {
                if (strlen(dir_path) < sizeof(ctx->acer_hwmon_dir)) {
                    strcpy(ctx->acer_hwmon_dir, dir_path);
                    ctx->has_acer_hwmon = true;
                }
            } else if (strcmp(name, "coretemp") == 0 || strcmp(name, "k10temp") == 0 ||
                       strcmp(name, "zenpower") == 0) {
                char tmp[256];
                if (best_cpu_prio < 3 && find_temp_input_in_dir(dir_path, tmp, sizeof(tmp))) {
                    strcpy(ctx->fallback_cpu_path, tmp);
                    ctx->has_fallback_cpu = true;
                    best_cpu_prio = 3;
                }
            } else if (strcmp(name, "acpitz") == 0) {
                char tmp[256];
                if (best_cpu_prio < 1 && find_temp_input_in_dir(dir_path, tmp, sizeof(tmp))) {
                    strcpy(ctx->fallback_cpu_path, tmp);
                    ctx->has_fallback_cpu = true;
                    best_cpu_prio = 1;
                }
            } else if (strcmp(name, "amdgpu") == 0 || strcmp(name, "nouveau") == 0 ||
                       strcmp(name, "radeon") == 0) {
                char tmp[256];
                if (!ctx->has_fallback_gpu && find_temp_input_in_dir(dir_path, tmp, sizeof(tmp))) {
                    strcpy(ctx->fallback_gpu_path, tmp);
                    ctx->has_fallback_gpu = true;
                }
            }
        }
        closedir(d);
    }

    /* 2. Scan <root>/class/power_supply */
    char ps_base[256];
    snprintf(ps_base, sizeof(ps_base), "%s/class/power_supply", root);
    d = opendir(ps_base);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.')
                continue;
            char dir_path[300];
            char type_path[320];
            char type_val[32];
            int n = snprintf(dir_path, sizeof(dir_path), "%s/%s", ps_base, ent->d_name);
            if (n <= 0 || (size_t)n >= sizeof(dir_path))
                continue;

            bool is_mains = false;
            bool is_bat = false;
            snprintf(type_path, sizeof(type_path), "%s/type", dir_path);
            if (read_small_file(type_path, type_val, sizeof(type_val))) {
                if (strcmp(type_val, "Mains") == 0)
                    is_mains = true;
                else if (strcmp(type_val, "Battery") == 0)
                    is_bat = true;
            } else {
                if (strncmp(ent->d_name, "AC", 2) == 0 || strncmp(ent->d_name, "ADP", 3) == 0)
                    is_mains = true;
                else if (strncmp(ent->d_name, "BAT", 3) == 0)
                    is_bat = true;
            }

            if (is_mains && !ctx->has_ac) {
                char online_p[320];
                int m = snprintf(online_p, sizeof(online_p), "%s/online", dir_path);
                if (m > 0 && (size_t)m < sizeof(ctx->ac_online_path) && path_readable(online_p)) {
                    strcpy(ctx->ac_online_path, online_p);
                    ctx->has_ac = true;
                }
            } else if (is_bat && !ctx->has_battery) {
                char cap_p[320];
                snprintf(cap_p, sizeof(cap_p), "%s/capacity", dir_path);
                if (strlen(dir_path) < sizeof(ctx->bat_dir) && path_readable(cap_p)) {
                    strcpy(ctx->bat_dir, dir_path);
                    ctx->has_battery = true;
                }
            }
        }
        closedir(d);
    }
}

void ls_hwmon_read(const ls_hwmon_ctx_t *ctx, ls_telemetry_t *out) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    if (!ctx)
        return;

    long val = 0;
    char path[320];

    /* Acer hwmon primary sensors */
    if (ctx->has_acer_hwmon) {
        snprintf(path, sizeof(path), "%s/temp1_input", ctx->acer_hwmon_dir);
        if (read_long_file(path, &val) && val > -40000 && val < 150000) {
            out->has_cpu_temp = true;
            out->cpu_temp_c = (double)val / 1000.0;
        }
        snprintf(path, sizeof(path), "%s/temp2_input", ctx->acer_hwmon_dir);
        if (read_long_file(path, &val) && val > -40000 && val < 150000) {
            out->has_gpu_temp = true;
            out->gpu_temp_c = (double)val / 1000.0;
        }
        snprintf(path, sizeof(path), "%s/temp3_input", ctx->acer_hwmon_dir);
        if (read_long_file(path, &val) && val > -40000 && val < 150000) {
            out->has_sys_temp = true;
            out->sys_temp_c = (double)val / 1000.0;
        }
        snprintf(path, sizeof(path), "%s/fan1_input", ctx->acer_hwmon_dir);
        if (read_long_file(path, &val) && val >= 0 && val < 25000) {
            out->has_cpu_fan = true;
            out->cpu_fan_rpm = (int)val;
        }
        snprintf(path, sizeof(path), "%s/fan2_input", ctx->acer_hwmon_dir);
        if (read_long_file(path, &val) && val >= 0 && val < 25000) {
            out->has_gpu_fan = true;
            out->gpu_fan_rpm = (int)val;
        }
    }

    /* Fallbacks when acer hwmon doesn't expose a sensor */
    if (!out->has_cpu_temp && ctx->has_fallback_cpu) {
        if (read_long_file(ctx->fallback_cpu_path, &val) && val > -40000 && val < 150000) {
            out->has_cpu_temp = true;
            out->cpu_temp_c = (double)val / 1000.0;
        }
    }
    if (!out->has_gpu_temp && ctx->has_fallback_gpu) {
        if (read_long_file(ctx->fallback_gpu_path, &val) && val > -40000 && val < 150000) {
            out->has_gpu_temp = true;
            out->gpu_temp_c = (double)val / 1000.0;
        }
    }

    /* AC status */
    if (ctx->has_ac) {
        if (read_long_file(ctx->ac_online_path, &val)) {
            out->has_ac = true;
            out->ac_online = (val != 0);
        }
    }

    /* Battery status & wattage */
    if (ctx->has_battery) {
        snprintf(path, sizeof(path), "%s/capacity", ctx->bat_dir);
        if (read_long_file(path, &val) && val >= 0 && val <= 100) {
            out->has_battery = true;
            out->battery_percent = (int)val;
        }
        snprintf(path, sizeof(path), "%s/status", ctx->bat_dir);
        read_small_file(path, out->battery_status, sizeof(out->battery_status));

        long power_uw = 0;
        snprintf(path, sizeof(path), "%s/power_now", ctx->bat_dir);
        if (read_long_file(path, &power_uw) && power_uw >= 0) {
            out->has_power_w = true;
            out->power_watts = (double)power_uw / 1000000.0;
        } else {
            long curr_ua = 0, volt_uv = 0;
            snprintf(path, sizeof(path), "%s/current_now", ctx->bat_dir);
            bool has_c = read_long_file(path, &curr_ua);
            snprintf(path, sizeof(path), "%s/voltage_now", ctx->bat_dir);
            bool has_v = read_long_file(path, &volt_uv);
            if (has_c && has_v) {
                double w = ((double)labs(curr_ua) * (double)labs(volt_uv)) / 1e12;
                out->has_power_w = true;
                out->power_watts = w;
            }
        }
    }
}

void ls_hwmon_sample_demo(ls_telemetry_t *out, const char *profile,
                          int cpu_fan_pct, int gpu_fan_pct, unsigned int tick) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));

    double base_cpu = 54.0;
    double base_gpu = 46.0;
    double base_sys = 39.0;
    int auto_cpu_rpm = 2400;
    int auto_gpu_rpm = 2200;
    double power_w = 24.5;

    if (profile) {
        if (strcmp(profile, "low-power") == 0 || strcmp(profile, "quiet") == 0) {
            base_cpu = 44.0; base_gpu = 38.0; base_sys = 34.0;
            auto_cpu_rpm = 1850; auto_gpu_rpm = 1700; power_w = 14.2;
        } else if (strcmp(profile, "performance") == 0) {
            base_cpu = 71.0; base_gpu = 64.0; base_sys = 45.0;
            auto_cpu_rpm = 3900; auto_gpu_rpm = 3800; power_w = 48.0;
        } else if (strcmp(profile, "turbo") == 0) {
            base_cpu = 77.0; base_gpu = 69.0; base_sys = 48.0;
            auto_cpu_rpm = 5400; auto_gpu_rpm = 5300; power_w = 64.5;
        }
    }

    /* Subtle organic wave */
    double wave1 = sin((double)tick * 0.45) * 1.8;
    double wave2 = cos((double)tick * 0.35) * 1.4;

    /* Manual high fan speeds cool temperatures slightly */
    double cool_cpu = (cpu_fan_pct > 50) ? (double)(cpu_fan_pct - 50) * 0.12 : 0.0;
    double cool_gpu = (gpu_fan_pct > 50) ? (double)(gpu_fan_pct - 50) * 0.10 : 0.0;

    out->has_cpu_temp = true;
    out->cpu_temp_c = base_cpu - cool_cpu + wave1;

    out->has_gpu_temp = true;
    out->gpu_temp_c = base_gpu - cool_gpu + wave2;

    out->has_sys_temp = true;
    out->sys_temp_c = base_sys + wave2 * 0.5;

    out->has_cpu_fan = true;
    if (cpu_fan_pct == 0)
        out->cpu_fan_rpm = auto_cpu_rpm + (int)(wave1 * 45.0);
    else
        out->cpu_fan_rpm = 1100 + (cpu_fan_pct * 48) + (int)(wave1 * 20.0);

    out->has_gpu_fan = true;
    if (gpu_fan_pct == 0)
        out->gpu_fan_rpm = auto_gpu_rpm + (int)(wave2 * 40.0);
    else
        out->gpu_fan_rpm = 1000 + (gpu_fan_pct * 49) + (int)(wave2 * 20.0);

    out->has_ac = true;
    out->ac_online = true;
    out->has_battery = true;
    out->battery_percent = 80;
    snprintf(out->battery_status, sizeof(out->battery_status), "Not charging");
    out->has_power_w = true;
    out->power_watts = power_w + wave1 * 0.8;
}
