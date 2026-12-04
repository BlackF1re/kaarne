CC ?= cc
AR ?= ar
PKG_CONFIG ?= pkg-config
CFLAGS ?= -Os
CPPFLAGS += -Iinclude $(shell $(PKG_CONFIG) --cflags x11 xft fontconfig xext xtst xrender)
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror -ffunction-sections -fdata-sections
UI_LIBS := $(shell $(PKG_CONFIG) --libs x11 xft fontconfig xext xtst xrender)
DESKTOP_FLAGS := $(shell $(PKG_CONFIG) --cflags gio-unix-2.0 gdk-pixbuf-2.0)
DESKTOP_LIBS := $(shell $(PKG_CONFIG) --libs gio-unix-2.0 gdk-pixbuf-2.0)
LDFLAGS += -Wl,--gc-sections
PREFIX ?= /usr
LIBEXECDIR ?= $(PREFIX)/libexec/kaarne
LOCALEDIR ?= $(PREFIX)/share/locale
BUILD := build
UI := $(addprefix $(BUILD)/,canvas.o controls.o input.o)
SHELL_OBJS := $(addprefix $(BUILD)/,shell.o catalog.o config.o battery.o visual.o settings-provider.o)
# Optional trusted source supplied by a distribution, linked into the shell.
PLATFORM_SRC ?=
PLATFORM_CFLAGS ?=
PLATFORM_LIBS ?=
PLATFORM_OBJS :=
ifneq ($(strip $(PLATFORM_SRC)),)
PLATFORM_OBJS := $(BUILD)/platform-module.o
$(BUILD)/shell.o: CPPFLAGS += -DKAARNE_STATIC_PLATFORM
$(BUILD)/platform-module.o: $(PLATFORM_SRC) src/settings-provider.h $(BUILD)/platform-config | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc $(PLATFORM_CFLAGS) -c $< -o $@
endif
LANGS := $(patsubst po/%.po,%,$(wildcard po/*.po))
MO := $(addprefix $(BUILD)/locale/,$(addsuffix /LC_MESSAGES/kaarne.mo,$(LANGS)))

.DEFAULT_GOAL := all
.PHONY: all clean check check-built test-binaries install pot FORCE_PLATFORM_CONFIG
# Rebuild when the selected source or flags change, including switching back
# to the generic build. Keep the ordinary build directory/package layout.
$(BUILD)/platform-config: FORCE_PLATFORM_CONFIG | $(BUILD)
	@printf '%s\n' "$(PLATFORM_SRC)" "$(PLATFORM_CFLAGS)" "$(PLATFORM_LIBS)" > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv -f $@.tmp $@
$(BUILD)/shell.o: $(BUILD)/platform-config
all: $(BUILD)/libkaarne-ui.a $(BUILD)/kaarne $(BUILD)/kaarne-keyboard $(BUILD)/desktop $(BUILD)/wifi $(BUILD)/settings-backend $(BUILD)/kaarne-file-picker $(BUILD)/auth_kaarne $(BUILD)/saver_kaarne $(MO)

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: src/%.c include/kaarne/ui.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(SHELL_OBJS): src/shell.h src/battery.h src/idle.h src/blank.h src/settings-provider.h
$(BUILD)/shell.o: src/visual.h src/buttons.h src/settings-view.h
$(BUILD)/settings-provider.o: src/buttons.h
$(BUILD)/visual.o: src/visual.h
$(SHELL_OBJS): CPPFLAGS += -DKAARNE_HELPER=\"$(LIBEXECDIR)/desktop\" -DKAARNE_WIFI_HELPER=\"$(LIBEXECDIR)/wifi\" -DLOCALEDIR=\"$(LOCALEDIR)\"

$(BUILD)/libkaarne-ui.a: $(UI)
	$(AR) rcs $@ $^

$(BUILD)/kaarne: $(SHELL_OBJS) $(PLATFORM_OBJS) $(BUILD)/libkaarne-ui.a
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) $(PLATFORM_LIBS) -o $@

# Isolated shell fixture, never used by all/install/package.
$(BUILD)/test-idle-shell.o: src/shell.c src/shell.h src/battery.h src/idle.h src/blank.h src/visual.h src/buttons.h src/settings-view.h src/settings-provider.h include/kaarne/ui.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DKAARNE_HELPER=\"$(LIBEXECDIR)/desktop\" -DKAARNE_WIFI_HELPER=\"$(LIBEXECDIR)/wifi\" -DLOCALEDIR=\"$(LOCALEDIR)\" -DKAARNE_TEST_FAST_IDLE -c $< -o $@

$(BUILD)/test-idle-shell: $(BUILD)/test-idle-shell.o $(filter-out $(BUILD)/shell.o,$(SHELL_OBJS)) $(BUILD)/libkaarne-ui.a
	$(CC) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/kaarne-keyboard: src/keyboard.c $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell $(PKG_CONFIG) --cflags atspi-2 gio-2.0 xi xkbcommon) $(LDFLAGS) $^ $(UI_LIBS) $(shell $(PKG_CONFIG) --libs atspi-2 gio-2.0 xi xkbcommon) -o $@

$(BUILD)/desktop: src/desktop.c | $(BUILD)
	$(CC) $(CFLAGS) $(DESKTOP_FLAGS) -DKAARNE_UI_ICON_DIR=\"$(PREFIX)/share/icons/KaarneUI/scalable/actions\" $(LDFLAGS) $< $(DESKTOP_LIBS) -o $@

$(BUILD)/wifi: src/wifi.c | $(BUILD)
	$(CC) $(CFLAGS) $(DESKTOP_FLAGS) $(LDFLAGS) $< $(DESKTOP_LIBS) -o $@

$(BUILD)/settings-backend: src/settings-backend.c src/settings-network.c src/settings-network.h src/buttons.h $(BUILD)/settings-provider.o | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DESKTOP_FLAGS) -DKAARNE_WIFI_HELPER=\"$(LIBEXECDIR)/wifi\" $(LDFLAGS) $< src/settings-network.c $(BUILD)/settings-provider.o $(UI_LIBS) $(DESKTOP_LIBS) -o $@

$(BUILD)/kaarne-file-picker: src/file-picker.c $(BUILD)/settings-provider.o $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/auth_kaarne: src/lock.c $(BUILD)/visual.o $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -DLOCALEDIR=\"$(LOCALEDIR)\" $(LDFLAGS) $^ $(UI_LIBS) -lcrypt -o $@

$(BUILD)/saver_kaarne: src/saver.c $(BUILD)/visual.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/test-visual: tests/visual.c $(BUILD)/visual.o | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/locale/%/LC_MESSAGES/kaarne.mo: po/%.po
	mkdir -p $(dir $@)
	msgfmt --check -o $@ $<

$(BUILD)/test-input: tests/input.c $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/test-render: tests/render.c $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(UI_LIBS) -o $@

$(BUILD)/test-battery: tests/battery.c src/battery.c src/battery.h src/visual.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/battery.c src/battery.c -o $@

$(BUILD)/test-idle: tests/idle.c src/idle.h src/blank.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/idle.c $(UI_LIBS) -o $@

$(BUILD)/test-buttons: tests/buttons.c src/buttons.h | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) tests/buttons.c -o $@

$(BUILD)/test-settings-provider: tests/settings-provider.c src/settings-provider.c src/settings-provider.h src/buttons.h | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) tests/settings-provider.c src/settings-provider.c -o $@

test-binaries: $(BUILD)/test-settings-provider $(BUILD)/test-buttons $(BUILD)/test-idle $(BUILD)/test-input $(BUILD)/test-render $(BUILD)/test-battery $(BUILD)/test-visual

check: all test-binaries
	$(MAKE) check-built

# CI checks the exact binaries from the native package build without rebuilding.
check-built:
	sh tests/platform.sh
	$(BUILD)/test-battery
	$(BUILD)/test-buttons
	$(BUILD)/test-settings-provider
	$(BUILD)/test-visual
	$(BUILD)/test-input
	$(BUILD)/auth_kaarne --self-test
	xvfb-run -a -s "-screen 0 760x1024x16" $(BUILD)/test-idle
	xvfb-run -a -s "-screen 0 760x1024x16" $(BUILD)/test-render
	xvfb-run -a -s "-screen 0 760x1024x24" $(BUILD)/test-render
	python3 tests/catalog.py $(BUILD)/desktop
	xgettext --language=C --keyword=_ --keyword=N_ --from-code=UTF-8 -o $(BUILD)/messages.pot src/shell.c src/settings-view.h src/catalog.c src/controls.c src/lock.c src/file-picker.c
	msgcmp --no-fuzzy-matching po/ru.po $(BUILD)/messages.pot

install: all
	install -Dm755 $(BUILD)/kaarne $(DESTDIR)$(PREFIX)/bin/kaarne
	install -Dm755 $(BUILD)/kaarne-keyboard $(DESTDIR)$(PREFIX)/bin/kaarne-keyboard
	install -Dm755 $(BUILD)/desktop $(DESTDIR)$(LIBEXECDIR)/desktop
	install -Dm755 $(BUILD)/wifi $(DESTDIR)$(LIBEXECDIR)/wifi
	install -Dm755 $(BUILD)/settings-backend $(DESTDIR)$(LIBEXECDIR)/settings-backend
	install -Dm755 $(BUILD)/kaarne-file-picker $(DESTDIR)$(PREFIX)/bin/kaarne-file-picker
	install -Dm644 data/builtin-settings.tsv $(DESTDIR)$(PREFIX)/share/kaarne/builtin-settings.tsv
	ln -sf ../libexec/kaarne/settings-backend $(DESTDIR)$(PREFIX)/bin/kaarne-poweroff-frame
	install -Dm755 $(BUILD)/auth_kaarne $(DESTDIR)$(LIBEXECDIR)/auth_kaarne
	install -Dm755 $(BUILD)/saver_kaarne $(DESTDIR)$(LIBEXECDIR)/saver_kaarne
	install -Dm755 data/lock-wake-parent $(DESTDIR)$(LIBEXECDIR)/lock-wake-parent
	install -d $(DESTDIR)$(PREFIX)/bin
	ln -sf ../libexec/kaarne/auth_kaarne $(DESTDIR)$(PREFIX)/bin/kaarne-lock-settings
	install -Dm755 data/lock $(DESTDIR)$(PREFIX)/bin/kaarne-lock
	install -Dm755 data/session-event $(DESTDIR)$(PREFIX)/bin/kaarne-session-event
	install -Dm644 assets/banner.svg $(DESTDIR)$(PREFIX)/share/kaarne/banner.svg
	install -Dm644 assets/kaarne.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/256x256/apps/kaarne.png
	install -Dm644 data/icons/KaarneUI/index.theme $(DESTDIR)$(PREFIX)/share/icons/KaarneUI/index.theme
	install -Dm644 data/icons/KaarneUI/LICENSE $(DESTDIR)$(PREFIX)/share/icons/KaarneUI/LICENSE
	install -Dm644 data/icons/KaarneUI/README.md $(DESTDIR)$(PREFIX)/share/icons/KaarneUI/README.md
	install -d $(DESTDIR)$(PREFIX)/share/icons/KaarneUI/scalable/actions
	install -m644 data/icons/KaarneUI/scalable/actions/*.svg $(DESTDIR)$(PREFIX)/share/icons/KaarneUI/scalable/actions/
	install -Dm644 data/kaarne.desktop $(DESTDIR)$(PREFIX)/share/xsessions/kaarne.desktop
	install -Dm755 data/kaarne-session $(DESTDIR)$(PREFIX)/bin/kaarne-session
	install -Dm755 data/platform $(DESTDIR)$(LIBEXECDIR)/platform
	for lang in $(LANGS); do install -Dm644 $(BUILD)/locale/$$lang/LC_MESSAGES/kaarne.mo $(DESTDIR)$(LOCALEDIR)/$$lang/LC_MESSAGES/kaarne.mo; done

pot:
	xgettext --language=C --keyword=_ --keyword=N_ --keyword=dgettext:2 --from-code=UTF-8 --package-name=kaarne -o po/kaarne.pot src/shell.c src/settings-view.h src/catalog.c src/controls.c src/lock.c src/file-picker.c

clean:
	rm -rf $(BUILD)
