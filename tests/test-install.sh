#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

# Stage `make install` and check that it ships the programs, the service, the
# manual pages, the example configuration and the licence, then that
# `make uninstall` removes them.
set -eu
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
make --no-print-directory install DESTDIR="$stage" PREFIX=/usr >/dev/null
test -x "$stage/usr/bin/gps"
test -x "$stage/usr/bin/gps-daemon"
unit="$stage/usr/lib/systemd/system/gps-daemon.service"
grep -q '^ExecStart=/usr/bin/gps-daemon --socket /run/gps-gpd/gps-daemon.sock$' "$unit"
grep -q '^User=gps-gpd$' "$unit"
grep -q '^CapabilityBoundingSet=$' "$unit"
if grep -q '@[A-Z]*@' "$unit"; then exit 1; fi
if grep -q '^PrivateDevices=' "$unit"; then exit 1; fi
grep -q '^u gps-gpd ' "$stage/usr/lib/sysusers.d/gps-gpd.conf"
grep -q '^m gps-gpd uucp$' "$stage/usr/lib/sysusers.d/gps-gpd.conf"
page="$stage/usr/share/man/man1/gps.1"
grep -q '^\.TH GPS 1 ' "$page"
grep -q '^\.SH "NAME"' "$page"
page="$stage/usr/share/man/man8/gps-daemon.8"
grep -q '^\.TH GPS\\-DAEMON 8 ' "$page"
grep -q '^\.SH "NAME"' "$page"
cmp -s examples/config.toml "$stage/usr/share/doc/gps-gpd/config.toml"
cmp -s LICENSE "$stage/usr/share/licenses/gps-gpd/LICENSE"
make --no-print-directory uninstall DESTDIR="$stage" PREFIX=/usr >/dev/null
test -z "$(find "$stage" -type f)"
echo "install test passed"
