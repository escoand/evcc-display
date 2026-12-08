.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
SHELL := /bin/bash
.SHELLFLAGS := -eu -o pipefail -c

BACKEND ?= SDL
BUILD_ROOT ?= build
PREFIX ?= /usr/local
DESTDIR ?=
PYTHON ?= python3
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2 -g
CXXFLAGS ?= -O2 -g

ifeq ($(BACKEND),SDL)
BUILD_DIR := $(BUILD_ROOT)/sdl
BACKEND_FLAGS := -DBACKEND_SDL=1 -DBACKEND_DRM=0 -DBACKEND_WASM=0
PACKAGES := libcurl freetype2 sdl2
else ifeq ($(BACKEND),DRM)
BUILD_DIR := $(BUILD_ROOT)/drm
BACKEND_FLAGS := -DBACKEND_SDL=0 -DBACKEND_DRM=1 -DBACKEND_WASM=0
PACKAGES := libcurl freetype2 libdrm
else ifeq ($(BACKEND),WASM)
BUILD_DIR := $(BUILD_ROOT)/wasm
BACKEND_FLAGS := -DBACKEND_SDL=0 -DBACKEND_DRM=0 -DBACKEND_WASM=1
PACKAGES :=
else
$(error BACKEND must be SDL, DRM, or WASM)
endif

LVGL_DIR := libs/lvgl
JSON_DIR := libs/json
ASSETS_DIR := third_party/evcc-assets

ifneq ($(MAKECMDGOALS),clean)
ifeq ($(wildcard $(LVGL_DIR)/src/lvgl.h),)
$(error Missing LVGL sources; run git submodule update --init --recursive)
endif
ifeq ($(wildcard $(JSON_DIR)/include/nlohmann/json.hpp),)
$(error Missing JSON headers; run git submodule update --init --recursive)
endif
ifneq ($(BACKEND),WASM)
ifeq ($(shell $(PKG_CONFIG) --exists $(PACKAGES) && echo yes),)
$(error Missing development packages; pkg-config requires: $(PACKAGES))
endif
PACKAGE_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PACKAGES))
PACKAGE_LIBS := $(shell $(PKG_CONFIG) --libs $(PACKAGES))
else
PACKAGE_CFLAGS :=
PACKAGE_LIBS :=
endif
endif
BUILD_CPPFLAGS := $(CPPFLAGS) $(BACKEND_FLAGS) \
	-DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DLV_KCONFIG_IGNORE \
	-Isrc -Iconfig -I$(ASSETS_DIR) \
	-isystem $(LVGL_DIR) -isystem $(JSON_DIR)/include $(PACKAGE_CFLAGS)
BUILD_LDLIBS := $(PACKAGE_LIBS) -pthread -lm $(LDLIBS)
FLAGS_FILE := $(BUILD_DIR)/build.flags

ifneq ($(wildcard $(LVGL_DIR)/src),)
LVGL_SOURCES := $(shell find "$(LVGL_DIR)/src" -type f -name '*.c' | LC_ALL=C sort)
endif

CORE_OBJECTS := $(addprefix $(BUILD_DIR)/obj/src/,model.o client.o worker.o options.o i18n.o)
UI_OBJECTS := $(addprefix $(BUILD_DIR)/obj/src/,dashboard.o ui_runtime.o)
APP_OBJECTS := $(addprefix $(BUILD_DIR)/obj/src/,main.o platform.o)
TEST_OBJECTS := $(addprefix $(BUILD_DIR)/obj/tests/,model_tests.o dashboard_tests.o client_probe.o)
FONT_FILES := Montserrat-Medium.ttf Montserrat-SemiBold.ttf Montserrat-Bold.ttf evcc-icons.ttf
RUNTIME_FONTS := $(addprefix $(BUILD_DIR)/fonts/,$(FONT_FILES))
LVGL_OBJECTS := $(patsubst $(LVGL_DIR)/%.c,$(BUILD_DIR)/obj/lvgl/%.o,$(LVGL_SOURCES))
ALL_OBJECTS := $(CORE_OBJECTS) $(UI_OBJECTS) $(APP_OBJECTS) $(TEST_OBJECTS) $(LVGL_OBJECTS)
CORE_LIBRARY := $(BUILD_DIR)/libevcc_core.a
LVGL_LIBRARY := $(BUILD_DIR)/liblvgl.a
UI_LIBRARIES := $(CORE_LIBRARY) $(LVGL_LIBRARY)
BINARIES := $(addprefix $(BUILD_DIR)/,evcc-display model-tests dashboard-tests client-probe)

.PHONY: all preview test test-model test-dashboard test-api test-ui install clean FORCE
ifeq ($(BACKEND),WASM)
all: $(BUILD_DIR)/evcc.html
else
all: $(BUILD_DIR)/evcc-display
endif

ifeq ($(BACKEND),SDL)
preview: $(BUILD_DIR)/evcc-display
	"$<" --demo
else ifeq ($(BACKEND),WASM)
preview: $(BUILD_DIR)/evcc.html
	@echo 'WASM preview: open $< in a browser or serve via python3 -m http.server -d $(BUILD_DIR)'
else
preview:
	@echo 'Interactive preview requires BACKEND=SDL or BACKEND=WASM' >&2; exit 1
endif

FORCE:
$(FLAGS_FILE): FORCE
	@mkdir -p "$(@D)"
	@printf '%s\n' '$(CC)' '$(CXX)' '$(AR)' '$(BUILD_CPPFLAGS)' '$(CFLAGS)' \
		'$(CXXFLAGS)' '$(LDFLAGS)' '$(BUILD_LDLIBS)' '$(LVGL_SOURCES)' > "$@.tmp"
	@if cmp -s "$@.tmp" "$@"; then rm "$@.tmp"; else mv "$@.tmp" "$@"; fi

$(ALL_OBJECTS): $(FLAGS_FILE) Makefile

$(BUILD_DIR)/obj/%.o: %.cpp
	@mkdir -p "$(@D)"
ifeq ($(BACKEND),WASM)
	emcc $(BUILD_CPPFLAGS) $(CXXFLAGS) -std=c++17 -Wall -Wextra -Wpedantic -Werror -MD -MP -c "$<" -o "$@"
else
	$(CXX) $(BUILD_CPPFLAGS) $(CXXFLAGS) -std=c++17 -Wall -Wextra -Wpedantic -Werror -pthread -MD -MP -c "$<" -o "$@"
endif

$(BUILD_DIR)/fonts/%.ttf: $(ASSETS_DIR)/fonts/%.ttf
	@mkdir -p "$(@D)"
	cp "$<" "$@"

$(BUILD_DIR)/obj/lvgl/%.o: $(LVGL_DIR)/%.c
	@mkdir -p "$(@D)"
ifeq ($(BACKEND),WASM)
	emcc $(BUILD_CPPFLAGS) $(CFLAGS) -std=gnu99 -MD -MP -c "$<" -o "$@"
else
	$(CC) $(BUILD_CPPFLAGS) $(CFLAGS) -std=gnu99 -MD -MP -c "$<" -o "$@"
endif

$(CORE_LIBRARY): $(CORE_OBJECTS)
	$(RM) "$@"
	$(AR) rcs "$@" $^

$(LVGL_LIBRARY): $(LVGL_OBJECTS)
	$(RM) "$@"
	$(AR) rcs "$@" $^

$(BUILD_DIR)/evcc-display: $(APP_OBJECTS) $(UI_OBJECTS) $(UI_LIBRARIES)
	$(CXX) $(LDFLAGS) -o "$@" $^ $(BUILD_LDLIBS)

$(BUILD_DIR)/evcc.html: $(APP_OBJECTS) $(UI_OBJECTS) $(UI_LIBRARIES) | $(RUNTIME_FONTS)
	emcc $(LDFLAGS) -o "$@" $^ $(BUILD_LDLIBS) \
		-s USE_SDL=2 \
		--preload-file $(BUILD_DIR)/fonts@/fonts \
		--shell-file src/index.html

$(BUILD_DIR)/model-tests: $(BUILD_DIR)/obj/tests/model_tests.o $(CORE_LIBRARY)
	$(CXX) $(LDFLAGS) -o "$@" $^ $(BUILD_LDLIBS)

$(BUILD_DIR)/dashboard-tests: $(BUILD_DIR)/obj/tests/dashboard_tests.o $(UI_OBJECTS) $(UI_LIBRARIES)
	$(CXX) $(LDFLAGS) -o "$@" $^ $(BUILD_LDLIBS)

$(BUILD_DIR)/evcc-display $(BUILD_DIR)/dashboard-tests: | $(RUNTIME_FONTS)

$(BUILD_DIR)/client-probe: $(BUILD_DIR)/obj/tests/client_probe.o $(CORE_LIBRARY)
	$(CXX) $(LDFLAGS) -o "$@" $^ $(BUILD_LDLIBS)

test: all test-model test-dashboard test-api
ifeq ($(BACKEND),SDL)
test: test-ui
endif
test-model: $(BUILD_DIR)/model-tests
	"$<"
test-dashboard: $(BUILD_DIR)/dashboard-tests
	"$<"
test-api: $(BUILD_DIR)/client-probe
	$(PYTHON) tests/api_tests.py "$(abspath $<)"
test-ui: $(BUILD_DIR)/evcc-display
ifeq ($(BACKEND),SDL)
	$(PYTHON) tests/ui_tests.py "$(abspath $<)"
else
	@echo 'UI pointer tests require BACKEND=SDL' >&2; exit 1
endif

install: $(BUILD_DIR)/evcc-display
	install -Dm755 "$<" "$(DESTDIR)$(PREFIX)/bin/evcc-display"
	@for font in $(FONT_FILES); do \
		install -Dm644 "$(ASSETS_DIR)/fonts/$$font" "$(DESTDIR)$(PREFIX)/share/evcc-display/fonts/$$font"; \
	done
	install -Dm644 "$(ASSETS_DIR)/licenses/upstream-MIT.txt" "$(DESTDIR)$(PREFIX)/share/licenses/evcc-display/upstream-MIT.txt"
	install -Dm644 "$(ASSETS_DIR)/licenses/OFL-Montserrat.txt" "$(DESTDIR)$(PREFIX)/share/licenses/evcc-display/OFL-Montserrat.txt"
	install -Dm644 "$(ASSETS_DIR)/licenses/LICENSE-shopicons" "$(DESTDIR)$(PREFIX)/share/licenses/evcc-display/LICENSE-shopicons"

clean:
	$(RM) $(ALL_OBJECTS) $(ALL_OBJECTS:.o=.d) $(BINARIES) $(UI_LIBRARIES) $(FLAGS_FILE) $(RUNTIME_FONTS)

-include $(ALL_OBJECTS:.o=.d)
