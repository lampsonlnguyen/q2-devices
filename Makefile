# Devices for the Shanling Q2. `make` builds the card app into dist/.devices/ and dist/devices.zip
# (needs the Q2 sysroot, see README); `make check` builds tests/check.c for this computer and runs
# it under ASan and UBSan.
SYSROOT ?= $(HOME)/.cache/q2/sysroot
CC_Q2 = clang -D_GNU_SOURCE --target=mipsel-linux-gnu --sysroot=$(SYSROOT) -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008
CFLAGS = -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -fno-strict-aliasing
LDFLAGS_Q2 = -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack \
             --hash-style=sysv --build-id=none -s
Q2_LIBS = $(SYSROOT)/lib/libc.so.6 --no-as-needed $(SYSROOT)/lib/ld-linux-mipsn8.so.1
HOST_CFLAGS = -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -D_GNU_SOURCE -fsanitize=address,undefined \
              -fno-sanitize-recover=all
DIST = dist/.devices

all: $(DIST)/q2-devices $(DIST)/q2app $(DIST)/run dist/devices.zip

build/q2/%.o: src/%.c
	@mkdir -p build/q2
	$(CC_Q2) $(CFLAGS) -c $< -o $@
$(DIST)/q2-devices: build/q2/devices.o build/q2/crt-q2.o
	@mkdir -p $(DIST)
	ld.lld $(LDFLAGS_Q2) -o $@ $^ $(Q2_LIBS)
$(DIST)/q2app: q2app
	@mkdir -p $(DIST)
	cp $< $@
$(DIST)/run: run
	@mkdir -p $(DIST)
	cp $< $@
	chmod 755 $@
dist/devices.zip: $(DIST)/q2-devices $(DIST)/q2app $(DIST)/run
	cd dist && rm -f devices.zip && zip -qX devices.zip .devices/q2app .devices/run .devices/q2-devices
	@ls -l $@

build/q2/devices.o: src/keyboard-uinput.h src/keyboard-usb.h
build/host/check: tests/check.c src/devices.c src/keyboard-uinput.h include/q2_keyboard.h
	@mkdir -p build/host
	cc $(HOST_CFLAGS) -o $@ tests/check.c
check: build/host/check
	sh -n run
	./build/host/check

clean:
	rm -rf build dist
.PHONY: all check clean

# Optional standalone BLE binary. Keep the normal card build dependency-free.
# Use only target pkg-config metadata; never link host GLib into MIPS.
GATT_PKG = env PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR=$(SYSROOT) PKG_CONFIG_LIBDIR=$(SYSROOT)/usr/lib/pkgconfig:$(SYSROOT)/lib/pkgconfig:$(SYSROOT)/usr/share/pkgconfig:$(SYSROOT)/usr/lib/mipsel-linux-gnu/pkgconfig pkg-config
gatt-check:
	$(GATT_PKG) --exists gio-2.0
	$(GATT_PKG) --cflags --libs gio-2.0
build/q2/devices-gatt.o: src/devices.c src/keyboard-gatt.h src/keyboard-uinput.h src/keyboard-usb.h
	@mkdir -p build/q2
	$(CC_Q2) $(CFLAGS) -DQ2_GATT $$($(GATT_PKG) --cflags gio-2.0) -c $< -o $@
gatt: gatt-check build/q2/devices-gatt.o build/q2/crt-q2.o
	@mkdir -p dist
	ld.lld $(LDFLAGS_Q2) -o dist/q2-devices-gatt build/q2/devices-gatt.o build/q2/crt-q2.o $(Q2_LIBS) $$($(GATT_PKG) --libs gio-2.0) -rpath-link $(SYSROOT)/lib -rpath-link $(SYSROOT)/usr/lib
.PHONY: gatt gatt-check
