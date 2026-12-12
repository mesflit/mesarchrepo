PREFIX ?= /usr
DESTDIR ?=

CC ?= gcc
PKG_CONFIG ?= pkg-config

BASE_CFLAGS := -O2 -Wall -Wextra -std=gnu11
GTK_CFLAGS  := $(shell $(PKG_CONFIG) --cflags gtk4 libadwaita-1)
GTK_LIBS    := $(shell $(PKG_CONFIG) --libs gtk4 libadwaita-1) -lm

BUILD_DIR   := build
GUI_BIN     := $(BUILD_DIR)/linuwu-sense-gui
HELPER_BIN  := $(BUILD_DIR)/linuwu-sense-helper
TEST_BIN    := $(BUILD_DIR)/test_backend

CORE_SRCS := \
	src/validate.c \
	src/i18n.c \
	src/hwmon.c \
	src/backend.c \
	src/config.c

UI_SRCS := \
	src/ui.c \
	src/ui_dashboard.c \
	src/ui_fans.c \
	src/ui_rgb.c \
	src/ui_hardware.c \
	src/ui_settings.c \
	src/main.c

HELPER_SRCS := \
	helper/linuwu-sense-helper.c \
	src/validate.c

TEST_SRCS := \
	tests/test_backend.c \
	$(CORE_SRCS)

.PHONY: all test install clean

all: $(GUI_BIN) $(HELPER_BIN)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(GUI_BIN): $(CORE_SRCS) $(UI_SRCS) src/*.h | $(BUILD_DIR)
	$(CC) $(BASE_CFLAGS) $(CFLAGS) $(GTK_CFLAGS) $(CORE_SRCS) $(UI_SRCS) -o $@ $(LDFLAGS) $(GTK_LIBS)

$(HELPER_BIN): $(HELPER_SRCS) src/validate.h | $(BUILD_DIR)
	$(CC) $(BASE_CFLAGS) $(CFLAGS) $(HELPER_SRCS) -o $@ $(LDFLAGS)

$(TEST_BIN): $(TEST_SRCS) src/*.h | $(BUILD_DIR)
	$(CC) $(BASE_CFLAGS) $(CFLAGS) $(TEST_SRCS) -o $@ $(LDFLAGS) -lm

test: $(TEST_BIN)
	./$(TEST_BIN)

install: all
	install -Dm755 $(GUI_BIN) $(DESTDIR)$(PREFIX)/bin/linuwu-sense-gui
	install -Dm755 $(HELPER_BIN) $(DESTDIR)$(PREFIX)/lib/linuwu-sense-gui/linuwu-sense-helper
	install -Dm644 data/linuwu-sense-gui.desktop $(DESTDIR)$(PREFIX)/share/applications/linuwu-sense-gui.desktop
	install -Dm644 data/linuwu-sense-gui.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/linuwu-sense-gui.svg
	install -Dm644 data/org.mesarch.linuwu-sense.policy $(DESTDIR)$(PREFIX)/share/polkit-1/actions/org.mesarch.linuwu-sense.policy

clean:
	rm -rf $(BUILD_DIR)
