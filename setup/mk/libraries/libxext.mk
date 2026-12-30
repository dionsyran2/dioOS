LIBXEXT_KIND         = lib
LIBXEXT_VERSION      = 1.3.6
LIBXEXT_TARBALL      = libXext-$(LIBXEXT_VERSION).tar.xz
LIBXEXT_DIR          = $(TMPDIR)/libXext-$(LIBXEXT_VERSION)
LIBXEXT_SITE         = https://www.x.org/archive/individual/lib
LIBXEXT_CONFIG       = CONFIG_X11
LIBXEXT_DEPS         = libx11
LIBXEXT_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --disable-specs --with-pkgconfigdir=/usr/share/pkgconfig
LIBXEXT_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxext))