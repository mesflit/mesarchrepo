#include "backend.h"
#include "config.h"
#include "ui.h"
#include "version.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static void print_help(FILE *out) {
    fprintf(out,
            "%s v%s\n"
            "Native GTK4 + libadwaita controller for Acer Predator / Nitro (Linuwu-Sense).\n\n"
            "Usage: linuwu-sense-gui [OPTIONS]\n\n"
            "Options:\n"
            "  --demo          Launch UI in simulated Predator/Nitro preview mode\n"
            "  --apply-saved   Apply saved profile from ~/.config/linuwu-sense-gui/config.ini and exit\n"
            "  --status        Print hardware/driver diagnostics to stdout and exit\n"
            "  --version       Print application version and exit\n"
            "  -h, --help      Show this help message and exit\n",
            LS_APP_NAME, LS_APP_VERSION);
}

int main(int argc, char **argv) {
    bool demo_mode = false;
    bool apply_saved = false;
    bool show_status = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--demo") == 0) {
            demo_mode = true;
        } else if (strcmp(argv[i], "--apply-saved") == 0) {
            apply_saved = true;
        } else if (strcmp(argv[i], "--status") == 0) {
            show_status = true;
        } else if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            printf("%s %s\n", LS_APP_NAME, LS_APP_VERSION);
            return 0;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help(stdout);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n\n", argv[i]);
            print_help(stderr);
            return 2;
        }
    }

    if (show_status) {
        ls_backend_t backend;
        ls_backend_init(&backend, NULL, demo_mode);
        ls_backend_print_status(&backend, stdout);
        return 0;
    }

    if (apply_saved) {
        ls_config_t cfg;
        if (!ls_config_load(&cfg, NULL) || !cfg.has_saved_profile) {
            fprintf(stderr, "linuwu-sense-gui: no saved profile found in config.ini\n");
            return 1;
        }
        ls_backend_t backend;
        ls_backend_init(&backend, NULL, demo_mode);
        int failures = ls_config_apply_saved(&cfg, &backend);
        if (failures > 0) {
            fprintf(stderr, "linuwu-sense-gui: %d setting(s) failed to apply\n", failures);
            return 1;
        }
        return 0;
    }

    return ls_ui_run(argc, argv, demo_mode);
}
