#ifndef LINUWU_SENSE_UI_H
#define LINUWU_SENSE_UI_H

#include "backend.h"
#include "config.h"
#include "i18n.h"

#include <adwaita.h>
#include <gtk/gtk.h>

typedef struct ls_app_ui ls_app_ui_t;
typedef void (*ls_write_done_cb)(ls_app_ui_t *ui, bool success);

struct ls_app_ui {
    AdwApplication *app;
    AdwApplicationWindow *window;
    AdwToastOverlay *toast_overlay;
    AdwViewStack *stack;
    AdwViewSwitcher *header_switcher;
    AdwViewSwitcherBar *bottom_switcher;
    AdwBanner *banner;
    GtkLabel *status_pill;

    ls_backend_t backend;
    ls_config_t config;
    bool start_demo;

    /* Background sources (paused when window inactive/unmapped) */
    guint telemetry_timer_id;
    int turbo_fd;
    guint turbo_source_id;

    /* Guard against re-entrant widget signal loops during state sync */
    bool syncing_ui;

    /* --- Dashboard tab widgets --- */
    GtkLabel *lbl_cpu_temp;
    GtkLabel *lbl_gpu_temp;
    GtkLabel *lbl_sys_temp;
    GtkLabel *lbl_cpu_fan;
    GtkLabel *lbl_gpu_fan;
    GtkLabel *lbl_bat_val;
    GtkLabel *lbl_bat_sub;
    GtkWidget *profile_buttons[LS_MAX_PROFILES];
    int profile_btn_count;
    GtkLabel *lbl_turbo_badge;
    GtkLabel *lbl_ov_model;
    GtkLabel *lbl_ov_fan;
    GtkLabel *lbl_ov_limiter;
    GtkLabel *lbl_ov_usb;
    GtkLabel *lbl_ov_timeout;

    /* --- Fans tab widgets --- */
    GtkLabel *lbl_fans_cpu_rpm;
    GtkLabel *lbl_fans_gpu_rpm;
    GtkToggleButton *btn_fan_auto;
    GtkToggleButton *btn_fan_max;
    GtkToggleButton *btn_fan_manual;
    AdwSwitchRow *sw_fan_link;
    GtkScale *scale_cpu_fan;
    GtkScale *scale_gpu_fan;
    GtkLabel *lbl_cpu_fan_pct;
    GtkLabel *lbl_gpu_fan_pct;
    GtkWidget *box_fan_safety;

    /* --- RGB tab widgets --- */
    GtkWidget *rgb_preview_area;
    GtkToggleButton *btn_rgb_per_zone;
    GtkToggleButton *btn_rgb_effects;
    GtkStack *rgb_mode_stack;
    GtkColorDialogButton *zone_btns[4];
    GtkScale *scale_pz_bright;
    GtkLabel *lbl_pz_bright;
    AdwComboRow *combo_effect;
    GtkScale *scale_fx_speed;
    GtkLabel *lbl_fx_speed;
    GtkScale *scale_fx_bright;
    GtkLabel *lbl_fx_bright;
    AdwComboRow *combo_fx_dir;
    GtkColorDialogButton *btn_fx_color;
    GtkWidget *row_fx_color;
    AdwSwitchRow *sw_kb_timeout;

    /* --- Hardware tab widgets --- */
    AdwSwitchRow *sw_bat_limiter;
    AdwActionRow *row_bat_calib;
    GtkButton *btn_bat_calib;
    AdwComboRow *combo_usb_charge;
    AdwSwitchRow *sw_lcd_override;
    AdwSwitchRow *sw_boot_sound;

    /* --- Settings tab widgets --- */
    AdwSwitchRow *sw_autostart;
    AdwComboRow *combo_lang;
    AdwSwitchRow *sw_demo_mode;
};

/* Launch the main GTK4 + libadwaita application. */
int ls_ui_run(int argc, char **argv, bool demo_mode);

/* Show a transient toast notification. */
void ls_ui_toast(ls_app_ui_t *ui, const char *msg);

/* Write a sysfs feature (direct fast path; async pkexec fallback on EACCES/EPERM). */
void ls_ui_write_feature(ls_app_ui_t *ui, ls_feature_id_t feat,
                         const char *val, ls_write_done_cb done_cb);

/* Rebuild window content (used on language switch, demo toggle, or hardware rescan). */
void ls_ui_rebuild(ls_app_ui_t *ui);

/* Refresh telemetry values across Dashboard and Fans tabs. */
void ls_ui_update_telemetry(ls_app_ui_t *ui);

/* Sync all widget controls from ui->backend.state without triggering writes. */
void ls_ui_sync_all_tabs(ls_app_ui_t *ui);

/* Tab builders & sync helpers (each implemented in its own src/ui_*.c file). */
GtkWidget *ls_ui_build_dashboard_tab(ls_app_ui_t *ui);
void ls_ui_sync_dashboard(ls_app_ui_t *ui);
void ls_ui_dashboard_update_telemetry(ls_app_ui_t *ui, const ls_telemetry_t *tel);

GtkWidget *ls_ui_build_fans_tab(ls_app_ui_t *ui);
void ls_ui_sync_fans(ls_app_ui_t *ui);
void ls_ui_fans_update_telemetry(ls_app_ui_t *ui, const ls_telemetry_t *tel);

GtkWidget *ls_ui_build_rgb_tab(ls_app_ui_t *ui);
void ls_ui_sync_rgb(ls_app_ui_t *ui);

GtkWidget *ls_ui_build_hardware_tab(ls_app_ui_t *ui);
void ls_ui_sync_hardware(ls_app_ui_t *ui);

GtkWidget *ls_ui_build_settings_tab(ls_app_ui_t *ui);
void ls_ui_sync_settings(ls_app_ui_t *ui);

#endif /* LINUWU_SENSE_UI_H */
