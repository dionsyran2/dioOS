LIBEVDEV_KIND      = lib
LIBEVDEV_VERSION   = 1.9.1
LIBEVDEV_TARBALL   = libevdev-$(LIBEVDEV_VERSION).tar.xz
LIBEVDEV_SITE      = https://www.freedesktop.org/software/libevdev
LIBEVDEV_CONFIG    = CONFIG_X11
LIBEVDEV_DEPS      = mtdev
LIBEVDEV_CONF_OPTS = --disable-static

$(eval $(call autotools-package,libevdev))

EVDEV_KIND    = lib
EVDEV_VERSION = 2.10.6
EVDEV_TARBALL = xf86-input-evdev-$(EVDEV_VERSION).tar.bz2
EVDEV_DIR     = $(TMPDIR)/xf86-input-evdev-$(EVDEV_VERSION)
EVDEV_SITE    = https://www.x.org/releases/individual/driver
EVDEV_CONFIG  = CONFIG_X11
EVDEV_DEPS    = xorg libevdev
EVDEV_CONF_ENV = \
	CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/xorg -I$(DISKDIR)/usr/include/pixman-1 -I$(DISKDIR)/usr/include/libevdev-1.0" \
	CFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/xorg -I$(DISKDIR)/usr/include/pixman-1 -I$(DISKDIR)/usr/include/libevdev-1.0"
EVDEV_CONF_OPTS    = --disable-libudev --disable-mtdev --with-pkgconfigdir=/usr/share/pkgconfig
EVDEV_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,evdev))