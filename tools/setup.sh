#!/bin/sh
# Explicit local opt-in. No package installation, boot edits or automatic start.
set -eu
cd "$(dirname "$0")/.."
dir=/usr/local/libexec/himi-oled
cfg=/etc/himi-oled
unit=/etc/systemd/system/himi-panel.service
idfile=/sys/firmware/devicetree/base/serial-number
fail() { echo "$*" >&2; exit 1; }
usage() {
    echo "Usage: sudo sh tools/setup.sh install --bc547 [--meter] | remove" >&2
    exit 64
}
case "${1:-}" in
    install)
        [ "${2:-}" = --bc547 ] || usage
        if [ "$#" -eq 3 ] && [ "$3" = --meter ]; then meter=yes
        elif [ "$#" -eq 2 ]; then meter=no
        else usage
        fi ;;
    remove) [ "$#" = 1 ] || usage ;;
    *) usage ;;
esac
[ "$(id -u)" = 0 ] || fail "Run with sudo after the bench test."
[ -d /run/systemd/system ] || fail "A running systemd installation is required."

if [ "$1" = remove ]; then
    [ -f "$cfg/installed-v1" ] || fail "No installation marker. No files removed."
    if [ -L "$cfg" ] || [ -L "$dir" ]; then fail "Unexpected symlink."; fi
    systemctl disable --now himi-panel.service
    if [ -e "$cfg/mobile-meter" ]; then
        echo "Optional runtime nftables counters disappear on reboot."
    fi
    rm -f "$unit" "$dir/himi-panel" "$dir/himi-oled-meter"
    rm -f "$cfg/approved-board" "$cfg/mobile-meter" "$cfg/installed-v1"
    rmdir "$cfg" "$dir" 2>/dev/null || true
    systemctl daemon-reload
    echo "OLED service removed. Boot files unchanged."
    exit 0
fi

for f in "$unit" "$unit.d" "$dir" "$cfg" /usr/local/bin/himi-panel; do
    if [ -e "$f" ] || [ -L "$f" ]; then
        fail "Existing path $f. Review the previous installation first."
    fi
done
if systemctl cat himi-panel.service >/dev/null 2>&1; then
    fail "An existing himi-panel.service must be reviewed first."
fi
[ -x build/himi-panel ] || fail "Run make first."
[ -r "$idfile" ] || fail "Missing board serial."
[ -n "$(tr -d '\000' < "$idfile")" ] || fail "Empty board serial."
if [ ! -f tools/himi-oled-meter ] || [ ! -f systemd/himi-panel.service ]; then fail "Incomplete source tree."; fi
if [ "$meter" = yes ]; then
    [ -x /usr/sbin/nft ] || fail "Install nftables or omit --meter."
    [ -d /sys/class/net/wwan0 ] || fail "No wwan0. Omit --meter."
fi
./build/himi-panel --check
umask 077
install -d -m 0755 "$dir"
install -d -m 0700 "$cfg"
rollback() {
    rm -f "$unit" "$cfg/mobile-meter" "$cfg/approved-board" "$cfg/installed-v1"
    rm -f "$dir/himi-panel" "$dir/himi-oled-meter"
    rmdir "$cfg" "$dir" 2>/dev/null || true
}
trap rollback EXIT
trap 'exit 1' HUP INT TERM
install -m 0755 build/himi-panel "$dir/himi-panel"
install -m 0755 tools/himi-oled-meter "$dir/himi-oled-meter"
cat "$idfile" > "$cfg/approved-board"
cmp -s "$cfg/approved-board" "$idfile" || fail "Could not verify local board binding."
if [ "$meter" = yes ]; then : > "$cfg/mobile-meter"; fi
install -m 0644 systemd/himi-panel.service "$unit"
: > "$cfg/installed-v1"
systemctl daemon-reload
trap - EXIT HUP INT TERM
echo "Installed, still stopped. After inspection: sudo systemctl enable --now himi-panel.service"
