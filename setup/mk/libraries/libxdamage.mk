LIBXDAMAGE_KIND         = lib
LIBXDAMAGE_VERSION      = 1.1.7
LIBXDAMAGE_TARBALL      = libXdamage-$(LIBXDAMAGE_VERSION).tar.xz
LIBXDAMAGE_DIR          = $(TMPDIR)/libXdamage-$(LIBXDAMAGE_VERSION)
LIBXDAMAGE_SITE         = https://www.x.org/releases/individual/lib
LIBXDAMAGE_CONFIG       = CONFIG_X11
LIBXDAMAGE_DEPS         = xorg libxt
LIBXDAMAGE_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXDAMAGE_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxdamage))