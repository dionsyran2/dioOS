PIXMAN_KIND         = lib
PIXMAN_VERSION      = 0.42.2
PIXMAN_TARBALL      = pixman-$(PIXMAN_VERSION).tar.gz
PIXMAN_DIR          = $(TMPDIR)/pixman-$(PIXMAN_VERSION)
PIXMAN_SITE         = https://xorg.freedesktop.org/archive/individual/lib
PIXMAN_CONFIG       = CONFIG_X11
PIXMAN_DEPS         = libx11
PIXMAN_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --disable-gtk --disable-libpng LIBS="-lm"
PIXMAN_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,pixman))