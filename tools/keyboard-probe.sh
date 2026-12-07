#!/bin/sh
# Read-only diagnostics; does not pair, load modules or change Bluetooth state.
echo '=== Kernel ==='
uname -a
echo '=== Input nodes ==='
for p in /dev/uhid /dev/uinput /dev/input/uinput; do
    if [ -c "$p" ]; then ls -l "$p"; else echo "$p: absent"; fi
done
echo '=== Kernel configuration ==='
if [ -r /proc/config.gz ]; then
    zcat /proc/config.gz | grep -E '^(CONFIG_(BT|BT_LE|BT_HIDP|HID|HID_GENERIC|UHID|INPUT_EVDEV|INPUT_UINPUT)=|# CONFIG_(BT|BT_LE|BT_HIDP|HID|HID_GENERIC|UHID|INPUT_EVDEV|INPUT_UINPUT) is not set)'
else
    echo '/proc/config.gz unavailable'
fi
echo '=== Input devices (names and handlers only) ==='
grep -E '^(N:|H:)' /proc/bus/input/devices 2>/dev/null
echo '=== Driver modules ==='
grep -Ei 'hid|uinput|bluetooth' /proc/modules 2>/dev/null
echo '=== Bluetooth tools ==='
for cmd in bluetoothd bluetoothctl btmgmt dbus-send busctl gdbus; do
    command -v "$cmd" || echo "$cmd: unavailable"
done
if command -v bluetoothd >/dev/null 2>&1; then bluetoothd --version; fi
echo '=== BlueZ service interfaces ==='
if command -v busctl >/dev/null 2>&1; then
    busctl --system introspect org.bluez /org/bluez/hci0 2>/dev/null | grep -E 'org.bluez.(Adapter1|GattManager1)'
elif command -v dbus-send >/dev/null 2>&1; then
    dbus-send --system --print-reply --dest=org.bluez /org/bluez/hci0 org.freedesktop.DBus.Introspectable.Introspect 2>/dev/null | grep -E 'org.bluez.(Adapter1|GattManager1)'
else
    echo 'No supported D-Bus inspection utility'
fi
echo '=== Controller capabilities (no peer addresses) ==='
if command -v btmgmt >/dev/null 2>&1; then
    btmgmt info 2>/dev/null | grep -E 'supported settings:|current settings:'
fi
echo '=== End ==='
