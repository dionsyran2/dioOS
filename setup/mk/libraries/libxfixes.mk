LIBXFIXES_KIND         = lib
LIBXFIXES_VERSION      = 6.0.2
LIBXFIXES_TARBALL      = libXfixes-$(LIBXFIXES_VERSION).tar.xz
LIBXFIXES_DIR          = $(TMPDIR)/libXfixes-$(LIBXFIXES_VERSION)
LIBXFIXES_SITE         = https://www.x.org/releases/individual/lib
LIBXFIXES_CONFIG       = CONFIG_X11
LIBXFIXES_DEPS         = xorg libxt
LIBXFIXES_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXFIXES_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxfixes))