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
CONSOLE_TESTS := $(ROOT)/tests/console
UNIT_TESTS := $(ROOT)/tests/unit
RUNTIME_DIR := $(ROOT)/dist/runtime/psp
GAME_FOLDER = $(or $(FOLDER),$(notdir $(PROJECT)))
APP_EMULATOR_STICK = $(PROJECT)/dist/ppsspp/.config/ppsspp
RUNTIME_PRX = $(FRAMEWORK)/programs/psp/target/mipsel-sony-psp/release/pocketjs-psp.prx
EMULATOR_HOME := $(CONSOLE_TESTS)/.run/home
EMULATOR_STICK := $(EMULATOR_HOME)/.config/ppsspp
PPSSPP_CONFIG := printf '[General]\nFirstRun = False\n[Network]\nEnableWlan = True\n[System]\nEnableWlan = True\n'

CLANG_FORMAT := $(if $(LLVM),$(LLVM)/bin/)clang-format
CLANG_TIDY := $(if $(LLVM),$(LLVM)/bin/)clang-tidy
C_FILES = $(wildcard \
	$(ROOT)/core/*.c $(ROOT)/core/*.h $(ROOT)/core/config/*.h \
	$(ROOT)/loader/*.c $(ROOT)/loader/*.h \
	$(CONSOLE_TESTS)/*.c $(UNIT_TESTS)/*.c)
PSP_LINTED = $(wildcard $(ROOT)/core/*.c $(ROOT)/loader/*.c) $(CONSOLE_TESTS)/main.c
HOST_LINTED = $(ROOT)/core/device_info.c $(ROOT)/core/request.c $(wildcard $(UNIT_TESTS)/*.c)
PSP_TIDY_ARGUMENTS = --extra-arg-before=--target=mipsel-unknown-elf --extra-arg=-nostdinc \
	--extra-arg=-DCURL_DISABLE_TYPECHECK \
	--extra-arg=-isystem$(PSPDEV)/psp/include --extra-arg=-isystem$(PSPDEV)/psp/sdk/include \
	--extra-arg=-isystem$(shell PATH=$(PATH) psp-gcc -print-file-name=include)

PROFILE := $(ROOT)/conan/profiles/psp
CONAN := uv run --project $(ROOT) --locked conan
CONAN_PSP := --profile:host=$(PROFILE) --profile:build=default --build=missing
CONAN_HOST := --profile:host=default --profile:build=default --build=missing
DEPENDENCIES := $(ROOT)/deps/psp/conan_toolchain.cmake

PSP_BUILD := $(ROOT)/build/psp
HOST_BUILD := $(ROOT)/build/host
ANALYZE_BUILD := $(ROOT)/build/analyze
CMAKE_PSP := cmake -S $(ROOT) --toolchain $(ROOT)/deps/psp/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release
CMAKE_HOST = cmake -S $(ROOT) -B $(HOST_BUILD) --toolchain $(ROOT)/deps/host/conan_toolchain.cmake \
	-DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=$(HOST_CC)

define build_psp
	$(CMAKE_PSP) -B $(PSP_BUILD) -DLOADER_PSAR=$(1) >/dev/null
	cmake --build $(PSP_BUILD) --clean-first --parallel $(if $(2),--target $(2)) >/dev/null
endef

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
	$(CONAN) install $(ROOT) $(CONAN_PSP) --output-folder=$(ROOT)/deps/psp
	$(CONAN) install $(ROOT)/conan/host $(CONAN_HOST) --output-folder=$(ROOT)/deps/host
endef

deps: recipes
	$(install_dependencies)

$(DEPENDENCIES): $(ROOT)/conanfile.txt $(ROOT)/conan/host/conanfile.txt $(wildcard $(ROOT)/conan/recipes/*/conanfile.py)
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

lint-c: configure
	status=0; for source in $(PSP_LINTED); do \
		$(CLANG_TIDY) --quiet -p $(PSP_BUILD) $(PSP_TIDY_ARGUMENTS) $$source || status=1; \
	done; exit $$status
	status=0; for source in $(HOST_LINTED); do \
		$(CLANG_TIDY) --quiet -p $(HOST_BUILD) $$source || status=1; \
	done; exit $$status

lint-python:
	cd $(ROOT) && uv run --locked ruff check conan

lint-js:
	npm --prefix $(ROOT) run lint
	cd $(ROOT) && markdownlint-cli2 "**/*.md" "!CHANGELOG.md"

.PHONY: configure test-native test analyze build typecheck typecheck-python check

configure: $(DEPENDENCIES)
	$(CMAKE_PSP) -B $(PSP_BUILD) >/dev/null
	$(CMAKE_HOST) >/dev/null

test-native: $(DEPENDENCIES)
	$(CMAKE_HOST) >/dev/null
	cmake --build $(HOST_BUILD) --parallel >/dev/null
	ctest --test-dir $(HOST_BUILD) --output-on-failure

test: test-native
	npm --prefix $(ROOT) test

analyze: $(DEPENDENCIES)
	$(CMAKE_PSP) -B $(ANALYZE_BUILD) -DANALYZE=ON >/dev/null
	cmake --build $(ANALYZE_BUILD) --clean-first --parallel --target pocketloader >/dev/null

build: $(DEPENDENCIES)
	$(call build_psp,)

typecheck:
	$(FRAMEWORK)/node_modules/.bin/tsc --noEmit -p $(ROOT)/tsconfig.json

typecheck-python:
	cd $(ROOT) && for recipe in conan/recipes/*/conanfile.py; do \
		uv run --locked mypy $$recipe || exit 1; \
	done

check: format-check lint test analyze build typecheck typecheck-python

.PHONY: runtime package console-tests emulator

# The loader poses as a generic runtime for pocket pack, with the real one inside its DATA.PSAR.
runtime: $(DEPENDENCIES)
	cd $(FRAMEWORK) && bun tools/runtime/psp.ts --out=$(RUNTIME_DIR)
	$(call build_psp,$(RUNTIME_PRX),pocketloader)
	cp $(PSP_BUILD)/loader/EBOOT.PBP $(RUNTIME_DIR)/EBOOT.PBP
	node $(ROOT)/scripts/stamp-runtime.mjs $(RUNTIME_DIR)

package: runtime
	test -n "$(APP)" && test -n "$(OUT)" || { \
		echo "usage: make package APP=<app.pocket> OUT=<folder> [TITLE=<title>]" >&2; exit 2; }
	bun $(FRAMEWORK)/tools/pocket.ts pack --target psp "$(APP)" --runtime $(RUNTIME_DIR) \
		--output "$(OUT).zip" $(if $(TITLE),--title "$(TITLE)")
	mkdir -p "$(OUT)"
	unzip -o -j -q "$(OUT).zip" 'PSP/GAME/*/*' -d "$(OUT)"
	cp $(ROOT)/LICENSE $(ROOT)/THIRD_PARTY_LICENSES "$(OUT)/"

console-tests: $(DEPENDENCIES)
	$(call build_psp,,consoletests)
	mkdir -p $(ROOT)/dist/console-tests
	cp $(PSP_BUILD)/console-tests/EBOOT.PBP $(ROOT)/dist/console-tests/EBOOT.PBP
	@echo "copy $(ROOT)/dist/console-tests to PSP/GAME/TEST"

emulator: $(DEPENDENCIES)
	$(call build_psp,,consoletests)
	rm -rf $(EMULATOR_HOME)
	mkdir -p $(EMULATOR_STICK)/PSP/SYSTEM
	$(PPSSPP_CONFIG) > $(EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini
	HOME=$(EMULATOR_HOME) $(PPSSPP) $(PSP_BUILD)/console-tests/EBOOT.PBP \
		> $(CONSOLE_TESTS)/.run/ppsspp.out 2>&1 & emulator=$$!; \
	for second in $$(seq 1 120); do \
		grep -q DONE $(EMULATOR_STICK)/mbed.log 2>/dev/null && break; \
		kill -0 $$emulator 2>/dev/null || break; \
		sleep 1; \
	done; \
	kill $$emulator 2>/dev/null; wait $$emulator 2>/dev/null; \
	cat $(EMULATOR_STICK)/mbed.log

.PHONY: app-setup app-build app-emulator clean

app-setup:
	test -n "$(PROJECT)" || { echo "usage: make app-setup PROJECT=<app folder>" >&2; exit 2; }
	$(call link_pocketjs,$(PROJECT))
	mkdir -p "$(PROJECT)/node_modules/@wielorzeczownik"
	ln -sfn $(ROOT) "$(PROJECT)/node_modules/@wielorzeczownik/pocketjs-net"

app-build:
	test -n "$(PROJECT)" || { \
		echo "usage: make app-build PROJECT=<app folder> [TITLE=<title>]" >&2; exit 2; }
	mkdir -p "$(PROJECT)/dist"
	cd $(FRAMEWORK) && bun tools/pocket.ts compile --manifest "$(PROJECT)/pocket.app.json" \
		--project-root "$(PROJECT)" --target psp-runtime --outdir "$(PROJECT)/dist" \
		--plan-dir "$(PROJECT)/.pocket" --output "$(PROJECT)/dist/app.pocket"
	$(MAKE) -C $(ROOT) package APP="$(PROJECT)/dist/app.pocket" OUT="$(PROJECT)/dist/game" \
		TITLE="$(TITLE)"

app-emulator:
	$(MAKE) -C $(ROOT) app-build PROJECT="$(PROJECT)" TITLE="$(TITLE)"
	mkdir -p "$(APP_EMULATOR_STICK)/PSP/SYSTEM" "$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)"
	test -f "$(APP_EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini" || $(PPSSPP_CONFIG) > "$(APP_EMULATOR_STICK)/PSP/SYSTEM/ppsspp.ini"
	cp "$(PROJECT)/dist/game/EBOOT.PBP" "$(PROJECT)/dist/game/app.pocket" \
		"$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)/"
	HOME="$(PROJECT)/dist/ppsspp" $(PPSSPP) "$(APP_EMULATOR_STICK)/PSP/GAME/$(GAME_FOLDER)/EBOOT.PBP"

clean:
	rm -rf $(ROOT)/build $(ROOT)/dist $(CONSOLE_TESTS)/.run
