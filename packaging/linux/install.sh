#!/bin/sh
# SPDX-License-Identifier: MIT
# Works both from a prebuilt release tarball and from the source repository.
set -eu
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
name=deepcool-tiny-display

if [ -f "$script_dir/99-$name.rules" ]; then
    rules_src="$script_dir/99-$name.rules"
    service_src="$script_dir/$name.service"
else
    rules_src="$script_dir/../../packaging/linux/99-$name.rules"
    service_src="$script_dir/../../packaging/linux/$name.service"
fi

if [ "$#" -eq 1 ] && [ "$1" = --udev ]; then
    # The active seat receives access in 73-seat-late.rules.
    install -Dm644 "$rules_src" "/etc/udev/rules.d/70-$name.rules"
    udevadm control --reload-rules
    udevadm trigger --subsystem-match=hidraw --attr-match=idVendor=3633 2>/dev/null || :
    echo 'Installed udev rule. Reconnect the cooler if permissions do not apply immediately.'
    exit 0
fi

if [ "$#" -ne 0 ] || [ "$(id -u)" -eq 0 ]; then
    echo "Run sh install.sh as your desktop user, or add --udev as root." >&2
    exit 2
fi

if [ -x "$script_dir/$name" ]; then
    bin_src="$script_dir/$name"
else
    cd "$script_dir/../.."
    make
    bin_src="build/$name"
fi

units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
install -Dm755 "$bin_src" "$HOME/.local/bin/$name"
install -Dm644 "$service_src" "$units/$name.service"
systemctl --user daemon-reload
systemctl --user enable --now "$name.service"
echo "Installed and started $name.service. Check with: ~/.local/bin/$name --status"
