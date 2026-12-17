#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
cd "$(dirname "$0")/../.."
name=deepcool-tiny-display
if [ "$#" -eq 1 ] && [ "$1" = --udev ]; then
    # The active seat receives access in 73-seat-late.rules.
    install -Dm644 "packaging/linux/99-$name.rules" "/etc/udev/rules.d/70-$name.rules"
    udevadm control --reload-rules
    echo 'Reconnect the cooler to apply the new permissions.'
    exit 0
fi
if [ "$#" -ne 0 ] || [ "$(id -u)" -eq 0 ]; then
    echo "Run sh packaging/linux/install.sh as your desktop user, or add --udev as root." >&2
    exit 2
fi
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
make
install -Dm755 "build/$name" "$HOME/.local/bin/$name"
install -Dm644 "packaging/linux/$name.service" "$units/$name.service"
systemctl --user daemon-reload
systemctl --user enable --now "$name.service"
