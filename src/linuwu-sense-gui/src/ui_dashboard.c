#include "ui.h"

#include <stdio.h>
#include <string.h>

static GtkWidget *make_metric_card(const char *icon_name, const char *title,
                                   GtkLabel **val_out, GtkLabel **sub_out) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(card, "ls-card");
    gtk_widget_set_hexpand(card, TRUE);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *icon = gtk_image_new_from_icon_name(icon_name);
    gtk_widget_set_opacity(icon, 0.8);
    GtkWidget *lbl = gtk_label_new(title);
    gtk_widget_add_css_class(lbl, "ls-metric-label");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_append(GTK_BOX(hdr), icon);
    gtk_box_append(GTK_BOX(hdr), lbl);
    gtk_box_append(GTK_BOX(card), hdr);

    GtkWidget *val = gtk_label_new(ls_tr(STR_COMMON_NA));
    gtk_widget_add_css_class(val, "ls-metric-value");
    gtk_label_set_xalign(GTK_LABEL(val), 0.0f);
    gtk_box_append(GTK_BOX(card), val);
    if (val_out)
        *val_out = GTK_LABEL(val);

    if (sub_out) {
        GtkWidget *sub = gtk_label_new("");
        gtk_widget_add_css_class(sub, "ls-metric-sub");
        gtk_label_set_xalign(GTK_LABEL(sub), 0.0f);
        gtk_box_append(GTK_BOX(card), sub);
        *sub_out = GTK_LABEL(sub);
    }

    return card;
}

static void set_temp_label(GtkLabel *lbl, bool valid, double temp_c) {
    if (!lbl)
        return;
    GtkWidget *w = GTK_WIDGET(lbl);
    gtk_widget_remove_css_class(w, "ls-temp-cool");
    gtk_widget_remove_css_class(w, "ls-temp-warm");
    gtk_widget_remove_css_class(w, "ls-temp-hot");

    if (!valid) {
        gtk_label_set_text(lbl, ls_tr(STR_COMMON_NA));
        return;
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "%.0f °C", temp_c);
    gtk_label_set_text(lbl, buf);

    if (temp_c >= 80.0)
        gtk_widget_add_css_class(w, "ls-temp-hot");
    else if (temp_c >= 65.0)
        gtk_widget_add_css_class(w, "ls-temp-warm");
    else
        gtk_widget_add_css_class(w, "ls-temp-cool");
}

static void set_rpm_label(GtkLabel *lbl, bool valid, int rpm) {
    if (!lbl)
        return;
    if (!valid) {
        gtk_label_set_text(lbl, ls_tr(STR_COMMON_NA));
        return;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%d %s", rpm, ls_tr(STR_COMMON_RPM));
    gtk_label_set_text(lbl, buf);
}

static const char *translate_bat_status(const char *raw) {
    if (!raw || !*raw)
        return "";
    if (strcmp(raw, "Charging") == 0)     return ls_tr(STR_DASH_CHARGING);
    if (strcmp(raw, "Discharging") == 0)  return ls_tr(STR_DASH_DISCHARGING);
    if (strcmp(raw, "Full") == 0)         return ls_tr(STR_DASH_FULL);
    if (strcmp(raw, "Not charging") == 0) return ls_tr(STR_DASH_NOT_CHARGING);
    return raw;
}

static void on_profile_btn_clicked(GtkButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    const char *prof = (const char *)g_object_get_data(G_OBJECT(btn), "ls-profile-key");
    if (!prof || !*prof)
        return;
    ls_ui_write_feature(ui, LS_FEAT_PLATFORM_PROFILE, prof, NULL);
}

static GtkWidget *make_overview_row(const char *title, GtkLabel **val_out) {
    AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    GtkWidget *val = gtk_label_new(ls_tr(STR_COMMON_NA));
    gtk_widget_add_css_class(val, "dim-label");
    gtk_widget_set_valign(val, GTK_ALIGN_CENTER);
    adw_action_row_add_suffix(row, val);
    if (val_out)
        *val_out = GTK_LABEL(val);
    return GTK_WIDGET(row);
}

GtkWidget *ls_ui_build_dashboard_tab(ls_app_ui_t *ui) {
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());

    /* 1. Live Telemetry Group */
    AdwPreferencesGroup *tel_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(tel_grp, ls_tr(STR_DASH_TELEMETRY_TITLE));

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);

    GtkWidget *c_cpu = make_metric_card("temperature-symbolic", ls_tr(STR_DASH_CPU_TEMP), &ui->lbl_cpu_temp, NULL);
    GtkWidget *c_gpu = make_metric_card("video-display-symbolic", ls_tr(STR_DASH_GPU_TEMP), &ui->lbl_gpu_temp, NULL);
    GtkWidget *c_sys = make_metric_card("computer-symbolic", ls_tr(STR_DASH_SYS_TEMP), &ui->lbl_sys_temp, NULL);

    GtkWidget *c_fan1 = make_metric_card("weather-windy-symbolic", ls_tr(STR_DASH_CPU_FAN), &ui->lbl_cpu_fan, NULL);
    GtkWidget *c_fan2 = make_metric_card("weather-windy-symbolic", ls_tr(STR_DASH_GPU_FAN), &ui->lbl_gpu_fan, NULL);
    GtkWidget *c_bat  = make_metric_card("battery-level-80-symbolic", ls_tr(STR_DASH_BATTERY),
                                         &ui->lbl_bat_val, &ui->lbl_bat_sub);

    gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_cpu_fan), "ls-fan-accent");
    gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_gpu_fan), "ls-fan-accent");

    gtk_grid_attach(GTK_GRID(grid), c_cpu,  0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), c_gpu,  1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), c_sys,  2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), c_fan1, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), c_fan2, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), c_bat,  2, 1, 1, 1);

    adw_preferences_group_add(tel_grp, grid);
    adw_preferences_page_add(page, tel_grp);

    /* 2. Thermal Profile Strip */
    AdwPreferencesGroup *prof_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(prof_grp, ls_tr(STR_DASH_PROFILE_TITLE));
    adw_preferences_group_set_description(prof_grp, ls_tr(STR_DASH_PROFILE_DESC));

    bool has_prof = ls_backend_has_feature(&ui->backend, LS_FEAT_PLATFORM_PROFILE) &&
                    ui->backend.state.profile_count > 0;

    if (has_prof) {
        GtkWidget *flow = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 8);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 8);
        gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 5);

        ui->profile_btn_count = ui->backend.state.profile_count;
        for (int i = 0; i < ui->backend.state.profile_count && i < LS_MAX_PROFILES; i++) {
            const char *raw = ui->backend.state.profile_choices[i];
            GtkWidget *btn = gtk_button_new_with_label(ls_tr_profile_name(raw));
            gtk_widget_add_css_class(btn, "ls-profile-btn");
            g_object_set_data_full(G_OBJECT(btn), "ls-profile-key", g_strdup(raw), g_free);
            g_signal_connect(btn, "clicked", G_CALLBACK(on_profile_btn_clicked), ui);
            gtk_flow_box_append(GTK_FLOW_BOX(flow), btn);
            ui->profile_buttons[i] = btn;
        }
        adw_preferences_group_add(prof_grp, flow);
    } else {
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ls_tr(STR_DASH_PROFILE_UNSUPPORTED));
        gtk_widget_set_sensitive(GTK_WIDGET(row), FALSE);
        adw_preferences_group_add(prof_grp, GTK_WIDGET(row));
    }
    adw_preferences_page_add(page, prof_grp);

    /* 3. Turbo Hotkey Live Indicator (only if hardware exposes turbo_sense) */
    if (ui->backend.has_turbo_state) {
        AdwPreferencesGroup *turbo_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        AdwActionRow *trow = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(trow), ls_tr(STR_DASH_TURBO_TITLE));
        adw_action_row_set_subtitle(trow, ls_tr(STR_DASH_TURBO_DESC));

        ui->lbl_turbo_badge = GTK_LABEL(gtk_label_new(ls_tr(STR_DASH_TURBO_OFF)));
        gtk_widget_set_valign(GTK_WIDGET(ui->lbl_turbo_badge), GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(trow, GTK_WIDGET(ui->lbl_turbo_badge));

        adw_preferences_group_add(turbo_grp, GTK_WIDGET(trow));
        adw_preferences_page_add(page, turbo_grp);
    }

    /* 4. Quick Hardware Overview */
    AdwPreferencesGroup *ov_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(ov_grp, ls_tr(STR_DASH_QUICK_TITLE));

    adw_preferences_group_add(ov_grp, make_overview_row(ls_tr(STR_DASH_DRIVER_MODEL), &ui->lbl_ov_model));
    adw_preferences_group_add(ov_grp, make_overview_row(ls_tr(STR_DASH_FAN_MODE), &ui->lbl_ov_fan));
    adw_preferences_group_add(ov_grp, make_overview_row(ls_tr(STR_DASH_BAT_LIMITER), &ui->lbl_ov_limiter));
    adw_preferences_group_add(ov_grp, make_overview_row(ls_tr(STR_DASH_USB_CHARGE), &ui->lbl_ov_usb));
    adw_preferences_group_add(ov_grp, make_overview_row(ls_tr(STR_DASH_KB_TIMEOUT), &ui->lbl_ov_timeout));

    adw_preferences_page_add(page, ov_grp);

    return GTK_WIDGET(page);
}

void ls_ui_sync_dashboard(ls_app_ui_t *ui) {
    if (!ui)
        return;

    /* Highlight active thermal profile button */
    for (int i = 0; i < ui->profile_btn_count; i++) {
        GtkWidget *btn = ui->profile_buttons[i];
        if (!btn) continue;
        const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "ls-profile-key");
        bool active = (key && strcmp(key, ui->backend.state.platform_profile) == 0);
        gtk_widget_remove_css_class(btn, "ls-profile-active");
        gtk_widget_remove_css_class(btn, "ls-profile-turbo-active");
        if (active) {
            if (strcmp(key, "turbo") == 0 || strcmp(key, "performance") == 0)
                gtk_widget_add_css_class(btn, "ls-profile-turbo-active");
            else
                gtk_widget_add_css_class(btn, "ls-profile-active");
        }
    }

    /* Turbo indicator */
    if (ui->lbl_turbo_badge) {
        GtkWidget *w = GTK_WIDGET(ui->lbl_turbo_badge);
        gtk_widget_remove_css_class(w, "ls-turbo-on");
        gtk_widget_remove_css_class(w, "ls-turbo-off");
        if (ui->backend.state.turbo_state) {
            gtk_label_set_text(ui->lbl_turbo_badge, ls_tr(STR_DASH_TURBO_ON));
            gtk_widget_add_css_class(w, "ls-turbo-on");
        } else {
            gtk_label_set_text(ui->lbl_turbo_badge, ls_tr(STR_DASH_TURBO_OFF));
            gtk_widget_add_css_class(w, "ls-turbo-off");
        }
    }

    /* Hardware overview */
    if (ui->lbl_ov_model)
        gtk_label_set_text(ui->lbl_ov_model, ls_backend_model_name(&ui->backend));

    if (ui->lbl_ov_fan) {
        if (!ls_backend_has_feature(&ui->backend, LS_FEAT_FAN_SPEED)) {
            gtk_label_set_text(ui->lbl_ov_fan, ls_tr(STR_COMMON_NA));
        } else if (ui->backend.state.cpu_fan_pct == 0 && ui->backend.state.gpu_fan_pct == 0) {
            gtk_label_set_text(ui->lbl_ov_fan, ls_tr(STR_FAN_MODE_AUTO));
        } else if (ui->backend.state.cpu_fan_pct == 100 && ui->backend.state.gpu_fan_pct == 100) {
            gtk_label_set_text(ui->lbl_ov_fan, ls_tr(STR_FAN_MODE_MAX));
        } else {
            char buf[48];
            snprintf(buf, sizeof(buf), "CPU %d%% · GPU %d%%",
                     ui->backend.state.cpu_fan_pct, ui->backend.state.gpu_fan_pct);
            gtk_label_set_text(ui->lbl_ov_fan, buf);
        }
    }

    if (ui->lbl_ov_limiter) {
        if (!ls_backend_has_feature(&ui->backend, LS_FEAT_BATTERY_LIMITER))
            gtk_label_set_text(ui->lbl_ov_limiter, ls_tr(STR_COMMON_NA));
        else
            gtk_label_set_text(ui->lbl_ov_limiter,
                               ui->backend.state.battery_limiter ? ls_tr(STR_COMMON_ON) : ls_tr(STR_COMMON_OFF));
    }

    if (ui->lbl_ov_usb) {
        if (!ls_backend_has_feature(&ui->backend, LS_FEAT_USB_CHARGING)) {
            gtk_label_set_text(ui->lbl_ov_usb, ls_tr(STR_COMMON_NA));
        } else if (ui->backend.state.usb_charging == 0) {
            gtk_label_set_text(ui->lbl_ov_usb, ls_tr(STR_COMMON_OFF));
        } else {
            char buf[32];
            snprintf(buf, sizeof(buf), "%d%%", ui->backend.state.usb_charging);
            gtk_label_set_text(ui->lbl_ov_usb, buf);
        }
    }

    if (ui->lbl_ov_timeout) {
        if (!ls_backend_has_feature(&ui->backend, LS_FEAT_BACKLIGHT_TIMEOUT))
            gtk_label_set_text(ui->lbl_ov_timeout, ls_tr(STR_COMMON_NA));
        else
            gtk_label_set_text(ui->lbl_ov_timeout,
                               ui->backend.state.backlight_timeout ? ls_tr(STR_COMMON_ON) : ls_tr(STR_COMMON_OFF));
    }
}

void ls_ui_dashboard_update_telemetry(ls_app_ui_t *ui, const ls_telemetry_t *tel) {
    if (!ui || !tel)
        return;

    set_temp_label(ui->lbl_cpu_temp, tel->has_cpu_temp, tel->cpu_temp_c);
    set_temp_label(ui->lbl_gpu_temp, tel->has_gpu_temp, tel->gpu_temp_c);
    set_temp_label(ui->lbl_sys_temp, tel->has_sys_temp, tel->sys_temp_c);
    set_rpm_label(ui->lbl_cpu_fan, tel->has_cpu_fan, tel->cpu_fan_rpm);
    set_rpm_label(ui->lbl_gpu_fan, tel->has_gpu_fan, tel->gpu_fan_rpm);

    if (ui->lbl_bat_val) {
        if (tel->has_battery) {
            char buf[24];
            snprintf(buf, sizeof(buf), "%d%%", tel->battery_percent);
            gtk_label_set_text(ui->lbl_bat_val, buf);
        } else if (tel->has_ac) {
            gtk_label_set_text(ui->lbl_bat_val,
                               tel->ac_online ? ls_tr(STR_DASH_AC_ONLINE) : ls_tr(STR_DASH_ON_BATTERY));
        } else {
            gtk_label_set_text(ui->lbl_bat_val, ls_tr(STR_COMMON_NA));
        }
    }

    if (ui->lbl_bat_sub) {
        char sub[96] = "";
        const char *ac_str = tel->has_ac
            ? (tel->ac_online ? ls_tr(STR_DASH_AC_ONLINE) : ls_tr(STR_DASH_ON_BATTERY))
            : "";
        const char *st_str = translate_bat_status(tel->battery_status);

        if (ac_str[0] && tel->has_power_w) {
            snprintf(sub, sizeof(sub), "%s · %.1f W", ac_str, tel->power_watts);
        } else if (ac_str[0] && st_str[0]) {
            snprintf(sub, sizeof(sub), "%s · %s", ac_str, st_str);
        } else if (ac_str[0]) {
            snprintf(sub, sizeof(sub), "%s", ac_str);
        } else if (st_str[0]) {
            snprintf(sub, sizeof(sub), "%s", st_str);
        }
        gtk_label_set_text(ui->lbl_bat_sub, sub);
    }
}
