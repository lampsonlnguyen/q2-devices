# Devices

Bluetooth controllers and media remotes for [Q2 Pod](https://github.com/DiamondBond/q2-pod): an Xbox controller turns the Q2's wheel and presses its buttons, a remote plays, pauses and skips, and card games can read the whole controller.

A card app for the Shanling Q2, with no row of its own. It needs Q2 Pod 1.9.6 or later. Install it from Q2 Pod's App Store, or unzip `devices.zip` at the card's root (it holds one folder, `.devices`). A game that needs it brings it along: the App Store installs Devices with the game. Q2 Pod starts it when Bluetooth turns on and stops it when Bluetooth turns off.

## Devices

- **Xbox One S and Xbox Wireless controllers** over Bluetooth Classic.
- **Media remotes** that send Play/Pause, Next and Previous: Bluetooth Classic remotes, ring and steering-wheel buttons, and keyboards' media keys.
- **Other gamepads and joysticks** over Bluetooth Classic, read by the layout they describe.

Generic Bluetooth Classic typing keyboards are supported experimentally. Controllers that describe no gamepad or joystick aren't read. Bluetooth LE devices can't work: the Q2's kernel has no uhid, the way in for them, so a controller that connects over LE only isn't read either.

## Pairing

1. Turn on Bluetooth in **System settings → Bluetooth**.
2. Put the device in pairing mode. On an Xbox controller, turn it on and hold the pair button on its top until the Xbox button flashes fast.
3. Choose it in the Bluetooth list.

The device then connects by itself each time it turns on while the Q2's Bluetooth is on. Unpair it from the same page to forget it.

## Controls

| Xbox controller | Does |
| --- | --- |
| D-pad up/down, left stick up/down | Turns the wheel; held, it keeps turning |
| A | Centre |
| B, View | Return |
| Y, Menu | Play/Pause |
| D-pad left/right, LB/RB, left stick left/right | Previous / Next |

Another gamepad works as an Xbox controller, its buttons 1 to 10 as A, B, X, Y, LB, RB, View, Menu, LS and RS, its hat as the D-pad and its first two axes as the left stick. `buttons`, below, changes its buttons.

| Remote | Does |
| --- | --- |
| Play/Pause, Play, Pause | Play/Pause |
| Next, Previous | Next, Previous |

A button held is the Q2's button held, so a long press does what it does on the Q2. A remote's volume keys do nothing: the Q2 changes the volume with its wheel, and has no volume key a program can press.

## Keyboard controls (experimental)

Up/Down and Page Up/Page Down turn the wheel; Enter is Centre, Escape is Return,
Left/Right are Previous/Next, and Space is Play/Pause. Other typing keys are
available to apps via the keyboard socket, not the stock firmware text fields.

An app can bind a Unix datagram socket at `/tmp/q2-devices.keyboard`. Each
valid report sends a line `k HEX\n`, where HEX is 64 hexadecimal digits
representing 32 bytes of HID Keyboard Usage Page 7 state. Usage U is held if
byte U/8 has bit U%8 set. This includes modifiers E0–E7. Compare snapshots to
detect presses and releases; implement layout, text conversion and repeat in
the receiving app. On disconnect, an all-zero snapshot is sent. While a
receiver is bound, navigation is suppressed but media keys retain their system
behavior. A full queue may drop snapshots; the next report resynchronizes.
The app must remove its socket when exiting.

The existing one-device limit still applies. BLE keyboards are not supported
by this implementation. Pairing and input require real Q2 validation.

## Experimental native Linux keyboard

The optional virtual keyboard backend creates a standard Linux input device
through /dev/uinput (or /dev/input/uinput or /dev/misc/uinput). No Q2 firmware
changes are needed to create the device if the running kernel exposes uinput.
Whether demo's native text fields consume its events is not yet verified.

The background service enables virtual keyboard and USB scanning by default.
Create `.devices/legacy-input` and restart Bluetooth to opt out.
For a controlled manual test with the normal Devices service stopped, run
`q2-devices --uinput`. The experimental BLE binary accepts
`q2-devices-gatt --uinput --ble auto`.

Ordinary typing keys and modifiers are emitted as Linux EV_KEY events; the
kernel handles repeat. Media controls retain the existing Q2 path.
If uinput cannot be opened or configured, the previous socket/navigation
behavior remains available. Create the legacy-input marker and restart Bluetooth to disable the experiment. Creating the device does not prove the firmware
will discover it dynamically or interpret its key codes as characters.

## Experimental Bluetooth LE keyboards

The optional GATT driver uses BlueZ D-Bus and GIO to receive HID reports
without UHID. It is not included in the default card package yet.

Build with the Q2 target sysroot (including target GIO headers, libraries and
pkg-config metadata):

```sh
make gatt-check
make gatt
```

For a controlled hardware test, stop the normal Devices service first and
keep Bluetooth enabled. Pair and connect the keyboard through the system
settings, then run the experimental binary on Q2:

```sh
./q2-devices-gatt --ble auto
```

Auto mode discovers already paired, connected HID peers and subscribes again
after BlueZ reconnects them. It does not initiate pairing or force connections.
A specific BlueZ device object path may be supplied instead of auto.
Use -n for a no-input-injection diagnostic run. Do not run the Classic and
experimental BLE modes simultaneously: they currently share the Q2 input
outputs. Stop the experimental process before restarting the normal service.

Only HID Report mode is implemented; boot-only devices, automatic pairing,
simultaneous peripherals and actual target runtime compatibility are unverified.
The host CI build does not establish availability of GIO on the Q2.

## A gamepad's buttons

To set up another gamepad, edit `.q2/apps/devices/buttons` on the card. If Q2 Pod hasn’t moved Devices yet, use `.devices/buttons`. Write one line per gamepad with its name as the Bluetooth list shows it, `=`, then the buttons in order, each one of `A B X Y LB RB View Menu Xbox LS RS Up Down Left Right`, or `-` for none. Buttons after the line's last word keep their places above. Devices reads the line when the gamepad connects, and an update leaves the file.

```
Bluetooth Gamepad=B A Y X LB RB - - View Menu LS RS Xbox
```

makes button 1 B, 2 A, 3 Y and 4 X, 7 and 8 nothing, and 13 the Xbox button, Return in a game.

## Limits

- One device at a time: a second that connects takes the first's place.
- Bluetooth Classic only (above).
- While Devices runs, the Q2's Bluetooth uses L2CAP's basic mode on every link (`disable_ertm` on), as an Xbox controller drops the link when it is offered the enhanced mode. Headphones and phones play as before, but a phone or car may lose AVRCP browsing; track info, play controls and audio are unaffected. Devices puts the setting back when it stops, and a restart of the Q2 does too.
- Only a device paired with the Q2 is read.
- Devices reads a remote's or another gamepad's buttons from the layout it describes when it pairs, as the Q2 keeps it. One paired before Devices was installed works too.

## For game authors

A card game reads the controller itself by binding a datagram socket at `/tmp/q2-devices.pad`. While it does, Devices presses none of the Q2's controls except the Xbox button, which is Return (held, it leaves the game, as Return's hold does), and sends each controller report as one line:

```
p BUTTONS LX LY RX RY LT RT
```

- `BUTTONS`, in hex: A 1, B 2, X 4, Y 8, LB 10, RB 20, View 40, Menu 80, Xbox 100, LS 200, RS 400, D-pad up 800, down 1000, left 2000, right 4000.
- `LX LY RX RY`: the sticks, -32768 to 32767 from centre, x rising to the right and y rising down.
- `LT RT`: the triggers, 0 to 1023.
- A disconnect sends `p 0 0 0 0 0 0 0`.
- Another gamepad's line has its buttons as above, its hat as the D-pad, its X, Y, Z, Rx, Ry and Rz axes, in the order its layout lists them, as `LX LY RX RY LT RT`, and Brake and Accelerator as `LT` and `RT`.

Once the socket is closed (the game ended), Devices drives the Q2 again. A remote is not sent to the game: its keys stay the Q2's.

A game's own input never reaches Q2 Pod, so while a game reads the controller, Devices touches `/tmp/q2-addon.seen` at most every 2 seconds; Q2 Pod takes a new time on it as input, and doesn't end the game as idle.

Put `needs=devices` in the game's `q2app`: the App Store then installs Devices with the game. Devices runs while Bluetooth is on, whether a game is running or not.

## Building

`make` builds `dist/devices.zip` with clang and ld.lld for the Q2 (mipsel, glibc 2.28), against the Q2 sysroot in `~/.cache/q2/sysroot` (`make SYSROOT=…`).

| Command | Does |
| --- | --- |
| `make` | Builds `dist/.devices/` and `dist/devices.zip`, the card app |
| `make check` | Builds `tests/check.c` for this computer and runs it under ASan and UBSan, and checks `run`'s syntax |
| `make clean` | Removes `build/` and `dist/` |

`q2-devices -v` prints each report and what it maps to; `-n` prints only and presses nothing.

The code is C11, formatted with clang-format (`.clang-format`). `src/crt-q2.c` is kept as it came.

## Credits

The Xbox decoder, the button mapping, the wheel finger and the game feed are Carbon-66's, written for Q2 Pod as q2pad.

## Licence

GPL-3.0-only. `src/crt-q2.c` is GPL-2.0-or-later, from q2-groovebox.

## USB keyboards (experimental)

The normal service scans USB hidraw interfaces while Bluetooth is enabled.
A connected Bluetooth input device takes priority; USB resumes when it disconnects.
For USB-only testing with the normal service stopped, run:

```sh
q2-devices --usb auto --uinput
````

Requires USB host mode, a USB HID keyboard interface exposed as /dev/hidrawN,
and uinput for virtual Linux keyboard output. USB receivers with a keyboard HID
interface may work. The service does not switch USB roles or detach kernel drivers.
Native text entry, target build and actual USB host support require physical testing.
The default service still stops when Bluetooth is disabled. BLE requires the
optional GIO build and standalone mode; it is not enabled in the standard package.
