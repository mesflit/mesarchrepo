#define _GNU_SOURCE
#include "ui.h"
#include "style.h"
#include "version.h"

#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    ls_app_ui_t *ui;
    ls_feature_id_t feat;
    char val[128];
    ls_write_done_cb done_cb;
} async_write_ctx_t;

void ls_ui_toast(ls_app_ui_t *ui, const char *msg) {
    if (!ui || !ui->toast_overlay || !msg || !*msg)
        return;
    AdwToast *toast = adw_toast_new(msg);
    adw_toast_set_timeout(toast, 3);
    adw_toast_overlay_add_toast(ui->toast_overlay, toast);
}

static void on_pkexec_finished(GObject *source, GAsyncResult *res, gpointer user_data) {
    GSubprocess *proc = G_SUBPROCESS(source);
    async_write_ctx_t *wctx = (async_write_ctx_t *)user_data;
    GError *err = NULL;

    gboolean waited = g_subprocess_wait_finish(proc, res, &err);
    bool success = false;

    if (waited && g_subprocess_get_if_exited(proc)) {
        int code = g_subprocess_get_exit_status(proc);
        if (code == 0) {
            ls_backend_apply_cached(&wctx->ui->backend, wctx->feat, wctx->val);
            ls_ui_toast(wctx->ui, ls_tr(STR_TOAST_APPLIED));
            success = true;
        } else if (code == 126 || code == 127) {
            ls_ui_toast(wctx->ui, ls_tr(STR_TOAST_AUTH_CANCELLED));
        } else {
            ls_ui_toast(wctx->ui, ls_tr(STR_TOAST_WRITE_FAILED));
        }
    } else {
        ls_ui_toast(wctx->ui, ls_tr(STR_TOAST_WRITE_FAILED));
    }

    if (err)
        g_error_free(err);

    if (wctx->done_cb)
        wctx->done_cb(wctx->ui, success);
    ls_ui_sync_all_tabs(wctx->ui);
    g_object_unref(proc);
    g_free(wctx);
}

void ls_ui_write_feature(ls_app_ui_t *ui, ls_feature_id_t feat,
                         const char *val, ls_write_done_cb done_cb) {
    if (!ui || !val)
        return;

    ls_write_res_t res = ls_backend_write_direct(&ui->backend, feat, val);
    if (res == LS_WRITE_OK) {
        ls_ui_toast(ui, ls_tr(STR_TOAST_APPLIED));
        if (done_cb)
            done_cb(ui, true);
        ls_ui_sync_all_tabs(ui);
        return;
    }

    if (res == LS_WRITE_NEED_AUTH) {
        const char *key = ls_feature_to_key(feat);
        if (!key) {
            ls_ui_toast(ui, ls_tr(STR_TOAST_WRITE_FAILED));
            if (done_cb) done_cb(ui, false);
            ls_ui_sync_all_tabs(ui);
            return;
        }

        GError *err = NULL;
        GSubprocess *proc = g_subprocess_new(
            G_SUBPROCESS_FLAGS_NONE, &err,
            "pkexec", LS_HELPER_PATH, key, val, NULL);

        if (!proc) {
            if (err) g_error_free(err);
            ls_ui_toast(ui, ls_tr(STR_TOAST_WRITE_FAILED));
            if (done_cb) done_cb(ui, false);
            ls_ui_sync_all_tabs(ui);
            return;
        }

        async_write_ctx_t *wctx = g_new0(async_write_ctx_t, 1);
        wctx->ui = ui;
        wctx->feat = feat;
        snprintf(wctx->val, sizeof(wctx->val), "%s", val);
        wctx->done_cb = done_cb;

        g_subprocess_wait_async(proc, NULL, on_pkexec_finished, wctx);
        return;
    }

    ls_ui_toast(ui, ls_tr(STR_TOAST_WRITE_FAILED));
    if (done_cb)
        done_cb(ui, false);
    ls_ui_sync_all_tabs(ui);
}

/* --- Turbo state POLLPRI|POLLERR watcher --- */

static void stop_turbo_watcher(ls_app_ui_t *ui) {
    if (ui->turbo_source_id > 0) {
        g_source_remove(ui->turbo_source_id);
        ui->turbo_source_id = 0;
    }
    if (ui->turbo_fd >= 0) {
        close(ui->turbo_fd);
        ui->turbo_fd = -1;
    }
}

static gboolean on_turbo_fd_event(gint fd, GIOCondition cond, gpointer user_data) {
    (void)cond;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    char buf[16] = {0};
    if (lseek(fd, 0, SEEK_SET) == 0) {
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        if (n > 0) {
            while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
                buf[--n] = '\0';
            int v = 0;
            if (ls_validate_bool01(buf, &v)) {
                ui->backend.state.turbo_state = v;
                ls_ui_sync_dashboard(ui);
            }
        }
    }
    return G_SOURCE_CONTINUE;
}

static void start_turbo_watcher(ls_app_ui_t *ui) {
    stop_turbo_watcher(ui);
    if (ui->backend.demo_mode || !ui->backend.has_turbo_state || !ui->backend.turbo_state_path[0])
        return;

    int fd = open(ui->backend.turbo_state_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;

    /* Initial read clears existing sysfs notification state before polling */
    char buf[16];
    if (read(fd, buf, sizeof(buf) - 1) < 0) {
        /* non-fatal: fd still polls for sysfs notifications */
    }

    ui->turbo_fd = fd;
    ui->turbo_source_id = g_unix_fd_add(fd, (GIOCondition)(G_IO_PRI | G_IO_ERR),
                                        on_turbo_fd_event, ui);
}

/* --- Telemetry polling (auto-paused when inactive/unmapped) --- */

void ls_ui_update_telemetry(ls_app_ui_t *ui) {
    if (!ui)
        return;
    ls_telemetry_t tel;
    ls_backend_read_telemetry(&ui->backend, &tel);
    ls_ui_dashboard_update_telemetry(ui, &tel);
    ls_ui_fans_update_telemetry(ui, &tel);
}

static gboolean on_telemetry_tick(gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    ls_ui_update_telemetry(ui);
    return G_SOURCE_CONTINUE;
}

static void update_polling_state(ls_app_ui_t *ui) {
    if (!ui || !ui->window)
        return;

    gboolean mapped = gtk_widget_get_mapped(GTK_WIDGET(ui->window));
    gboolean active = gtk_window_is_active(GTK_WINDOW(ui->window));
    gboolean should_poll = mapped && active;

    if (should_poll && ui->telemetry_timer_id == 0) {
        ls_ui_update_telemetry(ui);
        ui->telemetry_timer_id = g_timeout_add(1500, on_telemetry_tick, ui);
    } else if (!should_poll && ui->telemetry_timer_id != 0) {
        g_source_remove(ui->telemetry_timer_id);
        ui->telemetry_timer_id = 0;
    }
}

static void on_window_activity_changed(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)obj;
    (void)pspec;
    update_polling_state((ls_app_ui_t *)user_data);
}

void ls_ui_sync_all_tabs(ls_app_ui_t *ui) {
    if (!ui)
        return;
    ui->syncing_ui = true;
    ls_ui_sync_dashboard(ui);
    ls_ui_sync_fans(ui);
    ls_ui_sync_rgb(ui);
    ls_ui_sync_hardware(ui);
    ls_ui_sync_settings(ui);
    ui->syncing_ui = false;
}

static void on_banner_button_clicked(AdwBanner *banner, gpointer user_data) {
    (void)banner;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;

    if (ui->backend.demo_mode) {
        ls_backend_set_demo(&ui->backend, false);
        ls_ui_rebuild(ui);
    } else if (!ui->backend.module_loaded || ui->backend.acer_wmi_conflict) {
        ls_backend_set_demo(&ui->backend, true);
        ls_ui_rebuild(ui);
    } else {
        adw_view_stack_set_visible_child_name(ui->stack, "settings");
    }
}

static void configure_banner_and_pill(ls_app_ui_t *ui) {
    /* Status pill */
    const char *pill_text = ls_tr(STR_PILL_INACTIVE);
    const char *pill_class = "ls-pill-inactive";

    if (ui->backend.demo_mode) {
        pill_text = ls_tr(STR_PILL_DEMO);
        pill_class = "ls-pill-demo";
    } else if (ui->backend.model == LS_MODEL_PREDATOR) {
        pill_text = ls_tr(STR_PILL_PREDATOR);
        pill_class = "ls-pill-predator";
    } else if (ui->backend.model == LS_MODEL_NITRO) {
        pill_text = ls_tr(STR_PILL_NITRO);
        pill_class = "ls-pill-nitro";
    } else if (ui->backend.module_loaded) {
        pill_text = ls_tr(STR_PILL_GENERIC);
        pill_class = "ls-pill-predator";
    }

    gtk_label_set_text(ui->status_pill, pill_text);
    gtk_widget_add_css_class(GTK_WIDGET(ui->status_pill), "ls-pill");
    gtk_widget_add_css_class(GTK_WIDGET(ui->status_pill), pill_class);

    /* Non-intrusive top banner */
    if (ui->backend.demo_mode) {
        adw_banner_set_title(ui->banner, ls_tr(STR_BANNER_DEMO_ACTIVE));
        adw_banner_set_button_label(ui->banner, ls_tr(STR_BANNER_BTN_EXIT_DEMO));
        adw_banner_set_revealed(ui->banner, TRUE);
    } else if (ui->backend.acer_wmi_conflict) {
        adw_banner_set_title(ui->banner, ls_tr(STR_BANNER_CONFLICT));
        adw_banner_set_button_label(ui->banner, ls_tr(STR_BANNER_BTN_DEMO));
        adw_banner_set_revealed(ui->banner, TRUE);
    } else if (!ui->backend.module_loaded) {
        adw_banner_set_title(ui->banner, ls_tr(STR_BANNER_NO_DRIVER));
        adw_banner_set_button_label(ui->banner, ls_tr(STR_BANNER_BTN_DEMO));
        adw_banner_set_revealed(ui->banner, TRUE);
    } else if (!ui->backend.in_linuwu_group) {
        adw_banner_set_title(ui->banner, ls_tr(STR_BANNER_NO_GROUP));
        adw_banner_set_button_label(ui->banner, ls_tr(STR_BANNER_BTN_DIAG));
        adw_banner_set_revealed(ui->banner, TRUE);
    } else {
        adw_banner_set_revealed(ui->banner, FALSE);
    }
}

static void clear_widget_refs(ls_app_ui_t *ui) {
    ui->toast_overlay = NULL;
    ui->stack = NULL;
    ui->header_switcher = NULL;
    ui->bottom_switcher = NULL;
    ui->banner = NULL;
    ui->status_pill = NULL;

    ui->lbl_cpu_temp = NULL;
    ui->lbl_gpu_temp = NULL;
    ui->lbl_sys_temp = NULL;
    ui->lbl_cpu_fan = NULL;
    ui->lbl_gpu_fan = NULL;
    ui->lbl_bat_val = NULL;
    ui->lbl_bat_sub = NULL;
    memset(ui->profile_buttons, 0, sizeof(ui->profile_buttons));
    ui->profile_btn_count = 0;
    ui->lbl_turbo_badge = NULL;
    ui->lbl_ov_model = NULL;
    ui->lbl_ov_fan = NULL;
    ui->lbl_ov_limiter = NULL;
    ui->lbl_ov_usb = NULL;
    ui->lbl_ov_timeout = NULL;

    ui->lbl_fans_cpu_rpm = NULL;
    ui->lbl_fans_gpu_rpm = NULL;
    ui->btn_fan_auto = NULL;
    ui->btn_fan_max = NULL;
    ui->btn_fan_manual = NULL;
    ui->sw_fan_link = NULL;
    ui->scale_cpu_fan = NULL;
    ui->scale_gpu_fan = NULL;
    ui->lbl_cpu_fan_pct = NULL;
    ui->lbl_gpu_fan_pct = NULL;
    ui->box_fan_safety = NULL;

    ui->rgb_preview_area = NULL;
    ui->btn_rgb_per_zone = NULL;
    ui->btn_rgb_effects = NULL;
    ui->rgb_mode_stack = NULL;
    memset(ui->zone_btns, 0, sizeof(ui->zone_btns));
    ui->scale_pz_bright = NULL;
    ui->lbl_pz_bright = NULL;
    ui->combo_effect = NULL;
    ui->scale_fx_speed = NULL;
    ui->lbl_fx_speed = NULL;
    ui->scale_fx_bright = NULL;
    ui->lbl_fx_bright = NULL;
    ui->combo_fx_dir = NULL;
    ui->btn_fx_color = NULL;
    ui->row_fx_color = NULL;
    ui->sw_kb_timeout = NULL;

    ui->sw_bat_limiter = NULL;
    ui->row_bat_calib = NULL;
    ui->btn_bat_calib = NULL;
    ui->combo_usb_charge = NULL;
    ui->sw_lcd_override = NULL;
    ui->sw_boot_sound = NULL;

    ui->sw_autostart = NULL;
    ui->combo_lang = NULL;
    ui->sw_demo_mode = NULL;
}

static void apply_narrow_layout(ls_app_ui_t *ui, gboolean narrow) {
    if (!ui)
        return;
    if (ui->header_switcher)
        gtk_widget_set_visible(GTK_WIDGET(ui->header_switcher), !narrow);
    if (ui->bottom_switcher)
        adw_view_switcher_bar_set_reveal(ui->bottom_switcher, narrow);
}

static void on_bp_apply(AdwBreakpoint *bp, gpointer user_data) {
    (void)bp;
    apply_narrow_layout((ls_app_ui_t *)user_data, TRUE);
}

static void on_bp_unapply(AdwBreakpoint *bp, gpointer user_data) {
    (void)bp;
    apply_narrow_layout((ls_app_ui_t *)user_data, FALSE);
}

static void build_window_content(ls_app_ui_t *ui, const char *initial_tab) {
    clear_widget_refs(ui);

    gtk_window_set_title(GTK_WINDOW(ui->window), ls_tr(STR_APP_TITLE));

    AdwToolbarView *toolbar_view = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());

    /* Header bar */
    AdwHeaderBar *header = ADW_HEADER_BAR(adw_header_bar_new());
    ui->stack = ADW_VIEW_STACK(adw_view_stack_new());

    ui->header_switcher = ADW_VIEW_SWITCHER(adw_view_switcher_new());
    adw_view_switcher_set_stack(ui->header_switcher, ui->stack);
    adw_view_switcher_set_policy(ui->header_switcher, ADW_VIEW_SWITCHER_POLICY_WIDE);
    adw_header_bar_set_title_widget(header, GTK_WIDGET(ui->header_switcher));

    ui->status_pill = GTK_LABEL(gtk_label_new(""));
    gtk_widget_set_valign(GTK_WIDGET(ui->status_pill), GTK_ALIGN_CENTER);
    adw_header_bar_pack_end(header, GTK_WIDGET(ui->status_pill));

    adw_toolbar_view_add_top_bar(toolbar_view, GTK_WIDGET(header));

    /* Banner */
    ui->banner = ADW_BANNER(adw_banner_new(""));
    g_signal_connect(ui->banner, "button-clicked", G_CALLBACK(on_banner_button_clicked), ui);
    adw_toolbar_view_add_top_bar(toolbar_view, GTK_WIDGET(ui->banner));
    configure_banner_and_pill(ui);

    /* Bottom switcher bar for narrow screens */
    ui->bottom_switcher = ADW_VIEW_SWITCHER_BAR(adw_view_switcher_bar_new());
    adw_view_switcher_bar_set_stack(ui->bottom_switcher, ui->stack);
    adw_toolbar_view_add_bottom_bar(toolbar_view, GTK_WIDGET(ui->bottom_switcher));

    /* 5 Tabs */
    AdwViewStackPage *page;

    page = adw_view_stack_add_titled_with_icon(
        ui->stack, ls_ui_build_dashboard_tab(ui),
        "dashboard", ls_tr(STR_TAB_DASHBOARD), "speedometer-symbolic");
    (void)page;

    page = adw_view_stack_add_titled_with_icon(
        ui->stack, ls_ui_build_fans_tab(ui),
        "fans", ls_tr(STR_TAB_FANS), "weather-windy-symbolic");
    (void)page;

    page = adw_view_stack_add_titled_with_icon(
        ui->stack, ls_ui_build_rgb_tab(ui),
        "rgb", ls_tr(STR_TAB_RGB), "input-keyboard-symbolic");
    (void)page;

    page = adw_view_stack_add_titled_with_icon(
        ui->stack, ls_ui_build_hardware_tab(ui),
        "hardware", ls_tr(STR_TAB_HARDWARE), "battery-level-80-symbolic");
    (void)page;

    page = adw_view_stack_add_titled_with_icon(
        ui->stack, ls_ui_build_settings_tab(ui),
        "settings", ls_tr(STR_TAB_SETTINGS), "emblem-system-symbolic");
    (void)page;

    if (initial_tab && *initial_tab)
        adw_view_stack_set_visible_child_name(ui->stack, initial_tab);

    /* Toast overlay wraps the main stack */
    ui->toast_overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(ui->toast_overlay, GTK_WIDGET(ui->stack));
    adw_toolbar_view_set_content(toolbar_view, GTK_WIDGET(ui->toast_overlay));

    adw_application_window_set_content(ui->window, GTK_WIDGET(toolbar_view));

    /* Apply current breakpoint layout state */
    gboolean is_narrow = (adw_application_window_get_current_breakpoint(ui->window) != NULL);
    apply_narrow_layout(ui, is_narrow);

    ls_ui_sync_all_tabs(ui);
    ls_ui_update_telemetry(ui);
    start_turbo_watcher(ui);
}

void ls_ui_rebuild(ls_app_ui_t *ui) {
    if (!ui || !ui->window)
        return;
    char current_tab[32] = "dashboard";
    if (ui->stack) {
        const char *name = adw_view_stack_get_visible_child_name(ui->stack);
        if (name && *name)
            snprintf(current_tab, sizeof(current_tab), "%s", name);
    }
    build_window_content(ui, current_tab);
}

static void on_window_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->telemetry_timer_id > 0) {
        g_source_remove(ui->telemetry_timer_id);
        ui->telemetry_timer_id = 0;
    }
    stop_turbo_watcher(ui);
}

static void on_app_activate(GtkApplication *app, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;

    if (ui->window) {
        gtk_window_present(GTK_WINDOW(ui->window));
        return;
    }

    /* Dark-first Adwaita theme */
    AdwStyleManager *style_mgr = adw_style_manager_get_default();
    adw_style_manager_set_color_scheme(style_mgr, ADW_COLOR_SCHEME_PREFER_DARK);

    /* Load embedded CSS */
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, LS_APP_CSS);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    ui->window = ADW_APPLICATION_WINDOW(adw_application_window_new(app));
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 940, 680);
    gtk_widget_set_size_request(GTK_WIDGET(ui->window), 360, 480);

    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 720sp"));
    g_signal_connect(bp, "apply", G_CALLBACK(on_bp_apply), ui);
    g_signal_connect(bp, "unapply", G_CALLBACK(on_bp_unapply), ui);
    adw_application_window_add_breakpoint(ui->window, bp);

    g_signal_connect(ui->window, "notify::is-active",
                     G_CALLBACK(on_window_activity_changed), ui);
    g_signal_connect(ui->window, "notify::mapped",
                     G_CALLBACK(on_window_activity_changed), ui);
    g_signal_connect(ui->window, "destroy",
                     G_CALLBACK(on_window_destroy), ui);

    build_window_content(ui, "dashboard");
    gtk_window_present(GTK_WINDOW(ui->window));
    update_polling_state(ui);
}

int ls_ui_run(int argc, char **argv, bool demo_mode) {
    ls_app_ui_t ui;
    memset(&ui, 0, sizeof(ui));
    ui.turbo_fd = -1;
    ui.start_demo = demo_mode;

    /* Load config & apply saved language (or auto-detect env) */
    ls_config_load(&ui.config, NULL);
    if (ui.config.lang[0])
        ls_i18n_set_lang(ls_i18n_parse_code(ui.config.lang));
    else
        ls_i18n_set_lang(ls_i18n_detect_env());

    /* Initialize hardware backend */
    ls_backend_init(&ui.backend, NULL, demo_mode);

    ui.app = adw_application_new(LS_APP_ID, G_APPLICATION_NON_UNIQUE);
    g_signal_connect(ui.app, "activate", G_CALLBACK(on_app_activate), &ui);

    /* We already parsed our own CLI flags in main.c; pass argv[0] only to GApplication */
    char *gtk_argv[2] = { (argc > 0 && argv && argv[0]) ? argv[0] : "linuwu-sense-gui", NULL };
    int status = g_application_run(G_APPLICATION(ui.app), 1, gtk_argv);

    if (ui.telemetry_timer_id > 0)
        g_source_remove(ui.telemetry_timer_id);
    stop_turbo_watcher(&ui);
    g_object_unref(ui.app);
    return status;
}
