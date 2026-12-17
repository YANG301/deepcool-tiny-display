#!/bin/sh
# SPDX-License-Identifier: MIT
set -eu
name=deepcool-tiny-display
if [ "$#" -eq 1 ] && [ "$1" = --udev ]; then
    rm -f "/etc/udev/rules.d/70-$name.rules"
    udevadm control --reload-rules
    echo 'Reconnect the cooler to refresh permissions.'
    exit 0
fi
if [ "$#" -ne 0 ] || [ "$(id -u)" -eq 0 ]; then
    echo "Run sh packaging/linux/uninstall.sh as your desktop user, or add --udev as root." >&2
    exit 2
fi
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
if [ -f "$units/$name.service" ]; then
    systemctl --user disable --now "$name.service"
    rm -f "$units/$name.service"
fi
rm -f "$HOME/.local/bin/$name"
systemctl --user daemon-reload
