#define _GNU_SOURCE
#include "../src/backend.h"
#include "../src/config.h"
#include "../src/hwmon.h"
#include "../src/i18n.h"
#include "../src/validate.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_passed++; \
    } else { \
        g_failed++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
    } \
} while (0)

static void mkdir_p(const char *dir) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void write_file_text(const char *path, const char *content) {
    char parent[512];
    snprintf(parent, sizeof(parent), "%s", path);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        mkdir_p(parent);
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        perror(path);
        exit(1);
    }
    fputs(content, fp);
    fclose(fp);
}

static bool read_file_text(const char *path, char *buf, size_t sz) {
    FILE *fp = fopen(path, "r");
    if (!fp) return false;
    size_t n = fread(buf, 1, sz - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
        buf[--n] = '\0';
    return true;
}

static void rm_rf(const char *dir) {
    char cmd[512];
    /* Safe: only called with mkdtemp("/tmp/ls-test-XXXXXX") paths */
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd) != 0) {
        /* ignore cleanup failures in test teardown */
    }
}

static void test_validation(void) {
    /* Feature key mapping */
    CHECK(ls_feature_from_key("platform_profile") == LS_FEAT_PLATFORM_PROFILE, "key platform_profile");
    CHECK(ls_feature_from_key("four_zone_mode") == LS_FEAT_FOUR_ZONE_MODE, "key four_zone_mode");
    CHECK(ls_feature_from_key("per_zone_mode") == LS_FEAT_PER_ZONE_MODE, "key per_zone_mode");
    CHECK(ls_feature_from_key("/etc/passwd") == LS_FEAT_UNKNOWN, "reject path as feature key");
    CHECK(ls_feature_from_key("../fan_speed") == LS_FEAT_UNKNOWN, "reject traversal key");
    CHECK(ls_feature_from_key("") == LS_FEAT_UNKNOWN, "reject empty key");

    /* platform_profile */
    CHECK(ls_validate_platform_profile("balanced"), "profile balanced");
    CHECK(ls_validate_platform_profile("low-power"), "profile low-power");
    CHECK(ls_validate_platform_profile("balanced-performance"), "profile balanced-performance");
    CHECK(ls_validate_platform_profile("turbo"), "profile turbo");
    CHECK(!ls_validate_platform_profile(""), "reject empty profile");
    CHECK(!ls_validate_platform_profile("-turbo"), "reject leading hyphen");
    CHECK(!ls_validate_platform_profile("turbo;rm -rf /"), "reject shell metachars");
    CHECK(!ls_validate_platform_profile("balanced\n"), "reject newline");

    /* fan_speed */
    int c = -1, g = -1;
    CHECK(ls_validate_fan_speed("0,0", &c, &g) && c == 0 && g == 0, "fan 0,0");
    CHECK(ls_validate_fan_speed("50,70", &c, &g) && c == 50 && g == 70, "fan 50,70");
    CHECK(ls_validate_fan_speed("100,100", &c, &g) && c == 100 && g == 100, "fan 100,100");
    CHECK(!ls_validate_fan_speed("101,50", NULL, NULL), "reject cpu > 100");
    CHECK(!ls_validate_fan_speed("50,101", NULL, NULL), "reject gpu > 100");
    CHECK(!ls_validate_fan_speed("-1,50", NULL, NULL), "reject negative fan");
    CHECK(!ls_validate_fan_speed("50", NULL, NULL), "reject missing comma");
    CHECK(!ls_validate_fan_speed("50,50,50", NULL, NULL), "reject extra comma");
    CHECK(!ls_validate_fan_speed("50, 50", NULL, NULL), "reject whitespace in fan");

    /* bool01 */
    int b = -1;
    CHECK(ls_validate_bool01("0", &b) && b == 0, "bool 0");
    CHECK(ls_validate_bool01("1", &b) && b == 1, "bool 1");
    CHECK(!ls_validate_bool01("2", NULL), "reject bool 2");
    CHECK(!ls_validate_bool01("01", NULL), "reject bool 01");
    CHECK(!ls_validate_bool01("true", NULL), "reject bool true");

    /* usb_charging */
    int u = -1;
    CHECK(ls_validate_usb_charging("0", &u) && u == 0, "usb 0");
    CHECK(ls_validate_usb_charging("10", &u) && u == 10, "usb 10");
    CHECK(ls_validate_usb_charging("20", &u) && u == 20, "usb 20");
    CHECK(ls_validate_usb_charging("30", &u) && u == 30, "usb 30");
    CHECK(!ls_validate_usb_charging("15", NULL), "reject usb 15");
    CHECK(!ls_validate_usb_charging("40", NULL), "reject usb 40");

    /* four_zone_mode */
    ls_four_zone_t fz;
    CHECK(ls_validate_four_zone("0,0,100,0,255,0,128", &fz) &&
          fz.mode == 0 && fz.r == 255 && fz.b == 128, "four_zone static");
    CHECK(ls_validate_four_zone("3,5,80,2,0,0,0", &fz) &&
          fz.mode == 3 && fz.direction == 2, "four_zone wave dir=2");
    CHECK(!ls_validate_four_zone("3,5,80,0,0,0,0", NULL), "reject wave with dir=0");
    CHECK(!ls_validate_four_zone("4,5,80,0,255,0,0", NULL), "reject shifting with dir=0");
    CHECK(ls_validate_four_zone("4,9,100,1,255,255,255", &fz), "four_zone shifting max");
    CHECK(!ls_validate_four_zone("8,1,100,1,0,0,0", NULL), "reject mode 8");
    CHECK(!ls_validate_four_zone("1,10,100,0,0,0,0", NULL), "reject speed 10");
    CHECK(!ls_validate_four_zone("1,5,101,0,0,0,0", NULL), "reject brightness 101");
    CHECK(!ls_validate_four_zone("1,5,50,3,0,0,0", NULL), "reject dir 3");
    CHECK(!ls_validate_four_zone("1,5,50,0,256,0,0", NULL), "reject red 256");
    CHECK(!ls_validate_four_zone("1,5,50,0,0,0", NULL), "reject 6 fields");

    /* per_zone_mode */
    ls_per_zone_t pz;
    CHECK(ls_validate_per_zone("4287f5,ff5733,33ff57,ff33a6,100", &pz) &&
          pz.zones[0] == 0x4287f5 && pz.zones[3] == 0xff33a6 && pz.brightness == 100,
          "per_zone valid");
    CHECK(ls_validate_per_zone("000000,FFFFFF,aAbBcC,123456,0", &pz) &&
          pz.zones[1] == 0xFFFFFF && pz.brightness == 0, "per_zone uppercase hex");
    CHECK(!ls_validate_per_zone("4287f,ff5733,33ff57,ff33a6,100", NULL), "reject 5-char hex");
    CHECK(!ls_validate_per_zone("zzzzzz,ff5733,33ff57,ff33a6,100", NULL), "reject non-hex");
    CHECK(!ls_validate_per_zone("4287f5,ff5733,33ff57,ff33a6,101", NULL), "reject brightness 101");
    CHECK(!ls_validate_per_zone("4287f5,ff5733,33ff57,100", NULL), "reject 3 zones");
}

static void test_predator_sysfs_and_hwmon(void) {
    char tmpl[] = "/tmp/ls-test-pred-XXXXXX";
    char *root = mkdtemp(tmpl);
    CHECK(root != NULL, "mkdtemp predator");
    if (!root) return;

    char p[512];
    const char *base = "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi";

    snprintf(p, sizeof(p), "%s/firmware/acpi/platform_profile", root);
    write_file_text(p, "balanced\n");
    snprintf(p, sizeof(p), "%s/firmware/acpi/platform_profile_choices", root);
    write_file_text(p, "low-power quiet balanced performance turbo\n");

    snprintf(p, sizeof(p), "%s/predator_sense/fan_speed", base);
    char fp[512];
    snprintf(fp, sizeof(fp), p, root); write_file_text(fp, "45,55\n");

    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/battery_limiter", root);
    write_file_text(fp, "1\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/battery_calibration", root);
    write_file_text(fp, "0\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/usb_charging", root);
    write_file_text(fp, "20\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/lcd_override", root);
    write_file_text(fp, "1\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/boot_animation_sound", root);
    write_file_text(fp, "0\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/backlight_timeout", root);
    write_file_text(fp, "1\n");

    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/four_zoned_kb/four_zone_mode", root);
    write_file_text(fp, "3,4,90,2,0,0,0\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/four_zoned_kb/per_zone_mode", root);
    write_file_text(fp, "00d4ff,0088ff,7a2bff,ff2a6d,85\n");
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/turbo_sense/turbo_state", root);
    write_file_text(fp, "1\n");

    /* Fake acer hwmon + power supply */
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/name", root);        write_file_text(fp, "acer\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/temp1_input", root); write_file_text(fp, "62000\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/temp2_input", root); write_file_text(fp, "54000\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/temp3_input", root); write_file_text(fp, "41000\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/fan1_input", root);  write_file_text(fp, "3120\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon0/fan2_input", root);  write_file_text(fp, "2980\n");

    snprintf(fp, sizeof(fp), "%s/class/power_supply/AC0/type", root);    write_file_text(fp, "Mains\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/AC0/online", root);  write_file_text(fp, "1\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT0/type", root);   write_file_text(fp, "Battery\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT0/capacity", root); write_file_text(fp, "79\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT0/status", root); write_file_text(fp, "Charging\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT0/power_now", root); write_file_text(fp, "34500000\n");

    ls_backend_t ctx;
    ls_backend_init(&ctx, root, false);

    CHECK(ctx.module_loaded, "module loaded");
    CHECK(!ctx.acer_wmi_conflict, "no acer_wmi conflict");
    CHECK(ctx.model == LS_MODEL_PREDATOR, "predator model detected");
    CHECK(ctx.has_turbo_state && ctx.state.turbo_state == 1, "turbo_state read");
    CHECK(ctx.state.profile_count == 5, "5 platform profiles parsed");
    CHECK(strcmp(ctx.state.platform_profile, "balanced") == 0, "current profile balanced");
    CHECK(ctx.state.cpu_fan_pct == 45 && ctx.state.gpu_fan_pct == 55, "fan speed read");
    CHECK(ctx.state.battery_limiter == 1, "battery_limiter read");
    CHECK(ctx.state.usb_charging == 20, "usb_charging read");
    CHECK(ctx.state.lcd_override == 1, "lcd_override read");
    CHECK(ctx.state.boot_animation_sound == 0, "boot_animation_sound read");
    CHECK(ctx.state.per_zone.zones[0] == 0x00d4ff && ctx.state.per_zone.brightness == 85, "per_zone read");
    CHECK(ctx.state.four_zone.mode == 3 && ctx.state.four_zone.direction == 2, "four_zone read");

    /* Telemetry read */
    ls_telemetry_t tel;
    ls_backend_read_telemetry(&ctx, &tel);
    CHECK(tel.has_cpu_temp && (int)tel.cpu_temp_c == 62, "acer cpu temp 62C");
    CHECK(tel.has_gpu_temp && (int)tel.gpu_temp_c == 54, "acer gpu temp 54C");
    CHECK(tel.has_sys_temp && (int)tel.sys_temp_c == 41, "acer sys temp 41C");
    CHECK(tel.has_cpu_fan && tel.cpu_fan_rpm == 3120, "acer cpu fan 3120");
    CHECK(tel.has_gpu_fan && tel.gpu_fan_rpm == 2980, "acer gpu fan 2980");
    CHECK(tel.has_ac && tel.ac_online, "AC online");
    CHECK(tel.has_battery && tel.battery_percent == 79, "BAT 79%");
    CHECK(tel.has_power_w && tel.power_watts > 34.4 && tel.power_watts < 34.6, "power 34.5W");

    /* Direct writes */
    CHECK(ls_backend_write_direct(&ctx, LS_FEAT_FAN_SPEED, "65,75") == LS_WRITE_OK, "write fan_speed");
    char verify[64];
    snprintf(fp, sizeof(fp), "%s/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi/predator_sense/fan_speed", root);
    CHECK(read_file_text(fp, verify, sizeof(verify)) && strcmp(verify, "65,75") == 0, "fan_speed persisted");
    CHECK(ctx.state.cpu_fan_pct == 65 && ctx.state.gpu_fan_pct == 75, "fan_speed cached");

    CHECK(ls_backend_write_direct(&ctx, LS_FEAT_FAN_SPEED, "999,0") == LS_WRITE_ERR_INVALID,
          "invalid write rejected");

    /* Read-only file triggers LS_WRITE_NEED_AUTH (unless running as root) */
    if (geteuid() != 0) {
        chmod(fp, 0444);
        CHECK(ls_backend_write_direct(&ctx, LS_FEAT_FAN_SPEED, "0,0") == LS_WRITE_NEED_AUTH,
              "read-only sysfs returns LS_WRITE_NEED_AUTH");
        chmod(fp, 0644);
    }

    /* Config round-trip & apply-saved */
    char cfg_tmpl[] = "/tmp/ls-test-cfg-XXXXXX";
    char *cfg_root = mkdtemp(cfg_tmpl);
    CHECK(cfg_root != NULL, "mkdtemp cfg");
    if (cfg_root) {
        ls_config_t cfg;
        ls_config_defaults(&cfg);
        ls_config_capture_from_backend(&cfg, &ctx);
        snprintf(cfg.platform_profile, sizeof(cfg.platform_profile), "performance");
        cfg.cpu_fan_pct = 70;
        cfg.gpu_fan_pct = 70;
        cfg.usb_charging = 30;
        cfg.restore_on_login = true;
        CHECK(ls_config_save(&cfg, cfg_root), "config save");

        ls_config_t loaded;
        CHECK(ls_config_load(&loaded, cfg_root), "config load");
        CHECK(loaded.has_saved_profile, "loaded has_saved_profile");
        CHECK(strcmp(loaded.platform_profile, "performance") == 0, "loaded profile");
        CHECK(loaded.cpu_fan_pct == 70 && loaded.gpu_fan_pct == 70, "loaded fans");
        CHECK(loaded.usb_charging == 30, "loaded usb_charging");

        int fails = ls_config_apply_saved(&loaded, &ctx);
        CHECK(fails == 0, "config apply_saved 0 failures");
        CHECK(strcmp(ctx.state.platform_profile, "performance") == 0, "applied profile");
        CHECK(ctx.state.cpu_fan_pct == 70 && ctx.state.usb_charging == 30, "applied fans & usb");
        CHECK(ctx.state.battery_calibration == 0, "battery_calibration never auto-started");

        /* Autostart toggle */
        CHECK(!ls_config_is_autostart_enabled(cfg_root), "autostart initially off");
        CHECK(ls_config_set_autostart(true, cfg_root), "enable autostart");
        CHECK(ls_config_is_autostart_enabled(cfg_root), "autostart now on");
        CHECK(ls_config_set_autostart(false, cfg_root), "disable autostart");
        CHECK(!ls_config_is_autostart_enabled(cfg_root), "autostart removed");

        rm_rf(cfg_root);
    }

    rm_rf(root);
}

static void test_nitro_conflict_enek_fallback_hwmon(void) {
    char tmpl[] = "/tmp/ls-test-nitro-XXXXXX";
    char *root = mkdtemp(tmpl);
    CHECK(root != NULL, "mkdtemp nitro");
    if (!root) return;

    char fp[512];
    /* Fallback devices/platform path + nitro_sense subset + acer_wmi conflict + ENEK5130 */
    snprintf(fp, sizeof(fp), "%s/module/acer_wmi", root);
    mkdir_p(fp);
    snprintf(fp, sizeof(fp), "%s/devices/platform/acer-wmi/nitro_sense/fan_speed", root);
    write_file_text(fp, "0,0\n");
    snprintf(fp, sizeof(fp), "%s/devices/platform/acer-wmi/nitro_sense/battery_limiter", root);
    write_file_text(fp, "0\n");

    snprintf(fp, sizeof(fp), "%s/class/hidraw/hidraw2/device/uevent", root);
    write_file_text(fp, "HID_ID=0018:00000CF2:00005130\nHID_NAME=ENEK5130:00 0CF2:5130\n");

    /* Fallback hwmon (no acer hwmon) + current*voltage battery */
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon1/name", root);        write_file_text(fp, "k10temp\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon1/temp1_input", root); write_file_text(fp, "51500\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon2/name", root);        write_file_text(fp, "amdgpu\n");
    snprintf(fp, sizeof(fp), "%s/class/hwmon/hwmon2/temp1_input", root); write_file_text(fp, "47000\n");

    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT1/type", root);        write_file_text(fp, "Battery\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT1/capacity", root);    write_file_text(fp, "55\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT1/status", root);      write_file_text(fp, "Discharging\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT1/current_now", root); write_file_text(fp, "1500000\n");
    snprintf(fp, sizeof(fp), "%s/class/power_supply/BAT1/voltage_now", root); write_file_text(fp, "15000000\n");

    ls_backend_t ctx;
    ls_backend_init(&ctx, root, false);

    CHECK(!ctx.module_loaded, "linuwu_sense not loaded");
    CHECK(ctx.acer_wmi_conflict, "acer_wmi conflict detected");
    CHECK(ctx.model == LS_MODEL_NITRO, "nitro model detected via fallback path");
    CHECK(ctx.has_enek5130, "ENEK5130 HID detected");
    CHECK(ls_backend_has_feature(&ctx, LS_FEAT_FAN_SPEED), "nitro has fan_speed");
    CHECK(!ls_backend_has_feature(&ctx, LS_FEAT_LCD_OVERRIDE), "nitro lacks lcd_override");
    CHECK(!ls_backend_has_feature(&ctx, LS_FEAT_BOOT_ANIMATION_SOUND), "nitro lacks boot_animation_sound");

    ls_telemetry_t tel;
    ls_backend_read_telemetry(&ctx, &tel);
    CHECK(tel.has_cpu_temp && tel.cpu_temp_c > 51.0 && tel.cpu_temp_c < 52.0, "fallback k10temp");
    CHECK(tel.has_gpu_temp && (int)tel.gpu_temp_c == 47, "fallback amdgpu");
    CHECK(tel.has_power_w && tel.power_watts > 22.4 && tel.power_watts < 22.6, "power via I*V = 22.5W");

    rm_rf(root);
}

static void test_demo_and_i18n(void) {
    ls_backend_t ctx;
    ls_backend_init(&ctx, "/nonexistent-sysfs", true);

    CHECK(ctx.demo_mode, "demo mode active");
    for (int i = 0; i < LS_FEAT_COUNT; i++) {
        CHECK(ls_backend_has_feature(&ctx, (ls_feature_id_t)i), "demo supports all features");
    }
    CHECK(ls_backend_write_direct(&ctx, LS_FEAT_PLATFORM_PROFILE, "turbo") == LS_WRITE_OK, "demo write turbo");
    CHECK(ctx.state.turbo_state == 1, "demo turbo_state follows profile");

    ls_telemetry_t tel;
    ls_backend_read_telemetry(&ctx, &tel);
    CHECK(tel.has_cpu_temp && tel.has_gpu_temp && tel.has_cpu_fan && tel.has_battery, "demo telemetry complete");

    /* i18n completeness in both EN and TR */
    ls_i18n_set_lang(LS_LANG_EN);
    for (int i = 0; i < STR_COUNT; i++) {
        const char *s = ls_tr((ls_str_id_t)i);
        CHECK(s && s[0] != '\0', "EN translation non-empty");
    }
    CHECK(strcmp(ls_tr_profile_name("balanced"), "Balanced") == 0, "EN profile balanced");

    ls_i18n_set_lang(LS_LANG_TR);
    for (int i = 0; i < STR_COUNT; i++) {
        const char *s = ls_tr((ls_str_id_t)i);
        CHECK(s && s[0] != '\0', "TR translation non-empty");
    }
    CHECK(strcmp(ls_tr_profile_name("balanced"), "Dengeli") == 0, "TR profile balanced");
    CHECK(ls_i18n_parse_code("tr_TR.UTF-8") == LS_LANG_TR, "parse tr_TR");
    CHECK(ls_i18n_parse_code("en_US.UTF-8") == LS_LANG_EN, "parse en_US");
}

int main(void) {
    test_validation();
    test_predator_sysfs_and_hwmon();
    test_nitro_conflict_enek_fallback_hwmon();
    test_demo_and_i18n();

    printf("test_backend: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}
