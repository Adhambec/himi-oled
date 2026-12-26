#!/bin/sh
# Check the unit in a disposable root so no OLED files reach the host system.
set -eu
cd "$(dirname "$0")/.."
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
install -d "$root/etc/systemd/system" "$root/usr/bin" "$root/usr/local/libexec/himi-oled"
install -m 0644 systemd/himi-panel.service "$root/etc/systemd/system"
install -m 0755 /usr/bin/cmp "$root/usr/bin"
install -m 0755 build/himi-panel tools/himi-oled-meter "$root/usr/local/libexec/himi-oled"
systemd-analyze --root="$root" verify --man=no --recursive-errors=no himi-panel.service
