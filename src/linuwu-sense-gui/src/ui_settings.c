#include "ui.h"
#include "version.h"

#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>

static GtkWidget *make_diag_row(const char *title, const char *subtitle,
                                const char *badge_text, bool is_ok, bool is_muted) {
    AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
    if (subtitle && *subtitle)
        adw_action_row_set_subtitle(row, subtitle);

    const char *icon_name = is_muted ? "dialog-information-symbolic"
                                     : (is_ok ? "emblem-ok-symbolic" : "dialog-warning-symbolic");
    GtkWidget *icon = gtk_image_new_from_icon_name(icon_name);
    adw_action_row_add_prefix(row, icon);

    GtkWidget *badge = gtk_label_new(badge_text);
    gtk_widget_set_valign(badge, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(badge, "ls-badge");
    gtk_widget_add_css_class(badge, is_muted ? "ls-badge-muted"
                                             : (is_ok ? "ls-badge-ok" : "ls-badge-warn"));
    adw_action_row_add_suffix(row, badge);

    return GTK_WIDGET(row);
}

static void on_rescan_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    ls_backend_rescan(&ui->backend);
    ls_ui_rebuild(ui);
    ls_ui_toast(ui, ls_tr(STR_TOAST_REFRESHED));
}

static void on_save_profile_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    ls_config_capture_from_backend(&ui->config, &ui->backend);
    ui->config.restore_on_login = ls_config_is_autostart_enabled(NULL);
    if (ls_config_save(&ui->config, NULL))
        ls_ui_toast(ui, ls_tr(STR_TOAST_SAVED));
    else
        ls_ui_toast(ui, ls_tr(STR_TOAST_SAVE_FAILED));
}

static void on_autostart_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;

    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    if (ls_config_set_autostart(active, NULL)) {
        ui->config.restore_on_login = active;
        if (active && !ui->config.has_saved_profile)
            ls_config_capture_from_backend(&ui->config, &ui->backend);
        ls_config_save(&ui->config, NULL);
        ls_ui_toast(ui, active ? ls_tr(STR_TOAST_AUTOSTART_ON) : ls_tr(STR_TOAST_AUTOSTART_OFF));
    } else {
        ls_ui_toast(ui, ls_tr(STR_TOAST_SAVE_FAILED));
        ui->syncing_ui = true;
        adw_switch_row_set_active(ADW_SWITCH_ROW(obj), !active);
        ui->syncing_ui = false;
    }
}

static void on_lang_selected(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;

    guint sel = adw_combo_row_get_selected(ADW_COMBO_ROW(obj));
    ls_lang_t next = (sel == 1) ? LS_LANG_TR : LS_LANG_EN;
    if (next == ls_i18n_get_lang())
        return;

    ls_i18n_set_lang(next);
    snprintf(ui->config.lang, sizeof(ui->config.lang), "%s", ls_i18n_lang_code(next));
    ls_config_save(&ui->config, NULL);
    ls_ui_rebuild(ui);
}

static void on_demo_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;

    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    ls_backend_set_demo(&ui->backend, active);
    ls_ui_rebuild(ui);
}

static void on_about_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;

    AdwAboutDialog *about = ADW_ABOUT_DIALOG(adw_about_dialog_new());
    adw_about_dialog_set_application_name(about, LS_APP_NAME);
    adw_about_dialog_set_application_icon(about, "linuwu-sense-gui");
    adw_about_dialog_set_version(about, LS_APP_VERSION);
    adw_about_dialog_set_developer_name(about, "MesArch");
    adw_about_dialog_set_license_type(about, GTK_LICENSE_GPL_3_0);
    adw_about_dialog_set_website(about, "https://github.com/0x7375646F/Linuwu-Sense");
    adw_about_dialog_set_comments(about, ls_tr(STR_SET_ABOUT_DESC));

    adw_dialog_present(ADW_DIALOG(about), GTK_WIDGET(ui->window));
}

GtkWidget *ls_ui_build_settings_tab(ls_app_ui_t *ui) {
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());

    /* 1. System Diagnostics */
    AdwPreferencesGroup *diag_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(diag_grp, ls_tr(STR_SET_DIAG_GROUP));

    GtkWidget *rescan_btn = gtk_button_new_with_label(ls_tr(STR_SET_REFRESH_BTN));
    gtk_widget_set_valign(rescan_btn, GTK_ALIGN_CENTER);
    g_signal_connect(rescan_btn, "clicked", G_CALLBACK(on_rescan_clicked), ui);
    adw_preferences_group_set_header_suffix(diag_grp, rescan_btn);

    struct utsname uts;
    const char *kernel = (uname(&uts) == 0) ? uts.release : "unknown";

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_MODULE),
        ui->backend.module_loaded ? ui->backend.platform_base : "/sys/module/linuwu_sense",
        ui->backend.module_loaded ? ls_tr(STR_SET_LOADED) : ls_tr(STR_SET_NOT_LOADED),
        ui->backend.module_loaded, false));

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_CONFLICT),
        "/sys/module/acer_wmi",
        ui->backend.acer_wmi_conflict ? ls_tr(STR_SET_CONFLICT_FOUND) : ls_tr(STR_SET_NO_CONFLICT),
        !ui->backend.acer_wmi_conflict, false));

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_GROUP_MEM),
        ui->backend.in_linuwu_group ? ls_tr(STR_SET_IN_GROUP) : ls_tr(STR_SET_NOT_IN_GROUP),
        ui->backend.in_linuwu_group ? ls_tr(STR_SET_OK) : ls_tr(STR_SET_WARN),
        ui->backend.in_linuwu_group, false));

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_HWMON),
        ui->backend.hwmon.has_acer_hwmon ? ui->backend.hwmon.acer_hwmon_dir : "/sys/class/hwmon",
        ui->backend.hwmon.has_acer_hwmon ? ls_tr(STR_SET_DETECTED) : ls_tr(STR_SET_NOT_DETECTED),
        ui->backend.hwmon.has_acer_hwmon, !ui->backend.hwmon.has_acer_hwmon));

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_HID),
        "0CF2:5130 (hidraw)",
        ui->backend.has_enek5130 ? ls_tr(STR_SET_DETECTED) : ls_tr(STR_SET_NOT_DETECTED),
        !ui->backend.has_enek5130, !ui->backend.has_enek5130));

    adw_preferences_group_add(diag_grp, make_diag_row(
        ls_tr(STR_SET_DIAG_KERNEL),
        kernel,
        ls_tr(STR_SET_OK),
        true, true));

    adw_preferences_page_add(page, diag_grp);

    /* 2. Detected Sysfs Interfaces */
    AdwPreferencesGroup *sysfs_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    AdwExpanderRow *exp = ADW_EXPANDER_ROW(adw_expander_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(exp), ls_tr(STR_SET_SYSFS_GROUP));

    for (int i = 0; i < LS_FEAT_COUNT; i++) {
        const ls_feat_info_t *fi = &ui->backend.features[i];
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ls_feature_to_key((ls_feature_id_t)i));
        adw_action_row_set_subtitle(row, fi->exists ? fi->path : ls_tr(STR_SET_SYSFS_MISSING));

        const char *st = !fi->exists ? ls_tr(STR_SET_SYSFS_MISSING)
                                     : (fi->writable ? ls_tr(STR_SET_SYSFS_RW) : ls_tr(STR_SET_SYSFS_RO));
        GtkWidget *badge = gtk_label_new(st);
        gtk_widget_set_valign(badge, GTK_ALIGN_CENTER);
        gtk_widget_add_css_class(badge, "ls-badge");
        gtk_widget_add_css_class(badge, !fi->exists ? "ls-badge-muted"
                                                    : (fi->writable ? "ls-badge-ok" : "ls-badge-warn"));
        adw_action_row_add_suffix(row, badge);
        adw_expander_row_add_row(exp, GTK_WIDGET(row));
    }
    adw_preferences_group_add(sysfs_grp, GTK_WIDGET(exp));
    adw_preferences_page_add(page, sysfs_grp);

    /* 3. Profile Persistence */
    AdwPreferencesGroup *prof_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(prof_grp, ls_tr(STR_SET_PROFILE_GROUP));

    AdwActionRow *save_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(save_row), ls_tr(STR_SET_SAVE_TITLE));
    adw_action_row_set_subtitle(save_row, ls_tr(STR_SET_SAVE_DESC));
    GtkWidget *save_btn = gtk_button_new_with_label(ls_tr(STR_SET_SAVE_BTN));
    gtk_widget_add_css_class(save_btn, "suggested-action");
    gtk_widget_set_valign(save_btn, GTK_ALIGN_CENTER);
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_profile_clicked), ui);
    adw_action_row_add_suffix(save_row, save_btn);
    adw_preferences_group_add(prof_grp, GTK_WIDGET(save_row));

    ui->sw_autostart = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_autostart), ls_tr(STR_SET_AUTOSTART_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_autostart), ls_tr(STR_SET_AUTOSTART_DESC));
    g_signal_connect(ui->sw_autostart, "notify::active", G_CALLBACK(on_autostart_toggled), ui);
    adw_preferences_group_add(prof_grp, GTK_WIDGET(ui->sw_autostart));

    adw_preferences_page_add(page, prof_grp);

    /* 4. Application Preferences */
    AdwPreferencesGroup *pref_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(pref_grp, ls_tr(STR_SET_PREFS_GROUP));

    const char *langs[] = { "English", "Türkçe", NULL };
    ui->combo_lang = ADW_COMBO_ROW(adw_combo_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->combo_lang), ls_tr(STR_SET_LANG_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->combo_lang), ls_tr(STR_SET_LANG_DESC));
    adw_combo_row_set_model(ui->combo_lang, G_LIST_MODEL(gtk_string_list_new(langs)));
    g_signal_connect(ui->combo_lang, "notify::selected", G_CALLBACK(on_lang_selected), ui);
    adw_preferences_group_add(pref_grp, GTK_WIDGET(ui->combo_lang));

    ui->sw_demo_mode = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_demo_mode), ls_tr(STR_SET_DEMO_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_demo_mode), ls_tr(STR_SET_DEMO_DESC));
    g_signal_connect(ui->sw_demo_mode, "notify::active", G_CALLBACK(on_demo_toggled), ui);
    adw_preferences_group_add(pref_grp, GTK_WIDGET(ui->sw_demo_mode));

    AdwActionRow *about_row = ADW_ACTION_ROW(adw_action_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(about_row), ls_tr(STR_SET_ABOUT_TITLE));
    adw_action_row_set_subtitle(about_row, ls_tr(STR_SET_ABOUT_DESC));
    GtkWidget *about_btn = gtk_button_new_with_label(ls_tr(STR_SET_ABOUT_BTN));
    gtk_widget_set_valign(about_btn, GTK_ALIGN_CENTER);
    g_signal_connect(about_btn, "clicked", G_CALLBACK(on_about_clicked), ui);
    adw_action_row_add_suffix(about_row, about_btn);
    adw_preferences_group_add(pref_grp, GTK_WIDGET(about_row));

    adw_preferences_page_add(page, pref_grp);

    return GTK_WIDGET(page);
}

void ls_ui_sync_settings(ls_app_ui_t *ui) {
    if (!ui)
        return;
    if (ui->sw_autostart)
        adw_switch_row_set_active(ui->sw_autostart, ls_config_is_autostart_enabled(NULL));
    if (ui->combo_lang)
        adw_combo_row_set_selected(ui->combo_lang, (ls_i18n_get_lang() == LS_LANG_TR) ? 1u : 0u);
    if (ui->sw_demo_mode)
        adw_switch_row_set_active(ui->sw_demo_mode, ui->backend.demo_mode);
}
