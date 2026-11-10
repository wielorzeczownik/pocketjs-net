PSPDEV ?= $(or $(shell psp-config --pspdev-path 2>/dev/null),$(HOME)/pspdev)
PPSSPP ?= $(or $(shell command -v PPSSPPSDL 2>/dev/null),/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL)
LLVM ?= $(shell brew --prefix llvm 2>/dev/null)
HOST_CC ?= cc

export PSPDEV
export PATH := $(PSPDEV)/bin:$(PATH)

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
POCKETJS ?= $(ROOT)/.pocketjs
FRAMEWORK := $(abspath $(POCKETJS))
POCKETJS_VERSION = $(shell sed -n 's/^ *POCKETJS_VERSION: //p' $(ROOT)/.github/actions/pocketjs/action.yml)
LOADER := $(ROOT)/loader
CONSOLE_TESTS := $(ROOT)/tests/console
UNIT_TESTS := $(ROOT)/tests/unit
TEST_OUTPUT := $(ROOT)/dist/test
RUNTIME_DIR := $(ROOT)/dist/runtime/$(if $(EMULATOR),psp-emulator,psp)
GAME_FOLDER = $(or $(FOLDER),$(notdir $(PROJECT)))
APP_EMULATOR_STICK = $(PROJECT)/dist/ppsspp/.config/ppsspp
RUNTIME_PRX = $(FRAMEWORK)/programs/psp/target/mipsel-sony-psp/release/pocketjs-psp.prx
EMULATOR_HOME := $(CONSOLE_TESTS)/.run/home
EMULATOR_STICK := $(EMULATOR_HOME)/.config/ppsspp

-include $(ROOT)/deps/conandeps.mk

CLANG_FORMAT := $(if $(LLVM),$(LLVM)/bin/)clang-format
CLANG_TIDY := $(if $(LLVM),$(LLVM)/bin/)clang-tidy
C_FILES = $(wildcard \
	$(ROOT)/core/*.c $(ROOT)/core/*.h $(ROOT)/core/config/*.h \
	$(LOADER)/*.c $(LOADER)/*.h \
	$(CONSOLE_TESTS)/*.c $(UNIT_TESTS)/*.c)
ANALYZED = $(wildcard $(ROOT)/core/*.c) $(wildcard $(LOADER)/*.c)
HOST_TESTS := $(wildcard $(UNIT_TESTS)/test_*.c)
PSP_LINTED = $(ANALYZED) $(CONSOLE_TESTS)/main.c
STUB_HEADERS := pspkernel.h psputility.h pspnet.h pspnet_inet.h pspnet_apctl.h \
	pspnet_resolver.h pspwlan.h

PROFILE := $(ROOT)/conan/profiles/psp
CONAN := uv run --project $(ROOT) --locked conan
CONAN_PSP := --profile:host=$(PROFILE) --profile:build=default --build=missing
CONAN_HOST := --profile:host=default --profile:build=default --build=missing
HOST_CONAN := $(ROOT)/conan/host
CONAN_INCLUDES = $(addsuffix /include, \
	$(CONAN_ROOT_LIBCURL) $(CONAN_ROOT_MBEDTLS) $(CONAN_ROOT_ZLIB) $(CONAN_ROOT_CJSON) \
	$(CONAN_ROOT_LIBJPEG_TURBO) $(CONAN_ROOT_LIBPNG) $(CONAN_ROOT_GIFLIB) $(CONAN_ROOT_LIBWEBP))
PROJECT_INCLUDES := -I$(ROOT)/core -I$(ROOT)/core/config -I$(LOADER)

STRICT := -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes -Werror
PSP_DEFINES := -DPSP -D_PSP_FW_VERSION=600 '-DMBEDTLS_USER_CONFIG_FILE=<mbedtls_psp.h>' \
	-DCURL_STATICLIB
PSP_INCLUDES = -I$(PSPDEV)/psp/include -I$(PSPDEV)/psp/sdk/include \
	$(addprefix -I,$(CONAN_INCLUDES)) $(PROJECT_INCLUDES)
PSP_PARSE_FLAGS = --target=mipsel-unknown-elf -nostdinc -DCURL_DISABLE_TYPECHECK $(PSP_DEFINES) \
	$(addprefix -isystem ,$(CONAN_INCLUDES)) \
	-I$(CONAN_ROOT_UNITY)/include/unity $(PROJECT_INCLUDES) \
	-isystem $(PSPDEV)/psp/include -isystem $(PSPDEV)/psp/sdk/include \
	-isystem $(shell PATH=$(PATH) psp-gcc -print-file-name=include)

HOST_CJSON = $(shell sed -n 's/^CONAN_ROOT_CJSON = //p' $(ROOT)/deps/host/conandeps.mk)
HOST_UNITY = $(shell sed -n 's/^CONAN_ROOT_UNITY = //p' $(ROOT)/deps/host/conandeps.mk)
HOST_TEST_FLAGS = -std=gnu2x -I$(ROOT)/core -I$(LOADER) -I$(TEST_OUTPUT)/psp \
	-I$(HOST_CJSON)/include -I$(HOST_UNITY)/include/unity
HOST_COMPILE = $(HOST_CC) $(STRICT) -fsanitize=address,undefined $(HOST_TEST_FLAGS)
HOST_CJSON_LINK = -L$(HOST_CJSON)/lib -lcjson
host_root = $(shell sed -n 's/^CONAN_ROOT_$(1) = //p' $(ROOT)/deps/host/conandeps.mk)
HOST_IMAGE_ROOTS = $(foreach name,LIBJPEG_TURBO LIBPNG GIFLIB LIBWEBP ZLIB,$(call host_root,$(name)))
HOST_IMAGE_FLAGS = $(addprefix -I,$(addsuffix /include,$(HOST_IMAGE_ROOTS))) \
	-DTEST_DIRECTORY='"$(TEST_OUTPUT)"'
HOST_IMAGE_LINK = $(addprefix -L,$(addsuffix /lib,$(HOST_IMAGE_ROOTS))) \
	-lwebpdemux -lwebp -lsharpyuv -lpng -ljpeg -lgif -lz
HOST_LINK = -L$(HOST_UNITY)/lib -lunity

define link_pocketjs
	mkdir -p "$(1)/node_modules/@pocketjs"
	ln -sfn $(FRAMEWORK) "$(1)/node_modules/@pocketjs/framework"
	ln -sfn $(FRAMEWORK)/node_modules/solid-js "$(1)/node_modules/solid-js"
endef

.PHONY: pocketjs setup recipes deps

# The PocketJS release comes from the CI action, which Renovate keeps up to date.
pocketjs:
	test -d $(FRAMEWORK)/.git || git clone --quiet https://github.com/pocket-nexus/pocketjs.git $(FRAMEWORK)
	git -C $(FRAMEWORK) fetch --quiet origin tag $(POCKETJS_VERSION)
	git -C $(FRAMEWORK) checkout --quiet $(POCKETJS_VERSION)
	cd $(FRAMEWORK) && bun install --frozen-lockfile

setup:
	$(call link_pocketjs,$(ROOT))

define create_recipes
	for recipe in ca-certificates libcurl; do \
		$(CONAN) create $(ROOT)/conan/recipes/$$recipe $(CONAN_PSP) || exit 1; \
	done
endef

recipes:
	$(create_recipes)

define install_dependencies
	$(CONAN) install $(ROOT) $(CONAN_PSP) --output-folder=$(ROOT)/deps
	$(CONAN) install $(HOST_CONAN) $(CONAN_HOST) --output-folder=$(ROOT)/deps/host
endef

deps: recipes
	$(install_dependencies)

# Installs directly: calling make again would re-read the missing file and loop.
$(ROOT)/deps/conandeps.mk: $(ROOT)/conanfile.txt $(wildcard $(ROOT)/conan/recipes/*/conanfile.py)
	$(create_recipes)
	$(install_dependencies)

.PHONY: format format-check lint lint-c lint-python lint-js

format:
	$(CLANG_FORMAT) -i $(C_FILES)
	cd $(ROOT) && uv run --locked ruff format conan
	npm --prefix $(ROOT) run format

format-check:
	$(CLANG_FORMAT) --dry-run -Werror $(C_FILES)
	cd $(ROOT) && uv run --locked ruff format --check conan
	npm --prefix $(ROOT) run format:check

lint: lint-c lint-python lint-js

lint-c: $(ROOT)/deps/conandeps.mk test-stubs
	status=0; for source in $(PSP_LINTED); do \
		$(CLANG_TIDY) --quiet $$source -- $(PSP_PARSE_FLAGS) || status=1; \
	done; exit $$status
	status=0; for source in $(ROOT)/core/device_info.c $(ROOT)/core/request.c $(HOST_TESTS); do \
		$(CLANG_TIDY) --quiet $$source -- $(HOST_TEST_FLAGS) $(HOST_IMAGE_FLAGS) || status=1; \
	done; exit $$status

lint-python:
	cd $(ROOT) && uv run --locked ruff check conan

lint-js:
	npm --prefix $(ROOT) run lint
	cd $(ROOT) && markdownlint-cli2 "**/*.md" "!CHANGELOG.md"

.PHONY: test-stubs test-native test analyze build typecheck typecheck-python check

test-stubs:
	mkdir -p $(TEST_OUTPUT)/psp
	cd $(TEST_OUTPUT)/psp && touch $(STUB_HEADERS)

test-native: $(ROOT)/deps/conandeps.mk test-stubs
	$(HOST_COMPILE) $(ROOT)/core/request.c $(UNIT_TESTS)/test_request.c \
		$(HOST_CJSON_LINK) $(HOST_LINK) -o $(TEST_OUTPUT)/request
	$(HOST_COMPILE) $(ROOT)/core/device_info.c $(UNIT_TESTS)/test_device.c \
		$(HOST_LINK) -o $(TEST_OUTPUT)/device
	$(HOST_COMPILE) $(UNIT_TESTS)/test_wifi.c \
		$(HOST_LINK) -o $(TEST_OUTPUT)/wifi
	$(HOST_COMPILE) $(ROOT)/core/request.c $(UNIT_TESTS)/test_mailbox.c \
		$(HOST_CJSON_LINK) $(HOST_LINK) -o $(TEST_OUTPUT)/mailbox
	$(HOST_COMPILE) $(HOST_IMAGE_FLAGS) $(ROOT)/core/image.c $(UNIT_TESTS)/test_image.c \
		$(HOST_IMAGE_LINK) $(HOST_LINK) -o $(TEST_OUTPUT)/image
	for binary in request device wifi mailbox image; do $(TEST_OUTPUT)/$$binary || exit 1; done

test: test-native
	npm --prefix $(ROOT) test

analyze: $(ROOT)/deps/conandeps.mk
	for source in $(ANALYZED); do \
		psp-gcc -O2 -G0 -fanalyzer $(STRICT) $(PSP_DEFINES) $(PSP_INCLUDES) \
			-c $$source -o /dev/null || exit 1; \
	done

build: $(ROOT)/deps/conandeps.mk
	for program in loader tests/console; do \
		$(MAKE) -C $(ROOT)/$$program clean >/dev/null && \
		$(MAKE) -C $(ROOT)/$$program >/dev/null && \
		$(MAKE) -C $(ROOT)/$$program clean >/dev/null || exit 1; \
	done

typecheck:
	$(FRAMEWORK)/node_modules/.bin/tsc --noEmit -p $(ROOT)/tsconfig.json

typecheck-python:
	cd $(ROOT) && for recipe in conan/recipes/*/conanfile.py; do \
		uv run --locked mypy $$recipe || exit 1; \
	done

check: format-check lint test analyze build typecheck typecheck-python

.PHONY: runtime package console-tests emulator

# The loader poses as a generic runtime for pocket pack, with the real one inside its DATA.PSAR.
runtime: $(ROOT)/deps/conandeps.mk
	cd $(FRAMEWORK) && bun tools/runtime/psp.ts --out=$(RUNTIME_DIR)
	$(MAKE) -C $(LOADER) clean >/dev/null
	$(MAKE) -C $(LOADER) PSP_EBOOT_PSAR=$(RUNTIME_PRX) $(if $(EMULATOR),EMULATOR_WEAK_RANDOM=1) >/dev/null
	cp $(LOADER)/EBOOT.PBP $(RUNTIME_DIR)/EBOOT.PBP
	$(MAKE) -C $(LOADER) clean >/dev/null
	node $(ROOT)/scripts/stamp-runtime.mjs $(RUNTIME_DIR)
	$(if $(EMULATOR),,! )strings -a $(RUNTIME_DIR)/EBOOT.PBP | grep -q EMULATOR-ONLY

package: runtime
	test -n "$(APP)" && test -n "$(OUT)" || { \
		echo "usage: make package APP=<app.pocket> OUT=<folder> [TITLE=<title>]" >&2; exit 2; }
	bun $(FRAMEWORK)/tools/pocket.ts pack --target psp "$(APP)" --runtime $(RUNTIME_DIR) \
		--output "$(OUT).zip" $(if $(TITLE),--title "$(TITLE)")
	mkdir -p "$(OUT)"
	unzip -o -j -q "$(OUT).zip" 'PSP/GAME/*/*' -d "$(OUT)"
	cp $(ROOT)/LICENSE $(ROOT)/THIRD_PARTY_LICENSES "$(OUT)/"

console-tests: $(ROOT)/deps/conandeps.mk
	$(MAKE) -C $(CONSOLE_TESTS) clean >/dev/null
	$(MAKE) -C $(CONSOLE_TESTS) >/dev/null
	mkdir -p $(ROOT)/dist/console-tests
	cp $(CONSOLE_TESTS)/EBOOT.PBP $(ROOT)/dist/console-tests/EBOOT.PBP
	$(MAKE) -C $(CONSOLE_TESTS) clean >/dev/null
	@echo "copy $(ROOT)/dist/console-tests to PSP/GAME/TEST"

emulator: $(ROOT)/deps/conandeps.mk
	$(MAKE) -C $(CONSOLE_TESTS) clean >/dev/null
	$(MAKE) -C $(CONSOLE_TESTS) EMULATOR_WEAK_RANDOM=1 >/dev/null
	rm -rf $(EMULATOR_HOME)
	mkdir -p $(EMULATOR_STICK)/PSP/SYSTEM
	printf '[General]\nFirstRun = False\n[Network]\nEnableWlan = True\n[System]\nEnableWlan = True\n' \
		> $(EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini
	HOME=$(EMULATOR_HOME) $(PPSSPP) $(CONSOLE_TESTS)/EBOOT.PBP \
		> $(CONSOLE_TESTS)/.run/ppsspp.out 2>&1 & emulator=$$!; \
	for second in $$(seq 1 120); do \
		grep -q DONE $(EMULATOR_STICK)/mbed.log 2>/dev/null && break; \
		kill -0 $$emulator 2>/dev/null || break; \
		sleep 1; \
	done; \
	kill $$emulator 2>/dev/null; wait $$emulator 2>/dev/null; \
	$(MAKE) -C $(CONSOLE_TESTS) clean >/dev/null; \
	cat $(EMULATOR_STICK)/mbed.log

.PHONY: app-setup app-check app-build app-emulator clean

app-setup:
	test -n "$(PROJECT)" || { echo "usage: make app-setup PROJECT=<app folder>" >&2; exit 2; }
	$(call link_pocketjs,$(PROJECT))
	mkdir -p "$(PROJECT)/node_modules/@wielorzeczownik"
	ln -sfn $(ROOT) "$(PROJECT)/node_modules/@wielorzeczownik/pocketjs-net"

app-check:
	test -n "$(PROJECT)" || { echo "usage: make app-check PROJECT=<app folder>" >&2; exit 2; }
	cd $(FRAMEWORK) && bun tools/pocket.ts check --manifest "$(PROJECT)/pocket.app.json" \
		--project-root "$(PROJECT)" --target psp-runtime

app-build:
	test -n "$(PROJECT)" || { \
		echo "usage: make app-build PROJECT=<app folder> [TITLE=<title>]" >&2; exit 2; }
	mkdir -p "$(PROJECT)/dist"
	cd $(FRAMEWORK) && bun tools/pocket.ts compile --manifest "$(PROJECT)/pocket.app.json" \
		--project-root "$(PROJECT)" --target psp-runtime --outdir "$(PROJECT)/dist" \
		--plan-dir "$(PROJECT)/.pocket" --output "$(PROJECT)/dist/app.pocket"
	$(MAKE) -C $(ROOT) package APP="$(PROJECT)/dist/app.pocket" OUT="$(PROJECT)/dist/game$(if $(EMULATOR),-emulator)" \
		TITLE="$(TITLE)"

# Builds the app with the weak emulator-only randomness and runs it in PPSSPP.
app-emulator:
	$(MAKE) -C $(ROOT) app-build PROJECT="$(PROJECT)" TITLE="$(TITLE)" EMULATOR=1
	mkdir -p "$(APP_EMULATOR_STICK)/PSP/SYSTEM" "$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)"
	test -f "$(APP_EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini" || printf '[General]\nFirstRun = False\n[Network]\nEnableWlan = True\n[System]\nEnableWlan = True\n' \
		> "$(APP_EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini"
	cp "$(PROJECT)/dist/game-emulator/EBOOT.PBP" "$(PROJECT)/dist/game-emulator/app.pocket" \
		"$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)/"
	HOME="$(PROJECT)/dist/ppsspp" $(PPSSPP) "$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)/EBOOT.PBP"

clean:
	$(MAKE) -C $(LOADER) clean >/dev/null
	$(MAKE) -C $(CONSOLE_TESTS) clean >/dev/null
	rm -rf $(ROOT)/dist $(CONSOLE_TESTS)/.run
