#!/bin/sh
# SPDX-License-Identifier: MIT
# The test binary uses relative sys/ and dev/ roots, never real hardware.
set -eu
app="$PWD/build/test_linux"
tmp=$(mktemp -d "$PWD/build/test-linux.XXXXXX")
pid=
cleanup() {
    if [ -n "$pid" ]; then
        kill -TERM "$pid" 2>/dev/null || :
        wait "$pid" || :
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
cd "$tmp"
export XDG_RUNTIME_DIR="$tmp/run"
mkdir -m 700 run
mkdir -p sys/hwmon/hwmon0 sys/hwmon/hwmon3 sys/thermal/thermal_zone0 dev

# Thermal zone fallback works when hwmon sensors are faulty (-128000 / 255000).
printf 'x86_pkg_temp\n' > sys/thermal/thermal_zone0/type
printf '51000\n' > sys/thermal/thermal_zone0/temp
printf 'coretemp\n' > sys/hwmon/hwmon0/name
printf 'Package id 0\n' > sys/hwmon/hwmon0/temp1_label
printf -- '-128000\n' > sys/hwmon/hwmon0/temp1_input
printf 'k10temp\n' > sys/hwmon/hwmon3/name
printf 'Tdie\n' > sys/hwmon/hwmon3/temp12_label
printf '255000\n' > sys/hwmon/hwmon3/temp12_input
"$app" --probe | grep -q '51.000 C  sys/thermal/thermal_zone0/temp  \[thermal:x86_pkg_temp\]'

# Valid coretemp overrides thermal_zone; valid k10temp Tdie overrides coretemp.
printf '52500\n' > sys/hwmon/hwmon0/temp1_input
"$app" --probe | grep -q '52.500 C  sys/hwmon/hwmon0/temp1_input  \[coretemp:Package id 0\]'
printf '47500\n' > sys/hwmon/hwmon3/temp12_input
"$app" --probe | grep -q '47.500 C  sys/hwmon/hwmon3/temp12_input  \[k10temp:Tdie\]'
"$app" --hwmon sys/hwmon/hwmon0/temp1_input --probe | grep -q '52.500 C'

fake_hid() {
    mkdir -p "sys/hidraw/hidraw$1/device"
    printf 'HID_NAME=%s\nHID_ID=%s\n' "$3" "$2" > "sys/hidraw/hidraw$1/device/uevent"
    : > "dev/hidraw$1"
}
fake_hid 1 0005:00003633:00000004 Bluetooth
fake_hid 2 0003:00003633:00000009 MYSTIQUE
fake_hid 3 0003:00001234:00000004 Other
fake_hid 6 0003:00003633:00000010 'AK400 DIGITAL PRO'
fake_hid 7 0003:00003633:00000004 'AK400 DIGITAL SE'
fake_hid 4 0003:00003633:00000004 AK500S-DIGITAL
"$app" --list-devices | grep -q 'dev/hidraw4'
if "$app" --list-devices | grep -Eq 'dev/hidraw[12367]'; then exit 1; fi
[ ! -s dev/hidraw4 ]

"$app" --once --alarm 47 --fahrenheit --pid 0004
[ "$(wc -c < dev/hidraw4)" -eq 128 ]
[ "$(od -An -tu1 -N2 dev/hidraw4 | xargs)" = '16 170' ]
[ "$(od -An -tu1 -j64 -N7 dev/hidraw4 | xargs)" = '16 35 1 1 1 8 1' ]
for n in 1 2 3 6 7; do [ ! -s "dev/hidraw$n" ]; done

# PID 0008 automatically uses the AG two-digit layout even without --ag-2digit.
fake_hid 8 0003:00003633:00000008 AG400-DIGITAL
"$app" --once --pid 0008
[ "$(wc -c < dev/hidraw8)" -eq 64 ]
[ "$(od -An -tu1 -N7 dev/hidraw8 | xargs)" = '16 19 0 4 8 0 0' ]

wait_status() {
    for attempt in 1 2 3 4 5 6 7 8 9 10; do
        if "$app" --status | grep -q "$1"; then return 0; fi
        sleep 0.2
    done
    "$app" --status
    return 1
}

# A stale PID must never be used as a signal target.
printf '%s\n' "$$" > run/deepcool-tiny-display.pid
"$app" --stop
"$app" --interval 500 --pid 0002 2> worker.log &
pid=$!
wait_status 'hidraw'
if "$app" --once 2>/dev/null; then exit 1; fi
fake_hid 5 0003:00003633:00000002 AK620-DIGITAL
wait_status 'temperature=47.500 C sent='
[ "$(wc -c < dev/hidraw5)" -ge 128 ]
"$app" --stop
wait "$pid"
pid=
[ ! -e run/deepcool-tiny-display.pid ]
[ ! -e run/deepcool-tiny-display.status ]
if "$app" --status; then exit 1; else [ "$?" -eq 3 ]; fi
echo 'Linux sensor, HID and worker tests passed'
