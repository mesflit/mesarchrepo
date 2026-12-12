#include "ui.h"

#include <cairo.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void rgba_from_hex(uint32_t hex, GdkRGBA *out) {
    out->red   = (float)((hex >> 16) & 0xFFu) / 255.0f;
    out->green = (float)((hex >> 8)  & 0xFFu) / 255.0f;
    out->blue  = (float)(hex         & 0xFFu) / 255.0f;
    out->alpha = 1.0f;
}

static uint32_t hex_from_rgba(const GdkRGBA *c) {
    unsigned int r = (unsigned int)lrint(fmax(0.0, fmin(1.0, c->red))   * 255.0);
    unsigned int g = (unsigned int)lrint(fmax(0.0, fmin(1.0, c->green)) * 255.0);
    unsigned int b = (unsigned int)lrint(fmax(0.0, fmin(1.0, c->blue))  * 255.0);
    return ((r & 0xFFu) << 16) | ((g & 0xFFu) << 8) | (b & 0xFFu);
}

static void draw_rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    double rad = fmin(r, fmin(w, h) * 0.5);
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - rad, y + rad,     rad, -M_PI * 0.5, 0);
    cairo_arc(cr, x + w - rad, y + h - rad, rad, 0,           M_PI * 0.5);
    cairo_arc(cr, x + rad,     y + h - rad, rad, M_PI * 0.5,  M_PI);
    cairo_arc(cr, x + rad,     y + rad,     rad, M_PI,        M_PI * 1.5);
    cairo_close_path(cr);
}

static void on_rgb_preview_draw(GtkDrawingArea *area, cairo_t *cr,
                                int width, int height, gpointer user_data) {
    (void)area;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;

    bool is_per_zone = !ui->btn_rgb_effects || !gtk_toggle_button_get_active(ui->btn_rgb_effects);
    GdkRGBA zc[4];
    double bright = 1.0;

    if (is_per_zone && ui->zone_btns[0]) {
        for (int i = 0; i < 4; i++) {
            const GdkRGBA *c = gtk_color_dialog_button_get_rgba(ui->zone_btns[i]);
            if (c)
                zc[i] = *c;
            else
                rgba_from_hex(ui->backend.state.per_zone.zones[i], &zc[i]);
        }
        if (ui->scale_pz_bright)
            bright = gtk_range_get_value(GTK_RANGE(ui->scale_pz_bright)) / 100.0;
    } else {
        guint mode = ui->combo_effect ? adw_combo_row_get_selected(ui->combo_effect) : 0;
        if (ui->scale_fx_bright)
            bright = gtk_range_get_value(GTK_RANGE(ui->scale_fx_bright)) / 100.0;
        if (mode == 2 || mode == 3) {
            /* Neon / Wave rainbow preview */
            rgba_from_hex(0x00D4FF, &zc[0]);
            rgba_from_hex(0x7A2BFF, &zc[1]);
            rgba_from_hex(0xFF2A85, &zc[2]);
            rgba_from_hex(0xFFAE00, &zc[3]);
        } else {
            const GdkRGBA *c = ui->btn_fx_color ? gtk_color_dialog_button_get_rgba(ui->btn_fx_color) : NULL;
            GdkRGBA base;
            if (c)
                base = *c;
            else
                rgba_from_hex(0x00D4FF, &base);
            for (int i = 0; i < 4; i++)
                zc[i] = base;
        }
    }

    double alpha = 0.12 + 0.88 * bright;
    if (bright <= 0.01)
        alpha = 0.0;

    /* Keyboard dark base */
    draw_rounded_rect(cr, 2, 2, (double)width - 4, (double)height - 4, 10);
    cairo_set_source_rgb(cr, 0.07, 0.08, 0.11);
    cairo_fill(cr);

    /* 4-zone blended ambient glow */
    double pad = 8.0;
    double inner_w = (double)width - 2.0 * pad;
    double inner_h = (double)height - 2.0 * pad;

    if (inner_w > 20.0 && inner_h > 20.0) {
        cairo_pattern_t *grad = cairo_pattern_create_linear(pad, 0, pad + inner_w, 0);
        static const double stops[4] = { 0.12, 0.37, 0.63, 0.88 };
        for (int i = 0; i < 4; i++) {
            cairo_pattern_add_color_stop_rgba(
                grad, stops[i],
                zc[i].red, zc[i].green, zc[i].blue, alpha);
        }

        draw_rounded_rect(cr, pad, pad, inner_w, inner_h, 7);
        cairo_set_source(cr, grad);
        cairo_fill(cr);
        cairo_pattern_destroy(grad);

        /* Subtle keycap grid overlay for authentic keyboard silhouette */
        int rows = 4;
        int cols = 16;
        double gap = 3.0;
        double kw = (inner_w - gap * (cols + 1)) / (double)cols;
        double kh = (inner_h - gap * (rows + 1)) / (double)rows;

        if (kw > 4.0 && kh > 4.0) {
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < cols; c++) {
                    double kx = pad + gap + c * (kw + gap);
                    double ky = pad + gap + r * (kh + gap);
                    double w = kw;
                    /* Spacebar on bottom row */
                    if (r == 3 && c == 4) {
                        w = kw * 5.0 + gap * 4.0;
                        c += 4;
                    }
                    draw_rounded_rect(cr, kx, ky, w, kh, 3.0);
                    cairo_set_source_rgba(cr, 0.08, 0.09, 0.12, 0.72);
                    cairo_fill(cr);
                }
            }
        }
    }
}

static void queue_rgb_preview(ls_app_ui_t *ui) {
    if (ui && ui->rgb_preview_area)
        gtk_widget_queue_draw(ui->rgb_preview_area);
}

static void update_effect_sensitivity(ls_app_ui_t *ui) {
    if (!ui || !ui->combo_effect)
        return;
    guint mode = adw_combo_row_get_selected(ui->combo_effect);
    bool uses_speed = (mode != 0);
    bool uses_dir   = (mode == 3 || mode == 4);
    bool uses_color = (mode != 2 && mode != 3);

    if (ui->scale_fx_speed)
        gtk_widget_set_sensitive(GTK_WIDGET(ui->scale_fx_speed), uses_speed);
    if (ui->combo_fx_dir)
        gtk_widget_set_sensitive(GTK_WIDGET(ui->combo_fx_dir), uses_dir);
    if (ui->row_fx_color)
        gtk_widget_set_sensitive(ui->row_fx_color, uses_color);

    queue_rgb_preview(ui);
}

static void on_rgb_mode_toggled(GtkToggleButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (!gtk_toggle_button_get_active(btn) || !ui->rgb_mode_stack)
        return;
    bool per_zone = (btn == ui->btn_rgb_per_zone);
    gtk_stack_set_visible_child_name(ui->rgb_mode_stack, per_zone ? "per_zone" : "effects");
    queue_rgb_preview(ui);
}

static void on_zone_color_changed(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)obj;
    (void)pspec;
    queue_rgb_preview((ls_app_ui_t *)user_data);
}

static void on_pz_bright_changed(GtkRange *range, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int v = (int)lrint(gtk_range_get_value(range));
    if (ui->lbl_pz_bright) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", v);
        gtk_label_set_text(ui->lbl_pz_bright, buf);
    }
    queue_rgb_preview(ui);
}

static void on_sync_all_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (!ui->zone_btns[0])
        return;
    const GdkRGBA *c0 = gtk_color_dialog_button_get_rgba(ui->zone_btns[0]);
    if (!c0)
        return;
    for (int i = 1; i < 4; i++) {
        if (ui->zone_btns[i])
            gtk_color_dialog_button_set_rgba(ui->zone_btns[i], c0);
    }
    queue_rgb_preview(ui);
}

static void apply_per_zone_from_ui(ls_app_ui_t *ui) {
    uint32_t z[4] = {0};
    for (int i = 0; i < 4; i++) {
        const GdkRGBA *c = gtk_color_dialog_button_get_rgba(ui->zone_btns[i]);
        z[i] = c ? hex_from_rgba(c) : 0x00D4FFu;
    }
    int bright = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_pz_bright)));
    char val[64];
    snprintf(val, sizeof(val), "%06x,%06x,%06x,%06x,%d", z[0], z[1], z[2], z[3], bright);
    ls_ui_write_feature(ui, LS_FEAT_PER_ZONE_MODE, val, NULL);
}

static void on_apply_zones_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    apply_per_zone_from_ui((ls_app_ui_t *)user_data);
}

typedef struct {
    ls_str_id_t name;
    uint32_t z[4];
    int bright;
} rgb_preset_t;

static const rgb_preset_t RGB_PRESETS[] = {
    { STR_RGB_PRESET_CYAN,      { 0x00D4FF, 0x00B4FF, 0x0088FF, 0x00D4FF }, 100 },
    { STR_RGB_PRESET_NITRO,     { 0xFF1A3C, 0xFF2E4C, 0xFF1A3C, 0xCC0022 }, 100 },
    { STR_RGB_PRESET_EMERALD,   { 0x00E676, 0x00C853, 0x00E676, 0x1DE9B6 }, 100 },
    { STR_RGB_PRESET_SYNTHWAVE, { 0x00F0FF, 0x7A2BFF, 0xFF2A85, 0xFF6A00 }, 100 },
    { STR_RGB_PRESET_SUNSET,    { 0xFF3B30, 0xFF7A00, 0xFFB300, 0xFF2D55 }, 100 },
    { STR_RGB_PRESET_WHITE,     { 0xF0F6FF, 0xF0F6FF, 0xF0F6FF, 0xF0F6FF }, 100 },
    { STR_RGB_PRESET_OFF,       { 0x000000, 0x000000, 0x000000, 0x000000 },   0 },
};

static void on_rgb_preset_clicked(GtkButton *btn, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "ls-rgb-preset"));
    if (idx < 0 || (size_t)idx >= sizeof(RGB_PRESETS) / sizeof(RGB_PRESETS[0]))
        return;

    const rgb_preset_t *p = &RGB_PRESETS[idx];
    for (int i = 0; i < 4; i++) {
        GdkRGBA rgba;
        rgba_from_hex(p->z[i], &rgba);
        gtk_color_dialog_button_set_rgba(ui->zone_btns[i], &rgba);
    }
    gtk_range_set_value(GTK_RANGE(ui->scale_pz_bright), (double)p->bright);
    queue_rgb_preview(ui);
    apply_per_zone_from_ui(ui);
}

static void on_effect_selected(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)obj;
    (void)pspec;
    update_effect_sensitivity((ls_app_ui_t *)user_data);
}

static void on_fx_speed_changed(GtkRange *range, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int v = (int)lrint(gtk_range_get_value(range));
    if (ui->lbl_fx_speed) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d / 9", v);
        gtk_label_set_text(ui->lbl_fx_speed, buf);
    }
}

static void on_fx_bright_changed(GtkRange *range, gpointer user_data) {
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int v = (int)lrint(gtk_range_get_value(range));
    if (ui->lbl_fx_bright) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", v);
        gtk_label_set_text(ui->lbl_fx_bright, buf);
    }
    queue_rgb_preview(ui);
}

static void on_apply_effect_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    int mode   = (int)adw_combo_row_get_selected(ui->combo_effect);
    int speed  = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_fx_speed)));
    int bright = (int)lrint(gtk_range_get_value(GTK_RANGE(ui->scale_fx_bright)));
    int dir    = (adw_combo_row_get_selected(ui->combo_fx_dir) == 0) ? 1 : 2;

    const GdkRGBA *c = gtk_color_dialog_button_get_rgba(ui->btn_fx_color);
    int r = c ? (int)lrint(fmax(0.0, fmin(1.0, c->red))   * 255.0) : 0;
    int g = c ? (int)lrint(fmax(0.0, fmin(1.0, c->green)) * 255.0) : 212;
    int b = c ? (int)lrint(fmax(0.0, fmin(1.0, c->blue))  * 255.0) : 255;

    char val[64];
    snprintf(val, sizeof(val), "%d,%d,%d,%d,%d,%d,%d",
             mode, speed, bright, dir, r, g, b);
    ls_ui_write_feature(ui, LS_FEAT_FOUR_ZONE_MODE, val, NULL);
}

static void on_kb_timeout_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    ls_app_ui_t *ui = (ls_app_ui_t *)user_data;
    if (ui->syncing_ui)
        return;
    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(obj));
    ls_ui_write_feature(ui, LS_FEAT_BACKLIGHT_TIMEOUT, active ? "1" : "0", NULL);
}

static GtkColorDialogButton *make_color_button(void) {
    GtkColorDialog *dlg = gtk_color_dialog_new();
    gtk_color_dialog_set_with_alpha(dlg, FALSE);
    GtkWidget *btn = gtk_color_dialog_button_new(dlg);
    gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
    return GTK_COLOR_DIALOG_BUTTON(btn);
}

GtkWidget *ls_ui_build_rgb_tab(ls_app_ui_t *ui) {
    AdwPreferencesPage *page = ADW_PREFERENCES_PAGE(adw_preferences_page_new());

    bool has_pz = ls_backend_has_feature(&ui->backend, LS_FEAT_PER_ZONE_MODE);
    bool has_fz = ls_backend_has_feature(&ui->backend, LS_FEAT_FOUR_ZONE_MODE);
    bool has_rgb = has_pz || has_fz;
    bool has_timeout = ls_backend_has_feature(&ui->backend, LS_FEAT_BACKLIGHT_TIMEOUT);

    /* ENEK5130 notice if detected */
    if (ui->backend.has_enek5130) {
        AdwPreferencesGroup *ngrp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        GtkWidget *nbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_add_css_class(nbox, "ls-notice-info");
        GtkWidget *icon = gtk_image_new_from_icon_name("dialog-information-symbolic");
        GtkWidget *lbl = gtk_label_new(ls_tr(STR_RGB_ENEK_NOTICE));
        gtk_label_set_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_box_append(GTK_BOX(nbox), icon);
        gtk_box_append(GTK_BOX(nbox), lbl);
        adw_preferences_group_add(ngrp, nbox);
        adw_preferences_page_add(page, ngrp);
    }

    if (has_rgb) {
        /* 1. Visual 4-zone live keyboard preview */
        AdwPreferencesGroup *prev_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(prev_grp, ls_tr(STR_RGB_PREVIEW_TITLE));

        GtkWidget *frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_add_css_class(frame, "ls-kb-preview-frame");
        ui->rgb_preview_area = gtk_drawing_area_new();
        gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(ui->rgb_preview_area), 94);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(ui->rgb_preview_area),
                                       on_rgb_preview_draw, ui, NULL);
        gtk_box_append(GTK_BOX(frame), ui->rgb_preview_area);
        adw_preferences_group_add(prev_grp, frame);

        /* Mode segmented toggle */
        GtkWidget *seg = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(seg, "linked");
        gtk_box_set_homogeneous(GTK_BOX(seg), TRUE);
        gtk_widget_set_margin_top(seg, 10);

        ui->btn_rgb_per_zone = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label(ls_tr(STR_RGB_MODE_PER_ZONE)));
        ui->btn_rgb_effects  = GTK_TOGGLE_BUTTON(gtk_toggle_button_new_with_label(ls_tr(STR_RGB_MODE_EFFECTS)));
        gtk_toggle_button_set_group(ui->btn_rgb_effects, ui->btn_rgb_per_zone);
        gtk_widget_set_sensitive(GTK_WIDGET(ui->btn_rgb_per_zone), has_pz);
        gtk_widget_set_sensitive(GTK_WIDGET(ui->btn_rgb_effects), has_fz);

        g_signal_connect(ui->btn_rgb_per_zone, "toggled", G_CALLBACK(on_rgb_mode_toggled), ui);
        g_signal_connect(ui->btn_rgb_effects,  "toggled", G_CALLBACK(on_rgb_mode_toggled), ui);

        gtk_box_append(GTK_BOX(seg), GTK_WIDGET(ui->btn_rgb_per_zone));
        gtk_box_append(GTK_BOX(seg), GTK_WIDGET(ui->btn_rgb_effects));
        adw_preferences_group_add(prev_grp, seg);
        adw_preferences_page_add(page, prev_grp);

        /* 2. Mode Stack (Per-Zone vs Effects) */
        AdwPreferencesGroup *stack_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        ui->rgb_mode_stack = GTK_STACK(gtk_stack_new());
        gtk_stack_set_transition_type(ui->rgb_mode_stack, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
        gtk_stack_set_vhomogeneous(ui->rgb_mode_stack, FALSE);

        /* --- Per-Zone page --- */
        GtkWidget *pz_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);

        GtkWidget *pz_list = gtk_list_box_new();
        gtk_widget_add_css_class(pz_list, "boxed-list");
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(pz_list), GTK_SELECTION_NONE);

        static const ls_str_id_t zone_labels[4] = {
            STR_RGB_ZONE_1, STR_RGB_ZONE_2, STR_RGB_ZONE_3, STR_RGB_ZONE_4
        };
        for (int i = 0; i < 4; i++) {
            AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ls_tr(zone_labels[i]));
            ui->zone_btns[i] = make_color_button();
            g_signal_connect(ui->zone_btns[i], "notify::rgba",
                             G_CALLBACK(on_zone_color_changed), ui);
            adw_action_row_add_suffix(row, GTK_WIDGET(ui->zone_btns[i]));
            if (i == 0) {
                GtkWidget *sync_btn = gtk_button_new_with_label(ls_tr(STR_RGB_SYNC_ALL));
                gtk_widget_set_valign(sync_btn, GTK_ALIGN_CENTER);
                g_signal_connect(sync_btn, "clicked", G_CALLBACK(on_sync_all_clicked), ui);
                adw_action_row_add_suffix(row, sync_btn);
            }
            gtk_list_box_append(GTK_LIST_BOX(pz_list), GTK_WIDGET(row));
        }

        /* Brightness row */
        AdwActionRow *pz_br_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(pz_br_row), ls_tr(STR_RGB_BRIGHTNESS));
        ui->scale_pz_bright = GTK_SCALE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1));
        gtk_widget_set_size_request(GTK_WIDGET(ui->scale_pz_bright), 200, -1);
        gtk_scale_set_draw_value(ui->scale_pz_bright, FALSE);
        gtk_widget_set_valign(GTK_WIDGET(ui->scale_pz_bright), GTK_ALIGN_CENTER);
        g_signal_connect(ui->scale_pz_bright, "value-changed", G_CALLBACK(on_pz_bright_changed), ui);
        ui->lbl_pz_bright = GTK_LABEL(gtk_label_new("100%"));
        gtk_widget_set_size_request(GTK_WIDGET(ui->lbl_pz_bright), 48, -1);
        gtk_label_set_xalign(ui->lbl_pz_bright, 1.0f);
        gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_pz_bright), "ls-mono");
        adw_action_row_add_suffix(pz_br_row, GTK_WIDGET(ui->scale_pz_bright));
        adw_action_row_add_suffix(pz_br_row, GTK_WIDGET(ui->lbl_pz_bright));
        gtk_list_box_append(GTK_LIST_BOX(pz_list), GTK_WIDGET(pz_br_row));

        gtk_box_append(GTK_BOX(pz_box), pz_list);

        /* 7 Curated Color Presets */
        GtkWidget *pre_lbl = gtk_label_new(ls_tr(STR_RGB_PRESETS_TITLE));
        gtk_widget_add_css_class(pre_lbl, "heading");
        gtk_label_set_xalign(GTK_LABEL(pre_lbl), 0.0f);
        gtk_box_append(GTK_BOX(pz_box), pre_lbl);

        GtkWidget *pre_flow = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(pre_flow), GTK_SELECTION_NONE);
        gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(pre_flow), 6);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(pre_flow), 6);
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(pre_flow), 4);

        for (size_t i = 0; i < sizeof(RGB_PRESETS) / sizeof(RGB_PRESETS[0]); i++) {
            GtkWidget *b = gtk_button_new_with_label(ls_tr(RGB_PRESETS[i].name));
            gtk_widget_add_css_class(b, "ls-preset-btn");
            g_object_set_data(G_OBJECT(b), "ls-rgb-preset", GINT_TO_POINTER((int)i));
            g_signal_connect(b, "clicked", G_CALLBACK(on_rgb_preset_clicked), ui);
            gtk_flow_box_append(GTK_FLOW_BOX(pre_flow), b);
        }
        gtk_box_append(GTK_BOX(pz_box), pre_flow);

        GtkWidget *apply_pz = gtk_button_new_with_label(ls_tr(STR_RGB_APPLY_ZONES));
        gtk_widget_add_css_class(apply_pz, "suggested-action");
        gtk_widget_add_css_class(apply_pz, "pill");
        gtk_widget_set_halign(apply_pz, GTK_ALIGN_END);
        g_signal_connect(apply_pz, "clicked", G_CALLBACK(on_apply_zones_clicked), ui);
        gtk_box_append(GTK_BOX(pz_box), apply_pz);

        gtk_stack_add_named(ui->rgb_mode_stack, pz_box, "per_zone");

        /* --- Effects page --- */
        GtkWidget *fx_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        GtkWidget *fx_list = gtk_list_box_new();
        gtk_widget_add_css_class(fx_list, "boxed-list");
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(fx_list), GTK_SELECTION_NONE);

        const char *effect_names[] = {
            ls_tr(STR_RGB_EFF_STATIC),
            ls_tr(STR_RGB_EFF_BREATHING),
            ls_tr(STR_RGB_EFF_NEON),
            ls_tr(STR_RGB_EFF_WAVE),
            ls_tr(STR_RGB_EFF_SHIFTING),
            ls_tr(STR_RGB_EFF_ZOOM),
            ls_tr(STR_RGB_EFF_METEOR),
            ls_tr(STR_RGB_EFF_TWINKLING),
            NULL
        };
        ui->combo_effect = ADW_COMBO_ROW(adw_combo_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->combo_effect), ls_tr(STR_RGB_EFFECT_TYPE));
        adw_combo_row_set_model(ui->combo_effect, G_LIST_MODEL(gtk_string_list_new(effect_names)));
        g_signal_connect(ui->combo_effect, "notify::selected", G_CALLBACK(on_effect_selected), ui);
        gtk_list_box_append(GTK_LIST_BOX(fx_list), GTK_WIDGET(ui->combo_effect));

        /* Speed 0..9 */
        AdwActionRow *sp_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sp_row), ls_tr(STR_RGB_EFFECT_SPEED));
        ui->scale_fx_speed = GTK_SCALE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 9, 1));
        gtk_widget_set_size_request(GTK_WIDGET(ui->scale_fx_speed), 200, -1);
        gtk_scale_set_draw_value(ui->scale_fx_speed, FALSE);
        gtk_widget_set_valign(GTK_WIDGET(ui->scale_fx_speed), GTK_ALIGN_CENTER);
        g_signal_connect(ui->scale_fx_speed, "value-changed", G_CALLBACK(on_fx_speed_changed), ui);
        ui->lbl_fx_speed = GTK_LABEL(gtk_label_new("3 / 9"));
        gtk_widget_set_size_request(GTK_WIDGET(ui->lbl_fx_speed), 48, -1);
        gtk_label_set_xalign(ui->lbl_fx_speed, 1.0f);
        gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_fx_speed), "ls-mono");
        adw_action_row_add_suffix(sp_row, GTK_WIDGET(ui->scale_fx_speed));
        adw_action_row_add_suffix(sp_row, GTK_WIDGET(ui->lbl_fx_speed));
        gtk_list_box_append(GTK_LIST_BOX(fx_list), GTK_WIDGET(sp_row));

        /* Brightness 0..100 */
        AdwActionRow *fx_br_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fx_br_row), ls_tr(STR_RGB_BRIGHTNESS));
        ui->scale_fx_bright = GTK_SCALE(gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1));
        gtk_widget_set_size_request(GTK_WIDGET(ui->scale_fx_bright), 200, -1);
        gtk_scale_set_draw_value(ui->scale_fx_bright, FALSE);
        gtk_widget_set_valign(GTK_WIDGET(ui->scale_fx_bright), GTK_ALIGN_CENTER);
        g_signal_connect(ui->scale_fx_bright, "value-changed", G_CALLBACK(on_fx_bright_changed), ui);
        ui->lbl_fx_bright = GTK_LABEL(gtk_label_new("100%"));
        gtk_widget_set_size_request(GTK_WIDGET(ui->lbl_fx_bright), 48, -1);
        gtk_label_set_xalign(ui->lbl_fx_bright, 1.0f);
        gtk_widget_add_css_class(GTK_WIDGET(ui->lbl_fx_bright), "ls-mono");
        adw_action_row_add_suffix(fx_br_row, GTK_WIDGET(ui->scale_fx_bright));
        adw_action_row_add_suffix(fx_br_row, GTK_WIDGET(ui->lbl_fx_bright));
        gtk_list_box_append(GTK_LIST_BOX(fx_list), GTK_WIDGET(fx_br_row));

        /* Direction (1=RTL, 2=LTR) */
        const char *dir_names[] = { ls_tr(STR_RGB_DIR_RTL), ls_tr(STR_RGB_DIR_LTR), NULL };
        ui->combo_fx_dir = ADW_COMBO_ROW(adw_combo_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->combo_fx_dir), ls_tr(STR_RGB_EFFECT_DIRECTION));
        adw_combo_row_set_model(ui->combo_fx_dir, G_LIST_MODEL(gtk_string_list_new(dir_names)));
        gtk_list_box_append(GTK_LIST_BOX(fx_list), GTK_WIDGET(ui->combo_fx_dir));

        /* Effect color picker */
        AdwActionRow *col_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(col_row), ls_tr(STR_RGB_EFFECT_COLOR));
        ui->btn_fx_color = make_color_button();
        g_signal_connect(ui->btn_fx_color, "notify::rgba", G_CALLBACK(on_zone_color_changed), ui);
        adw_action_row_add_suffix(col_row, GTK_WIDGET(ui->btn_fx_color));
        ui->row_fx_color = GTK_WIDGET(col_row);
        gtk_list_box_append(GTK_LIST_BOX(fx_list), GTK_WIDGET(col_row));

        gtk_box_append(GTK_BOX(fx_box), fx_list);

        GtkWidget *apply_fx = gtk_button_new_with_label(ls_tr(STR_RGB_APPLY_EFFECT));
        gtk_widget_add_css_class(apply_fx, "suggested-action");
        gtk_widget_add_css_class(apply_fx, "pill");
        gtk_widget_set_halign(apply_fx, GTK_ALIGN_END);
        g_signal_connect(apply_fx, "clicked", G_CALLBACK(on_apply_effect_clicked), ui);
        gtk_box_append(GTK_BOX(fx_box), apply_fx);

        gtk_stack_add_named(ui->rgb_mode_stack, fx_box, "effects");

        adw_preferences_group_add(stack_grp, GTK_WIDGET(ui->rgb_mode_stack));
        adw_preferences_page_add(page, stack_grp);
    } else {
        AdwPreferencesGroup *na_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), ls_tr(STR_RGB_UNSUPPORTED));
        gtk_widget_set_sensitive(GTK_WIDGET(row), FALSE);
        adw_preferences_group_add(na_grp, GTK_WIDGET(row));
        adw_preferences_page_add(page, na_grp);
    }

    /* 3. Backlight 30s Timeout Toggle */
    AdwPreferencesGroup *to_grp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    ui->sw_kb_timeout = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ui->sw_kb_timeout), ls_tr(STR_RGB_TIMEOUT_TITLE));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(ui->sw_kb_timeout),
                                has_timeout ? ls_tr(STR_RGB_TIMEOUT_DESC) : ls_tr(STR_HW_NOT_SUPPORTED));
    gtk_widget_set_sensitive(GTK_WIDGET(ui->sw_kb_timeout), has_timeout);
    g_signal_connect(ui->sw_kb_timeout, "notify::active", G_CALLBACK(on_kb_timeout_toggled), ui);
    adw_preferences_group_add(to_grp, GTK_WIDGET(ui->sw_kb_timeout));
    adw_preferences_page_add(page, to_grp);

    return GTK_WIDGET(page);
}

void ls_ui_sync_rgb(ls_app_ui_t *ui) {
    if (!ui)
        return;

    if (ui->sw_kb_timeout) {
        adw_switch_row_set_active(ui->sw_kb_timeout, ui->backend.state.backlight_timeout != 0);
    }

    if (!ui->zone_btns[0] || !ui->combo_effect)
        return;

    for (int i = 0; i < 4; i++) {
        GdkRGBA c;
        rgba_from_hex(ui->backend.state.per_zone.zones[i], &c);
        gtk_color_dialog_button_set_rgba(ui->zone_btns[i], &c);
    }
    gtk_range_set_value(GTK_RANGE(ui->scale_pz_bright),
                        (double)ui->backend.state.per_zone.brightness);
    on_pz_bright_changed(GTK_RANGE(ui->scale_pz_bright), ui);

    adw_combo_row_set_selected(ui->combo_effect, (guint)ui->backend.state.four_zone.mode);
    gtk_range_set_value(GTK_RANGE(ui->scale_fx_speed), (double)ui->backend.state.four_zone.speed);
    on_fx_speed_changed(GTK_RANGE(ui->scale_fx_speed), ui);
    gtk_range_set_value(GTK_RANGE(ui->scale_fx_bright), (double)ui->backend.state.four_zone.brightness);
    on_fx_bright_changed(GTK_RANGE(ui->scale_fx_bright), ui);
    adw_combo_row_set_selected(ui->combo_fx_dir,
                               (ui->backend.state.four_zone.direction == 1) ? 0u : 1u);

    GdkRGBA fx_c = {
        .red   = (float)ui->backend.state.four_zone.r / 255.0f,
        .green = (float)ui->backend.state.four_zone.g / 255.0f,
        .blue  = (float)ui->backend.state.four_zone.b / 255.0f,
        .alpha = 1.0f
    };
    gtk_color_dialog_button_set_rgba(ui->btn_fx_color, &fx_c);

    bool has_pz = ls_backend_has_feature(&ui->backend, LS_FEAT_PER_ZONE_MODE);
    bool show_pz = has_pz && ui->backend.state.rgb_is_per_zone;
    if (show_pz) {
        gtk_toggle_button_set_active(ui->btn_rgb_per_zone, TRUE);
        gtk_stack_set_visible_child_name(ui->rgb_mode_stack, "per_zone");
    } else {
        gtk_toggle_button_set_active(ui->btn_rgb_effects, TRUE);
        gtk_stack_set_visible_child_name(ui->rgb_mode_stack, "effects");
    }

    update_effect_sensitivity(ui);
    queue_rgb_preview(ui);
}
