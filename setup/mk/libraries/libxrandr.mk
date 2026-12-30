LIBXRANDR_KIND         = lib
LIBXRANDR_VERSION      = 1.5.4
LIBXRANDR_TARBALL      = libXrandr-$(LIBXRANDR_VERSION).tar.xz
LIBXRANDR_DIR          = $(TMPDIR)/libXrandr-$(LIBXRANDR_VERSION)
LIBXRANDR_SITE         = https://www.x.org/releases/individual/lib
LIBXRANDR_CONFIG       = CONFIG_X11
LIBXRANDR_DEPS         = xorg libexpat
LIBXRANDR_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXRANDR_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxrandr))