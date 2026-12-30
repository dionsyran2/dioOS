LIBXCOMPOSITE_KIND         = lib
LIBXCOMPOSITE_VERSION      = 0.4.7
LIBXCOMPOSITE_TARBALL      = libXcomposite-$(LIBXCOMPOSITE_VERSION).tar.xz
LIBXCOMPOSITE_DIR          = $(TMPDIR)/libXcomposite-$(LIBXCOMPOSITE_VERSION)
LIBXCOMPOSITE_SITE         = https://www.x.org/releases/individual/lib
LIBXCOMPOSITE_CONFIG       = CONFIG_X11
LIBXCOMPOSITE_DEPS         = xorg libxt
LIBXCOMPOSITE_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXCOMPOSITE_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxcomposite))