#include "ui.h"

#include <math.h>
#include <stdio.h>

static void update_fan_safety_warning(ls_app_ui_t *ui) {
    if (!ui || !ui->box_fan_safety || !ui->scale_cpu_fan || !ui->scale_gpu_fan)
        return;
    int cpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_cpu_fan)));
    int gpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_gpu_fan)));
    bool risky = (cpu >= 1 && cpu <= 19) || (gpu >= 1 && gpu <= 19);
    gtk_widget_set_visible(ui->box_fan_safety, risky);
}

static void update_fan_pct_labels(ls_app_ui_t *ui) {
    if (!ui || !ui->scale_cpu_fan || !ui->scale_gpu_fan)
        return;
    int cpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_cpu_fan)));
    int gpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_gpu_fan)));
    char buf[32];

    if (ui->lbl_cpu_fan_pct) {
        if (cpu == 0)
            snprintf(buf, sizeof(buf), "%s (0%%)", ls_tr(STR_FAN_MODE_AUTO));
        else
            snprintf(buf, sizeof(buf), "%d%%", cpu);
        gtk_label_set_text(ui->lbl_cpu_fan_pct, buf);
    }
    if (ui->lbl_gpu_fan_pct) {
        if (gpu == 0)
            snprintf(buf, sizeof(buf), "%s (0%%)", ls_tr(STR_FAN_MODE_AUTO));
        else
            snprintf(buf, sizeof(buf), "%d%%", gpu);
        gtk_label_set_text(ui->lbl_gpu_fan_pct, buf);
    }
    update_fan_safety_warning(ui);
}

static void apply_fan_values(ls_app_ui_t *ui, int cpu, int gpu) {
    char val[32];
    snprintf(val, sizeof(val), "%d,%d", cpu, gpu);
    ls_ui_write_feature(ui, LS_FEAT_FAN_SPEED, val, NULL);
}

static void on_fan_mode_auto(GtkToggleButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui || !gtk_toggle_button_get_active(btn))
        return;
    apply_fan_values(ui, 0, 0);
}

static void on_fan_mode_max(GtkToggleButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui || !gtk_toggle_button_get_active(btn))
        return;
    apply_fan_values(ui, 100, 100);
}

static void on_fan_mode_manual(GtkToggleButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui || !gtk_toggle_button_get_active(btn))
        return;
    int cpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_cpu_fan)));
    int gpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_gpu_fan)));
    if ((cpu == 0 && gpu == 0) || (cpu == 100 && gpu == 100)) {
        ui->syncing_ui = true;
        gtk_range_set_value(GTK_RANGE(ui->scale_cpu_fan), 50);
        gtk_range_set_value(GTK_RANGE(ui->scale_gpu_fan), 50);
        update_fan_pct_labels(ui);
        ui->syncing_ui = false;
    }
}

static void on_cpu_slider_changed(GtkRange *range, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    int val = (int)lrint(gtk_range_get_value(range));
    if (ui->sw_fan_link && adw_switch_row_get_active(ui->sw_fan_link)) {
        ui->syncing_ui = true;
        gtk_range_set_value(GTK_RANGE(ui->scale_gpu_fan), (double)val);
        ui->syncing_ui = false;
    }
    if (ui->btn_fan_manual && !gtk_toggle_button_get_active(ui->btn_fan_manual)) {
        ui->syncing_ui = true;
        gtk_toggle_button_set_active(ui->btn_fan_manual, TRUE);
        ui->syncing_ui = false;
    }
    update_fan_pct_labels(ui);
}

static void on_gpu_slider_changed(GtkRange *range, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    int val = (int)lrint(gtk_range_get_value(range));
    if (ui->sw_fan_link && adw_switch_row_get_active(ui->sw_fan_link)) {
        ui->syncing_ui = true;
        gtk_range_set_value(GTK_RANGE(ui->scale_cpu_fan), (double)val);
        ui->syncing_ui = false;
    }
    if (ui->btn_fan_manual && !gtk_toggle_button_get_active(ui->btn_fan_manual)) {
        ui->syncing_ui = true;
        gtk_toggle_button_set_active(ui->btn_fan_manual, TRUE);
        ui->syncing_ui = false;
    }
    update_fan_pct_labels(ui);
}

static void on_fan_apply_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int cpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_cpu_fan)));
    int gpu = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_gpu_fan)));
    apply_fan_values(ui, cpu, gpu);
}

static void on_preset_clicked(GtkButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int pct = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "ls-fan-pct"));
    apply_fan_values(ui, pct, pct);
}

static GtkWidget *make_rpm_card(const char *title, GtkLabel **val_out) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(card, "ls-card");
    gtk_widget_set_hexpand(card, TRUE);

    GtkWidget *lbl = gtk_label_new(title);
    gtk_widget_add_css_class(lbl, "ls-metric-label");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_append(GTK_BOX(card), lbl);

    GtkWidget *val = gtk_label_new(ls_tr(STR_COMMON_NA));
    gtk_widget_add_css_class(val, "ls-metric-value");
    gtk_widget_add_css_class(val, "ls-fan-accent");
    gtk_label_set_xalign(GTK_LABEL(val), 0.0f);
    gtk_box_append(GTK_BOX(card), val);

    if (val_out)
        *val_out = GTK_LABEL(val);
    return card;
}

GtkWidget *ls_ui_build_fans_tab(ls_app_ui_t *ui) {
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());
    bool supported = ls_backend_has_feature(&ui->backend, LS_FEAT_FAN_SPEED);

    /* 1. Live Fan RPM Cards */
    AdwPreferencesGroup *rpm_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(rpm_grp, ls_tr(STR_FAN_LIVE_TITLE));

    GtkWidget *rpm_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_set_homogeneous(GTK_BOX(rpm_box), TRUE);
    gtk_box_append(GTK_BOX(rpm_box), make_rpm_card(ls_tr(STR_DASH_CPU_FAN), &ui->lbl_fans_cpu_rpm));
    gtk_box_append(GTK_BOX(rpm_box), make_rpm_card(ls_tr(STR_DASH_GPU_FAN), &ui->lbl_fans_gpu_rpm));
    adw_preferences_group_add(rpm_grp, rpm_box);
    adw_preferences_page_add(page, rpm_grp);

    if (!supported) {
        AdwPreferencesGroup *na_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ls_tr(STR_FAN_UNSUPPORTED));
        gtk_widget_set_sensitive(GTK_WIDGET(row), FALSE);
        adw_preferences_group_add(na_grp, GTK_WIDGET(row));
        adw_preferences_page_add(page, na_grp);
        return GTK_WIDGET(page);
    }

    /* 2. Mode Selector (Auto / Max CoolBoost / Manual) */
    AdwPreferencesGroup *mode_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(mode_grp, ls_tr(STR_FAN_MODE_TITLE));
    adw_preferences_group_set_description(mode_grp, ls_tr(STR_FAN_MODE_DESC));

    GtkWidget *mode_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(mode_box, "linked");
    gtk_box_set_homogeneous(GTK_BOX(mode_box), TRUE);

    ui->btn_fan_auto   = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label(ls_tr(STR_FAN_MODE_AUTO)));
    ui->btn_fan_max    = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label(ls_tr(STR_FAN_MODE_MAX)));
    ui->btn_fan_manual = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label(ls_tr(STR_FAN_MODE_MANUAL)));

    gtk_toggle_button_set_group(ui->btn_fan_max, ui->btn_fan_auto);
    gtk_toggle_button_set_group(ui->btn_fan_manual, ui->btn_fan_auto);

    g_signal_connect(ui->btn_fan_auto,   "toggled", G_CALLBACK(on_fan_mode_auto), ui);
    g_signal_connect(ui->btn_fan_max,    "toggled", G_CALLBACK(on_fan_mode_max), ui);
    g_signal_connect(ui->btn_fan_manual, "toggled", G_CALLBACK(on_fan_mode_manual), ui);

    gtk_box_append(GTK_BOX(mode_box), GTK_WIDGET(ui->btn_fan_auto));
    gtk_box_append(GTK_BOX(mode_box), GTK_WIDGET(ui->btn_fan_max));
    gtk_box_append(GTK_BOX(mode_box), GTK_WIDGET(ui->btn_fan_manual));
    adw_preferences_group_add(mode_grp, mode_box);
    adw_preferences_page_add(page, mode_grp);

    /* 3. Quick Presets */
    AdwPreferencesGroup *pre_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(pre_grp, ls_tr(STR_FAN_PRESETS_TITLE));

    GtkWidget *pre_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_set_homogeneous(GTK_BOX(pre_box), TRUE);
    static const struct { ls_str_id_t label; int pct; } presets[] = {
        { STR_FAN_PRESET_AUTO,   0 },
        { STR_FAN_PRESET_QUIET,  35 },
        { STR_FAN_PRESET_GAMING, 70 },
        { STR_FAN_PRESET_MAX,    100 },
    };
    for (size_t i = 0; i < sizeof(presets) / sizeof(presets[0]); i++) {
        GtkWidget *b = gtk_button_new_with_label(ls_tr(presets[i].label));
        gtk_widget_add_css_class(b, "ls-preset-btn");
        g_object_set_data(G_OBJECT(b), "ls-fan-pct", GINT_TO_POINTER(presets[i].pct));
        g_signal_connect(b, "clicked", G_CALLBACK(on_preset_clicked), ui);
        gtk_box_append(GTK_BOX(pre_box), b);
    }
    adw_preferences_group_add(pre_grp, pre_box);
    adw_preferences_page_add(page, pre_grp);

    /* 4. Custom Fan Sliders */
    AdwPreferencesGroup *man_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(man_grp, ls_tr(STR_FAN_MANUAL_TITLE));

    ui->sw_fan_link = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_fan_link), ls_tr(STR_FAN_LINK_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_fan_link), ls_tr(STR_FAN_LINK_DESC));
    adw_switch_row_set_active(ui->sw_fan_link, TRUE);
    adw_preferences_group_add(man_grp, GTK_WIDGET(ui->sw_fan_link));

    /* CPU slider row */
    AdwActionRow *cpu_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cpu_row), ls_tr(STR_FAN_CPU_SLIDER));
    ui->scale_cpu_fan = GTK_SCALE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1));
    gtk_widget_set_size_request(GTK_WIDGET(ui->scale_cpu_fan), 220, -1);
    gtk_scale_set_draw_value(ui->scale_cpu_fan, FALSE);
    gtk_widget_set_valign(GTK_WIDGET(ui->scale_cpu_fan), GTK_ALIGN_CENTER);
    g_signal_connect(ui->scale_cpu_fan, "value-changed", G_CALLBACK(on_cpu_slider_changed), ui);
    ui->lbl_cpu_fan_pct = GTK_LABEL(gtk_label_new("0%"));
    gtk_widget_set_size_request(GTK_WIDGET(ui->lbl_cpu_fan_pct), 76, -1);
    gtk_label_set_xalign(ui->lbl_cpu_fan_pct, 1.0f);
    gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_cpu_fan_pct), "ls-mono");
    adw_action_row_add_suffix(cpu_row, GTK_WIDGET(ui->scale_cpu_fan));
    adw_action_row_add_suffix(cpu_row, GTK_WIDGET(ui->lbl_cpu_fan_pct));
    adw_preferences_group_add(man_grp, GTK_WIDGET(cpu_row));

    /* GPU slider row */
    AdwActionRow *gpu_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(gpu_row), ls_tr(STR_FAN_GPU_SLIDER));
    ui->scale_gpu_fan = GTK_SCALE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1));
    gtk_widget_set_size_request(GTK_WIDGET(ui->scale_gpu_fan), 220, -1);
    gtk_scale_set_draw_value(ui->scale_gpu_fan, FALSE);
    gtk_widget_set_valign(GTK_WIDGET(ui->scale_gpu_fan), GTK_ALIGN_CENTER);
    g_signal_connect(ui->scale_gpu_fan, "value-changed", G_CALLBACK(on_gpu_slider_changed), ui);
    ui->lbl_gpu_fan_pct = GTK_LABEL(gtk_label_new("0%"));
    gtk_widget_set_size_request(GTK_WIDGET(ui->lbl_gpu_fan_pct), 76, -1);
    gtk_label_set_xalign(ui->lbl_gpu_fan_pct, 1.0f);
    gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_gpu_fan_pct), "ls-mono");
    adw_action_row_add_suffix(gpu_row, GTK_WIDGET(ui->scale_gpu_fan));
    adw_action_row_add_suffix(gpu_row, GTK_WIDGET(ui->lbl_gpu_fan_pct));
    adw_preferences_group_add(man_grp, GTK_WIDGET(gpu_row));

    /* Safety callout for 1-19% */
    ui->box_fan_safety = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(ui->box_fan_safety, "ls-notice-warn");
    gtk_widget_set_margin_top(ui->box_fan_safety, 8);
    GtkWidget *wicon = gtk_image_new_from_icon_name("dialog-warning-symbolic");
    GtkWidget *wlbl = gtk_label_new(ls_tr(STR_FAN_SAFETY_NOTE));
    gtk_label_set_wrap(GTK_LABEL(wlbl), TRUE);
    gtk_label_set_xalign(GTK_LABEL(wlbl), 0.0f);
    gtk_box_append(GTK_BOX(ui->box_fan_safety), wicon);
    gtk_box_append(GTK_BOX(ui->box_fan_safety), wlbl);
    gtk_widget_set_visible(ui->box_fan_safety, FALSE);
    adw_preferences_group_add(man_grp, ui->box_fan_safety);

    /* Apply button */
    GtkWidget *apply_btn = gtk_button_new_with_label(ls_tr(STR_FAN_APPLY));
    gtk_widget_add_css_class(apply_btn, "suggested-action");
    gtk_widget_add_css_class(apply_btn, "pill");
    gtk_widget_set_halign(apply_btn, GTK_ALIGN_END);
    gtk_widget_set_margin_top(apply_btn, 10);
    g_signal_connect(apply_btn, "clicked", G_CALLBACK(on_fan_apply_clicked), ui);
    adw_preferences_group_add(man_grp, apply_btn);

    adw_preferences_page_add(page, man_grp);
    return GTK_WIDGET(page);
}

void ls_ui_sync_fans(ls_app_ui_t *ui) {
    if (!ui || !ui->scale_cpu_fan || !ui->scale_gpu_fan)
        return;

    int cpu = ui->backend.state.cpu_fan_pct;
    int gpu = ui->backend.state.gpu_fan_pct;

    gtk_range_set_value(GTK_RANGE(ui->scale_cpu_fan), (double)cpu);
    gtk_range_set_value(GTK_RANGE(ui->scale_gpu_fan), (double)gpu);
    update_fan_pct_labels(ui);

    if (cpu == 0 && gpu == 0)
        gtk_toggle_button_set_active(ui->btn_fan_auto, TRUE);
    else if (cpu == 100 && gpu == 100)
        gtk_toggle_button_set_active(ui->btn_fan_max, TRUE);
    else
        gtk_toggle_button_set_active(ui->btn_fan_manual, TRUE);
}

void ls_ui_fans_update_telemetry(ls_app_ui_t *ui, const ls_telemetry_t *tel) {
    if (!ui || !tel)
        return;
    char buf[32];
    if (ui->lbl_fans_cpu_rpm) {
        if (tel->has_cpu_fan) {
            snprintf(buf, sizeof(buf), "%d %s", tel->cpu_fan_rpm, ls_tr(STR_COMMON_RPM));
            gtk_label_set_text(ui->lbl_fans_cpu_rpm, buf);
        } else {
            gtk_label_set_text(ui->lbl_fans_cpu_rpm, ls_tr(STR_COMMON_NA));
        }
    }
    if (ui->lbl_fans_gpu_rpm) {
        if (tel->has_gpu_fan) {
            snprintf(buf, sizeof(buf), "%d %s", tel->gpu_fan_rpm, ls_tr(STR_COMMON_RPM));
            gtk_label_set_text(ui->lbl_fans_gpu_rpm, buf);
        } else {
            gtk_label_set_text(ui->lbl_fans_gpu_rpm, ls_tr(STR_COMMON_NA));
        }
    }
}
