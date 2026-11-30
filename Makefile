CC ?= cc
AR ?= ar
PKG_CONFIG ?= pkg-config
CFLAGS ?= -Os
CPPFLAGS += -Iinclude $(shell $(PKG_CONFIG) --cflags x11 xft fontconfig)
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror -ffunction-sections -fdata-sections
LDLIBS += $(shell $(PKG_CONFIG) --libs x11 xft fontconfig)
LDFLAGS += -Wl,--gc-sections
BUILD := build
OBJECTS := $(addprefix $(BUILD)/,canvas.o controls.o input.o)

.PHONY: all clean check test-binaries
all: $(BUILD)/libkaarne-ui.a

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: src/%.c include/kaarne/ui.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/libkaarne-ui.a: $(OBJECTS)
	$(AR) rcs $@ $^

$(BUILD)/test-input: tests/input.c $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/test-render: tests/render.c $(BUILD)/libkaarne-ui.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

test-binaries: $(BUILD)/test-input $(BUILD)/test-render

check: test-binaries
	$(BUILD)/test-input
	xvfb-run -a -s "-screen 0 760x1024x16" $(BUILD)/test-render
	xvfb-run -a -s "-screen 0 760x1024x24" $(BUILD)/test-render

clean:
	rm -rf $(BUILD)
