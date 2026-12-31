# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

CC      ?= cc
ifeq ($(origin CXX),default)
CXX := $(if $(findstring clang,$(CC)),clang++,g++)
endif
PKG_CONFIG ?= pkg-config
CTUI_CFLAGS = $(shell $(PKG_CONFIG) --cflags "ctui >= 0.2.0")
CTUI_LIBS = $(shell $(PKG_CONFIG) --libs "ctui >= 0.2.0")
JSON_CFLAGS = $(shell $(PKG_CONFIG) --cflags json-c)
JSON_LIBS = $(shell $(PKG_CONFIG) --libs json-c)
CPPFLAGS += -D_GNU_SOURCE $(CTUI_CFLAGS) $(JSON_CFLAGS)
LDLIBS  += $(CTUI_LIBS) $(JSON_LIBS)
# The C++ runtime of the toml11 bridge, for the programs linked by $(CC).
CXXLIBS ?= -lstdc++
CFLAGS  ?= -O2
# Pass WERROR= to build with warnings only (what a package build does).
WERROR  ?= -Werror
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic $(WERROR) -Iinclude
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++11 -Wall -Wextra -Wpedantic $(WERROR) -Iinclude
PREFIX  ?= /usr/local
PYTHON  ?= python3
SANITIZE ?= address,undefined
SOURCES := $(wildcard src/*.c src/*.cpp include/*.h tests/*.c tests/*.h)
HEADERS := $(wildcard include/*.h)
BUILD   := build

LIB_OBJ := $(BUILD)/cli.o $(BUILD)/config.o $(BUILD)/help.o $(BUILD)/ui.o \
	$(BUILD)/toml_bridge.o
LIB_OBJ += $(BUILD)/fixpage.o $(BUILD)/options.o $(BUILD)/mappage.o
# The modules gps and gps-daemon share.
CORE_OBJ := $(BUILD)/wire.o $(BUILD)/snapshot.o $(BUILD)/socket.o \
	$(BUILD)/client.o
# The modules of gps-daemon alone.
DAEMON_OBJ := $(BUILD)/nmea.o $(BUILD)/server.o $(BUILD)/daemon.o \
	$(BUILD)/receiver.o
LIB_OBJ += $(CORE_OBJ)
# What the unit tests link besides their own sources.
TEST_DEPS := src/config.c $(BUILD)/toml_bridge.o

.PHONY: all help test format format-check lint clean install uninstall

all: $(BUILD)/gps $(BUILD)/gps-daemon ## Build gps and gps-daemon (default target).

$(BUILD)/gps: $(BUILD)/main.o $(LIB_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# The daemon links neither ctui nor the C++ bridge.
$(BUILD)/gps-daemon: $(BUILD)/daemon_main.o $(DAEMON_OBJ) $(CORE_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ -lm

$(BUILD)/toml_bridge.o: src/toml_bridge.cpp include/toml_bridge.h | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD)/%.o: src/%.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD):
	mkdir -p $@

# Unit tests, built with the address and undefined behaviour sanitizers.
# Non-PIE keeps the executable outside the ASan shadow range on hardened kernels.
# Disable them with `make test SANITIZE=` where the platform rejects them.
test: $(BUILD)/test_cli $(BUILD)/test_config $(BUILD)/test_help $(BUILD)/test_wire $(BUILD)/test_nmea $(BUILD)/test_snapshot $(BUILD)/test_daemon $(BUILD)/test_client $(BUILD)/test_receiver $(BUILD)/test_options $(BUILD)/test_fixpage $(BUILD)/test_mappage $(BUILD)/gps $(BUILD)/gps-daemon ## Run the unit, daemon, interface and install tests.
	$(BUILD)/test_cli
	$(BUILD)/test_config
	$(BUILD)/test_help
	$(BUILD)/test_wire
	$(BUILD)/test_nmea
	$(BUILD)/test_snapshot
	$(BUILD)/test_daemon
	$(BUILD)/test_client
	$(BUILD)/test_receiver
	$(BUILD)/test_options
	$(BUILD)/test_fixpage
	$(BUILD)/test_mappage
	$(PYTHON) tests/test_daemon.py $(BUILD)/gps-daemon
	$(PYTHON) tests/test_ui.py $(BUILD)/gps
	$(BUILD)/gps --dump-config | cmp - examples/config.toml
	sh tests/test-install.sh

$(BUILD)/test_cli: tests/test_cli.c src/cli.c src/options.c src/socket.c $(TEST_DEPS) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_cli.c src/cli.c src/options.c src/socket.c $(TEST_DEPS) $(LDLIBS) $(CXXLIBS)

$(BUILD)/test_config: tests/test_config.c $(TEST_DEPS) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_config.c $(TEST_DEPS) $(LDLIBS) $(CXXLIBS)

$(BUILD)/test_help: tests/test_help.c src/help.c $(TEST_DEPS) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_help.c src/help.c $(TEST_DEPS) $(LDLIBS) $(CXXLIBS)

$(BUILD)/test_wire: tests/test_wire.c src/wire.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_wire.c src/wire.c

$(BUILD)/test_nmea: tests/test_nmea.c src/nmea.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_nmea.c src/nmea.c -lm

$(BUILD)/test_snapshot: tests/test_snapshot.c src/snapshot.c src/wire.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_snapshot.c src/snapshot.c src/wire.c -lm

$(BUILD)/test_daemon: tests/test_daemon.c src/daemon.c src/server.c src/socket.c src/wire.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_daemon.c src/daemon.c src/server.c src/socket.c src/wire.c

$(BUILD)/test_client: tests/test_client.c src/client.c src/daemon.c src/server.c src/socket.c src/snapshot.c src/wire.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_client.c src/client.c src/daemon.c src/server.c src/socket.c src/snapshot.c src/wire.c -lm

$(BUILD)/test_receiver: tests/test_receiver.c src/receiver.c src/nmea.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_receiver.c src/receiver.c src/nmea.c -lm

$(BUILD)/test_options: tests/test_options.c src/options.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_options.c src/options.c -lm

$(BUILD)/test_fixpage: tests/test_fixpage.c src/fixpage.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_fixpage.c src/fixpage.c $(LDLIBS)

$(BUILD)/test_mappage: tests/test_mappage.c src/mappage.c $(HEADERS) $(wildcard tests/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -g -fno-pie -no-pie $(if $(SANITIZE),-fsanitize=$(SANITIZE) -fno-sanitize-recover=all) \
		$(LDFLAGS) -o $@ tests/test_mappage.c src/mappage.c $(LDLIBS) -lm

format: ## Format the sources with clang-format.
	clang-format -i $(SOURCES)

format-check: ## Check the formatting without modifying files.
	clang-format --dry-run -Werror $(SOURCES)

lint: ## Analyse the sources with clang-tidy.
	clang-tidy --quiet $(filter %.c,$(SOURCES)) -- -std=c11 -Iinclude $(CPPFLAGS)
	clang-tidy --quiet $(filter %.cpp,$(SOURCES)) -- -std=c++11 -Iinclude $(CPPFLAGS)

install: all ## Install the programs, the service, the manual pages, the example configuration and the licence under PREFIX, honouring DESTDIR.
	install -Dm755 $(BUILD)/gps $(DESTDIR)$(PREFIX)/bin/gps
	install -Dm755 $(BUILD)/gps-daemon $(DESTDIR)$(PREFIX)/bin/gps-daemon
	sed -e 's|@BINDIR@|$(PREFIX)/bin|' systemd/gps-daemon.service.in > $(BUILD)/gps-daemon.service
	install -Dm644 $(BUILD)/gps-daemon.service $(DESTDIR)$(PREFIX)/lib/systemd/system/gps-daemon.service
	install -Dm644 sysusers/gps-gpd.conf $(DESTDIR)$(PREFIX)/lib/sysusers.d/gps-gpd.conf
	install -Dm644 doc/gps.1 $(DESTDIR)$(PREFIX)/share/man/man1/gps.1
	install -Dm644 doc/gps-daemon.8 $(DESTDIR)$(PREFIX)/share/man/man8/gps-daemon.8
	install -Dm644 examples/config.toml $(DESTDIR)$(PREFIX)/share/doc/gps-gpd/config.toml
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/gps-gpd/LICENSE

uninstall: ## Remove the files installed under PREFIX.
	rm -f $(DESTDIR)$(PREFIX)/bin/gps $(DESTDIR)$(PREFIX)/bin/gps-daemon
	rm -f $(DESTDIR)$(PREFIX)/lib/systemd/system/gps-daemon.service
	rm -f $(DESTDIR)$(PREFIX)/lib/sysusers.d/gps-gpd.conf
	rm -f $(DESTDIR)$(PREFIX)/share/man/man1/gps.1
	rm -f $(DESTDIR)$(PREFIX)/share/man/man8/gps-daemon.8
	rm -f $(DESTDIR)$(PREFIX)/share/doc/gps-gpd/config.toml
	rm -f $(DESTDIR)$(PREFIX)/share/licenses/gps-gpd/LICENSE

clean: ## Remove build artifacts.
	rm -rf $(BUILD)

help: ## Show the targets and the build options.
	@printf 'Usage: make [target] [VARIABLE=value ...]\n\nTargets:\n'
	@awk 'BEGIN {FS = ":.*## "} /^[a-zA-Z_-]+:.*## / {printf "  %-16s %s\n", $$1, $$2}' $(MAKEFILE_LIST)
	@printf '\nOptions:\n'
	@printf '  %-16s %s\n' \
		'CC' 'C compiler (default: cc).' \
		'CXX' 'C++ compiler of the toml11 bridge (g++, or clang++ with CC=clang).' \
		'CFLAGS' 'C compiler flags (default: -O2 plus the required C11 flags).' \
		'CXXFLAGS' 'C++ compiler flags (default: -O2 plus the required C++11 flags).' \
		'CPPFLAGS' 'Preprocessor flags; the ctui and json-c flags are added.' \
		'LDFLAGS' 'Linker flags.' \
		'LDLIBS' 'Libraries; the ctui and json-c libraries are added.' \
		'WERROR' 'Flag turning warnings into errors (default: -Werror; empty keeps them warnings).' \
		'PKG_CONFIG' 'pkg-config executable (default: pkg-config).' \
		'PREFIX' 'Installation prefix (default: /usr/local).' \
		'DESTDIR' 'Installation staging directory.' \
		'PYTHON' 'Python 3 executable of the daemon and interface tests (default: python3).' \
		'SANITIZE' 'Test sanitizers (default: address,undefined; empty disables them).'
