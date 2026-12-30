LIBXAU_KIND         = lib
LIBXAU_VERSION      = 1.0.11
LIBXAU_TARBALL      = libXau-$(LIBXAU_VERSION).tar.xz
LIBXAU_DIR          = $(TMPDIR)/libXau-$(LIBXAU_VERSION)
LIBXAU_SITE         = https://www.x.org/archive/individual/lib
LIBXAU_CONFIG       = CONFIG_X11
LIBXAU_DEPS         = glibc util_macros
LIBXAU_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXAU_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxau))