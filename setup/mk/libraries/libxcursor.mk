LIBXCURSOR_KIND         = lib
LIBXCURSOR_VERSION      = 1.2.3
LIBXCURSOR_TARBALL      = libXcursor-$(LIBXCURSOR_VERSION).tar.xz
LIBXCURSOR_DIR          = $(TMPDIR)/libXcursor-$(LIBXCURSOR_VERSION)
LIBXCURSOR_SITE         = https://www.x.org/releases/individual/lib
LIBXCURSOR_CONFIG       = CONFIG_X11
LIBXCURSOR_DEPS         = xorg libxt
LIBXCURSOR_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXCURSOR_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxcursor))