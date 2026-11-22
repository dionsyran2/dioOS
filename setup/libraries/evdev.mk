LIB_PACKAGES += build_libevdev build_evdev

LIBEVDEV_VERSION = libevdev-1.9.1
LIBEVDEV_URL = https://www.freedesktop.org/software/libevdev/$(LIBEVDEV_VERSION).tar.xz

XF86_INPUT_EVDEV_VERSION = xf86-input-evdev-2.10.6
XF86_INPUT_EVDEV_URL = https://www.x.org/releases/individual/driver/$(XF86_INPUT_EVDEV_VERSION).tar.bz2

build_libevdev: build_mtdev
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)
ifeq ($(BUILD_EVDEV),y)
	$(MAKE) make_libevdev
endif
else
	$(MAKE) make_libevdev
endif
endif

make_libevdev:
	@echo "Building libevdev..."
	@if [ ! -f $(TMPDIR)/$(LIBEVDEV_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(LIBEVDEV_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBEVDEV_VERSION).tar.xz
	
	cd $(TMPDIR)/$(LIBEVDEV_VERSION) && \
	CC="$(CROSS_GCC)" \
	LD="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ld" \
	LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib" \
	CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
	CFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
	./configure \
		--host=$(TARGET_ARCH) \
		--prefix=/usr \
		--disable-static

	$(MAKE) -C $(TMPDIR)/$(LIBEVDEV_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(LIBEVDEV_VERSION) DESTDIR=$(DISKDIR) install

build_evdev: build_xorg build_libevdev
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)
ifeq ($(BUILD_EVDEV),y)
	$(MAKE) make_evdev
endif
else
	$(MAKE) make_evdev
endif
endif

make_evdev:
	@echo "Building evdev..."
	@if [ ! -f $(TMPDIR)/$(XF86_INPUT_EVDEV_VERSION).tar.bz2 ]; then wget -P $(TMPDIR) $(XF86_INPUT_EVDEV_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(XF86_INPUT_EVDEV_VERSION).tar.bz2

	cd $(TMPDIR)/$(XF86_INPUT_EVDEV_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/share/pkgconfig:$(DISKDIR)/usr/lib/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	CC="$(CROSS_GCC)" \
	LD="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ld" \
	LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu" \
	CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/xorg -I$(DISKDIR)/usr/include/pixman-1 -I$(DISKDIR)/usr/include/libevdev-1.0" \
	CFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/xorg -I$(DISKDIR)/usr/include/pixman-1 -I$(DISKDIR)/usr/include/libevdev-1.0" \
	./configure \
		--host=$(TARGET_ARCH) \
		--prefix=/usr \
		--disable-libudev \
		--disable-mtdev \
		--with-pkgconfigdir=/usr/share/pkgconfig

	$(MAKE) -C $(TMPDIR)/$(XF86_INPUT_EVDEV_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(XF86_INPUT_EVDEV_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install