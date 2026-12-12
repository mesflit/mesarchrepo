#include "ui.h"

#include <stdio.h>
#include <string.h>

static void on_bat_limiter_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    ls_ui_write_feature(ui, LS_FEAT_BATTERY_LIMITER, active ? "1" : "0", NULL);
}

static void on_calib_dialog_response(AdwAlertDialog *dlg, const char *response, gpointer user_data) {
    (void)dlg;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (response && strcmp(response, "start") == 0) {
        ls_ui_write_feature(ui, LS_FEAT_BATTERY_CALIBRATION, "1", NULL);
    }
}

static void on_bat_calib_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;

    if (ui->backend.state.battery_calibration) {
        ls_ui_write_feature(ui, LS_FEAT_BATTERY_CALIBRATION, "0", NULL);
        return;
    }

    AdwAlertDialog *dlg = ADW_ALERT_DIALOG(adw_alert_dialog_new(
        ls_tr(STR_HW_CALIB_DIALOG_TITLE),
        ls_tr(STR_HW_CALIB_DIALOG_BODY)));
    adw_alert_dialog_add_responses(dlg,
        "cancel", ls_tr(STR_HW_CALIB_DIALOG_CANCEL),
        "start",  ls_tr(STR_HW_CALIB_DIALOG_CONFIRM),
        NULL);
    adw_alert_dialog_set_response_appearance(dlg, "start", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(dlg, "cancel");
    adw_alert_dialog_set_close_response(dlg, "cancel");

    g_signal_connect(dlg, "response", G_CALLBACK(on_calib_dialog_response), ui);
    adw_dialog_present(ADW_DIALOG(dlg), GTK_WIDGET(ui->window));
}

static void on_usb_charge_selected(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    static const char *const vals[] = { "0", "10", "20", "30" };
    guint sel = adw_combo_row_get_selected(ADW_COMBO_ROW(obj));
    if (sel < 4)
        ls_ui_write_feature(ui, LS_FEAT_USB_CHARGING, vals[sel], NULL);
}

static void on_lcd_override_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    ls_ui_write_feature(ui, LS_FEAT_LCD_OVERRIDE, active ? "1" : "0", NULL);
}

static void on_boot_sound_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    ls_ui_write_feature(ui, LS_FEAT_BOOT_ANIMATION_SOUND, active ? "1" : "0", NULL);
}

GtkWidget *ls_ui_build_hardware_tab(ls_app_ui_t *ui) {
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());

    bool has_lim   = ls_backend_has_feature(&ui->backend, LS_FEAT_BATTERY_LIMITER);
    bool has_cal   = ls_backend_has_feature(&ui->backend, LS_FEAT_BATTERY_CALIBRATION);
    bool has_usb   = ls_backend_has_feature(&ui->backend, LS_FEAT_USB_CHARGING);
    bool has_lcd   = ls_backend_has_feature(&ui->backend, LS_FEAT_LCD_OVERRIDE);
    bool has_boot  = ls_backend_has_feature(&ui->backend, LS_FEAT_BOOT_ANIMATION_SOUND);

    /* 1. Battery Health */
    AdwPreferencesGroup *bat_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(bat_grp, ls_tr(STR_HW_BATTERY_GROUP));

    ui->sw_bat_limiter = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_bat_limiter), ls_tr(STR_HW_LIMITER_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_bat_limiter),
                                has_lim ? ls_tr(STR_HW_LIMITER_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->sw_bat_limiter), has_lim);
    g_signal_connect(ui->sw_bat_limiter, "notify::active", G_CALLBACK(on_bat_limiter_toggled), ui);
    adw_preferences_group_add(bat_grp, GTK_WIDGET(ui->sw_bat_limiter));

    ui->row_bat_calib = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->row_bat_calib), ls_tr(STR_HW_CALIB_TITLE));
    adw_action_row_set_subtitle(ui->row_bat_calib,
                                has_cal ? ls_tr(STR_HW_CALIB_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->row_bat_calib), has_cal);
    ui->btn_bat_calib = GTK_BUTTON(gtk_button_new_with_label(ls_tr(STR_HW_CALIB_START)));
    gtk_widget_set_valign(GTK_WIDGET(ui->btn_bat_calib), GTK_ALIGN_CENTER);
    g_signal_connect(ui->btn_bat_calib, "clicked", G_CALLBACK(on_bat_calib_clicked), ui);
    adw_action_row_add_suffix(ui->row_bat_calib, GTK_WIDGET(ui->btn_bat_calib));
    adw_preferences_group_add(bat_grp, GTK_WIDGET(ui->row_bat_calib));

    adw_preferences_page_add(page, bat_grp);

    /* 2. Power Delivery */
    AdwPreferencesGroup *pwr_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(pwr_grp, ls_tr(STR_HW_POWER_GROUP));

    const char *usb_labels[] = {
        ls_tr(STR_HW_USB_OFF),
        ls_tr(STR_HW_USB_10),
        ls_tr(STR_HW_USB_20),
        ls_tr(STR_HW_USB_30),
        NULL
    };
    ui->combo_usb_charge = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->combo_usb_charge), ls_tr(STR_HW_USB_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->combo_usb_charge),
                                has_usb ? ls_tr(STR_HW_USB_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    adw_combo_row_set_model(ui->combo_usb_charge, G_LIST_MODEL(gtk_string_list_new(usb_labels)));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->combo_usb_charge), has_usb);
    g_signal_connect(ui->combo_usb_charge, "notify::selected", G_CALLBACK(on_usb_charge_selected), ui);
    adw_preferences_group_add(pwr_grp, GTK_WIDGET(ui->combo_usb_charge));

    adw_preferences_page_add(page, pwr_grp);

    /* 3. Display & Firmware */
    AdwPreferencesGroup *disp_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(disp_grp, ls_tr(STR_HW_DISPLAY_GROUP));

    ui->sw_lcd_override = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_lcd_override), ls_tr(STR_HW_LCD_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_lcd_override),
                                has_lcd ? ls_tr(STR_HW_LCD_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->sw_lcd_override), has_lcd);
    g_signal_connect(ui->sw_lcd_override, "notify::active", G_CALLBACK(on_lcd_override_toggled), ui);
    adw_preferences_group_add(disp_grp, GTK_WIDGET(ui->sw_lcd_override));

    ui->sw_boot_sound = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_boot_sound), ls_tr(STR_HW_BOOT_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_boot_sound),
                                has_boot ? ls_tr(STR_HW_BOOT_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->sw_boot_sound), has_boot);
    g_signal_connect(ui->sw_boot_sound, "notify::active", G_CALLBACK(on_boot_sound_toggled), ui);
    adw_preferences_group_add(disp_grp, GTK_WIDGET(ui->sw_boot_sound));

    adw_preferences_page_add(page, disp_grp);

    return GTK_WIDGET(page);
}

void ls_ui_sync_hardware(ls_app_ui_t *ui) {
    if (!ui)
        return;

    if (ui->sw_bat_limiter)
        adw_switch_row_set_active(ui->sw_bat_limiter, ui->backend.state.battery_limiter != 0);

    if (ui->btn_bat_calib && ui->row_bat_calib) {
        bool has_cal = ls_backend_has_feature(&ui->backend, LS_FEAT_BATTERY_CALIBRATION);
        bool active = ui->backend.state.battery_calibration != 0;
        gtk_button_set_label(ui->btn_bat_calib,
                             active ? ls_tr(STR_HW_CALIB_STOP) : ls_tr(STR_HW_CALIB_START));
        gtk_widget_remove_css_class(GTK_WIDGET(ui->btn_bat_calib), "destructive-action");
        if (active)
            gtk_widget_add_css_class(GTK_WIDGET(ui->btn_bat_calib), "destructive-action");
        if (has_cal) {
            adw_action_row_set_subtitle(ui->row_bat_calib,
                                        active ? ls_tr(STR_HW_CALIB_ACTIVE) : ls_tr(STR_HW_CALIB_DESC));
        }
    }

    if (ui->combo_usb_charge) {
        guint idx = 0;
        switch (ui->backend.state.usb_charging) {
        case 10: idx = 1; break;
        case 20: idx = 2; break;
        case 30: idx = 3; break;
        default: idx = 0; break;
        }
        adw_combo_row_set_selected(ui->combo_usb_charge, idx);
    }

    if (ui->sw_lcd_override)
        adw_switch_row_set_active(ui->sw_lcd_override, ui->backend.state.lcd_override != 0);

    if (ui->sw_boot_sound)
        adw_switch_row_set_active(ui->sw_boot_sound, ui->backend.state.boot_animation_sound != 0);
}
