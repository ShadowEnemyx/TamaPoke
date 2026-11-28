.DEFAULT_GOAL := help

FAST ?= 1
SAVE ?= tamapoke.nvs

PORT ?= 8000
SPRITES ?= 0

.PHONY: build server build-dev server-dev help clean emu-setup emu-build emu emu-fast emu-shot test test-agent-tools ai-docs-check web-check pages-check validate

help: ## List the documented targets
	@awk 'BEGIN {FS = ":[^#]*## "} /^[a-zA-Z_-]+:[^#]*## / {printf "  \033[36m%-20s\033[0m %s\n", $$1, $$2}' $(MAKEFILE_LIST)

emu-setup: ## Unpack SDL2 into tools/emu/.sdl without root (skip when libsdl2-dev is installed)
	@bash tools/emu/setup-sdl.sh

emu-build: ## Build the desktop emulator from the real firmware sources
	@bash tools/emu/build.sh

emu: emu-build ## Run the emulator in a window (FAST=<n> speeds up time, SAVE=<file> picks the save)
	@tools/emu/tamapoke-emu --scale 2 --fast $(FAST) --save $(SAVE)

emu-fast: ## Run the emulator at 60x time speed
	@$(MAKE) emu FAST=60

emu-shot: emu-build ## Headless screenshot to .dev/tmp/shot.ppm (TAPS="x,y x,y" MS=<ms> FAST=<n> optional)
	@mkdir -p .dev/tmp
	@tools/emu/tamapoke-emu --wipe --save .dev/tmp/shot.nvs --fast $(FAST) $(foreach t,$(TAPS),--tap $(t)) --shot .dev/tmp/shot.ppm --shot-ms $(or $(MS),3000)

clean: ## Remove native test and emulator build output
	@cd tests && make clean
	@rm -f tools/emu/tamapoke-emu tools/emu/proto.h tools/emu/sketch.cpp

test: ## Run the native firmware logic tests and the Web Serial tests
	@cd tests && make test

test-agent-tools: ## Test the agent hook
	@PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s .dev/tests -v

ai-docs-check: ## Check the agent docs for stale globs, Make targets, paths and skills
	@python3 .dev/ai-docs-check.py

web-check: ## Validate the installer builds without replacing artifacts
	@bash tools/build_pages.sh --check
	@bash tools/build_web_local.sh --check

pages-check: ## Build the Pages site into a temporary directory and run its guards (needs Arduino CLI)
	@bash tools/build_pages.sh --check

build: ## Build the installer site (same page and release firmware as GitHub Pages) into _site (needs Arduino CLI)
	@command -v arduino-cli >/dev/null 2>&1 || { echo "arduino-cli not found. Do the one-time setup first: see 'One-time setup (arduino-cli)' in .github/skills/firmware-development/SKILL.md." >&2; exit 1; }
	@bash tools/build_pages.sh

server: ## Serve _site (the GitHub Pages page) on 127.0.0.1 for flashing (PORT=<n>); run make build first
	@[ -f _site/index.html ] && [ -f _site/manifest.json ] && [ -f _site/build-info.json ] || { echo "Installer site is not built yet: run make build first." >&2; exit 1; }; \
	for p in $$(grep -o '"path": "[^"]*"' _site/manifest.json | cut -d'"' -f4); do \
	  [ -f "_site/$$p" ] || { echo "Installer site is not built yet: run make build first." >&2; exit 1; }; \
	done; \
	built=$$(sed -nE 's/^ *"commit": "([^"]+)".*/\1/p' _site/build-info.json); \
	if [ "$$built" != "$$(git rev-parse HEAD)" ] || [ -n "$$(find TamaPoke.ino *.cpp *.h -newer _site/build-info.json -print -quit)" ]; then \
	  echo "Site is older than the sources: run make build to rebuild."; \
	fi
	@echo "Open http://127.0.0.1:$(PORT)/ in Chrome or Edge (Ctrl+C stops the server)."
	@echo "Erase device OFF or the save is lost."
	@python3 -m http.server $(PORT) --bind 127.0.0.1 --directory _site

build-dev: ## Build the TAMAPOKE_LOCAL_TEST debug firmware (TESTMON etc.) into web/firmware for dev.html (sprites skipped unless SPRITES=1)
	@command -v arduino-cli >/dev/null 2>&1 || { echo "arduino-cli not found. Do the one-time setup first: see 'One-time setup (arduino-cli)' in .github/skills/firmware-development/SKILL.md." >&2; exit 1; }
	@echo "Local debug build: sprites $(if $(filter 1,$(SPRITES)),repacked (SPRITES=1),skipped; SPRITES=1 repacks them)."
	@bash tools/build_web_local.sh $(if $(filter 1,$(SPRITES)),,--no-sprites)

server-dev: ## Serve web/ on 127.0.0.1 for flashing the debug build from dev.html (PORT=<n>); run make build-dev first
	@v=$$(sed -nE '/^#ifdef TAMAPOKE_LOCAL_TEST/{n;s/^#define FW_VERSION "([^"]+)".*/\1/p;}' TamaPoke.ino); \
	[ -n "$$v" ] || { echo "Cannot read the local FW_VERSION from TamaPoke.ino." >&2; exit 1; }; \
	for s in bootloader partitions boot_app0 app; do \
	  [ -f "web/firmware/tamapoke-$$v-$$s.bin" ] || { echo "Local firmware $$v is not built yet: run make build-dev first." >&2; exit 1; }; \
	done; \
	if [ -n "$$(find TamaPoke.ino *.cpp *.h -newer "web/firmware/tamapoke-$$v-app.bin" -print -quit)" ]; then \
	  echo "Firmware is older than the sources: run make build-dev to rebuild."; \
	fi
	@echo "Open http://127.0.0.1:$(PORT)/dev.html in Chrome or Edge (Ctrl+C stops the server)."
	@echo "Erase device OFF or the save is lost."
	@python3 -m http.server $(PORT) --bind 127.0.0.1 --directory web

validate: test test-agent-tools ai-docs-check ## Fast checks that need no toolchain (use web-check for the Arduino build)
